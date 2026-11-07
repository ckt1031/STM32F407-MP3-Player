#ifndef BLE_UART_H
#define BLE_UART_H

#include <stdbool.h>
#include <stdint.h>

/* The link task owns these USART2 operations and all receive processing. */
bool ble_uart_start(void);
void ble_uart_stop(void);
bool ble_uart_read_byte(uint8_t *byte, uint32_t timeout_ticks);
bool ble_uart_write_line(const char *text);
bool ble_uart_receive_ok(void);
/* Returns false when no UART error is pending. */
bool ble_uart_error_get(uint32_t *error);

#endif
