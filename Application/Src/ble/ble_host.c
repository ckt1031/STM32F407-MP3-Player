#include "ble/ble_host.h"

#include "ble/ble_player.h"
#include "ble/ble_profile.h"
#include "ble/ble_uart.h"

#include "btstack.h"
#include "btstack_run_loop_freertos.h"
#include "btstack_uart_block.h"
#include "cmsis_os2.h"
#include "hal_time_ms.h"
#include "hci_transport_h4.h"
#include "stm32f4xx_hal.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* platform/freertos/btstack_uart_block_freertos.c has no public header. */
const btstack_uart_block_t *btstack_uart_block_freertos_instance(void);

#define BLE_STATUS_PERIOD_MS 100U
#define BLE_COMMAND_DEPTH 4U
#define BLE_RANDOM_ADDRESS_UPDATE_MS (120U * 60U * 1000U)

#define BLE_STATUS_READY (1UL << 0)
#define BLE_STATUS_ADVERTISING (1UL << 1)
#define BLE_STATUS_CONNECTED (1UL << 2)
#define BLE_STATUS_HANDLE_SHIFT 16U

static osMessageQueueId_t commands;
static atomic_uint status_value;

typedef struct {
  hci_con_handle_t handle;
  bd_addr_t peer_address;
} ble_host_link_t;

static ble_host_link_t link;
static bool connected;
static bool advertising;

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
static btstack_timer_source_t status_timer;
static uint8_t adv_data[31];

uint32_t hal_time_ms(void) { return HAL_GetTick(); }

bool ble_host_init(void) {
  commands =
      osMessageQueueNew(BLE_COMMAND_DEPTH, sizeof(ble_host_command_t), NULL);
  if (commands == NULL) {
    return false;
  }

  atomic_init(&status_value, 0U);
  return true;
}

void ble_host_status_get(ble_host_status_t *status) {
  uint32_t value = atomic_load_explicit(&status_value, memory_order_relaxed);
  status->ready = (value & BLE_STATUS_READY) != 0U;
  status->advertising = (value & BLE_STATUS_ADVERTISING) != 0U;
  status->connected = (value & BLE_STATUS_CONNECTED) != 0U;
  status->connection_handle = (uint16_t)(value >> BLE_STATUS_HANDLE_SHIFT);
}

bool ble_host_command_post(ble_host_command_t command) {
  return osMessageQueuePut(commands, &command, 0U, 0U) == osOK;
}

static void ble_host_status_publish(void) {
  bool ready = hci_get_state() == HCI_STATE_WORKING;
  uint32_t value = 0U;
  if (ready) {
    value |= BLE_STATUS_READY;
  }
  if (advertising && ready) {
    value |= BLE_STATUS_ADVERTISING;
  }
  if (connected) {
    value |= BLE_STATUS_CONNECTED;
  }
  value |= (uint32_t)link.handle << BLE_STATUS_HANDLE_SHIFT;
  atomic_store_explicit(&status_value, value, memory_order_relaxed);
}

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
  gap_advertisements_set_params(0x0030, 0x0030, 0, 0, NULL, 0x07, 0);
}

static void ble_host_update_advertising(void) {
  if (hci_get_state() != HCI_STATE_WORKING) {
    advertising = false;
    return;
  }
  // Accept new connections only while the single connection slot is free.
  if (!connected) {
    gap_advertisements_enable(1);
    advertising = true;
  } else {
    gap_advertisements_enable(0);
    advertising = false;
  }
}

static void ble_host_handle_commands(void) {
  ble_host_command_t command;
  while (osMessageQueueGet(commands, &command, NULL, 0U) == osOK) {
    switch (command.type) {
    case BLE_HOST_COMMAND_DISCONNECT:
      if (connected && command.connection_handle == link.handle) {
        // Request a disconnect. The completion event marks the link disconnected.
        uint8_t status = gap_disconnect(command.connection_handle);
        printf("BLE: disconnect request status 0x%02X\r\n", status);
      }
      break;
    case BLE_HOST_COMMAND_ADVERTISE:
      if (!connected && hci_get_state() == HCI_STATE_WORKING) {
        ble_host_update_advertising();
        printf("BLE: advertising re-enabled\r\n");
      }
      break;
    default:
      break;
    }
  }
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
      printf("BLE: ready as %s; advertising off\r\n", BLE_HOST_DEVICE_NAME);
      ble_host_status_publish();
    }
    break;
  case HCI_EVENT_LE_META:
    if (hci_event_le_meta_get_subevent_code(packet) ==
        HCI_SUBEVENT_LE_CONNECTION_COMPLETE) {
      uint8_t status = hci_subevent_le_connection_complete_get_status(packet);
      if (status == ERROR_CODE_SUCCESS) {
        hci_con_handle_t handle =
            hci_subevent_le_connection_complete_get_connection_handle(packet);
        link.handle = handle;
        hci_subevent_le_connection_complete_get_peer_address(packet,
                                                             link.peer_address);
        connected = true;
        ble_profile_connected(handle);
        ble_host_update_advertising();
        printf("BLE: connected handle 0x%04X %s\r\n", (unsigned)handle,
               bd_addr_to_str(link.peer_address));
        ble_host_status_publish();
      } else {
        printf("BLE: connection failed 0x%02X\r\n", status);
      }
    }
    break;
  case HCI_EVENT_DISCONNECTION_COMPLETE: {
    hci_con_handle_t handle =
        hci_event_disconnection_complete_get_connection_handle(packet);
    if (connected && link.handle == handle) {
      connected = false;
      ble_profile_disconnected(handle);
      ble_host_update_advertising();
      printf("BLE: disconnected handle 0x%04X\r\n", (unsigned)handle);
    }
    ble_host_status_publish();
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

static void ble_host_status_timer(struct btstack_timer_source *timer) {
  ble_profile_update(ble_player_process());
  ble_host_handle_commands();

  uint32_t error = ble_uart_error_take();
  if (error != 0U) {
    printf("BLE: UART error 0x%lX\r\n", (unsigned long)error);
  }
  uint32_t overruns = ble_uart_overruns_take();
  if (overruns != 0U) {
    printf("BLE: %lu UART receive overruns\r\n", (unsigned long)overruns);
  }
  ble_host_status_publish();

  // Re-arm the one-shot timer to keep processing commands and publishing status.
  btstack_run_loop_set_timer(timer, BLE_STATUS_PERIOD_MS);
  btstack_run_loop_add_timer(timer);
}

void ble_host_task(void *argument) {
  (void)argument;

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

  // Schedule the first pass for player updates, commands, and status.
  btstack_run_loop_set_timer_handler(&status_timer, ble_host_status_timer);
  btstack_run_loop_set_timer(&status_timer, BLE_STATUS_PERIOD_MS);
  btstack_run_loop_add_timer(&status_timer);

  // Start controller initialization. HCI_STATE_WORKING signals readiness.
  hci_power_control(HCI_POWER_ON);
  btstack_run_loop_execute();
}
