#ifndef BLE_UART_H
#define BLE_UART_H

#include <stdbool.h>
#include <stdint.h>

/* USART2 transport for the ESP32. The BLE link task must be the only caller of
 * the blocking operations; the HAL interrupt calls the callbacks in the .c. */
bool ble_uart_start(void);
void ble_uart_stop(void);
/* Link task only: abort the damaged reception, discard its queued bytes and
 * rearm the UART. No partially received line survives this operation. */
bool ble_uart_restart_receive(void);
/* Timeout is in RTOS ticks. */
bool ble_uart_read_byte(uint8_t *byte, uint32_t timeout_ticks);
/* Blocking. Appends '\n' and returns false for an oversized command. */
bool ble_uart_write_line(const char *text);
/* False after the interrupt path reports an overrun or other UART failure. */
bool ble_uart_receive_ok(void);
/* Returns false when no UART error is pending. */
bool ble_uart_error_get(uint32_t *error);

#endif
