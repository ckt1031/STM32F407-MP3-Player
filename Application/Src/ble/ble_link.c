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

/*
 * BLE link task.
 *
 * This task owns USART2 for its entire lifetime. ble_command() sends one line
 * and waits for its reply before another command can be sent, so the normal
 * STM32-to-ESP32 protocol is strictly request/response. Other tasks publish
 * requests through the atomic status and LED handoffs instead of touching the
 * UART directly.
 *
 * The ESP32 can emit unsolicited lines (connection changes and BLE_WRITE
 * events) while a command is outstanding. ble_wait_for() forwards those to
 * ble_event_handle() rather than mistaking them for command replies.
 */

/* Normal command response window, including peer processing time. */
#define REPLY_TIMEOUT_MS 2000U
/* REBOOT replies before restarting; the peer then sends ESP_READY. */
#define BOOT_TIMEOUT_MS 10000U

/* One complete received line. A BLE write can contain 512 bytes encoded as
 * hex, plus two UUIDs, so leave room for the maximum BLE_WRITE event. The
 * parser discards a line that exceeds this buffer and resynchronizes at
 * '\n'. */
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

/*
 * One-slot status request/result mailbox shared with the UI.
 *
 * UI:      IDLE   -> PENDING  (accept one request)
 * link:    PENDING -> READY   (publish the reply)
 * UI:      READY  -> IDLE     (take the reply)
 * failure: any    -> OFFLINE  (link task has exited)
 *
 * Compare-exchange prevents a second UI request from replacing one that is
 * still in flight. There is no backlog of status commands.
 */
static atomic_int status_state;
/* Written by the link task before READY; read by the UI only after READY. */
static char status_response[BLE_LINK_STATUS_SIZE];

/* Atomically claim the empty status slot. False means busy or unavailable. */
bool ble_link_request_status(void) {
  int expected = BLE_STATUS_IDLE;
  return atomic_compare_exchange_strong(&status_state, &expected,
                                        BLE_STATUS_PENDING);
}

/* Copy a completed status reply once. OFFLINE is returned as terminal text so
 * the UI does not wait forever after the link task exits. */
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

/* ESP_READY and this initialization error both mean the peer lost its BLE
 * database, so the full profile must be configured again. */
static bool ble_peer_reset(const char *text) {
  if (strcmp(text, "ESP_READY") == 0 ||
      strcmp(text, "ERROR BLE_NOT_INITIALIZED") == 0) {
    peer_reset = true;
    return true;
  }
  return false;
}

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
 * expected is compared exactly unless prefix is true. Most ERROR and
 * peer-reset lines abort normal waits; PONG synchronization and the notify
 * disconnect race are explicit exceptions. The PONG barrier drains replies
 * left by an interrupted command before setup is retried. */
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

    /* PONG is a barrier that drains replies from interrupted
     * commands before later commands reuse the same acknowledgement text. */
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

/* Send one command and wait for its reply before returning. All normal
 * startup, configuration, and LED operations use this path, which keeps
 * STM32-originated commands serialized. */
static bool ble_command(const char *command, const char *reply) {
  return ble_uart_write_line(command) &&
         ble_wait_for(reply, REPLY_TIMEOUT_MS, false);
}

/* An overrun loses bytes and can corrupt both an event and the reply to an
 * in-flight command. A newline ends any partial command at the peer; PING's
 * PONG follows earlier replies and events, all of which end in a newline. */
static bool ble_recover_receive(void) {
  uint32_t error = 0;
  (void)ble_uart_error_get(&error);
  printf("BLE: UART receive error (HAL=0x%lX); resynchronizing\r\n",
         (unsigned long)error);
  if (!ble_uart_restart_receive()) {
    return false;
  }
  line_length = 0;
  discard_line = false;
  if (!ble_uart_write_line("\nPING") ||
      !ble_wait_for("PONG", REPLY_TIMEOUT_MS, false)) {
    return false;
  }
  /* Lost connection events cannot be reconstructed from PONG. Reboot the
   * peer to establish a known disconnected state and rebuild its profile. */
  if (!ble_command("REBOOT", "OK REBOOT") ||
      !ble_wait_for("ESP_READY", BOOT_TIMEOUT_MS, false)) {
    return false;
  }
  peer_reset = true;
  return true;
}

/* Service at most one UI status request. The reply stays in `line`, so check
 * its length before copying it into the UI-visible buffer. */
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

  /* ESP32-S3 may not be ready immediately after reset, so wait before sending
   * the first command. */
  osDelay(2000);

  /* PING finds a running peer, REBOOT guarantees a known empty BLE state, and
   * ESP_READY confirms that the restarted peer can accept commands. */
  bool booted = ble_command("PING", "PONG") &&
                ble_command("REBOOT", "OK REBOOT") &&
                ble_wait_for("ESP_READY", BOOT_TIMEOUT_MS, false);
  if (!booted && !peer_reset) {
    printf("BLE: startup failed\r\n");
  }

  /* A normal failure is terminal. Only a peer reset returns here to rebuild
   * the GATT database for the newly booted ESP32. */
  while ((booted || peer_reset) && ble_uart_receive_ok()) {
    /* Keep a request or result already accepted from the UI, but reject new
     * requests while the BLE database is being rebuilt. */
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

    /* Configuration succeeded; allow new UI status requests. */
    expected = BLE_STATUS_OFFLINE;
    (void)atomic_compare_exchange_strong(&status_state, &expected,
                                         BLE_STATUS_IDLE);

    /* A receive error requires a peer reset to recover connection state. */
    for (;;) {
      bool ok = ble_uart_receive_ok();
      if (ok && ble_read_line((osKernelGetTickFreq() + 9U) / 10U)) {
        if (ble_peer_reset(line))
          break;
        ble_event_handle(line);
      }
      ok = ok && ble_uart_receive_ok();
      if (ok && ble_event_take_disconnect()) {
        ok = ble_command("BLE_START", "OK BLE_START");
      }
      if (ok) {
        ok = ble_event_process(&ble_command);
      }
      if (ok) {
        ok = ble_status_process();
      }
      if (peer_reset)
        break;
      if (!ble_uart_receive_ok()) {
        if (ble_recover_receive())
          break;
        if (peer_reset)
          break;
        ok = false;
      }
      if (!ok)
        break;
    }
    if (!peer_reset)
      break;
  }

  /* No retry from this task: a failed command leaves request/reply ordering
   * uncertain, so the application requires an STM32 reset to start cleanly. */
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
