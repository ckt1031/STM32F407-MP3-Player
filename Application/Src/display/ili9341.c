#include "display/ili9341.h"

#include "app_util.h"
#include "cmsis_os2.h"
#include "display/spi1_bus.h"
#include "main.h"
#include <stdatomic.h>
#include <stdbool.h>

#define ILI9341_SPI_TIMEOUT_MS 100U
#define ILI9341_DMA_TIMEOUT_MS 1000U
#define ILI9341_FILL_PIXELS (ILI9341_WIDTH * 8U)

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

static HAL_StatusTypeDef transmit_dma(const uint8_t *data, uint16_t size) {
  /* Clear any stale completion before the new transfer can interrupt us. */
  (void)osSemaphoreAcquire(dma_done, 0U);
  dma_status = HAL_BUSY;
  HAL_StatusTypeDef status = HAL_SPI_Transmit_DMA(&hspi1, data, size);
  if (status != HAL_OK) {
    return status;
  }
  /* The completion or error interrupt wakes the task. Abort on timeout. */
  if (osSemaphoreAcquire(dma_done, APP_MS_TO_TICKS(ILI9341_DMA_TIMEOUT_MS)) !=
      osOK) {
    (void)HAL_SPI_Abort(&hspi1);
    return HAL_TIMEOUT;
  }
  return dma_status;
}

/* DCX is low for the command byte and high for its parameters.
 * Keep CS low for both parts of the transaction. */
static HAL_StatusTypeDef write_command(uint8_t command, const uint8_t *data,
                                       uint16_t size) {
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET);
  HAL_StatusTypeDef status =
      HAL_SPI_Transmit(&hspi1, &command, 1U, ILI9341_SPI_TIMEOUT_MS);
  if (status == HAL_OK && size > 0U) {
    HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
    status = HAL_SPI_Transmit(&hspi1, data, size, ILI9341_SPI_TIMEOUT_MS);
  }
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  return status;
}

/* Column and page commands define the destination rectangle in display RAM.
 * Their end coordinates are inclusive, so a width of one ends at x itself.
 * Each coordinate is sent high byte first. */
static HAL_StatusTypeDef set_window(uint16_t x, uint16_t y, uint16_t width,
                                    uint16_t height) {
  uint8_t columns[4];
  uint8_t pages[4];
  put_be16(columns, x);
  put_be16(columns + 2, (uint16_t)(x + width - 1U));
  put_be16(pages, y);
  put_be16(pages + 2, (uint16_t)(y + height - 1U));
  HAL_StatusTypeDef status = write_command(0x2AU, columns, sizeof(columns));
  if (status == HAL_OK) {
    status = write_command(0x2BU, pages, sizeof(pages));
  }
  return status;
}

static bool valid_rect(uint16_t x, uint16_t y, uint16_t width,
                       uint16_t height) {
  return width > 0U && height > 0U && x < ILI9341_WIDTH && y < ILI9341_HEIGHT &&
         x + width <= ILI9341_WIDTH && y + height <= ILI9341_HEIGHT;
}

/* Select the rectangle, issue MEMORY_WRITE, then leave CS low and DCX high
 * for the pixel stream. The caller must release CS after the stream ends. */
static HAL_StatusTypeDef begin_memory_write(uint16_t x, uint16_t y,
                                            uint16_t width, uint16_t height) {
  HAL_StatusTypeDef status = set_window(x, y, width, height);
  if (status != HAL_OK) {
    return status;
  }

  uint8_t command = 0x2CU;
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET);
  status = HAL_SPI_Transmit(&hspi1, &command, 1U, ILI9341_SPI_TIMEOUT_MS);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
  if (status != HAL_OK) {
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  }
  return status;
}

/* Split the pixel byte stream at the HAL transfer-count limit. Each DMA
 * transfer completes before the next starts, while CS remains asserted. */
static HAL_StatusTypeDef write_pixel_bytes(const uint8_t *pixels, size_t size) {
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
  /* Delays precede their command. Panel-specific power and gamma values are
   * retained; the command flow follows the ILI9341 application note. */
  static const struct {
    uint8_t command;
    uint8_t parameter_count;
    uint16_t delay_before_ms;
    uint8_t parameters[15];
  } steps[] = {
      /* Power control B (CFh), datasheet 8.4.2. */
      {0xCFU, 3U, 0U, {0x00U, 0xC1U, 0x30U}},
      /* Power on sequence control (EDh), datasheet 8.4.6. */
      {0xEDU, 4U, 0U, {0x64U, 0x03U, 0x12U, 0x81U}},
      /* Driver timing control A (E8h), datasheet 8.4.3. */
      {0xE8U, 3U, 0U, {0x85U, 0x00U, 0x78U}},
      /* Power control A (CBh), datasheet 8.4.1. */
      {0xCBU, 5U, 0U, {0x39U, 0x2CU, 0x00U, 0x34U, 0x02U}},
      /* Pump ratio control (F7h), datasheet 8.4.8. */
      {0xF7U, 1U, 0U, {0x20U}},
      /* Driver timing control B (EAh), datasheet 8.4.5. */
      {0xEAU, 2U, 0U, {0x00U, 0x00U}},
      /* Power control 1 (C0h), datasheet 8.3.16. */
      {0xC0U, 1U, 0U, {0x23U}},
      /* Power control 2 (C1h), datasheet 8.3.17. */
      {0xC1U, 1U, 0U, {0x10U}},
      /* VCOM control 1 (C5h), datasheet 8.3.18. */
      {0xC5U, 2U, 0U, {0x3EU, 0x28U}},
      /* VCOM control 2 (C7h), datasheet 8.3.19. */
      {0xC7U, 1U, 0U, {0x86U}},
      /* Frame rate control 1 (B1h), datasheet 8.3.2. */
      {0xB1U, 2U, 0U, {0x00U, 0x13U}},
      /* Display function control (B6h), datasheet 8.3.7. */
      {0xB6U, 2U, 0U, {0x0AU, 0xA2U}},
      /* Memory access control (36h), datasheet 8.2.29: portrait, BGR order. */
      {0x36U, 1U, 0U, {0x08U}},
      /* Pixel format set (3Ah), datasheet 8.2.33: 16-bit RGB565. */
      {0x3AU, 1U, 0U, {0x55U}},
      /* Enable 3G (F2h), datasheet 8.4.7: parameter 00h disables 3-gamma. */
      {0xF2U, 1U, 0U, {0x00U}},
      /* Gamma set (26h), datasheet 8.2.17: gamma curve 1. */
      {0x26U, 1U, 0U, {0x01U}},
      /* Positive gamma correction (E0h), datasheet 8.3.24. */
      {0xE0U,
       15U,
       0U,
       {0x0FU, 0x31U, 0x2BU, 0x0CU, 0x0EU, 0x08U, 0x4EU, 0xF1U, 0x37U, 0x07U,
        0x10U, 0x03U, 0x0EU, 0x09U, 0x00U}},
      /* Negative gamma correction (E1h), datasheet 8.3.25. */
      {0xE1U,
       15U,
       0U,
       {0x00U, 0x0EU, 0x14U, 0x03U, 0x11U, 0x07U, 0x31U, 0xC1U, 0x48U, 0x08U,
        0x0FU, 0x0CU, 0x31U, 0x36U, 0x0FU}},
      /* Sleep out (11h), datasheet 8.2.12. */
      {0x11U, 0U, 0U, {0}},
      /* Display on (29h), datasheet 8.2.19; sleep out requires 120 ms. */
      {0x29U, 0U, 120U, {0}},
  };

  dma_done = osSemaphoreNew(1U, 0U, NULL);
  if (dma_done == NULL) {
    return HAL_ERROR;
  }

  /* Hold the reset pin low, then let the controller start before using SPI. */
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_RESET);
  osDelay(APP_MS_TO_TICKS(100U));
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_SET);
  osDelay(APP_MS_TO_TICKS(120U));

  for (size_t i = 0U; i < APP_ARRAY_COUNT(steps); ++i) {
    if (steps[i].delay_before_ms != 0U) {
      osDelay(APP_MS_TO_TICKS(steps[i].delay_before_ms));
    }
    HAL_StatusTypeDef status = write_command(
        steps[i].command, steps[i].parameters, steps[i].parameter_count);
    if (status != HAL_OK) {
      return status;
    }
  }
  return HAL_OK;
}

HAL_StatusTypeDef ili9341_write_rgb565(uint16_t x, uint16_t y, uint16_t width,
                                       uint16_t height, const uint8_t *pixels,
                                       size_t size) {
  if (!valid_rect(x, y, width, height) || pixels == NULL ||
      size != (size_t)width * height * 2U) {
    return HAL_ERROR;
  }

  HAL_StatusTypeDef status = begin_memory_write(x, y, width, height);
  if (status == HAL_OK) {
    status = write_pixel_bytes(pixels, size);
  }
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  return status;
}

HAL_StatusTypeDef ili9341_fill_rect(uint16_t x, uint16_t y, uint16_t width,
                                    uint16_t height, uint16_t color) {
  if (!valid_rect(x, y, width, height)) {
    return HAL_ERROR;
  }

  /* Reuse eight rows of one color instead of allocating a full-screen
   * framebuffer. Repeated DMA transfers fill the selected display window. */
  size_t pixels = (size_t)width * height;
  size_t fill_pixels =
      pixels < ILI9341_FILL_PIXELS ? pixels : ILI9341_FILL_PIXELS;
  for (size_t i = 0; i < fill_pixels; ++i) {
    put_be16(&fill_buffer[i * 2U], color);
  }

  HAL_StatusTypeDef status = begin_memory_write(x, y, width, height);
  size_t remaining = pixels * 2U;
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

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *const spi) {
  if (spi == &hspi1) {
    dma_status = HAL_ERROR;
    (void)osSemaphoreRelease(dma_done);
  }
}
