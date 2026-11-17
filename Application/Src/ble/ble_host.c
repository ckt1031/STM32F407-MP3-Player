#include "ble/ble_host.h"

#include "ble/ble_player.h"
#include "ble/ble_profile.h"
#include "ble/ble_uart.h"

#include "btstack.h"
#include "btstack_run_loop_freertos.h"
#include "btstack_uart_block.h"
#include "hal_time_ms.h"
#include "hci_transport_h4.h"
#include "stm32f4xx_hal.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* platform/freertos/btstack_uart_block_freertos.c has no public header. */
const btstack_uart_block_t *btstack_uart_block_freertos_instance(void);

#define BLE_DEVICE_NAME "ELEC3300 Music 32"
#define BLE_STATUS_PERIOD_MS 100U

static const bd_addr_t ble_random_address = {
    0xC0, 0x33, 0x20, 0x00, 0x00, 0x01}; /* C0:33:20:00:00:01 */

/*
 * HCI UART to the ESP32-S3 controller.
 *
 * The carrier PCB is already fabricated and has no RTS/CTS nets, with no time
 * to rework the board, so the link uses no hardware flow control. 115200 8N1
 * matches the flashed controller firmware.
 */
static const hci_transport_config_uart_t transport_config = {
    .type = HCI_TRANSPORT_CONFIG_UART,
    .baudrate_init = 115200,
    .baudrate_main = 115200,
    .flowcontrol = 0,
    .device_name = NULL,
    .parity = 0,
};

static btstack_packet_callback_registration_t hci_event_registration;
static btstack_packet_callback_registration_t sm_event_registration;
static btstack_timer_source_t status_timer;
static uint8_t adv_data[31];

uint32_t hal_time_ms(void) { return HAL_GetTick(); }

static void ble_host_advertise(void) {
  size_t length = 0U;
  size_t name_length = strlen(BLE_DEVICE_NAME);
  adv_data[length++] = 2U;
  adv_data[length++] = BLUETOOTH_DATA_TYPE_FLAGS;
  adv_data[length++] = 0x06; /* LE general discoverable, BR/EDR unsupported. */
  adv_data[length++] = (uint8_t)(name_length + 1U);
  adv_data[length++] = BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME;
  memcpy(&adv_data[length], BLE_DEVICE_NAME, name_length);
  length += name_length;

  gap_advertisements_set_data((uint8_t)length, adv_data);
  /* ADV_IND, public address, all three advertising channels. */
  gap_advertisements_set_params(0x0030, 0x0030, 0, 0, NULL, 0x07, 0);
  gap_advertisements_enable(1);
}

static void ble_host_event_handler(uint8_t packet_type, uint16_t channel,
                                   uint8_t *packet, uint16_t size) {
  (void)channel;
  (void)size;
  if (packet_type != HCI_EVENT_PACKET) {
    return;
  }

  switch (hci_event_packet_get_type(packet)) {
  case BTSTACK_EVENT_STATE:
    if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
      /* CoreBluetooth caches GATT by address. A static random address gives
       * the current database a fresh identity without changing the profile. */
      gap_random_address_set(ble_random_address);
      ble_host_advertise();
      printf("BLE: advertising as %s at %s\r\n", BLE_DEVICE_NAME,
             bd_addr_to_str(ble_random_address));
    }
    break;
  case HCI_EVENT_LE_META:
    if (hci_event_le_meta_get_subevent_code(packet) ==
        HCI_SUBEVENT_LE_CONNECTION_COMPLETE) {
      ble_profile_connected(
          hci_subevent_le_connection_complete_get_connection_handle(packet));
      printf("BLE: connected\r\n");
    }
    break;
  case HCI_EVENT_DISCONNECTION_COMPLETE:
    ble_profile_disconnected();
    printf("BLE: disconnected\r\n");
    gap_advertisements_enable(1);
    break;
  case SM_EVENT_JUST_WORKS_REQUEST:
    sm_just_works_confirm(sm_event_just_works_request_get_handle(packet));
    break;
  case ATT_EVENT_CAN_SEND_NOW:
    ble_profile_notify_now();
    break;
  default:
    break;
  }
}

static void ble_host_status_timer(struct btstack_timer_source *timer) {
  ble_profile_update(ble_player_process());

  uint32_t error = ble_uart_error_take();
  if (error != 0U) {
    printf("BLE: UART error 0x%lX\r\n", (unsigned long)error);
  }
  uint32_t overruns = ble_uart_overruns_take();
  if (overruns != 0U) {
    printf("BLE: %lu UART receive overruns\r\n", (unsigned long)overruns);
  }

  btstack_run_loop_set_timer(timer, BLE_STATUS_PERIOD_MS);
  btstack_run_loop_add_timer(timer);
}

void ble_host_task(void *argument) {
  (void)argument;

  btstack_memory_init();
  btstack_run_loop_init(btstack_run_loop_freertos_get_instance());
  hci_init(hci_transport_h4_instance(btstack_uart_block_freertos_instance()),
           &transport_config);

  l2cap_init();
  sm_init();
  sm_set_io_capabilities(IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
  sm_set_authentication_requirements(0);
  ble_profile_init();

  hci_event_registration.callback = &ble_host_event_handler;
  hci_add_event_handler(&hci_event_registration);
  sm_event_registration.callback = &ble_host_event_handler;
  sm_add_event_handler(&sm_event_registration);
  att_server_register_packet_handler(&ble_host_event_handler);

  btstack_run_loop_set_timer_handler(&status_timer, ble_host_status_timer);
  btstack_run_loop_set_timer(&status_timer, BLE_STATUS_PERIOD_MS);
  btstack_run_loop_add_timer(&status_timer);

  hci_power_control(HCI_POWER_ON);
  btstack_run_loop_execute();
}
