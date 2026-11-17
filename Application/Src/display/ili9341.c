#include "display/ili9341.h"

#include "app_util.h"
#include "cmsis_os2.h"
#include "display/spi1_bus.h"
#include "main.h"
#include <stdatomic.h>

/* This graphic LCD receives commands and pixel data over SPI. Unlike the
 * parallel character LCD in the lecture, SPI supplies the clock and serial
 * data; DCX chooses command or data and CS selects this device. The basic
 * drawing sequence is still: initialize, select an area, then write pixels. */
#define ILI9341_DMA_TIMEOUT_MS 1000U
#define ILI9341_FILL_PIXELS (ILI9341_WIDTH * 8U)

/* ILI9341 datasheet sections 8.2-8.4 describe these command bytes. The
 * command is sent with DCX low; any following parameters use DCX high.
 * These are controller commands, not the character-LCD codes in the lecture. */
#define CMD_SOFT_RESET 0x01U        /* Reset controller state in software. */
#define CMD_ENTER_SLEEP 0x10U       /* Enter sleep mode. */
#define CMD_EXIT_SLEEP 0x11U        /* Leave sleep mode. */
#define CMD_ENTER_NORMAL 0x13U      /* Select normal display mode. */
#define CMD_DISPLAY_ON 0x29U        /* Turn the display output on. */
#define CMD_COLUMN_ADDRESS 0x2AU    /* Set first and last column. */
#define CMD_PAGE_ADDRESS 0x2BU      /* Set first and last page (row). */
#define CMD_MEMORY_WRITE 0x2CU      /* Write pixels into the selected window. */
#define CMD_MADCTL 0x36U            /* Memory access and color order. */
#define CMD_PIXEL_FORMAT 0x3AU      /* Select bits per pixel. */
#define CMD_INTERFACE_CONTROL 0xF6U /* Configure controller interfaces. */

extern SPI_HandleTypeDef hspi1;

/* One UI task uses the driver, so one completion token and one reusable fill
 * buffer are sufficient. DMA reads the buffer until completion or abort. */
static osSemaphoreId_t dma_done;
static _Atomic HAL_StatusTypeDef dma_status;
static uint8_t fill_buffer[ILI9341_FILL_PIXELS * 2U];

_Static_assert(__atomic_always_lock_free(sizeof(dma_status), 0),
               "ILI9341 DMA status must be lock-free in the interrupt handler");

/* SPI1 sends bytes, most significant bit first. Store the high byte of each
 * 16-bit RGB565 color first, regardless of the CPU's in-memory byte order. */
static void put_be16(uint8_t *destination, uint16_t value) {
  destination[0] = (uint8_t)(value >> 8);
  destination[1] = (uint8_t)value;
}

/* The UI task sleeps while DMA sends pixels. The interrupt callbacks below
 * publish the result and wake it; a timeout aborts the SPI transfer. */
static HAL_StatusTypeDef wait_dma(void) {
  if (osSemaphoreAcquire(dma_done, APP_MS_TO_TICKS(ILI9341_DMA_TIMEOUT_MS)) !=
      osOK) {
    (void)HAL_SPI_Abort(&hspi1);
    return HAL_TIMEOUT;
  }
  return dma_status;
}

static HAL_StatusTypeDef transmit_dma(const uint8_t *data, uint16_t size) {
  /* Discard a completion token left from an earlier transfer before starting.
   */
  (void)osSemaphoreAcquire(dma_done, 0U);
  dma_status = HAL_BUSY;
  HAL_StatusTypeDef status = HAL_SPI_Transmit_DMA(&hspi1, data, size);
  if (status != HAL_OK) {
    return status;
  }
  return wait_dma();
}

/* DCX has the same command-versus-data role as RS in the lecture, although
 * the ILI9341 uses a serial bus rather than D0-D7 and an enable pulse. Keep
 * CS low across the command and its parameters, then release the display. */
static HAL_StatusTypeDef write_command(uint8_t command, const uint8_t *data,
                                       size_t size) {
  HAL_StatusTypeDef status;

  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET);
  status = HAL_SPI_Transmit(&hspi1, &command, 1U, 100U);
  if (status == HAL_OK && size > 0U) {
    HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
    /* HAL takes a 16-bit byte count; split larger parameter buffers. */
    while (size > 0U) {
      uint16_t count = size > UINT16_MAX ? UINT16_MAX : (uint16_t)size;
      status = HAL_SPI_Transmit(&hspi1, data, count, 100U);
      if (status != HAL_OK) {
        break;
      }
      data += count;
      size -= count;
    }
  }
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  return status;
}

static HAL_StatusTypeDef write_command_byte(uint8_t command, uint8_t value) {
  return write_command(command, &value, 1U);
}

/* Column and page commands define the destination rectangle in display RAM.
 * Their end coordinates are inclusive, so a width of one ends at x itself.
 * Each coordinate is sent high byte first. */
static HAL_StatusTypeDef set_window(uint16_t x, uint16_t y, uint16_t width,
                                    uint16_t height) {
  uint16_t x_end = (uint16_t)(x + width - 1U);
  uint16_t y_end = (uint16_t)(y + height - 1U);
  uint8_t columns[] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x_end >> 8),
                       (uint8_t)x_end};
  uint8_t pages[] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y_end >> 8),
                     (uint8_t)y_end};
  HAL_StatusTypeDef status =
      write_command(CMD_COLUMN_ADDRESS, columns, sizeof(columns));
  if (status == HAL_OK) {
    status = write_command(CMD_PAGE_ADDRESS, pages, sizeof(pages));
  }
  return status;
}

/* Select the rectangle, issue MEMORY_WRITE, then leave CS low and DCX high
 * for the pixel stream. The caller must release CS after the stream ends. */
static HAL_StatusTypeDef begin_memory_write(uint16_t x, uint16_t y,
                                            uint16_t width, uint16_t height) {
  if (width == 0U || height == 0U || x >= ILI9341_WIDTH ||
      y >= ILI9341_HEIGHT || x + width > ILI9341_WIDTH ||
      y + height > ILI9341_HEIGHT) {
    return HAL_ERROR;
  }

  HAL_StatusTypeDef status = set_window(x, y, width, height);
  if (status != HAL_OK) {
    return status;
  }

  uint8_t command = CMD_MEMORY_WRITE;
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET);
  status = HAL_SPI_Transmit(&hspi1, &command, 1U, 100U);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
  if (status != HAL_OK) {
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  }
  return status;
}

/* Split the pixel byte stream at the HAL transfer-count limit. Each DMA
 * transfer completes before the next starts, while CS remains asserted. */
static HAL_StatusTypeDef write_data(const uint8_t *pixels, size_t size) {
  while (size > 0U) {
    uint16_t count = size > UINT16_MAX ? UINT16_MAX : (uint16_t)size;
    HAL_StatusTypeDef status = transmit_dma(pixels, count);
    if (status != HAL_OK) {
      return status;
    }
    pixels += count;
    size -= count;
  }
  return HAL_OK;
}

HAL_StatusTypeDef ili9341_init(void) {
  dma_done = osSemaphoreNew(1U, 0U, NULL);
  if (dma_done == NULL) {
    return HAL_ERROR;
  }

  /* Reset the controller and allow time for its internal startup. The later
   * waits are controller execution delays, separate from SPI bus timing. */
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_RESET);
  osDelay(APP_MS_TO_TICKS(100U));
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_SET);
  osDelay(APP_MS_TO_TICKS(120U));

  /* This sequence enters sleep, resets, wakes, then selects normal mode.
   * These commands have no parameter bytes; waits separate the operations. */
  HAL_StatusTypeDef status = write_command(CMD_ENTER_SLEEP, NULL, 0U);
  if (status == HAL_OK) {
    osDelay(APP_MS_TO_TICKS(10U));
    status = write_command(CMD_SOFT_RESET, NULL, 0U);
  }
  if (status == HAL_OK) {
    osDelay(APP_MS_TO_TICKS(200U));
    status = write_command(CMD_EXIT_SLEEP, NULL, 0U);
  }
  if (status == HAL_OK) {
    osDelay(APP_MS_TO_TICKS(300U));
    status = write_command(CMD_ENTER_NORMAL, NULL, 0U);
  }

  /* Controller setup values for power, timing, display function, and gamma.
   * The table below pairs each command with its parameter bytes in order. */
  static const uint8_t power_b[] = {0x00U, 0xc1U, 0x30U};
  static const uint8_t power_on_sequence[] = {0x64U, 0x03U, 0x12U, 0x81U};
  static const uint8_t driver_timing_a[] = {0x85U, 0x00U, 0x78U};
  static const uint8_t power_a[] = {0x39U, 0x2cU, 0x00U, 0x34U, 0x02U};
  static const uint8_t pump_ratio[] = {0x20U};
  static const uint8_t driver_timing_b[] = {0x00U, 0x00U};
  static const uint8_t power_1[] = {0x23U};
  static const uint8_t power_2[] = {0x10U};
  static const uint8_t vcom_1[] = {0x3eU, 0x28U};
  static const uint8_t vcom_2[] = {0x86U};
  static const uint8_t frame_rate[] = {0x00U, 0x13U};
  static const uint8_t display_function[] = {0x0aU, 0xa2U};
  static const uint8_t interface_control[] = {0x09U, 0x30U, 0x00U};
  static const uint8_t enable_3g[] = {0x00U};
  static const uint8_t gamma_curve[] = {0x01U};
  static const uint8_t positive_gamma[] = {0x0fU, 0x31U, 0x2bU, 0x0cU, 0x0eU,
                                           0x08U, 0x4eU, 0xf1U, 0x37U, 0x07U,
                                           0x10U, 0x03U, 0x0eU, 0x09U, 0x00U};
  static const uint8_t negative_gamma[] = {0x00U, 0x0eU, 0x14U, 0x03U, 0x11U,
                                           0x07U, 0x31U, 0xc1U, 0x48U, 0x08U,
                                           0x0fU, 0x0cU, 0x31U, 0x36U, 0x0fU};

  struct command_data {
    uint8_t command;
    const uint8_t *data;
    uint8_t size;
  };
  /* The payload arrays above are sent in order, unchanged. These settings
   * configure the panel/controller; they are not pixel colors. The extended
   * register descriptions in section 8.4 specify that EXTC must be high to
   * enable those commands. This table does not write an EXTC setting. */
  static const struct command_data commands[] = {
      /* Power control B: internal power settings. */
      {0xcfU, power_b, sizeof(power_b)},
      /* Power-on sequence control. */
      {0xedU, power_on_sequence, sizeof(power_on_sequence)},
      /* Driver timing control A. */
      {0xe8U, driver_timing_a, sizeof(driver_timing_a)},
      /* Power control A: internal power settings. */
      {0xcbU, power_a, sizeof(power_a)},
      /* Pump ratio control. */
      {0xf7U, pump_ratio, sizeof(pump_ratio)},
      /* Driver timing control B. */
      {0xeaU, driver_timing_b, sizeof(driver_timing_b)},
      /* Power control 1: VRH voltage setting. */
      {0xc0U, power_1, sizeof(power_1)},
      /* Power control 2: step-up factor settings. */
      {0xc1U, power_2, sizeof(power_2)},
      /* VCOM control 1: VCOM voltage settings. */
      {0xc5U, vcom_1, sizeof(vcom_1)},
      /* VCOM control 2: VCOM offset setting. */
      {0xc7U, vcom_2, sizeof(vcom_2)},
      /* Normal-mode frame rate control. */
      {0xb1U, frame_rate, sizeof(frame_rate)},
      /* Display function control. */
      {0xb6U, display_function, sizeof(display_function)},
      /* Interface control. */
      {CMD_INTERFACE_CONTROL, interface_control, sizeof(interface_control)},
      /* Enable 3G: bit 0 is clear in 0x00. */
      {0xf2U, enable_3g, sizeof(enable_3g)},
      /* Gamma set: 0x01 selects curve 1. */
      {0x26U, gamma_curve, sizeof(gamma_curve)},
      /* Positive gamma correction parameters. */
      {0xe0U, positive_gamma, sizeof(positive_gamma)},
      /* Negative gamma correction parameters. */
      {0xe1U, negative_gamma, sizeof(negative_gamma)},
  };

  for (size_t i = 0; status == HAL_OK && i < APP_ARRAY_COUNT(commands); ++i) {
    status =
        write_command(commands[i].command, commands[i].data, commands[i].size);
  }
  /* MADCTL 0x00 clears MY, MX, and MV (address order/exchange), ML and
   * MH (refresh order), and BGR (RGB color order). Pixel format 0x55 has
   * DPI=101 and DBI=101: 16 bits per pixel for the RGB and MCU interfaces.
   * The driver sends RGB565 over the MCU serial interface (DBI). */
  if (status == HAL_OK) {
    status = write_command_byte(CMD_MADCTL, 0x00U);
  }
  if (status == HAL_OK) {
    status = write_command_byte(CMD_PIXEL_FORMAT, 0x55U);
  }
  if (status == HAL_OK) {
    osDelay(APP_MS_TO_TICKS(50U));
    status = write_command(CMD_DISPLAY_ON, NULL, 0U);
  }
  return status;
}

HAL_StatusTypeDef ili9341_write_rgb565(uint16_t x, uint16_t y, uint16_t width,
                                       uint16_t height, const uint8_t *pixels,
                                       size_t size) {
  if (pixels == NULL || size != (size_t)width * height * 2U) {
    return HAL_ERROR;
  }

  HAL_StatusTypeDef status = begin_memory_write(x, y, width, height);
  if (status == HAL_OK) {
    status = write_data(pixels, size);
  }
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  return status;
}

HAL_StatusTypeDef ili9341_fill_rect(uint16_t x, uint16_t y, uint16_t width,
                                    uint16_t height, uint16_t color) {
  if (width == 0U || height == 0U || x >= ILI9341_WIDTH ||
      y >= ILI9341_HEIGHT || x + width > ILI9341_WIDTH ||
      y + height > ILI9341_HEIGHT) {
    return HAL_ERROR;
  }

  /* Reuse eight rows of one color instead of allocating a full-screen
   * framebuffer. Repeated DMA transfers fill the selected display window. */
  for (size_t i = 0; i < ILI9341_FILL_PIXELS; ++i) {
    put_be16(&fill_buffer[i * 2U], color);
  }

  HAL_StatusTypeDef status = begin_memory_write(x, y, width, height);
  size_t remaining = (size_t)width * height * 2U;
  while (status == HAL_OK && remaining > 0U) {
    uint16_t count = remaining > sizeof(fill_buffer) ? sizeof(fill_buffer)
                                                     : (uint16_t)remaining;
    status = transmit_dma(fill_buffer, count);
    remaining -= count;
  }
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  return status;
}

/* Interrupt context: record the result and wake the waiting UI task. Pixel
 * generation, device selection, and the next transfer stay in task context. */
void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *spi) {
  if (spi == &hspi1) {
    dma_status = HAL_OK;
    (void)osSemaphoreRelease(dma_done);
  }
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *spi) {
  if (spi == &hspi1) {
    dma_status = HAL_ERROR;
    (void)osSemaphoreRelease(dma_done);
  }
}
