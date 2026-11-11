#include "ble/ble_link.h"

#include "ble/ble_event.h"
#include "ble/ble_profile.h"
#include "ble/ble_uart.h"
#include "cmsis_os2.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/*
 * BLE link task.
 *
 * This task owns USART2 for its entire lifetime. ble_command() sends one line
 * and waits for its reply before another command can be sent, so the normal
 * STM32-to-ESP32 protocol is strictly request/response. Other tasks publish
 * requests through the LED handoff instead of touching the
 * UART directly.
 *
 * The ESP32 can emit unsolicited lines (connection changes and BLE_WRITE
 * events) while a command is outstanding. ble_wait_for() forwards those to
 * ble_event_handle() rather than mistaking them for command replies.
 */

/* Normal command response window, including peer processing time. */
#define REPLY_TIMEOUT_MS 2000U

/* One complete received line. A BLE write can contain 512 bytes encoded as
 * hex, plus two UUIDs, so leave room for the maximum BLE_WRITE event. The
 * parser discards a line that exceeds this buffer and resynchronizes at
 * '\n'. */
static char line[1120];
static size_t line_length;
static bool discard_line;
/* Read one byte and return true only when a complete non-empty line is ready.
 * False means "no line yet" (partial line, timeout, or overlong line), not a
 * fatal error; callers continue until their own deadline. */
static bool ble_read_line(uint32_t timeout_ticks) {
  uint8_t byte;

  if (!ble_uart_read_byte(&byte, timeout_ticks)) {
    return false;
  }

  if (byte == '\n') {
    bool valid = !discard_line && line_length != 0;
    line[line_length] = '\0';
    line_length = 0;
    discard_line = false;
    return valid;
  }

  if (byte == '\r' || discard_line) {
    return false;
  }

  if (line_length == sizeof(line) - 1) {
    line_length = 0;
    discard_line = true;
  } else {
    line[line_length++] = (char)byte;
  }
  return false;
}

/* Wait for a command reply while dispatching unsolicited events.
 *
 * Unexpected errors or a peer restart end the session. A notify can race
 * with a disconnect, which is handled as a normal result. */
static bool ble_wait_for(const char *expected, uint32_t timeout_ms) {
  uint32_t timeout =
      (uint32_t)(((uint64_t)timeout_ms * osKernelGetTickFreq() + 999U) / 1000U);
  uint32_t start = osKernelGetTickCount();

  while (ble_uart_receive_ok()) {
    uint32_t elapsed = osKernelGetTickCount() - start;
    if (elapsed >= timeout)
      break;

    if (!ble_read_line(timeout - elapsed))
      continue;

    if (strcmp(line, expected) == 0) {
      return true;
    }

    /* ESP_READY may already be queued when the initial PING is sent. */
    if (strcmp(line, "ESP_READY") == 0) {
      if (strcmp(expected, "PONG") == 0)
        continue;
      printf("BLE: ESP32 restarted\r\n");
      return false;
    }

    /* A peer can disconnect after the connection check but before notify. */
    if (strcmp(expected, "OK BLE_CHAR_NOTIFY") == 0 &&
        strcmp(line, "ERROR BLE_NOT_CONNECTED") == 0) {
      return true;
    }

    if (strncmp(line, "ERROR ", 6) == 0) {
      printf("BLE: %s\r\n", line);
      return false;
    }

    ble_event_handle(line);
  }

  if (ble_uart_receive_ok()) {
    printf("BLE: timeout waiting for %s\r\n", expected);
  }
  return false;
}

/* Send one command and wait for its reply before returning. All normal
 * startup, configuration, and LED operations use this path, which keeps
 * STM32-originated commands serialized. */
static bool ble_command(const char *command, const char *reply) {
  return ble_uart_write_line(command) && ble_wait_for(reply, REPLY_TIMEOUT_MS);
}

void ble_link_task(void *argument) {
  (void)argument;
  if (!ble_uart_start()) {
    osThreadExit();
  }

  /* ESP32-S3 may not be ready immediately after reset, so wait before sending
   * the first command. */
  osDelay(2000);

  /* Configure once. Both boards must start with a fresh ESP32 BLE state. */
  ble_event_reset();
  if (ble_command("PING", "PONG") && ble_profile_configure(&ble_command)) {
    while (ble_uart_receive_ok()) {
      if (ble_read_line((osKernelGetTickFreq() + 9U) / 10U)) {
        if (strcmp(line, "ESP_READY") == 0) {
          printf("BLE: ESP32 restarted\r\n");
          break;
        }
        ble_event_handle(line);
      }
      if (!ble_uart_receive_ok() ||
          (ble_event_take_disconnect() &&
           !ble_command("BLE_START", "OK BLE_START")) ||
          !ble_event_process(&ble_command)) {
        break;
      }
    }
  }

  /* No retry from this task: a failed command leaves request/reply ordering
   * uncertain, so the application requires an STM32 reset to start cleanly. */
  printf("BLE: link failed; reset both boards to retry\r\n");
  ble_uart_stop();
  uint32_t uart_error;
  if (ble_uart_error_get(&uart_error)) {
    printf("BLE: UART receive failure (HAL=0x%lX)\r\n",
           (unsigned long)uart_error);
  }
  osThreadExit();
}
