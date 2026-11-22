#include "ble/ble_host.h"

#include "app_util.h"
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

#define BLE_HOST_DEVICE_NAME "ELEC3300 Music 32"
#define BLE_CONTROLLER_BOOT_GRACE_MS 500U
#define BLE_POLL_PERIOD_MS 100U
#define BLE_RANDOM_ADDRESS_UPDATE_MS (120U * 60U * 1000U)

static hci_con_handle_t connection_handle = HCI_CON_HANDLE_INVALID;

/*
 * HCI UART to the ESP32-S3 controller.
 *
 * The carrier PCB has no RTS/CTS nets, so the handshake pair is jumpered from
 * the module headers. 921600 8N1 with CTS/RTS matches the flashed controller
 * firmware and the CubeMX USART2 configuration.
 */
static const hci_transport_config_uart_t transport_config = {
    .type = HCI_TRANSPORT_CONFIG_UART,
    .baudrate_init = 921600,
    .baudrate_main = 921600,
    .flowcontrol = 1,
    .device_name = BLE_HOST_DEVICE_NAME,
    .parity = 0,
};

static btstack_packet_callback_registration_t hci_event_registration;
static btstack_packet_callback_registration_t sm_event_registration;
static btstack_timer_source_t poll_timer;
static uint8_t adv_data[31];

uint32_t hal_time_ms(void) { return HAL_GetTick(); }

static void ble_host_configure_advertising(void) {
  size_t length = 0U;
  size_t name_length = strlen(BLE_HOST_DEVICE_NAME);
  adv_data[length++] = 2U;
  adv_data[length++] = BLUETOOTH_DATA_TYPE_FLAGS;
  adv_data[length++] = 0x06; /* LE general discoverable, BR/EDR unsupported. */
  adv_data[length++] = (uint8_t)(name_length + 1U);
  adv_data[length++] = BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME;

  memcpy(&adv_data[length], BLE_HOST_DEVICE_NAME, name_length);

  length += name_length;

  // BTstack holds a pointer to the payload, so adv_data must stay valid.
  gap_advertisements_set_data((uint8_t)length, adv_data);
  // Send connectable, undirected advertisements (ADV_IND) on all three
  // advertising channels with a 30 ms base interval (0x0030 in 0.625 ms units).
  // BTstack copies the direct address even for undirected advertising.
  bd_addr_t direct_address = {0};
  gap_advertisements_set_params(0x0030, 0x0030, 0, 0, direct_address, 0x07, 0);
}

static void ble_host_event_handler(uint8_t packet_type, uint16_t channel,
                                   const uint8_t *packet, uint16_t size) {
  (void)channel;
  (void)size;
  if (packet_type != HCI_EVENT_PACKET) {
    return;
  }

  switch (hci_event_packet_get_type(packet)) {
  case BTSTACK_EVENT_STATE:
    if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
      // Rotate the local advertising address every two hours. Peers cannot
      // resolve a non-resolvable address to the device's identity.
      gap_random_address_set_update_period(BLE_RANDOM_ADDRESS_UPDATE_MS);
      gap_random_address_set_mode(GAP_RANDOM_ADDRESS_NON_RESOLVABLE);
      ble_host_configure_advertising();
      // BTstack pauses and resumes advertising around the single connection.
      gap_advertisements_enable(1);
      printf("BLE: advertising as %s\r\n", BLE_HOST_DEVICE_NAME);
    }
    break;
  case HCI_EVENT_LE_META:
    if (hci_event_le_meta_get_subevent_code(packet) ==
        HCI_SUBEVENT_LE_CONNECTION_COMPLETE) {
      uint8_t status = hci_subevent_le_connection_complete_get_status(packet);
      if (status == ERROR_CODE_SUCCESS) {
        hci_con_handle_t handle =
            hci_subevent_le_connection_complete_get_connection_handle(packet);
        bd_addr_t peer_address;
        hci_subevent_le_connection_complete_get_peer_address(packet,
                                                             peer_address);
        connection_handle = handle;
        ble_profile_connected(handle);
        printf("BLE: connected handle 0x%04X %s\r\n", (unsigned)handle,
               bd_addr_to_str(peer_address));
      } else {
        printf("BLE: connection failed 0x%02X\r\n", status);
      }
    }
    break;
  case HCI_EVENT_DISCONNECTION_COMPLETE: {
    hci_con_handle_t handle =
        hci_event_disconnection_complete_get_connection_handle(packet);
    if (connection_handle == handle) {
      connection_handle = HCI_CON_HANDLE_INVALID;
      ble_profile_disconnected(handle);
      printf("BLE: disconnected handle 0x%04X\r\n", (unsigned)handle);
    }
    break;
  }
  case SM_EVENT_JUST_WORKS_REQUEST:
    // Accept Just Works pairing automatically without prompting the user.
    sm_just_works_confirm(sm_event_just_works_request_get_handle(packet));
    break;
  default:
    break;
  }
}

static void ble_host_poll_timer(struct btstack_timer_source *timer) {
  ble_profile_update(ble_player_process());

  uint32_t error = ble_uart_error_take();
  if (error != 0U) {
    printf("BLE: UART error 0x%lX. Power-cycle the STM32 and ESP32-S3 "
           "to restore BLE.\r\n",
           (unsigned long)error);
  }

  btstack_run_loop_set_timer(timer, BLE_POLL_PERIOD_MS);
  btstack_run_loop_add_timer(timer);
}

void ble_host_task(void *argument) {
  (void)argument;

  /* GPIO43 carries the ESP32-S3 ROM console before the HCI UART takes over. */
  osDelay(APP_MS_TO_TICKS(BLE_CONTROLLER_BOOT_GRACE_MS));

  // Initialize the configured memory pools before starting the stack.
  btstack_memory_init();
  // Process Bluetooth events and timers in this FreeRTOS task.
  btstack_run_loop_init(btstack_run_loop_freertos_get_instance());
  // Use the H4 UART transport to exchange HCI packets with the ESP32-S3.
  hci_init(hci_transport_h4_instance(btstack_uart_block_freertos_instance()),
           &transport_config);
  // The host tracks one peripheral connection at a time.
  gap_set_max_number_peripheral_connections(1);

  // Set up logical channels for GATT traffic and Security Manager pairing.
  l2cap_init();
  sm_init();
  // Report no pairing input or display, so pairing uses Just Works.
  // It requires no passkey and provides no man-in-the-middle protection.
  sm_set_io_capabilities(IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
  // Leave the bonding and man-in-the-middle protection request flags clear.
  sm_set_authentication_requirements(0);
  ble_profile_init();

  hci_event_registration.callback =
      (btstack_packet_handler_t)&ble_host_event_handler;
  // Receive stack readiness and link events from HCI.
  hci_add_event_handler(&hci_event_registration);
  sm_event_registration.callback =
      (btstack_packet_handler_t)&ble_host_event_handler;
  // Receive pairing requests from the Security Manager.
  sm_add_event_handler(&sm_event_registration);

  // Schedule the first pass for player updates and UART diagnostics.
  btstack_run_loop_set_timer_handler(&poll_timer, ble_host_poll_timer);
  btstack_run_loop_set_timer(&poll_timer, BLE_POLL_PERIOD_MS);
  btstack_run_loop_add_timer(&poll_timer);

  // Start controller initialization. HCI_STATE_WORKING signals readiness.
  hci_power_control(HCI_POWER_ON);
  btstack_run_loop_execute();
}
