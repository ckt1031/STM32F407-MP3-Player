#include "esp_ble.h"

#include "lwesp/lwesp_private.h"
#include <stdio.h>
#include <string.h>

/* The pinned LwESP revision has no BLE API. Keep its internal queue adapter
 * here so BLE commands still share its UART, response parser, and timeouts. */
typedef struct {
  lwesp_msg_t message; /* First member: LwESP owns and frees this allocation. */
  const char *command;
} ble_command_t;

/* Runs in LwESP's producer task; its parser handles OK/ERROR in another task. */
static lwespr_t send_command(lwesp_msg_t *message) {
  const char *command = ((ble_command_t *)message)->command;
  size_t length = strlen(command);
  return esp.ll.send_fn(command, length) == length ? lwespOK : lwespERR;
}

static bool command_ok(const char *command) {
  ble_command_t *request = lwesp_mem_calloc(1U, sizeof(*request));
  if (request == NULL) {
    printf("BLE: command allocation failed\r\n");
    return false;
  }
  /* Use the existing BLE command category with our own transmit callback.
   * Only the generic OK/ERROR response is needed for these set commands. */
  request->message.cmd_def = LWESP_CMD_BLEINIT_GET;
  request->message.is_blocking = 1U;
  request->command = command;
  lwespr_t result =
      lwespi_send_msg_to_producer_mbox(&request->message, send_command, 2000U);
  /* Log from the application task after LwESP releases its internal locks. */
  printf("BLE: %.*s -> %s (%d)\r\n", (int)strlen(command) - 2, command,
         result == lwespOK ? "OK" : result == lwespTIMEOUT ? "TIMEOUT" : "ERROR",
         (int)result);
  return result == lwespOK;
}

bool esp_ble_start_advertising(void) {
  /* Server role and GAP name, then connectable advertising on all three channels.
   * Payload: 02 01 06 = BLE flags; 14 09 + 19 ASCII bytes = complete local name.
   * The 24-byte payload fits the 31-byte legacy advertising limit. */
  return command_ok("AT+BLEINIT=2\r\n") &&
         command_ok("AT+BLENAME=\"ELEC3300 Player BLE\"\r\n") &&
         command_ok("AT+BLEADVPARAM=50,50,0,0,7,0,,\r\n") &&
         command_ok("AT+BLEADVDATA=\"0201061409454C45433333303020506C6179657220424C45\"\r\n") &&
         command_ok("AT+BLEADVSTART\r\n");
}
