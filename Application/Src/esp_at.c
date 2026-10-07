#include "esp_at.h"

#include "cmsis_os2.h"
#include "lwesp/lwesp.h"
#include "lwesp/lwesp_input.h"
#include "lwesp/lwesp_mem.h"
#include "main.h"
#include "system/lwesp_ll.h"
#include "ui_status.h"
#include <stdbool.h>

extern UART_HandleTypeDef huart2;
static uint8_t rx_byte;

static void start_receive(void) {
  if (HAL_UART_Receive_IT(&huart2, &rx_byte, 1U) != HAL_OK) {
    Error_Handler();
  }
}

static size_t send_data(const void *data, size_t length) {
  if (length == 0U) {
    return 0U;
  }
  if (length > UINT16_MAX ||
      HAL_UART_Transmit(&huart2, (uint8_t *)data, (uint16_t)length, 1000U) !=
          HAL_OK) {
    return 0U;
  }
  return length;
}

lwespr_t lwesp_ll_init(lwesp_ll_t *ll) {
  /* USART2 is configured by CubeMX; this application keeps 115200 baud. */
  ll->send_fn = send_data;
  return ll->uart.baudrate == huart2.Init.BaudRate ? lwespOK : lwespERR;
}

lwespr_t lwesp_ll_deinit(lwesp_ll_t *ll) {
  (void)ll;
  return HAL_UART_AbortReceive_IT(&huart2) == HAL_OK ? lwespOK : lwespERR;
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2) {
    /* LwESP buffers bytes and wakes its parser; parsing runs in a task. */
    (void)lwesp_input(&rx_byte, 1U);
    start_receive();
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2 && uart->RxState == HAL_UART_STATE_READY) {
    start_receive();
  }
}

void esp_at_run(void) {
  static uint32_t memory[1024];
  const lwesp_mem_region_t region = {memory, sizeof(memory)};
  bool ready = false;

  if (!lwesp_mem_assignmemory(&region, 1U) || lwesp_init(NULL, 1U) != lwespOK) {
    Error_Handler();
  }
  start_receive();

  for (;;) {
    lwesp_mode_t mode;
    /* Reset also identifies the module and configures the ESP-AT interface. */
    ready = (ready ? lwesp_get_wifi_mode(&mode, NULL, NULL, 1U)
                   : lwesp_reset(NULL, NULL, 1U)) == lwespOK;
    ui_post_esp_connection_status(ready);
    osDelay(2000U);
  }
}
