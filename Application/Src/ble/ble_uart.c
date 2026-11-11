#include "ble/ble_uart.h"

#include "cmsis_os2.h"
#include "FreeRTOS.h"
#include "stream_buffer.h"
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
#define BLE_UART_RX_FLAG 2U
#define BLE_UART_HAL_ERROR_SHIFT 8U
#define BLE_UART_ERROR_MASK                                                    \
  (BLE_UART_ERROR_FLAG | (0xFFU << BLE_UART_HAL_ERROR_SHIFT))
/* The FIFO holds one full DMA ring regardless of event boundaries. */
#define BLE_UART_DMA_SIZE 1536U

extern UART_HandleTypeDef huart2;

static StreamBufferHandle_t rx_stream;
static osThreadId_t link_thread;
/* DMA1 writes here continuously; keep the buffer in main SRAM. */
static uint8_t rx_dma[BLE_UART_DMA_SIZE];
/* Producer position copied from the circular DMA ring. UART/DMA ISRs only. */
static uint16_t dma_position;

/* Publish a UART failure without blocking the HAL callback. */
static void ble_uart_error(uint32_t error) {
  (void)osThreadFlagsSet(
      link_thread, BLE_UART_RX_FLAG | BLE_UART_ERROR_FLAG |
                       (error << BLE_UART_HAL_ERROR_SHIFT));
}

/* Copy received bytes before DMA can reuse them. There is one ISR producer
 * and one link-task consumer; both UART and DMA IRQs have the same priority. */
static void ble_uart_queue_dma(uint16_t begin, uint16_t length) {
  BaseType_t woken = pdFALSE;
  size_t sent = xStreamBufferSendFromISR(rx_stream, &rx_dma[begin], length,
                                         &woken);
  if (sent != length) {
    ble_uart_error(HAL_UART_ERROR_NONE);
  }
  if (sent != 0U) {
    (void)osThreadFlagsSet(link_thread, BLE_UART_RX_FLAG);
  }
  portYIELD_FROM_ISR(woken);
}

/* HAL reports an IDLE line boundary and the circular DMA half/transfer
 * events. The event size is measured from the start of the DMA buffer, so
 * track its position instead and copy only bytes not seen by a prior event. */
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
  uint16_t position =
      remaining == 0U ? 0U : (uint16_t)(BLE_UART_DMA_SIZE - remaining);
  if (position == dma_position) {
    return;
  }

  uint16_t contiguous =
      position > dma_position ? (uint16_t)(position - dma_position)
                              : (uint16_t)(BLE_UART_DMA_SIZE - dma_position);
  ble_uart_queue_dma(dma_position, contiguous);
  if (position != 0U && position < dma_position) {
    ble_uart_queue_dma(0U, position);
  }
  dma_position = position;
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
  rx_stream = xStreamBufferCreate(BLE_UART_DMA_SIZE, 1U);
  if (rx_stream == NULL) {
    printf("BLE: cannot allocate UART receive buffer\r\n");
    return false;
  }
  dma_position = 0U;

  /* Discard bytes and UART errors received before the task started. */
  __HAL_UART_CLEAR_OREFLAG(&huart2);
  if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_dma,
                                   (uint16_t)sizeof(rx_dma)) != HAL_OK) {
    printf("BLE: cannot start UART receiver\r\n");
    vStreamBufferDelete(rx_stream);
    rx_stream = NULL;
    return false;
  }
  return true;
}

/* Abort reception before the link task exits. The caller must not transmit or
 * read through this module after this returns. */
void ble_uart_stop(void) {
  (void)HAL_UART_AbortReceive(&huart2);
  vStreamBufferDelete(rx_stream);
  rx_stream = NULL;
  dma_position = 0U;
}

/* The task calls this only after an RX error. Abort first, so no callback can
 * touch the FIFO while it is reset or publish a stale error after it is
 * cleared. The next bytes can begin in the middle of an ESP32 line. */
bool ble_uart_restart_receive(void) {
  if (HAL_UART_AbortReceive(&huart2) != HAL_OK ||
      xStreamBufferReset(rx_stream) != pdPASS) {
    return false;
  }
  dma_position = 0U;
  (void)osThreadFlagsClear(BLE_UART_ERROR_MASK | BLE_UART_RX_FLAG);
  __HAL_UART_CLEAR_OREFLAG(&huart2);
  return HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_dma,
                                      (uint16_t)sizeof(rx_dma)) == HAL_OK;
}

/* timeout_ticks is an RTOS tick count. */
bool ble_uart_read_byte(uint8_t *byte, uint32_t timeout_ticks) {
  /* Do not block in the stream buffer: it uses the notification that also
   * carries UART error flags. Clear a stale wakeup, then recheck for data
   * before waiting so an ISR cannot be missed. */
  if (xStreamBufferReceive(rx_stream, byte, 1U, 0U) == 1U) {
    return true;
  }
  (void)osThreadFlagsWait(BLE_UART_RX_FLAG, osFlagsWaitAny, 0U);
  if (xStreamBufferReceive(rx_stream, byte, 1U, 0U) == 1U) {
    return true;
  }
  if (!ble_uart_receive_ok() ||
      (osThreadFlagsWait(BLE_UART_RX_FLAG, osFlagsWaitAny, timeout_ticks) &
       osFlagsError) != 0U) {
    return false;
  }
  return xStreamBufferReceive(rx_stream, byte, 1U, 0U) == 1U;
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
