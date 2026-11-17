#include "ble/ble_uart.h"

#include "btstack_config.h"
#include "hal_uart_dma.h"
#include "stm32f4xx_hal.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/*
 * USART2 HCI H4 transport for the ESP32-S3 controller.
 *
 * The carrier PCB is already fabricated and routes only PA2/PA3 to the ESP32,
 * with no RTS/CTS nets, and there is no time to rework the board, so hardware
 * flow control stays disabled. HCI runs at 115200 8N1 to match the controller
 * firmware.
 *
 * Reception uses the CubeMX circular DMA on DMA1 Stream 5. DMA events only
 * publish the new write position; a BTstack receive block is copied out of the
 * ring once all of its bytes have arrived. Transmission blocks the BLE task:
 * this profile sends at most a few tens of bytes per packet, so a second DMA
 * stream would not pay for itself.
 */

#define BLE_UART_RX_SIZE 1536U
#define BLE_UART_TX_TIMEOUT_MS 100U

extern UART_HandleTypeDef huart2;

static uint8_t rx_dma[BLE_UART_RX_SIZE];
/* Monotonic byte counts. The producer runs in the DMA interrupt, the consumer
 * in the BLE task. Their difference is the number of buffered bytes. */
static volatile uint32_t rx_written;
static volatile uint32_t rx_read;
/* Last DMA position already accounted for. DMA interrupt only. */
static volatile uint16_t rx_position;

static volatile uint8_t *block_buffer;
static volatile uint16_t block_length;
static volatile uint16_t block_offset;

static void (*block_received)(void);

static volatile uint32_t uart_error;
static volatile uint32_t rx_overruns;

/* Copy buffered bytes into the pending BTstack block. Returns true once the
 * whole block is available. */
static bool ble_uart_block_fill(void) {
  while (block_offset < block_length) {
    if ((uint32_t)(rx_written - rx_read) >= BLE_UART_RX_SIZE) {
      /* The consumer fell behind the DMA ring. Drop what is buffered and let
       * HCI resynchronize instead of handing over corrupted bytes. */
      rx_read = rx_written;
      rx_overruns++;
      return false;
    }
    ((uint8_t *)block_buffer)[block_offset] =
        rx_dma[rx_read % BLE_UART_RX_SIZE];
    block_offset++;
    rx_read++;
  }
  return true;
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *uart, uint16_t size) {
  (void)size;
  if (uart != &huart2) {
    return;
  }

  uint16_t remaining = (uint16_t)__HAL_DMA_GET_COUNTER(uart->hdmarx);
  uint16_t position = (uint16_t)(BLE_UART_RX_SIZE - remaining);
  if (position == BLE_UART_RX_SIZE) {
    position = 0U;
  }

  uint16_t delta = (uint16_t)(
      (position + BLE_UART_RX_SIZE - rx_position) % BLE_UART_RX_SIZE);
  if (delta == 0U) {
    return;
  }
  rx_position = position;
  rx_written += delta;

  if (block_buffer != NULL && ble_uart_block_fill()) {
    block_buffer = NULL;
    if (block_received != NULL) {
      block_received();
    }
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
  if (uart != &huart2) {
    return;
  }
  uart_error = HAL_UART_GetError(uart);
  __HAL_UART_CLEAR_OREFLAG(uart);

  /* Restart the receiver. Bytes lost to the fault stay lost; HCI discards the
   * damaged packet and resynchronizes on the next packet type. */
  rx_position = 0U;
  rx_read = rx_written;
  rx_overruns++;
  (void)HAL_UARTEx_ReceiveToIdle_DMA(uart, rx_dma, BLE_UART_RX_SIZE);
}

void hal_uart_dma_init(void) {
  block_buffer = NULL;
  block_length = 0U;
  block_offset = 0U;
  rx_written = 0U;
  rx_read = 0U;
  rx_position = 0U;
  uart_error = 0U;
  rx_overruns = 0U;

  __HAL_UART_CLEAR_OREFLAG(&huart2);
  if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_dma, BLE_UART_RX_SIZE) !=
      HAL_OK) {
    printf("BLE: cannot start UART receive\r\n");
  }
}

void hal_uart_dma_set_block_received(void (*callback)(void)) {
  block_received = callback;
}

void hal_uart_dma_set_block_sent(void (*callback)(void)) {
  (void)callback;
}

int hal_uart_dma_set_baud(uint32_t baud) {
  if (baud == huart2.Init.BaudRate) {
    return 0;
  }
  /* The controller firmware is fixed at 115200 and BTstack only changes the
   * link rate for chipsets that provide a baud change command. */
  huart2.Init.BaudRate = baud;
  if (HAL_UART_Init(&huart2) != HAL_OK) {
    return -1;
  }
  hal_uart_dma_init();
  return 0;
}

bool hal_uart_dma_send_block(const uint8_t *buffer, uint16_t length) {
  if (length == 0U) {
    return true;
  }
  if (HAL_UART_Transmit(&huart2, (uint8_t *)buffer, length,
                        BLE_UART_TX_TIMEOUT_MS) != HAL_OK) {
    uart_error = HAL_UART_GetError(&huart2);
  }
  /* The write attempt is over either way. Reporting "not sent yet" would make
   * the H4 transport wait for a completion callback that never comes. */
  return true;
}

bool hal_uart_dma_receive_block(uint8_t *buffer, uint16_t length) {
  block_offset = 0U;
  block_length = length;
  block_buffer = buffer;
  if (ble_uart_block_fill()) {
    block_buffer = NULL;
    return true;
  }
  return false;
}

void hal_uart_dma_set_csr_irq_handler(void (*csr_irq_handler)(void)) {
  (void)csr_irq_handler;
}

void hal_uart_dma_set_sleep(uint8_t sleep) { (void)sleep; }

uint32_t ble_uart_error_take(void) {
  uint32_t error = uart_error;
  uart_error = 0U;
  return error;
}

uint32_t ble_uart_overruns_take(void) {
  uint32_t overruns = rx_overruns;
  rx_overruns = 0U;
  return overruns;
}
