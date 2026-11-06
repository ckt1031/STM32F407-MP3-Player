#include "ble_link.h"

#include "ble_event.h"
#include "cmsis_os2.h"
#include "stm32f4xx_hal.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define BLE_UART_TIMEOUT_MS 1000U
#define BLE_DEVICE_NAME "ELEC3300 Music 32"
#define BLE_DIS_MANUFACTURER_NAME "454C454333333030" // ELEC3300
#define BLE_DIS_MODEL_NUMBER "4D75736963203332"      // Music 32
// STM32F407ZGT6 + ESP32-S3
#define BLE_DIS_HARDWARE_REVISION                                              \
  "53544D3332463430375A475436202B2045535033322D5333"
// CubeMX + Arduino ESP32
#define BLE_DIS_FIRMWARE_REVISION "437562654D58202B2041726475696E6F204553503332"
#define BLE_DIS_SOFTWARE_REVISION "76302E302E31" // v0.0.1

#define PLAYER_SERVICE "4bbaba4d-45cf-4cfc-bbd0-c41d84b0216f"
#define PLAYER_COMMAND "c6ce06bb-6d21-4e13-9e1e-d91e1572b8a7"
#define PLAYER_STATUS "2475b3ef-ed40-40eb-8bb5-74779352d3ea"
#define TRACK_CHAR "aa25c6b1-07d8-4158-872e-7c27a0f29cea"
#define TRACK_CHANGED "969a195c-e8a0-4f29-9c39-217f466b8d08"
#define UART_ERROR_FLAG 1U
#define UART_HAL_ERROR_SHIFT 8U
#define REPLY_TIMEOUT_MS 2000U
#define BOOT_TIMEOUT_MS 10000U

extern UART_HandleTypeDef huart2;
static osMessageQueueId_t rx_queue;
static osThreadId_t link_thread;
static uint8_t rx_byte;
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

static void ble_uart_error(uint32_t error) {
  (void)osThreadFlagsSet(link_thread,
                         UART_ERROR_FLAG | (error << UART_HAL_ERROR_SHIFT));
}

// This is called when UART2 from the ESP32-S3 receives a byte.
// It puts the byte into the queue for the link task to process.
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart) {
  if (uart != &huart2) {
    return;
  }

  // HAL may deliver the byte before calling the error callback. Rearming here
  // would clear ErrorCode and could hide an overrun or framing error.
  uint32_t error = HAL_UART_GetError(uart);
  if (error != HAL_UART_ERROR_NONE) {
    ble_uart_error(error);
    return;
  }

  if (osMessageQueuePut(rx_queue, &rx_byte, 0, 0) != osOK ||
      HAL_UART_Receive_IT(&huart2, &rx_byte, 1) != HAL_OK) {
    ble_uart_error(HAL_UART_ERROR_NONE);
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart2) {
    ble_uart_error(HAL_UART_GetError(uart));
  }
}

/* A receive failure ends the task; no partial line is treated as a reply. */
static bool ble_receive_ok(void) {
  return (osThreadFlagsGet() & UART_ERROR_FLAG) == 0U;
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

  // Obtain a byte from the UART queue.
  if (osMessageQueueGet(rx_queue, &byte, NULL, timeout_ticks) != osOK) {
    return false;
  }

  // Example: "PONG\r\n"
  // When "\n" is received, the line is complete.
  if (byte == '\n') {
    bool valid = !discard_line && line_length != 0;
    line[line_length] = '\0';
    line_length = 0;
    discard_line = false;
    return valid;
  }

  // "\r" is ignored.
  if (byte == '\r' || discard_line) {
    return false;
  }

  // If the line is too long, discard it and wait for the next "\n".
  if (line_length == sizeof(line) - 1) {
    line_length = 0;
    discard_line = true;
  } else {
    // Store the byte in the line buffer.
    line[line_length++] = (char)byte;
  }

  return false;
}

static bool ble_wait_for(const char *expected, uint32_t timeout_ms,
                         bool prefix) {
  uint32_t timeout =
      (uint32_t)(((uint64_t)timeout_ms * osKernelGetTickFreq() + 999U) / 1000U);

  uint32_t start = osKernelGetTickCount();

  while (ble_receive_ok()) {
    uint32_t elapsed = osKernelGetTickCount() - start;

    if (elapsed >= timeout) {
      break;
    }

    if (!ble_read_line(timeout - elapsed)) {
      continue;
    }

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

    // A peer can disconnect after the connection check but before notify.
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

  if (ble_receive_ok()) {
    printf("BLE: timeout waiting for %s\r\n", expected);
  }
  return false;
}

static bool ble_send_command(const char *command) {
  char tx[224];
  int length = snprintf(tx, sizeof(tx), "%s\n", command);

  if ((size_t)length >= sizeof(tx) ||
      HAL_UART_Transmit(&huart2, (uint8_t *)tx, (uint16_t)length,
                        BLE_UART_TIMEOUT_MS) != HAL_OK) {
    return false;
  }

  return true;
}

static bool ble_command(const char *command, const char *reply) {
  return ble_send_command(command) &&
         ble_wait_for(reply, REPLY_TIMEOUT_MS, false);
}

static bool ble_status_process(void) {
  if (atomic_load(&status_state) != BLE_STATUS_PENDING) {
    return true;
  }

  if (!ble_send_command("SYSTEM_STATUS") ||
      !ble_wait_for("OK SYSTEM_STATUS ", REPLY_TIMEOUT_MS, true) ||
      strlen(line) >= sizeof(status_response)) {
    return false;
  }
  strcpy(status_response, line);
  atomic_store(&status_state, BLE_STATUS_READY);
  return true;
}

static bool ble_setup(void) {
  static const struct {
    const char *command;
    const char *reply;
  } setup[] = {
      {"BLE_INIT " BLE_DEVICE_NAME, "OK BLE_INIT"},
      {"BLE_SERVICE_ADD 180A Device Information", "OK BLE_SERVICE_ADD"},
      {"BLE_CHAR_ADD 180A 2A29 READ Manufacturer Name", "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET 180A 2A29 " BLE_DIS_MANUFACTURER_NAME, "OK BLE_CHAR_SET"},
      {"BLE_CHAR_ADD 180A 2A24 READ Model Number", "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET 180A 2A24 " BLE_DIS_MODEL_NUMBER, "OK BLE_CHAR_SET"},
      {"BLE_CHAR_ADD 180A 2A27 READ Hardware Revision", "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET 180A 2A27 " BLE_DIS_HARDWARE_REVISION, "OK BLE_CHAR_SET"},
      {"BLE_CHAR_ADD 180A 2A26 READ Firmware Revision", "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET 180A 2A26 " BLE_DIS_FIRMWARE_REVISION, "OK BLE_CHAR_SET"},
      {"BLE_CHAR_ADD 180A 2A28 READ Software Revision", "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET 180A 2A28 " BLE_DIS_SOFTWARE_REVISION, "OK BLE_CHAR_SET"},
      {"BLE_SERVICE_ADD " PLAYER_SERVICE " Player Control",
       "OK BLE_SERVICE_ADD"},
      {"BLE_CHAR_ADD " PLAYER_SERVICE " " PLAYER_COMMAND " WRITE Command",
       "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_ADD " PLAYER_SERVICE " " PLAYER_STATUS " READ,NOTIFY Status",
       "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET " PLAYER_SERVICE " " PLAYER_STATUS " 000000000000",
       "OK BLE_CHAR_SET"},
      {"BLE_CHAR_ADD " PLAYER_SERVICE " " TRACK_CHAR " READ Current Track",
       "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET " PLAYER_SERVICE " " TRACK_CHAR " 00", "OK BLE_CHAR_SET"},
      {"BLE_CHAR_ADD " PLAYER_SERVICE " " TRACK_CHANGED
       " READ,NOTIFY Track Changed",
       "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET " PLAYER_SERVICE " " TRACK_CHANGED " 01",
       "OK BLE_CHAR_SET"},
      {"BLE_SERVICE_ADD " LED_SERVICE " Debug LED", "OK BLE_SERVICE_ADD"},
      {"BLE_CHAR_ADD " LED_SERVICE " " LED_CHAR " READ,WRITE,NOTIFY LED State",
       "OK BLE_CHAR_ADD"},
      {"BLE_CHAR_SET " LED_SERVICE " " LED_CHAR " 00", "OK BLE_CHAR_SET"},
      {"BLE_START", "OK BLE_START"},
  };
  for (size_t i = 0; i < sizeof(setup) / sizeof(setup[0]); i++) {
    if (!ble_command(setup[i].command, setup[i].reply))
      return false;
  }
  return true;
}

void ble_link_task(void *argument) {
  (void)argument;
  link_thread = osThreadGetId();
  rx_queue = osMessageQueueNew(1536, 1, NULL);

  if (rx_queue == NULL) {
    printf("BLE: cannot allocate UART queue\r\n");
    osThreadExit();
  }

  // Discard bytes and UART errors received before the task started.
  __HAL_UART_CLEAR_OREFLAG(&huart2);
  if (HAL_UART_Receive_IT(&huart2, &rx_byte, 1) != HAL_OK) {
    printf("BLE: cannot start UART receiver\r\n");
    (void)osMessageQueueDelete(rx_queue);
    osThreadExit();
  }

  // ESP32-S3 may not be ready immediately after reset, so wait a bit before
  // sending commands.
  osDelay(2000);

  bool booted = ble_command("PING", "PONG") &&
                ble_command("REBOOT", "OK REBOOT") &&
                ble_wait_for("ESP_READY", BOOT_TIMEOUT_MS, false);
  if (!booted && !peer_reset) {
    printf("BLE: startup failed\r\n");
  }

  while ((booted || peer_reset) && ble_receive_ok()) {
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
    if (!ble_setup()) {
      if (peer_reset)
        continue;
      break;
    }
    expected = BLE_STATUS_OFFLINE;
    (void)atomic_compare_exchange_strong(&status_state, &expected,
                                         BLE_STATUS_IDLE);
    for (;;) {
      if (!ble_receive_ok()) {
        break;
      }

      if (ble_read_line((osKernelGetTickFreq() + 9U) / 10U)) {
        if (ble_peer_reset(line))
          break;
        ble_event_handle(line);
      }

      // Continue advertising after a disconnect, so the phone can reconnect.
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
  (void)HAL_UART_AbortReceive(&huart2);
  uint32_t flags = osThreadFlagsGet();
  if ((flags & UART_ERROR_FLAG) != 0U) {
    printf("BLE: UART receive failure (HAL=0x%lX)\r\n",
           (unsigned long)(flags >> UART_HAL_ERROR_SHIFT));
  }
  (void)osMessageQueueDelete(rx_queue);
  osThreadExit();
}
