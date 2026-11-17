#ifndef BLE_UART_H
#define BLE_UART_H

#include <stdint.h>

/* Receive failures recorded by the USART2 interrupt path. The BLE task reads
 * and clears them from its status timer. */
uint32_t ble_uart_error_take(void);
uint32_t ble_uart_overruns_take(void);

#endif
