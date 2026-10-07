#ifndef ESP_AT_H
#define ESP_AT_H

#include <stdbool.h>

/* Send a CRLF-terminated command and wait up to 2 seconds for OK.
 * Call only from EspAT, after its UART receiver has started. */
bool esp_at_command(const char *command);

/* Start USART2 reception, reset/setup BLE, and monitor module communication.
 * Call once from EspAT. */
void esp_at_run(void);

#endif
