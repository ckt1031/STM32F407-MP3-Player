#include "ble/ble_uart.h"

#include "cmsis_os2.h"
#include "stm32f4xx_hal.h"

#include <stdio.h>

/*
 * USART2 transport for the ESP32-S3.
 *
 * The BLE link task owns every blocking operation in this file. The UART
 * interrupt only queues received bytes and records errors; it does not parse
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

extern UART_HandleTypeDef huart2;

/* Single-producer byte FIFO for data received from the ESP32. */
static osMessageQueueId_t rx_queue;
/* Task that owns the link; the interrupt uses this handle to report errors. */
static osThreadId_t link_thread;
/* Destination for the one-byte interrupt-driven HAL receive. */
static uint8_t rx_byte;

/* Publish a UART failure without blocking the HAL callback. */
static void ble_uart_error(uint32_t error) {
  (void)osThreadFlagsSet(
      link_thread, BLE_UART_ERROR_FLAG | (error << BLE_UART_HAL_ERROR_SHIFT));
}

/* HAL delivers one received byte here. Queue it before rearming the receiver;
 * a full FIFO or a failed rearm makes the link unusable until reset. */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart) {
  if (uart != &huart2) {
    return;
  }

  /* HAL may deliver the byte before calling the error callback. Rearming here
   * would clear ErrorCode and could hide an overrun or framing error. */
  uint32_t error = HAL_UART_GetError(uart);
  if (error != HAL_UART_ERROR_NONE) {
    ble_uart_error(error);
    return;
  }

  if (osMessageQueuePut(rx_queue, &rx_byte, 0, 0) != osOK ||
      HAL_UART_Receive_IT(&huart2, &rx_byte, 1) != HAL_OK) {
    ble_uart_error(HAL_UART_ERROR_NONE);
  }
}

/* HAL reports overrun, framing, noise, and parity failures here. The completion
 * callback can run first, so both paths publish through the same flag. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2) {
    ble_uart_error(HAL_UART_GetError(uart));
  }
}

/* Create the receive FIFO and arm one-byte interrupt reception.
 *
 * The FIFO is a byte buffer for a burst of complete UART lines, not a queue of
 * commands. Its 1536-byte capacity leaves room for one maximum-size BLE_WRITE
 * event plus the replies around it. */
bool ble_uart_start(void) {
  link_thread = osThreadGetId();
  rx_queue = osMessageQueueNew(1536, 1, NULL);
  if (rx_queue == NULL) {
    printf("BLE: cannot allocate UART queue\r\n");
    return false;
  }

  /* Discard bytes and UART errors received before the task started. */
  __HAL_UART_CLEAR_OREFLAG(&huart2);
  if (HAL_UART_Receive_IT(&huart2, &rx_byte, 1) != HAL_OK) {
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
  if (rx_queue != NULL) {
    (void)osMessageQueueDelete(rx_queue);
    rx_queue = NULL;
  }
}

/* The task calls this only after an RX error. Abort first, so no callback can
 * touch the queue while it is reset or publish a stale error after it is
 * cleared. The next bytes can begin in the middle of an ESP32 line. */
bool ble_uart_restart_receive(void) {
  if (HAL_UART_AbortReceive(&huart2) != HAL_OK ||
      osMessageQueueReset(rx_queue) != osOK) {
    return false;
  }
  (void)osThreadFlagsClear(BLE_UART_ERROR_MASK);
  __HAL_UART_CLEAR_OREFLAG(&huart2);
  return HAL_UART_Receive_IT(&huart2, &rx_byte, 1) == HAL_OK;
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
