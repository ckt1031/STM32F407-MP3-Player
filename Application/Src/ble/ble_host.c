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

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* platform/freertos/btstack_uart_block_freertos.c has no public header. */
const btstack_uart_block_t *btstack_uart_block_freertos_instance(void);

#define BLE_STATUS_PERIOD_MS 100U
#define BLE_DEBUG_COMMAND_DEPTH 4U

static const bd_addr_t ble_random_address = {
    0xC0, 0x33, 0x20, 0x00, 0x00, 0x01}; /* C0:33:20:00:00:01 */
static const osMutexAttr_t debug_mutex_attributes = {
    .name = "BleDebug",
};
static osMessageQueueId_t debug_commands;
static osMutexId_t debug_mutex;
static ble_host_status_t debug_status;

typedef struct {
  hci_con_handle_t handle;
  bd_addr_t peer_address;
} ble_host_link_t;

static ble_host_link_t links[BLE_MAX_CONNECTIONS];
static uint8_t link_count;
static bool advertising;
static bool secure;
static bool pairing_pending;
static hci_con_handle_t pairing_handle;
static uint32_t pairing_code;
static uint32_t pairing_id;
static uint32_t uart_errors_total;
static uint32_t uart_overruns_total;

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
    .device_name = NULL,
    .parity = 0,
};

static btstack_packet_callback_registration_t hci_event_registration;
static btstack_packet_callback_registration_t sm_event_registration;
static btstack_timer_source_t status_timer;
static uint8_t adv_data[31];

uint32_t hal_time_ms(void) { return HAL_GetTick(); }

static ble_host_hci_state_t ble_host_hci_state(void) {
  switch (hci_get_state()) {
  case HCI_STATE_OFF:
    return BLE_HOST_HCI_OFF;
  case HCI_STATE_INITIALIZING:
    return BLE_HOST_HCI_INITIALIZING;
  case HCI_STATE_WORKING:
    return BLE_HOST_HCI_WORKING;
  case HCI_STATE_HALTING:
    return BLE_HOST_HCI_HALTING;
  case HCI_STATE_SLEEPING:
    return BLE_HOST_HCI_SLEEPING;
  case HCI_STATE_FALLING_ASLEEP:
    return BLE_HOST_HCI_FALLING_ASLEEP;
  default:
    return BLE_HOST_HCI_UNKNOWN;
  }
}

bool ble_host_debug_init(void) {
  debug_mutex = osMutexNew(&debug_mutex_attributes);
  debug_commands = osMessageQueueNew(BLE_DEBUG_COMMAND_DEPTH,
                                     sizeof(ble_host_command_t), NULL);
  if (debug_mutex == NULL || debug_commands == NULL) {
    return false;
  }

  memset(&debug_status, 0, sizeof(debug_status));
  debug_status.hci_state = BLE_HOST_HCI_OFF;
  memcpy(debug_status.local_address, ble_random_address, BLE_HOST_ADDRESS_SIZE);
  return true;
}

bool ble_host_debug_snapshot(ble_host_status_t *status) {
  if (osMutexAcquire(debug_mutex, 0U) != osOK) {
    return false;
  }
  *status = debug_status;
  (void)osMutexRelease(debug_mutex);
  return true;
}

bool ble_host_debug_command(ble_host_command_t command) {
  return osMessageQueuePut(debug_commands, &command, 0U, 0U) == osOK;
}

static void ble_host_debug_publish(void) {
  if (osMutexAcquire(debug_mutex, 0U) != osOK) {
    return;
  }
  debug_status.hci_state = ble_host_hci_state();
  debug_status.advertising =
      advertising && debug_status.hci_state == BLE_HOST_HCI_WORKING;
  debug_status.secure = secure;
  debug_status.pairing_pending = pairing_pending;
  debug_status.pairing_handle = pairing_handle;
  debug_status.pairing_code = pairing_code;
  debug_status.pairing_id = pairing_id;
  debug_status.connection_count = link_count;
  memset(debug_status.connections, 0, sizeof(debug_status.connections));
  for (size_t i = 0U; i < link_count; ++i) {
    ble_host_connection_t *connection = &debug_status.connections[i];
    connection->connection_handle = links[i].handle;
    memcpy(connection->peer_address, links[i].peer_address,
           BLE_HOST_ADDRESS_SIZE);
    connection->status_subscribed =
        ble_profile_status_subscribed(links[i].handle);
    connection->track_subscribed =
        ble_profile_track_subscribed(links[i].handle);
  }
  memcpy(debug_status.local_address, ble_random_address, BLE_HOST_ADDRESS_SIZE);
  debug_status.uart_errors = uart_errors_total;
  debug_status.uart_overruns = uart_overruns_total;
  (void)osMutexRelease(debug_mutex);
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

  gap_advertisements_set_data((uint8_t)length, adv_data);
  /* ADV_IND, public address, all three advertising channels. */
  gap_advertisements_set_params(0x0030, 0x0030, 0, 0, NULL, 0x07, 0);
}

static ble_host_link_t *ble_host_link_for_handle(hci_con_handle_t handle) {
  for (size_t i = 0U; i < link_count; ++i) {
    if (links[i].handle == handle) {
      return &links[i];
    }
  }
  return NULL;
}

static void ble_host_update_advertising(void) {
  if (hci_get_state() != HCI_STATE_WORKING) {
    advertising = false;
    return;
  }
  if (link_count < BLE_MAX_CONNECTIONS) {
    gap_advertisements_enable(1);
    advertising = true;
  } else {
    gap_advertisements_enable(0);
    advertising = false;
  }
}

static void ble_host_debug_handle_commands(void) {
  ble_host_command_t command;
  while (osMessageQueueGet(debug_commands, &command, NULL, 0U) == osOK) {
    switch (command.type) {
    case BLE_HOST_COMMAND_DISCONNECT:
      if (ble_host_link_for_handle(command.connection_handle) != NULL) {
        uint8_t status = gap_disconnect(command.connection_handle);
        printf("BLE: disconnect request status 0x%02X\r\n", status);
      }
      break;
    case BLE_HOST_COMMAND_ADVERTISE:
      if (link_count < BLE_MAX_CONNECTIONS &&
          hci_get_state() == HCI_STATE_WORKING) {
        ble_host_update_advertising();
        printf("BLE: advertising re-enabled\r\n");
      }
      break;
    case BLE_HOST_COMMAND_TEST_NOTIFY:
      if (ble_host_link_for_handle(command.connection_handle) != NULL) {
        ble_profile_test_notify(command.connection_handle);
        printf("BLE: test notification requested for handle 0x%04X\r\n",
               (unsigned)command.connection_handle);
      }
      break;
    case BLE_HOST_COMMAND_SET_SECURITY:
      if (link_count == 0U) {
        secure = command.value != 0U;
        sm_set_io_capabilities(secure ? IO_CAPABILITY_DISPLAY_YES_NO
                                      : IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
        sm_set_authentication_requirements(
            secure ? SM_AUTHREQ_MITM_PROTECTION | SM_AUTHREQ_SECURE_CONNECTION
                   : 0U);
        sm_set_secure_connections_only_mode(secure);
        sm_set_accepted_stk_generation_methods(
            secure ? SM_STK_GENERATION_METHOD_NUMERIC_COMPARISON
                   : SM_STK_GENERATION_METHOD_JUST_WORKS);
        ble_profile_set_secure(secure);
      }
      break;
    case BLE_HOST_COMMAND_PAIR_ACCEPT:
    case BLE_HOST_COMMAND_PAIR_REJECT:
      if (pairing_pending && command.connection_handle == pairing_handle &&
          command.value == pairing_id) {
        pairing_pending = false;
        if (command.type == BLE_HOST_COMMAND_PAIR_ACCEPT) {
          sm_numeric_comparison_confirm(pairing_handle);
        } else {
          sm_bonding_decline(pairing_handle);
        }
      }
      break;
    default:
      break;
    }
  }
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
      ble_host_configure_advertising();
      printf("BLE: ready as %s at %s; advertising off\r\n",
             BLE_HOST_DEVICE_NAME, bd_addr_to_str(ble_random_address));
      ble_host_debug_publish();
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
        if (link_count >= BLE_MAX_CONNECTIONS) {
          (void)gap_disconnect(handle);
          break;
        }
        ble_host_link_t *link = &links[link_count];
        link->handle = handle;
        memcpy(link->peer_address, peer_address, BLE_HOST_ADDRESS_SIZE);
        link_count++;
        ble_profile_connected(handle);
        ble_host_update_advertising();
        printf("BLE: connected handle 0x%04X %s (%u/%u)\r\n", (unsigned)handle,
               bd_addr_to_str(link->peer_address), (unsigned)link_count,
               (unsigned)BLE_MAX_CONNECTIONS);
        ble_host_debug_publish();
      } else {
        printf("BLE: connection failed 0x%02X\r\n", status);
      }
    }
    break;
  case HCI_EVENT_DISCONNECTION_COMPLETE: {
    hci_con_handle_t handle =
        hci_event_disconnection_complete_get_connection_handle(packet);
    for (size_t i = 0U; i < link_count; ++i) {
      if (links[i].handle == handle) {
        links[i] = links[--link_count];
        break;
      }
    }
    if (pairing_pending && pairing_handle == handle) {
      pairing_pending = false;
    }
    ble_profile_disconnected(handle);
    ble_host_update_advertising();
    printf("BLE: disconnected handle 0x%04X (%u/%u)\r\n", (unsigned)handle,
           (unsigned)link_count, (unsigned)BLE_MAX_CONNECTIONS);
    ble_host_debug_publish();
    break;
  }
  case SM_EVENT_JUST_WORKS_REQUEST:
    if (secure) {
      sm_bonding_decline(sm_event_just_works_request_get_handle(packet));
    } else {
      sm_just_works_confirm(sm_event_just_works_request_get_handle(packet));
    }
    break;
  case SM_EVENT_NUMERIC_COMPARISON_REQUEST:
    pairing_handle = sm_event_numeric_comparison_request_get_handle(packet);
    pairing_code = sm_event_numeric_comparison_request_get_passkey(packet);
    pairing_id++;
    pairing_pending = true;
    ble_host_debug_publish();
    break;
  case SM_EVENT_PAIRING_COMPLETE:
    if (pairing_pending &&
        pairing_handle == sm_event_pairing_complete_get_handle(packet)) {
      pairing_pending = false;
      ble_host_debug_publish();
    }
    break;
  default:
    break;
  }
}

static void ble_host_status_timer(struct btstack_timer_source *timer) {
  ble_profile_update(ble_player_process());
  ble_host_debug_handle_commands();

  uint32_t error = ble_uart_error_take();
  if (error != 0U) {
    uart_errors_total++;
    printf("BLE: UART error 0x%lX\r\n", (unsigned long)error);
  }
  uint32_t overruns = ble_uart_overruns_take();
  if (overruns != 0U) {
    uart_overruns_total += overruns;
    printf("BLE: %lu UART receive overruns\r\n", (unsigned long)overruns);
  }
  ble_host_debug_publish();

  btstack_run_loop_set_timer(timer, BLE_STATUS_PERIOD_MS);
  btstack_run_loop_add_timer(timer);
}

void ble_host_task(void *argument) {
  (void)argument;

  btstack_memory_init();
  btstack_run_loop_init(btstack_run_loop_freertos_get_instance());
  hci_init(hci_transport_h4_instance(btstack_uart_block_freertos_instance()),
           &transport_config);
  gap_set_max_number_peripheral_connections(BLE_MAX_CONNECTIONS);

  l2cap_init();
  sm_init();
  sm_set_io_capabilities(IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
  sm_set_authentication_requirements(0);
  sm_set_secure_connections_only_mode(false);
  sm_set_accepted_stk_generation_methods(SM_STK_GENERATION_METHOD_JUST_WORKS);
  ble_profile_init();

  hci_event_registration.callback = &ble_host_event_handler;
  hci_add_event_handler(&hci_event_registration);
  sm_event_registration.callback = &ble_host_event_handler;
  sm_add_event_handler(&sm_event_registration);

  btstack_run_loop_set_timer_handler(&status_timer, ble_host_status_timer);
  btstack_run_loop_set_timer(&status_timer, BLE_STATUS_PERIOD_MS);
  btstack_run_loop_add_timer(&status_timer);

  hci_power_control(HCI_POWER_ON);
  btstack_run_loop_execute();
}
