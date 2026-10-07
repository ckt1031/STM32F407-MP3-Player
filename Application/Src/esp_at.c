#include "esp_at.h"
#include "esp_ble.h"

#include "FreeRTOS.h"
#include "cmsis_os2.h"
#include "main.h"
#include "task.h"
#include "ui_status.h"
#include <stdio.h>
#include <string.h>

extern UART_HandleTypeDef huart2;

/* The ISR writes bytes; only EspAT reads them and sends commands. No heap or
 * worker tasks are needed. Keep receiving during TX so command echoes are safe.
 */
static uint8_t rx_byte;
static volatile uint8_t rx_buffer[512];
static volatile uint16_t rx_head;
static volatile uint16_t rx_tail;
static volatile bool rx_failed;

static void start_receive(void) {
  if (HAL_UART_Receive_IT(&huart2, &rx_byte, 1U) != HAL_OK) {
    Error_Handler();
  }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2) {
    uint16_t next = (rx_head + 1U) % sizeof(rx_buffer);
    if (next == rx_tail) {
      rx_failed = true;
    } else {
      rx_buffer[rx_head] = rx_byte;
      rx_head = next;
    }
    start_receive();
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2) {
    rx_failed = true;
    if (uart->RxState == HAL_UART_STATE_READY) {
      start_receive();
    }
  }
}

static bool wait_response(const char *expected, uint32_t timeout_ms) {
  char line[128];
  size_t length = 0U;
  bool line_overflow = false;
  uint32_t started = HAL_GetTick();

  while ((uint32_t)(HAL_GetTick() - started) < timeout_ms) {
    if (rx_failed) {
      printf("ESP-AT: UART error or RX buffer full\r\n");
      return false;
    }
    if (rx_tail == rx_head) {
      osDelay(1U);
      continue;
    }
    char byte = (char)rx_buffer[rx_tail];
    rx_tail = (rx_tail + 1U) % sizeof(rx_buffer);
    if (byte == '\r') {
      continue;
    }
    if (byte != '\n') {
      if (length < sizeof(line) - 1U) {
        line[length++] = byte;
      } else {
        line_overflow = true;
      }
      continue;
    }
    line[length] = '\0';
    /* Match complete lines, never an OK substring in an echo or notification.
     * Ignore boot banners, command echoes, and unrelated module messages. */
    if (!line_overflow) {
      if (strcmp(line, expected) == 0) {
        return !rx_failed;
      }
      if (strcmp(line, "ERROR") == 0 || strcmp(line, "FAIL") == 0 ||
          strncmp(line, "busy", 4U) == 0 || strcmp(line, "ready") == 0) {
        printf("ESP-AT: %s\r\n", line);
        return false;
      }
    }
    length = 0U;
    line_overflow = false;
  }
  printf("ESP-AT: timeout waiting for %s\r\n", expected);
  return false;
}

static bool send_command(const char *command, const char *expected,
                         uint32_t timeout_ms) {
  size_t length = strlen(command);
  if (length > UINT16_MAX) {
    return false;
  }
  /* Discard old notifications/errors before starting a new transaction.
   * Only these shared indices/flag are touched with interrupts masked. */
  taskENTER_CRITICAL();
  rx_tail = rx_head;
  rx_failed = false;
  taskEXIT_CRITICAL();

  HAL_StatusTypeDef status =
      HAL_UART_Transmit(&huart2, (uint8_t *)command, (uint16_t)length, 1000U);
  bool ok = status == HAL_OK && wait_response(expected, timeout_ms);
  printf("ESP-AT: %.*s -> %s\r\n", (int)length - 2, command,
         ok ? "OK" : "FAILED");
  return ok;
}

bool esp_at_command(const char *command) {
  return send_command(command, "OK", 2000U);
}

void esp_at_run(void) {
  bool ready = false;
  start_receive();

  for (;;) {
    if (ready) {
      ready = esp_at_command("AT\r\n");
    } else {
      /* Reset acknowledges with OK before rebooting; wait for ready instead.
       * No implicit Wi-Fi configuration, credentials, or factory restore. */
      ready = send_command("AT+RST\r\n", "ready", 10000U) &&
              esp_at_command("ATE0\r\n") && esp_ble_start_advertising();
    }
    ui_post_esp_connection_status(ready);
    osDelay(2000U);
  }
}
