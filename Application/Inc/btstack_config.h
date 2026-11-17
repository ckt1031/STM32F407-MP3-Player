#ifndef BTSTACK_CONFIG_H
#define BTSTACK_CONFIG_H

#include "ble/ble_limits.h"

/*
 * BTstack configuration for the ELEC3300 music player.
 *
 * The STM32 is a BLE host only: the ESP32-S3 runs Espressif's HCI UART
 * controller firmware and owns the radio. Only LE peripheral features are
 * enabled, and every pool is sized statically so BTstack does not use the
 * FreeRTOS heap.
 */

#define HAVE_FREERTOS_TASK_NOTIFICATIONS
/* The STM32 UART can finish a block before returning, so the transport may
 * report synchronous completion. */
#define HAVE_HAL_UART_BUFFERS

#define ENABLE_BLE
#define ENABLE_LE_PERIPHERAL
#define ENABLE_LE_SECURE_CONNECTIONS
#define ENABLE_MICRO_ECC_FOR_LE_SECURE_CONNECTIONS
#define ENABLE_LOG_ERROR

/* Largest ACL payload the controller may use for this profile. */
#define HCI_ACL_PAYLOAD_SIZE (255 + 4)
#define MAX_NR_HCI_CONNECTIONS BLE_MAX_CONNECTIONS
#define MAX_NR_L2CAP_CHANNELS (2 * BLE_MAX_CONNECTIONS)
#define MAX_NR_L2CAP_SERVICES 1
#define MAX_NR_GATT_CLIENTS 1
#define MAX_NR_LE_DEVICE_DB_ENTRIES 1
#define MAX_NR_SM_LOOKUP_ENTRIES BLE_MAX_CONNECTIONS
#define MAX_NR_WHITELIST_ENTRIES 1

/* Device Information plus the Player Control service. */
#define MAX_ATT_DB_SIZE 512

#endif
