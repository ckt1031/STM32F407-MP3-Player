#include "ble/ble_link.h"

#include "ble/ble_event.h"
#include "ble/ble_profile.h"
#include "ble/ble_uart.h"
#include "cmsis_os2.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define REPLY_TIMEOUT_MS 2000U
#define BOOT_TIMEOUT_MS 10000U

/* A BLE write can contain 512 bytes encoded as hex, plus UUIDs. */
static char line[1120];
static size_t line_length;
static bool discard_line;
/* Link-task owned: a peer boot invalidates the entire BLE configuration. */
static bool peer_reset;

typedef enum {
  BLE_STATUS_OFFLINE,
  BLE_STATUS_IDLE,
  BLE_STATUS_PENDING,
  BLE_STATUS_READY,
} ble_status_state_t;

static atomic_int status_state;
static char status_response[BLE_LINK_STATUS_SIZE];

bool ble_link_request_status(void) {
  int expected = BLE_STATUS_IDLE;
  return atomic_compare_exchange_strong(&status_state, &expected,
                                        BLE_STATUS_PENDING);
}

bool ble_link_take_status(char response[BLE_LINK_STATUS_SIZE]) {
  int state = atomic_load(&status_state);
  if (state == BLE_STATUS_OFFLINE) {
    strcpy(response, "SYSTEM_STATUS failed");
    return true;
  }
  if (state != BLE_STATUS_READY) {
    return false;
  }

  /* Only this consumer can submit the next request, so the reply stays stable
   * during the copy. Preserve OFFLINE if the link exits concurrently. */
  strcpy(response, status_response);
  (void)atomic_compare_exchange_strong(&status_state, &state, BLE_STATUS_IDLE);
  return true;
}

static bool ble_peer_reset(const char *text) {
  if (strcmp(text, "ESP_READY") == 0 ||
      strcmp(text, "ERROR BLE_NOT_INITIALIZED") == 0) {
    peer_reset = true;
    return true;
  }
  return false;
}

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

static bool ble_wait_for(const char *expected, uint32_t timeout_ms,
                         bool prefix) {
  uint32_t timeout =
      (uint32_t)(((uint64_t)timeout_ms * osKernelGetTickFreq() + 999U) / 1000U);
  uint32_t start = osKernelGetTickCount();

  while (ble_uart_receive_ok()) {
    uint32_t elapsed = osKernelGetTickCount() - start;
    if (elapsed >= timeout)
      break;

    if (!ble_read_line(timeout - elapsed))
      continue;

    if (prefix ? strncmp(line, expected, strlen(expected)) == 0
               : strcmp(line, expected) == 0) {
      return true;
    }

    /* PONG is a barrier: drain replies from the interrupted command before
     * sending setup commands, whose acknowledgements can share the same text.
     */
    bool synchronizing = strcmp(expected, "PONG") == 0;
    if (ble_peer_reset(line)) {
      if (synchronizing)
        continue;
      return false;
    }

    /* A peer can disconnect after the connection check but before notify. */
    if (strcmp(expected, "OK BLE_CHAR_NOTIFY") == 0 &&
        strcmp(line, "ERROR BLE_NOT_CONNECTED") == 0) {
      return true;
    }

    if (strncmp(line, "ERROR ", 6) == 0) {
      printf("BLE: %s\r\n", line);
      if (synchronizing)
        continue;
      return false;
    }

    ble_event_handle(line);
  }

  if (ble_uart_receive_ok()) {
    printf("BLE: timeout waiting for %s\r\n", expected);
  }
  return false;
}

static bool ble_command(const char *command, const char *reply) {
  return ble_uart_write_line(command) &&
         ble_wait_for(reply, REPLY_TIMEOUT_MS, false);
}

static bool ble_status_process(void) {
  if (atomic_load(&status_state) != BLE_STATUS_PENDING) {
    return true;
  }

  if (!ble_uart_write_line("SYSTEM_STATUS") ||
      !ble_wait_for("OK SYSTEM_STATUS ", REPLY_TIMEOUT_MS, true) ||
      strlen(line) >= sizeof(status_response)) {
    return false;
  }
  strcpy(status_response, line);
  atomic_store(&status_state, BLE_STATUS_READY);
  return true;
}

void ble_link_task(void *argument) {
  (void)argument;
  if (!ble_uart_start()) {
    osThreadExit();
  }

  /* ESP32-S3 may not be ready immediately after reset, so wait a bit before
   * sending commands. */
  osDelay(2000);

  bool booted = ble_command("PING", "PONG") &&
                ble_command("REBOOT", "OK REBOOT") &&
                ble_wait_for("ESP_READY", BOOT_TIMEOUT_MS, false);
  if (!booted && !peer_reset) {
    printf("BLE: startup failed\r\n");
  }

  while ((booted || peer_reset) && ble_uart_receive_ok()) {
    /* Keep an accepted status request/result across reconfiguration. */
    int expected = BLE_STATUS_IDLE;
    (void)atomic_compare_exchange_strong(&status_state, &expected,
                                         BLE_STATUS_OFFLINE);
    if (peer_reset) {
      printf("BLE: ESP32 restarted; configuring BLE\r\n");
      if (!ble_command("PING", "PONG"))
        break;
      peer_reset = false;
    }
    ble_event_reset();
    if (!ble_profile_configure(&ble_command)) {
      if (peer_reset)
        continue;
      break;
    }
    expected = BLE_STATUS_OFFLINE;
    (void)atomic_compare_exchange_strong(&status_state, &expected,
                                         BLE_STATUS_IDLE);
    for (;;) {
      if (!ble_uart_receive_ok()) {
        break;
      }

      if (ble_read_line((osKernelGetTickFreq() + 9U) / 10U)) {
        if (ble_peer_reset(line))
          break;
        ble_event_handle(line);
      }

      /* Continue advertising after a disconnect, so the phone can reconnect. */
      if (ble_event_take_disconnect() &&
          !ble_command("BLE_START", "OK BLE_START")) {
        break;
      }
      if (!ble_event_process(&ble_command)) {
        break;
      }
      if (!ble_status_process()) {
        break;
      }
    }
    if (!peer_reset)
      break;
  }

  printf("BLE: link failed; reset STM32 to retry\r\n");
  atomic_store(&status_state, BLE_STATUS_OFFLINE);
  ble_uart_stop();
  uint32_t uart_error;
  if (ble_uart_error_get(&uart_error)) {
    printf("BLE: UART receive failure (HAL=0x%lX)\r\n",
           (unsigned long)uart_error);
  }
  osThreadExit();
}
