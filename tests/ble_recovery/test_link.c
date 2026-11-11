#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../Application/Src/ble/ble_link.c"

static const char *incoming;
static uint32_t tick;
uint32_t osKernelGetTickFreq(void) { return 1000; }
uint32_t osKernelGetTickCount(void) { return tick++; }
bool ble_uart_receive_ok(void) { return true; }
bool ble_uart_read_byte(uint8_t *byte, uint32_t timeout) {
  (void)timeout;
  if (*incoming == '\0') return false;
  *byte = (uint8_t)*incoming++;
  return true;
}
void ble_event_handle(const char *value) { (void)value; }

int main(void) {
  incoming = "ESP_READY\r\nPONG\r\n";
  assert(ble_wait_for("PONG", 100U));
  incoming = "ESP_READY\r\n";
  assert(!ble_wait_for("OK BLE_INIT", 100U));
  incoming = "ERROR BLE_NOT_INITIALIZED\r\n";
  assert(!ble_wait_for("OK BLE_CHAR_SET", 100U));
  puts("BLE link startup and failure tests passed");
}
