#ifndef ESP_AT_H
#define ESP_AT_H

#include <stdbool.h>

/* Sends an AT probe to the ESP-AT module on USART2. */
bool esp_at_check_connection(void);

#endif
