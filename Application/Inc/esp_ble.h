#ifndef ESP_BLE_H
#define ESP_BLE_H

#include <stdbool.h>

/* Start the BLE server and advertise its name. Call after a successful reset.
 */
bool esp_ble_start_advertising(void);

#endif
