#include "../../Application/Src/ble/ble_uart.c"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

UART_HandleTypeDef huart2;
static uint32_t flags;
static uint32_t dma_counter;
static uint8_t queued[BLE_UART_DMA_SIZE];
static uint32_t queue_head;
static uint32_t queue_tail;
static char steps[32];
static size_t step_count;
static void step(char c) {
  assert(step_count + 1U < sizeof(steps));
  steps[step_count++] = c;
  steps[step_count] = '\0';
}
osThreadId_t osThreadGetId(void) { return (void *)1; }
uint32_t osThreadFlagsGet(void) { return flags; }
uint32_t osThreadFlagsSet(osThreadId_t thread, uint32_t value) {
  (void)thread;
  flags |= value;
  return flags;
}
uint32_t osThreadFlagsClear(uint32_t value) {
  if ((value & BLE_UART_ERROR_FLAG) != 0U) step('F');
  flags &= ~value;
  return flags;
}
uint32_t osThreadFlagsWait(uint32_t wanted, uint32_t options, uint32_t timeout) {
  (void)options; (void)timeout;
  if ((flags & wanted) == 0U) return osFlagsError;
  uint32_t result = flags;
  flags &= ~wanted;
  return result;
}
StreamBufferHandle_t xStreamBufferCreate(size_t capacity, size_t trigger) {
  assert(capacity == BLE_UART_DMA_SIZE && trigger == 1U);
  return (void *)2;
}
size_t xStreamBufferSendFromISR(StreamBufferHandle_t stream, const void *data,
                                size_t length, BaseType_t *woken) {
  (void)stream; (void)woken;
  assert(length != 0U);
  const uint8_t *bytes = data;
  size_t sent = 0U;
  while (sent < length && queue_tail - queue_head < BLE_UART_DMA_SIZE) {
    queued[queue_tail++ % BLE_UART_DMA_SIZE] = bytes[sent++];
  }
  return sent;
}
size_t xStreamBufferReceive(StreamBufferHandle_t stream, void *data,
                            size_t length, unsigned int timeout) {
  (void)stream; (void)timeout;
  assert(length == 1U);
  if (queue_head == queue_tail) return 0U;
  *(uint8_t *)data = queued[queue_head++ % BLE_UART_DMA_SIZE];
  return 1U;
}
BaseType_t xStreamBufferReset(StreamBufferHandle_t stream) {
  (void)stream;
  step('Q');
  queue_head = 0U;
  queue_tail = 0U;
  return pdPASS;
}
void vStreamBufferDelete(StreamBufferHandle_t stream) { (void)stream; }
uint32_t HAL_UART_GetError(UART_HandleTypeDef *uart) { return uart->error; }
HAL_StatusTypeDef HAL_UART_AbortReceive(UART_HandleTypeDef *uart) {
  (void)uart;
  step('A');
  return HAL_OK;
}
void test_clear_overrun(UART_HandleTypeDef *uart) {
  step('C');
  uart->error = 0;
}
uint32_t test_dma_counter(void) { return dma_counter; }
HAL_StatusTypeDef HAL_UARTEx_ReceiveToIdle_DMA(UART_HandleTypeDef *uart,
                                               uint8_t *data, uint16_t size) {
  (void)uart;
  (void)data;
  (void)size;
  step('R');
  return HAL_OK;
}
int main(void) {
  assert(ble_uart_start());

  /* An IDLE event publishes only the new bytes from the circular ring. */
  static const char line[] = "OK\r\n";
  memcpy(rx_dma, line, sizeof(line) - 1U);
  dma_counter = BLE_UART_DMA_SIZE - (sizeof(line) - 1U);
  HAL_UARTEx_RxEventCallback(&huart2, (uint16_t)(sizeof(line) - 1U));
  for (size_t i = 0; i < sizeof(line) - 1U; ++i) {
    uint8_t byte = 0U;
    assert(ble_uart_read_byte(&byte, 0U) && byte == (uint8_t)line[i]);
  }

  /* Many short IDLE events must use capacity by byte, not by event. */
  assert(ble_uart_restart_receive());
  for (uint16_t i = 0U; i < 100U; ++i) {
    rx_dma[i] = (uint8_t)i;
    dma_counter = BLE_UART_DMA_SIZE - i - 1U;
    HAL_UARTEx_RxEventCallback(&huart2, i + 1U);
  }
  assert(ble_uart_receive_ok());
  for (uint16_t i = 0U; i < 100U; ++i) {
    uint8_t value;
    assert(ble_uart_read_byte(&value, 0U) && value == (uint8_t)i);
  }

  /* Fill all 1536 bytes starting at an unaligned DMA position. */
  assert(ble_uart_restart_receive());
  memset(rx_dma, 'x', 4U);
  dma_counter = BLE_UART_DMA_SIZE - 4U;
  HAL_UARTEx_RxEventCallback(&huart2, 4U);
  for (uint16_t i = 0U; i < 4U; ++i) {
    uint8_t value;
    assert(ble_uart_read_byte(&value, 0U) && value == 'x');
  }
  memset(&rx_dma[4], 'a', BLE_UART_DMA_SIZE - 4U);
  dma_counter = BLE_UART_DMA_SIZE / 2U;
  HAL_UARTEx_RxEventCallback(&huart2, BLE_UART_DMA_SIZE / 2U);
  dma_counter = 0U;
  HAL_UARTEx_RxEventCallback(&huart2, BLE_UART_DMA_SIZE);
  memset(rx_dma, 'b', 4U);
  dma_counter = BLE_UART_DMA_SIZE - 4U;
  HAL_UARTEx_RxEventCallback(&huart2, 4U);
  assert(ble_uart_receive_ok());
  for (uint16_t i = 0U; i < BLE_UART_DMA_SIZE; ++i) {
    uint8_t value;
    assert(ble_uart_read_byte(&value, 0U));
    assert(value == (i < BLE_UART_DMA_SIZE - 4U ? 'a' : 'b'));
  }

  step_count = 0U;
  steps[0] = 0;
  /* A byte beyond the FIFO capacity reports an error and can be reset. */
  assert(ble_uart_restart_receive());
  memset(rx_dma, 'c', sizeof(rx_dma));
  dma_counter = BLE_UART_DMA_SIZE / 2U;
  HAL_UARTEx_RxEventCallback(&huart2, BLE_UART_DMA_SIZE / 2U);
  dma_counter = 0U;
  HAL_UARTEx_RxEventCallback(&huart2, BLE_UART_DMA_SIZE);
  dma_counter = BLE_UART_DMA_SIZE - 1U;
  HAL_UARTEx_RxEventCallback(&huart2, 1U);
  assert(!ble_uart_receive_ok());
  assert(ble_uart_restart_receive());
  assert(ble_uart_receive_ok());

  /* A transfer-complete event advances the copy position across the wrap. */
  assert(ble_uart_restart_receive());
  step_count = 0;
  steps[0] = 0;
  uint16_t half = BLE_UART_DMA_SIZE / 2U;
  memset(rx_dma, 'a', half);
  dma_counter = half;
  HAL_UARTEx_RxEventCallback(&huart2, half);
  for (uint16_t i = 0U; i < half; ++i) {
    uint8_t byte = 0U;
    assert(ble_uart_read_byte(&byte, 0U) && byte == 'a');
  }
  memset(&rx_dma[half], 'b', half);
  dma_counter = 0U;
  HAL_UARTEx_RxEventCallback(&huart2, 0U);
  for (uint16_t i = 0U; i < half; ++i) {
    uint8_t byte = 0U;
    assert(ble_uart_read_byte(&byte, 0U) && byte == 'b');
  }
  uint8_t byte = 0U;
  assert(!ble_uart_read_byte(&byte, 0U));

  step_count = 0;
  steps[0] = 0;
  huart2.error = HAL_UART_ERROR_ORE;
  HAL_UART_ErrorCallback(&huart2);
  uint32_t error = 0;
  assert(!ble_uart_receive_ok() && ble_uart_error_get(&error) && error == 8);
  assert(ble_uart_restart_receive());
  assert(strcmp(steps, "AQFCR") == 0);
  assert(ble_uart_receive_ok() && !ble_uart_error_get(&error));
  assert(!ble_uart_read_byte(&byte, 0U));
  puts("BLE UART overrun restart tests passed");
}
