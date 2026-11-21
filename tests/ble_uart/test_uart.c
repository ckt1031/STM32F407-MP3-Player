#include "ble/ble_uart.h"
#include "hal_uart_dma.h"
#include "stm32f4xx_hal.h"
#include "unity.h"

#include <stddef.h>

static DMA_HandleTypeDef rx_dma;
UART_HandleTypeDef huart2 = {.Init.BaudRate = 921600U, .hdmarx = &rx_dma};

static const uint8_t *tx_buffer;
static uint8_t *rx_buffer;
static uint16_t tx_size;
static uint16_t rx_size;
static unsigned tx_completions;
static unsigned rx_completions;
static unsigned overrun_clears;
static HAL_StatusTypeDef tx_result;
static HAL_StatusTypeDef rx_result;

void test_clear_overrun(UART_HandleTypeDef *uart) {
  TEST_ASSERT_EQUAL_PTR(&huart2, uart);
  ++overrun_clears;
}

uint32_t HAL_UART_GetError(const UART_HandleTypeDef *uart) {
  TEST_ASSERT_EQUAL_PTR(&huart2, uart);
  return uart->ErrorCode;
}

uint32_t HAL_DMA_GetError(DMA_HandleTypeDef *dma) {
  TEST_ASSERT_EQUAL_PTR(&rx_dma, dma);
  return dma->ErrorCode;
}

HAL_StatusTypeDef HAL_UART_Transmit_DMA(UART_HandleTypeDef *uart,
                                       const uint8_t *data, uint16_t size) {
  TEST_ASSERT_EQUAL_PTR(&huart2, uart);
  tx_buffer = data;
  tx_size = size;
  return tx_result;
}

HAL_StatusTypeDef HAL_UART_Receive_DMA(UART_HandleTypeDef *uart,
                                      uint8_t *data, uint16_t size) {
  TEST_ASSERT_EQUAL_PTR(&huart2, uart);
  rx_buffer = data;
  rx_size = size;
  return rx_result;
}

static void block_sent(void) { ++tx_completions; }
static void block_received(void) { ++rx_completions; }

void setUp(void) {
  tx_buffer = NULL;
  rx_buffer = NULL;
  tx_size = rx_size = 0U;
  tx_completions = rx_completions = overrun_clears = 0U;
  tx_result = rx_result = HAL_OK;
  huart2.ErrorCode = HAL_UART_ERROR_NONE;
  rx_dma.ErrorCode = HAL_DMA_ERROR_NONE;
  hal_uart_dma_init();
  hal_uart_dma_set_block_sent(block_sent);
  hal_uart_dma_set_block_received(block_received);
}

void tearDown(void) {}

static void test_init_clears_uart_and_keeps_configured_baud(void) {
  TEST_ASSERT_EQUAL_UINT(1U, overrun_clears);
  TEST_ASSERT_NULL(tx_buffer);
  TEST_ASSERT_NULL(rx_buffer);
  TEST_ASSERT_EQUAL_HEX32(HAL_UART_ERROR_NONE, ble_uart_error_take());
  TEST_ASSERT_EQUAL_INT(0, hal_uart_dma_set_baud(921600U));
  TEST_ASSERT_EQUAL_INT(-1, hal_uart_dma_set_baud(115200U));
}

static void test_tx_and_rx_pass_btstack_buffers_to_dma_and_complete_separately(void) {
  const uint8_t command[] = {0x01, 0x03, 0x0c, 0x00};
  uint8_t event[3];
  hal_uart_dma_send_block(command, sizeof(command));
  hal_uart_dma_receive_block(event, sizeof(event));

  TEST_ASSERT_EQUAL_PTR(command, tx_buffer);
  TEST_ASSERT_EQUAL_UINT(sizeof(command), tx_size);
  TEST_ASSERT_EQUAL_PTR(event, rx_buffer);
  TEST_ASSERT_EQUAL_UINT(sizeof(event), rx_size);
  TEST_ASSERT_EQUAL_UINT(0U, tx_completions);
  TEST_ASSERT_EQUAL_UINT(0U, rx_completions);

  UART_HandleTypeDef unrelated = {0};
  HAL_UART_TxCpltCallback(&unrelated);
  HAL_UART_RxCpltCallback(&unrelated);
  TEST_ASSERT_EQUAL_UINT(0U, tx_completions);
  TEST_ASSERT_EQUAL_UINT(0U, rx_completions);

  HAL_UART_TxCpltCallback(&huart2);
  TEST_ASSERT_EQUAL_UINT(1U, tx_completions);
  TEST_ASSERT_EQUAL_UINT(0U, rx_completions);
  HAL_UART_RxCpltCallback(&huart2);
  TEST_ASSERT_EQUAL_UINT(1U, tx_completions);
  TEST_ASSERT_EQUAL_UINT(1U, rx_completions);
}

static void test_completion_waits_for_its_callback_registration(void) {
  hal_uart_dma_set_block_sent(NULL);
  hal_uart_dma_set_block_received(NULL);

  HAL_UART_TxCpltCallback(&huart2);
  HAL_UART_RxCpltCallback(&huart2);
  TEST_ASSERT_EQUAL_UINT(0U, tx_completions);
  TEST_ASSERT_EQUAL_UINT(0U, rx_completions);

  hal_uart_dma_set_block_received(block_received);
  TEST_ASSERT_EQUAL_UINT(0U, tx_completions);
  TEST_ASSERT_EQUAL_UINT(1U, rx_completions);
  hal_uart_dma_set_block_sent(block_sent);
  TEST_ASSERT_EQUAL_UINT(1U, tx_completions);

  hal_uart_dma_set_block_received(block_received);
  hal_uart_dma_set_block_sent(block_sent);
  TEST_ASSERT_EQUAL_UINT(1U, rx_completions);
  TEST_ASSERT_EQUAL_UINT(1U, tx_completions);
}

static void test_rx_dma_error_does_not_report_block_complete(void) {
  rx_dma.ErrorCode = HAL_DMA_ERROR_TE;
  HAL_UART_RxCpltCallback(&huart2);
  TEST_ASSERT_EQUAL_UINT(0U, rx_completions);

  rx_dma.ErrorCode = HAL_DMA_ERROR_NONE;
  HAL_UART_RxCpltCallback(&huart2);
  TEST_ASSERT_EQUAL_UINT(1U, rx_completions);
}

static void test_failed_start_reports_dma_error_and_notifies_btstack(void) {
  const uint8_t command[] = {0x01};
  uint8_t event[3];

  tx_result = HAL_BUSY;
  hal_uart_dma_send_block(command, sizeof(command));
  TEST_ASSERT_EQUAL_UINT(1U, tx_completions);
  TEST_ASSERT_EQUAL_UINT(0U, rx_completions);
  TEST_ASSERT_EQUAL_HEX32(HAL_UART_ERROR_DMA, ble_uart_error_take());

  rx_result = HAL_ERROR;
  hal_uart_dma_receive_block(event, sizeof(event));
  TEST_ASSERT_EQUAL_UINT(1U, tx_completions);
  TEST_ASSERT_EQUAL_UINT(1U, rx_completions);
  TEST_ASSERT_EQUAL_HEX32(HAL_UART_ERROR_DMA, ble_uart_error_take());
  TEST_ASSERT_EQUAL_HEX32(HAL_UART_ERROR_NONE, ble_uart_error_take());
}

static void test_uart_errors_accumulate_until_taken(void) {
  UART_HandleTypeDef unrelated = {.ErrorCode = HAL_UART_ERROR_PE};
  HAL_UART_ErrorCallback(&unrelated);

  huart2.ErrorCode = HAL_UART_ERROR_DMA;
  HAL_UART_ErrorCallback(&huart2);
  TEST_ASSERT_EQUAL_UINT(1U, overrun_clears);

  huart2.ErrorCode = HAL_UART_ERROR_ORE | HAL_UART_ERROR_FE;
  HAL_UART_ErrorCallback(&huart2);
  TEST_ASSERT_EQUAL_UINT(2U, overrun_clears);
  TEST_ASSERT_EQUAL_HEX32(HAL_UART_ERROR_DMA | HAL_UART_ERROR_ORE | HAL_UART_ERROR_FE,
                          ble_uart_error_take());
  TEST_ASSERT_EQUAL_HEX32(HAL_UART_ERROR_NONE, ble_uart_error_take());
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_init_clears_uart_and_keeps_configured_baud);
  RUN_TEST(test_tx_and_rx_pass_btstack_buffers_to_dma_and_complete_separately);
  RUN_TEST(test_completion_waits_for_its_callback_registration);
  RUN_TEST(test_rx_dma_error_does_not_report_block_complete);
  RUN_TEST(test_failed_start_reports_dma_error_and_notifies_btstack);
  RUN_TEST(test_uart_errors_accumulate_until_taken);
  return UNITY_END();
}
