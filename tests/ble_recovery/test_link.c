#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../Application/Src/ble/ble_link.c"

static const char *incoming;
static bool receive_ok;
static bool restart_ok = true;
static bool write_ok = true;
static unsigned reboot_count;
static unsigned event_count;
static uint32_t tick;

uint32_t osKernelGetTickFreq(void) { return 1000; }
uint32_t osKernelGetTickCount(void) { return tick++; }
bool ble_uart_receive_ok(void) { return receive_ok; }
bool ble_uart_error_get(uint32_t *error) {
  *error = 8;
  return true;
}
bool ble_uart_restart_receive(void) {
  receive_ok = restart_ok;
  return restart_ok;
}
bool ble_uart_write_line(const char *text) {
  if (strcmp(text, "REBOOT") == 0) {
    ++reboot_count;
  } else {
    assert(strcmp(text, "\nPING") == 0);
  }
  return write_ok;
}
bool ble_uart_read_byte(uint8_t *byte, uint32_t timeout) {
  (void)timeout;
  if (*incoming == '\0')
    return false;
  *byte = (uint8_t)*incoming++;
  return true;
}
void ble_event_handle(const char *value) {
  if (strcmp(value, "BLE_WRITE intact") == 0)
    ++event_count;
}

int main(void) {
  /* Lost bytes, a stale error, and an intact event precede the framing
   * newline. PING must drain them before normal commands can resume. */
  incoming = "damaged tail\r\nERROR UNKNOWN_COMMAND\r\nOK BLE_CHAR_SET\r\n"
             "BLE_WRITE intact\r\nPONG\r\nOK REBOOT\r\nESP_READY\r\n";
  line_length = 9;
  discard_line = true;
  assert(ble_recover_receive());
  assert(reboot_count == 1 && event_count == 1 && line_length == 0);
  assert(receive_ok && peer_reset && strcmp(line, "ESP_READY") == 0);
  assert(!ble_wait_for("OK BLE_CHAR_SET", 10U, false));

  restart_ok = false;
  assert(!ble_recover_receive() && reboot_count == 1);
  restart_ok = true;
  write_ok = false;
  assert(!ble_recover_receive() && reboot_count == 1);
  puts("BLE UART resynchronization tests passed");
}
