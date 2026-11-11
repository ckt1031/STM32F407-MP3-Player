#include "ble/ble_uart.h"

#include "cmsis_os2.h"
#include "stm32f4xx_hal.h"

#include <stdio.h>

/*
 * USART2 transport for the ESP32-S3.
 *
 * The BLE link task owns every blocking operation in this file. The UART
 * interrupts only queue received bytes and record errors; they do not parse
 * commands or decide when a transmission is allowed.
 */

/* Time limit for one blocking transmit. Command reply timeouts live in
 * ble_link.c because they cover both transmission and the peer's response. */
#define BLE_UART_TIMEOUT_MS 1000U
/* Bit 0 flags a UART failure; remaining bits carry the HAL error code. */
#define BLE_UART_ERROR_FLAG 1U
#define BLE_UART_HAL_ERROR_SHIFT 8U
#define BLE_UART_ERROR_MASK                                                    \
  (BLE_UART_ERROR_FLAG | (0xFFU << BLE_UART_HAL_ERROR_SHIFT))
/* The FIFO holds one full DMA ring regardless of event boundaries. */
#define BLE_UART_DMA_SIZE 1536U

extern UART_HandleTypeDef huart2;

static osMessageQueueId_t rx_queue;
static osThreadId_t link_thread;
/* DMA1 writes here continuously; keep the buffer in main SRAM. */
static uint8_t rx_dma[BLE_UART_DMA_SIZE];
/* Producer position copied from the circular DMA ring. UART/DMA ISRs only. */
static uint16_t dma_position;

/* Publish a UART failure without blocking the HAL callback. */
static void ble_uart_error(uint32_t error) {
  (void)osThreadFlagsSet(
      link_thread, BLE_UART_ERROR_FLAG | (error << BLE_UART_HAL_ERROR_SHIFT));
}

/* UART IDLE and DMA half/full interrupts report receive progress. Both IRQs
 * have the same priority, so only one callback updates dma_position at a time.
 * Read the current DMA position to avoid copying the same bytes twice. */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *uart, uint16_t size) {
  (void)size;
  if (uart != &huart2) {
    return;
  }

  uint32_t error = HAL_UART_GetError(uart);
  if (error != HAL_UART_ERROR_NONE) {
    ble_uart_error(error);
    return;
  }

  uint16_t remaining = (uint16_t)__HAL_DMA_GET_COUNTER(uart->hdmarx);
  uint16_t position = (uint16_t)(BLE_UART_DMA_SIZE - remaining);
  if (position == BLE_UART_DMA_SIZE) {
    position = 0U;
  }

  /* Copy each new byte into the queue before DMA can overwrite it. */
  while (dma_position != position) {
    if (osMessageQueuePut(rx_queue, &rx_dma[dma_position], 0U, 0U) != osOK) {
      ble_uart_error(HAL_UART_ERROR_NONE);
      return;
    }
    dma_position++;
    if (dma_position == BLE_UART_DMA_SIZE) {
      dma_position = 0U;
    }
  }
}

/* HAL reports overrun, framing, noise, parity, and DMA failures here. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2) {
    ble_uart_error(HAL_UART_GetError(uart));
  }
}

/* Create the receive FIFO and arm circular DMA with IDLE detection.
 *
 * The FIFO holds received bytes, not commands. Its capacity matches the DMA
 * ring so the link task can drain one maximum-size BLE_WRITE burst. */
bool ble_uart_start(void) {
  link_thread = osThreadGetId();
  rx_queue = osMessageQueueNew(BLE_UART_DMA_SIZE, sizeof(uint8_t), NULL);
  if (rx_queue == NULL) {
    printf("BLE: cannot allocate UART receive buffer\r\n");
    return false;
  }
  dma_position = 0U;

  /* Discard bytes and UART errors received before the task started. */
  __HAL_UART_CLEAR_OREFLAG(&huart2);
  if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_dma,
                                   (uint16_t)sizeof(rx_dma)) != HAL_OK) {
    printf("BLE: cannot start UART receiver\r\n");
    (void)osMessageQueueDelete(rx_queue);
    rx_queue = NULL;
    return false;
  }
  return true;
}

/* Abort reception before the link task exits. The caller must not transmit or
 * read through this module after this returns. */
void ble_uart_stop(void) {
  (void)HAL_UART_AbortReceive(&huart2);
  (void)osMessageQueueDelete(rx_queue);
  rx_queue = NULL;
  dma_position = 0U;
}

/* The task calls this only after an RX error. Abort first, so no callback can
 * touch the FIFO while it is reset or publish a stale error after it is
 * cleared. The next bytes can begin in the middle of an ESP32 line. */
bool ble_uart_restart_receive(void) {
  if (HAL_UART_AbortReceive(&huart2) != HAL_OK ||
      osMessageQueueReset(rx_queue) != osOK) {
    return false;
  }
  dma_position = 0U;
  (void)osThreadFlagsClear(BLE_UART_ERROR_MASK);
  __HAL_UART_CLEAR_OREFLAG(&huart2);
  return HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_dma,
                                      (uint16_t)sizeof(rx_dma)) == HAL_OK;
}

/* timeout_ticks is an RTOS tick count. */
bool ble_uart_read_byte(uint8_t *byte, uint32_t timeout_ticks) {
  return osMessageQueueGet(rx_queue, byte, NULL, timeout_ticks) == osOK;
}

/* Blocking, link-task-only line transmit.
 *
 * Format into a local buffer so HAL owns the storage only for this call, and
 * append the newline that frames one UART command. The ESP32 replies with
 * CRLF-terminated lines. Reject an oversized command instead of truncating
 * it. */
bool ble_uart_write_line(const char *text) {
  char tx[224];
  int length = snprintf(tx, sizeof(tx), "%s\n", text);
  if (length < 0 || (size_t)length >= sizeof(tx))
    return false;

  return HAL_UART_Transmit(&huart2, (uint8_t *)tx, (uint16_t)length,
                           BLE_UART_TIMEOUT_MS) == HAL_OK;
}

/* True while the interrupt path has not reported a UART failure. */
bool ble_uart_receive_ok(void) {
  return (osThreadFlagsGet() & BLE_UART_ERROR_FLAG) == 0U;
}

/* Return the HAL error code recorded by the interrupt path, if any. */
bool ble_uart_error_get(uint32_t *error) {
  uint32_t flags = osThreadFlagsGet();
  if ((flags & BLE_UART_ERROR_FLAG) == 0U)
    return false;
  *error = flags >> BLE_UART_HAL_ERROR_SHIFT;
  return true;
}
