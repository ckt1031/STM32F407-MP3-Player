#ifndef BLE_UART_H
#define BLE_UART_H

#include <stdint.h>

/* Read and clear the accumulated USART2 error flags. */
uint32_t ble_uart_error_take(void);

#endif
