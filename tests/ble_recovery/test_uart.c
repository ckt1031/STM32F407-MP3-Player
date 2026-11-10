#include "../../Application/Src/ble/ble_uart.c"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

UART_HandleTypeDef huart2;
static uint32_t flags;
static char steps[32];
static size_t step_count;
static void step(char c) {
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
  step('F');
  flags &= ~value;
  return flags;
}
osMessageQueueId_t osMessageQueueNew(uint32_t count, uint32_t size,
                                     const void *attr) {
  (void)count;
  (void)size;
  (void)attr;
  return (void *)2;
}
osStatus_t osMessageQueuePut(osMessageQueueId_t queue, const void *value,
                             uint8_t priority, uint32_t timeout) {
  (void)queue;
  (void)value;
  (void)priority;
  (void)timeout;
  return osOK;
}
osStatus_t osMessageQueueReset(osMessageQueueId_t queue) {
  (void)queue;
  step('Q');
  return osOK;
}
osStatus_t osMessageQueueDelete(osMessageQueueId_t queue) {
  (void)queue;
  return osOK;
}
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
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *uart, uint8_t *data,
                                      uint16_t size) {
  (void)uart;
  (void)data;
  (void)size;
  step('R');
  return HAL_OK;
}
int main(void) {
  assert(ble_uart_start());
  step_count = 0;
  steps[0] = 0;
  huart2.error = HAL_UART_ERROR_ORE;
  HAL_UART_RxCpltCallback(&huart2);
  uint32_t error = 0;
  assert(!ble_uart_receive_ok() && ble_uart_error_get(&error) && error == 8);
  assert(ble_uart_restart_receive());
  assert(strcmp(steps, "AQFCR") == 0);
  assert(ble_uart_receive_ok() && !ble_uart_error_get(&error));
  puts("BLE UART overrun restart tests passed");
}
