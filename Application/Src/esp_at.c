#include "esp_at.h"
#include "esp_ble.h"

#include "cmsis_os2.h"
#include "lwesp/lwesp.h"
#include "lwesp/lwesp_input.h"
#include "lwesp/lwesp_mem.h"
#include "main.h"
#include "system/lwesp_ll.h"
#include "ui_status.h"
#include <stdbool.h>
#include <stdio.h>

/*
 * LwESP handles AT commands and responses, but needs a board-specific UART port.
 * The functions below connect it to CubeMX's USART2 using HAL callbacks.
 * esp_at_run() contains the application's initialization and status loop.
 */
extern UART_HandleTypeDef huart2;
/* HAL writes each received byte here before calling RxCpltCallback. */
static uint8_t rx_byte;

/* Arm one-byte reception. HAL must be rearmed after every completed receive. */
static void start_receive(void) {
  if (HAL_UART_Receive_IT(&huart2, &rx_byte, 1U) != HAL_OK) {
    Error_Handler();
  }
}

/* LwESP calls this from a task to transmit commands and data. */
static size_t send_data(const void *data, size_t length) {
  /* A zero-length call requests a flush; blocking HAL TX is already complete. */
  if (length == 0U) {
    return 0U;
  }
  /* HAL accepts a 16-bit length. Report failed transfers as zero bytes sent. */
  if (length > UINT16_MAX ||
      HAL_UART_Transmit(&huart2, (uint8_t *)data, (uint16_t)length, 1000U) !=
          HAL_OK) {
    return 0U;
  }
  return length;
}

/* Required LwESP hook: supply its transmit function and check the baud rate. */
lwespr_t lwesp_ll_init(lwesp_ll_t *ll) {
  /* USART2 is configured by CubeMX; this application keeps 115200 baud. */
  ll->send_fn = send_data;
  return ll->uart.baudrate == huart2.Init.BaudRate ? lwespOK : lwespERR;
}

/* Required LwESP hook: stop reception when the UART port is released. */
lwespr_t lwesp_ll_deinit(lwesp_ll_t *ll) {
  (void)ll;
  return HAL_UART_AbortReceive_IT(&huart2) == HAL_OK ? lwespOK : lwespERR;
}

/* Runs in the USART2 ISR: queue the byte, then receive the next one. */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2) {
    /* LwESP buffers bytes and wakes its parser; parsing runs in a task. */
    (void)lwesp_input(&rx_byte, 1U);
    start_receive();
  }
}

/* Restart reception if a UART error stopped it; leave an active receive alone. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2 && uart->RxState == HAL_UART_STATE_READY) {
    start_receive();
  }
}

void esp_at_run(void) {
  /* A separate, word-aligned 4 KB pool for LwESP's internal allocations. */
  static uint32_t memory[1024];
  const lwesp_mem_region_t region = {memory, sizeof(memory)};
  /* Tracks successful module setup/communication, not Wi-Fi association. */
  bool ready = false;

  /* Initialize once. LwESP creates its own command and response worker tasks.
   * Automatic reset is disabled in lwesp_opts.h so RX starts before commands. */
  if (!lwesp_mem_assignmemory(&region, 1U) || lwesp_init(NULL, 1U) != lwespOK) {
    Error_Handler();
  }
  start_receive();

  for (;;) {
    lwesp_mode_t mode;
    /* First connection or a failed probe: reset, configure ESP-AT, and advertise.
     * Otherwise query Wi-Fi mode as a harmless communication check.
     * NULL arguments omit command callbacks; 1U waits for the result. */
    if (ready) {
      ready = lwesp_get_wifi_mode(&mode, NULL, NULL, 1U) == lwespOK;
    } else {
      lwespr_t result = lwesp_reset(NULL, NULL, 1U);
      printf("ESP-AT: reset/setup -> %s (%d)\r\n",
             result == lwespOK ? "OK" : result == lwespTIMEOUT ? "TIMEOUT" : "ERROR",
             (int)result);
      ready = result == lwespOK && esp_ble_start_advertising();
    }
    /* Send the result to the UI task, which owns LVGL and the display. */
    ui_post_esp_connection_status(ready);
    osDelay(2000U);
  }
}
