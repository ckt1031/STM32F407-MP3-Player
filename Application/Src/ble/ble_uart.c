#include "ble/ble_uart.h"

#include "btstack_config.h"
#include "hal_uart_dma.h"
#include "stm32f4xx_hal.h"

#include <stdatomic.h>
#include <stdint.h>

/*
 * USART2 HCI H4 transport for the ESP32-S3 at 921600 8N1 with RTS/CTS.
 * Normal DMA transfers each block directly from or to BTstack's buffer.
 */

extern UART_HandleTypeDef huart2;

static void (*block_received)(void);
static void (*block_sent)(void);
static atomic_uint uart_error;
static atomic_bool tx_callback_pending;
static atomic_bool rx_callback_pending;

_Static_assert(ATOMIC_INT_LOCK_FREE == 2,
               "UART error reporting must be lock-free");

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2) {
    void (*callback)(void) = block_sent;
    if (callback != NULL) {
      callback();
    } else {
      /* Keep the completion for the unlikely case BTstack has not registered yet. */
      atomic_store(&tx_callback_pending, true);
    }
  }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2 && HAL_DMA_GetError(uart->hdmarx) == HAL_DMA_ERROR_NONE) {
    void (*callback)(void) = block_received;
    if (callback != NULL) {
      callback();
    } else {
      /* Keep the completion for the unlikely case BTstack has not registered yet. */
      atomic_store(&rx_callback_pending, true);
    }
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2) {
    uint32_t error = HAL_UART_GetError(uart);
    atomic_fetch_or(&uart_error, error);
    if ((error & (HAL_UART_ERROR_PE | HAL_UART_ERROR_NE | HAL_UART_ERROR_FE |
                  HAL_UART_ERROR_ORE)) != 0U) {
      __HAL_UART_CLEAR_OREFLAG(uart);
    }
  }
}

void hal_uart_dma_init(void) {
  atomic_store(&uart_error, HAL_UART_ERROR_NONE);
  atomic_store(&tx_callback_pending, false);
  atomic_store(&rx_callback_pending, false);
  /* Clear startup errors once. The receive start preserves pending H4 bytes. */
  __HAL_UART_CLEAR_OREFLAG(&huart2);
}

void hal_uart_dma_set_block_received(void (*callback)(void)) {
  block_received = callback;
  if (callback != NULL && atomic_exchange(&rx_callback_pending, false)) {
    callback();
  }
}

void hal_uart_dma_set_block_sent(void (*callback)(void)) {
  block_sent = callback;
  if (callback != NULL && atomic_exchange(&tx_callback_pending, false)) {
    callback();
  }
}

int hal_uart_dma_set_baud(uint32_t baud) {
  /* The controller and CubeMX USART configuration use a fixed baud rate. */
  return baud == huart2.Init.BaudRate ? 0 : -1;
}

/* BTstack keeps each buffer valid until its completion callback. */
void hal_uart_dma_send_block(const uint8_t *buffer, uint16_t length) {
  if (HAL_UART_Transmit_DMA(&huart2, buffer, length) != HAL_OK) {
    atomic_fetch_or(&uart_error, HAL_UART_ERROR_DMA);
    if (block_sent != NULL) {
      block_sent();
    }
  }
}

void hal_uart_dma_receive_block(uint8_t *buffer, uint16_t length) {
  if (HAL_UART_Receive_DMA(&huart2, buffer, length) != HAL_OK) {
    atomic_fetch_or(&uart_error, HAL_UART_ERROR_DMA);
    if (block_received != NULL) {
      block_received();
    }
  }
}

void hal_uart_dma_set_csr_irq_handler(void (*csr_irq_handler)(void)) {
  (void)csr_irq_handler;
}

void hal_uart_dma_set_sleep(uint8_t sleep) { (void)sleep; }

uint32_t ble_uart_error_take(void) {
  return atomic_exchange(&uart_error, HAL_UART_ERROR_NONE);
}
