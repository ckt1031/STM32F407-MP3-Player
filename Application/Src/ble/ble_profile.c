#include "ble/ble_profile.h"

#include "ble/att_db_util.h"
#include "ble/ble_player.h"
#include "btstack.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define BLE_TRACK_CHANGED_VALUE 1U

/* Player Control service and characteristics in canonical order. BTstack
 * reverses 128-bit UUIDs into the little-endian ATT wire order. */
// 4bbaba4d-45cf-4cfc-bbd0-c41d84b0216f
static const uint8_t player_service_uuid[] = {
    0x4b, 0xba, 0xba, 0x4d, 0x45, 0xcf, 0x4c, 0xfc,
    0xbb, 0xd0, 0xc4, 0x1d, 0x84, 0xb0, 0x21, 0x6f};
// c6ce06bb-6d21-4e13-9e1e-d91e1572b8a7
static const uint8_t command_uuid[] = {0xc6, 0xce, 0x06, 0xbb, 0x6d, 0x21,
                                       0x4e, 0x13, 0x9e, 0x1e, 0xd9, 0x1e,
                                       0x15, 0x72, 0xb8, 0xa7};
// 2475b3ef-ed40-40eb-8bb5-74779352d3ea
static const uint8_t status_uuid[] = {0x24, 0x75, 0xb3, 0xef, 0xed, 0x40,
                                      0x40, 0xeb, 0x8b, 0xb5, 0x74, 0x77,
                                      0x93, 0x52, 0xd3, 0xea};
// aa25c6b1-07d8-4158-872e-7c27a0f29cea
static const uint8_t track_uuid[] = {0xaa, 0x25, 0xc6, 0xb1, 0x07, 0xd8,
                                     0x41, 0x58, 0x87, 0x2e, 0x7c, 0x27,
                                     0xa0, 0xf2, 0x9c, 0xea};
// 969a195c-e8a0-4f29-9c39-217f466b8d08
static const uint8_t track_changed_uuid[] = {0x96, 0x9a, 0x19, 0x5c, 0xe8, 0xa0,
                                             0x4f, 0x29, 0x9c, 0x39, 0x21, 0x7f,
                                             0x46, 0x6b, 0x8d, 0x08};

typedef struct {
  hci_con_handle_t connection;
  bool status_subscribed;
  bool track_subscribed;
  bool status_pending;
  bool track_pending;
  bool notify_requested;
  btstack_context_callback_registration_t notify_request;
} ble_profile_connection_t;

static ble_profile_connection_t active_connection;

static uint16_t command_handle;
static uint16_t status_handle;
static uint16_t status_cccd_handle;
static uint16_t track_handle;
static uint16_t track_changed_handle;
static uint16_t track_changed_cccd_handle;

static uint8_t status_value[BLE_PLAYER_STATUS_LENGTH];
static uint8_t track_value[BLE_PLAYER_TITLE_SIZE + 1U];
static const uint8_t track_changed_value = BLE_TRACK_CHANGED_VALUE;

static ble_profile_connection_t *
ble_profile_connection_for_handle(hci_con_handle_t handle) {
  return active_connection.connection == handle ? &active_connection : NULL;
}

static void ble_profile_connection_clear(ble_profile_connection_t *connection) {
  connection->connection = HCI_CON_HANDLE_INVALID;
  connection->status_subscribed = false;
  connection->track_subscribed = false;
  connection->status_pending = false;
  connection->track_pending = false;
  connection->notify_requested = false;
}

static void ble_profile_notify_ready(void *context);

static void ble_profile_log_raw(const char *direction, uint16_t handle,
                                const uint8_t *value, uint16_t length,
                                bool has_opcode) {
  printf("BLE %s handle=0x%04X", direction, (unsigned)handle);
  if (length == 0U) {
    printf(" data=[]\r\n");
    return;
  }

  uint16_t start = 0U;
  if (has_opcode) {
    printf(" opcode=0x%02X payload=[", value[0]);
    start = 1U;
  } else {
    printf(" data=[");
  }
  for (uint16_t i = start; i < length; ++i) {
    printf("%s%02X", i == start ? "" : " ", value[i]);
  }
  printf("]\r\n");
}

static uint16_t ble_profile_read(hci_con_handle_t con_handle,
                                 uint16_t att_handle, uint16_t offset,
                                 uint8_t *buffer, uint16_t buffer_size) {
  (void)con_handle;
  if (att_handle == status_handle) {
    return att_read_callback_handle_blob(status_value, BLE_PLAYER_STATUS_LENGTH,
                                         offset, buffer, buffer_size);
  }
  if (att_handle == track_handle) {
    uint16_t length = ble_player_track(track_value);
    return att_read_callback_handle_blob(track_value, length, offset, buffer,
                                         buffer_size);
  }
  if (att_handle == track_changed_handle) {
    return att_read_callback_handle_blob(&track_changed_value, 1U, offset,
                                         buffer, buffer_size);
  }
  return 0;
}

static int ble_profile_write(hci_con_handle_t con_handle, uint16_t att_handle,
                             uint16_t transaction_mode, uint16_t offset,
                             const uint8_t *buffer, uint16_t buffer_size) {
  (void)transaction_mode;

  if (att_handle == command_handle && offset == 0U) {
    ble_profile_log_raw("RX", att_handle, buffer, buffer_size, true);
    ble_player_write(buffer, buffer_size);
    return 0;
  }

  ble_profile_connection_t *connection =
      ble_profile_connection_for_handle(con_handle);
  if (connection == NULL) {
    return 0;
  }
  if (att_handle == status_cccd_handle && buffer_size >= 2U) {
    connection->status_subscribed =
        (little_endian_read_16(buffer, 0) & 1U) != 0U;
    if (!connection->status_subscribed) {
      connection->status_pending = false;
    }
  } else if (att_handle == track_changed_cccd_handle && buffer_size >= 2U) {
    connection->track_subscribed =
        (little_endian_read_16(buffer, 0) & 1U) != 0U;
    if (!connection->track_subscribed) {
      connection->track_pending = false;
    }
  }
  return 0;
}

void ble_profile_init(void) {
  ble_profile_connection_clear(&active_connection);

  att_db_util_init();

  att_db_util_add_service_uuid128(player_service_uuid);
  command_handle = att_db_util_add_characteristic_uuid128(
      command_uuid, ATT_PROPERTY_WRITE | ATT_PROPERTY_DYNAMIC,
      ATT_SECURITY_NONE, ATT_SECURITY_NONE, NULL, 0U);
  status_handle = att_db_util_add_characteristic_uuid128(
      status_uuid,
      ATT_PROPERTY_READ | ATT_PROPERTY_NOTIFY | ATT_PROPERTY_DYNAMIC,
      ATT_SECURITY_NONE, ATT_SECURITY_NONE, NULL, 0U);
  status_cccd_handle = (uint16_t)(status_handle + 1U);
  track_handle = att_db_util_add_characteristic_uuid128(
      track_uuid, ATT_PROPERTY_READ | ATT_PROPERTY_DYNAMIC, ATT_SECURITY_NONE,
      ATT_SECURITY_NONE, NULL, 0U);
  track_changed_handle = att_db_util_add_characteristic_uuid128(
      track_changed_uuid,
      ATT_PROPERTY_READ | ATT_PROPERTY_NOTIFY | ATT_PROPERTY_DYNAMIC,
      ATT_SECURITY_NONE, ATT_SECURITY_NONE, NULL, 0U);
  track_changed_cccd_handle = (uint16_t)(track_changed_handle + 1U);

  (void)ble_player_process();
  ble_player_status(status_value);
  att_server_init(att_db_util_get_address(), ble_profile_read,
                  (att_write_callback_t)ble_profile_write);
}

void ble_profile_connected(uint16_t handle) {
  ble_profile_connection_clear(&active_connection);
  active_connection.connection = (hci_con_handle_t)handle;
  active_connection.notify_request.callback = ble_profile_notify_ready;
  active_connection.notify_request.context = &active_connection;
}

void ble_profile_disconnected(uint16_t handle) {
  ble_profile_connection_t *connection =
      ble_profile_connection_for_handle((hci_con_handle_t)handle);
  if (connection == NULL) {
    return;
  }
  ble_profile_connection_clear(connection);
}

static void ble_profile_request_notify(ble_profile_connection_t *connection) {
  if (connection->connection == HCI_CON_HANDLE_INVALID ||
      connection->notify_requested) {
    return;
  }
  bool status_ready =
      connection->status_pending && connection->status_subscribed;
  bool track_ready = connection->track_pending && connection->track_subscribed;
  if (!status_ready && !track_ready) {
    return;
  }
  connection->notify_requested = true;
  if (att_server_request_to_send_notification(&connection->notify_request,
                                              connection->connection) !=
      ERROR_CODE_SUCCESS) {
    connection->notify_requested = false;
  }
}

void ble_profile_update(uint8_t changes) {
  if ((changes & BLE_PLAYER_STATUS_CHANGED) != 0U) {
    ble_player_status(status_value);
    if (active_connection.connection != HCI_CON_HANDLE_INVALID) {
      active_connection.status_pending = true;
    }
  }
  if ((changes & BLE_PLAYER_TRACK_CHANGED) != 0U &&
      active_connection.connection != HCI_CON_HANDLE_INVALID) {
    active_connection.track_pending = true;
  }
  ble_profile_request_notify(&active_connection);
}

static void ble_profile_notify_ready(void *context) {
  ble_profile_connection_t *connection = context;
  connection->notify_requested = false;
  if (connection->connection == HCI_CON_HANDLE_INVALID) {
    return;
  }
  uint8_t result = ERROR_CODE_SUCCESS;
  if (connection->status_pending && connection->status_subscribed) {
    result = att_server_notify(connection->connection, status_handle,
                               status_value, BLE_PLAYER_STATUS_LENGTH);
    if (result == ERROR_CODE_SUCCESS) {
      ble_profile_log_raw("TX", status_handle, status_value,
                          BLE_PLAYER_STATUS_LENGTH, false);
    }
    connection->status_pending = false;
  } else if (connection->track_pending && connection->track_subscribed) {
    result = att_server_notify(connection->connection, track_changed_handle,
                               &track_changed_value, 1U);
    if (result == ERROR_CODE_SUCCESS) {
      ble_profile_log_raw("TX", track_changed_handle, &track_changed_value, 1U,
                          false);
    }
    connection->track_pending = false;
  }
  if (result != ERROR_CODE_SUCCESS) {
    printf("BLE: notification failed (0x%02X)\r\n", (unsigned)result);
  }
  ble_profile_request_notify(connection);
}
