#include "ble/ble_uart.h"

#include "cmsis_os2.h"
#include "stm32f4xx_hal.h"

#include <stdio.h>

#define BLE_UART_TIMEOUT_MS 1000U
#define BLE_UART_ERROR_FLAG 1U
#define BLE_UART_HAL_ERROR_SHIFT 8U

extern UART_HandleTypeDef huart2;

static osMessageQueueId_t rx_queue;
static osThreadId_t link_thread;
static uint8_t rx_byte;

static void ble_uart_error(uint32_t error) {
  (void)osThreadFlagsSet(
      link_thread, BLE_UART_ERROR_FLAG | (error << BLE_UART_HAL_ERROR_SHIFT));
}

/* HAL delivers received bytes here. Queue them for the link task. */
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

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2) {
    ble_uart_error(HAL_UART_GetError(uart));
  }
}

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

void ble_uart_stop(void) {
  (void)HAL_UART_AbortReceive(&huart2);
  if (rx_queue != NULL) {
    (void)osMessageQueueDelete(rx_queue);
    rx_queue = NULL;
  }
}

bool ble_uart_read_byte(uint8_t *byte, uint32_t timeout_ticks) {
  return osMessageQueueGet(rx_queue, byte, NULL, timeout_ticks) == osOK;
}

bool ble_uart_write_line(const char *text) {
  char tx[224];
  int length = snprintf(tx, sizeof(tx), "%s\n", text);
  if (length < 0 || (size_t)length >= sizeof(tx))
    return false;

  return HAL_UART_Transmit(&huart2, (uint8_t *)tx, (uint16_t)length,
                           BLE_UART_TIMEOUT_MS) == HAL_OK;
}

bool ble_uart_receive_ok(void) {
  return (osThreadFlagsGet() & BLE_UART_ERROR_FLAG) == 0U;
}

bool ble_uart_error_get(uint32_t *error) {
  uint32_t flags = osThreadFlagsGet();
  if ((flags & BLE_UART_ERROR_FLAG) == 0U)
    return false;
  *error = flags >> BLE_UART_HAL_ERROR_SHIFT;
  return true;
}
