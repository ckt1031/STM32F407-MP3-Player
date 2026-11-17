#include "ble/ble_profile.h"

#include "ble/att_db_util.h"
#include "ble/ble_limits.h"
#include "ble/ble_player.h"
#include "btstack.h"

#include <stdbool.h>
#include <string.h>

#define BLE_STATUS_LENGTH 6U
#define BLE_TRACK_CHANGED_VALUE 1U

/* Device Information service values. */
static const uint8_t manufacturer_name[] = "ELEC3300";
static const uint8_t model_number[] = "Music 32";
static const uint8_t hardware_revision[] = "STM32F407ZGT6 + ESP32-S3";
static const uint8_t firmware_revision[] = "CubeMX + BTstack";
static const uint8_t software_revision[] = "v0.0.1";

/* Player Control service and characteristics in canonical order. BTstack
 * reverses 128-bit UUIDs into the little-endian ATT wire order. */
static const uint8_t player_service_uuid[] = {
    0x4b, 0xba, 0xba, 0x4d, 0x45, 0xcf, 0x4c, 0xfc,
    0xbb, 0xd0, 0xc4, 0x1d, 0x84, 0xb0, 0x21, 0x6f};
static const uint8_t command_uuid[] = {0xc6, 0xce, 0x06, 0xbb, 0x6d, 0x21,
                                       0x4e, 0x13, 0x9e, 0x1e, 0xd9, 0x1e,
                                       0x15, 0x72, 0xb8, 0xa7};
static const uint8_t status_uuid[] = {0x24, 0x75, 0xb3, 0xef, 0xed, 0x40,
                                      0x40, 0xeb, 0x8b, 0xb5, 0x74, 0x77,
                                      0x93, 0x52, 0xd3, 0xea};
static const uint8_t track_uuid[] = {0xaa, 0x25, 0xc6, 0xb1, 0x07, 0xd8,
                                     0x41, 0x58, 0x87, 0x2e, 0x7c, 0x27,
                                     0xa0, 0xf2, 0x9c, 0xea};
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

static ble_profile_connection_t connections[BLE_MAX_CONNECTIONS];

static uint16_t command_handle;
static uint16_t status_handle;
static uint16_t status_cccd_handle;
static uint16_t track_handle;
static uint16_t track_changed_handle;
static uint16_t track_changed_cccd_handle;

static uint8_t status_value[BLE_STATUS_LENGTH];
static uint8_t track_value[BLE_PLAYER_TITLE_SIZE + 1U];
static const uint8_t track_changed_value = BLE_TRACK_CHANGED_VALUE;

static ble_profile_connection_t *
ble_profile_connection_for_handle(hci_con_handle_t handle) {
  for (size_t i = 0U; i < BLE_MAX_CONNECTIONS; ++i) {
    if (connections[i].connection == handle) {
      return &connections[i];
    }
  }
  return NULL;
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

static uint16_t ble_profile_read(hci_con_handle_t con_handle,
                                 uint16_t att_handle, uint16_t offset,
                                 uint8_t *buffer, uint16_t buffer_size) {
  (void)con_handle;
  if (att_handle == status_handle) {
    return att_read_callback_handle_blob(status_value, BLE_STATUS_LENGTH,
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
                             uint8_t *buffer, uint16_t buffer_size) {
  (void)transaction_mode;

  if (att_handle == command_handle && offset == 0U) {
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

void ble_profile_set_secure(bool secure) {
  memset(connections, 0, sizeof(connections));
  for (size_t i = 0U; i < BLE_MAX_CONNECTIONS; ++i) {
    ble_profile_connection_clear(&connections[i]);
  }

  att_db_util_init();

  att_db_util_add_service_uuid16(0x180A);
  att_db_util_add_characteristic_uuid16(
      0x2A29, ATT_PROPERTY_READ, ATT_SECURITY_NONE, ATT_SECURITY_NONE,
      (uint8_t *)manufacturer_name, sizeof(manufacturer_name) - 1U);
  att_db_util_add_characteristic_uuid16(
      0x2A24, ATT_PROPERTY_READ, ATT_SECURITY_NONE, ATT_SECURITY_NONE,
      (uint8_t *)model_number, sizeof(model_number) - 1U);
  att_db_util_add_characteristic_uuid16(
      0x2A27, ATT_PROPERTY_READ, ATT_SECURITY_NONE, ATT_SECURITY_NONE,
      (uint8_t *)hardware_revision, sizeof(hardware_revision) - 1U);
  att_db_util_add_characteristic_uuid16(
      0x2A26, ATT_PROPERTY_READ, ATT_SECURITY_NONE, ATT_SECURITY_NONE,
      (uint8_t *)firmware_revision, sizeof(firmware_revision) - 1U);
  att_db_util_add_characteristic_uuid16(
      0x2A28, ATT_PROPERTY_READ, ATT_SECURITY_NONE, ATT_SECURITY_NONE,
      (uint8_t *)software_revision, sizeof(software_revision) - 1U);

  uint8_t permission =
      secure ? ATT_SECURITY_AUTHENTICATED_SC : ATT_SECURITY_NONE;
  att_db_util_add_service_uuid128(player_service_uuid);
  command_handle = att_db_util_add_characteristic_uuid128(
      command_uuid, ATT_PROPERTY_WRITE | ATT_PROPERTY_DYNAMIC, permission,
      permission, NULL, 0U);
  status_handle = att_db_util_add_characteristic_uuid128(
      status_uuid,
      ATT_PROPERTY_READ | ATT_PROPERTY_NOTIFY | ATT_PROPERTY_DYNAMIC,
      permission, permission, NULL, 0U);
  status_cccd_handle = (uint16_t)(status_handle + 1U);
  track_handle = att_db_util_add_characteristic_uuid128(
      track_uuid, ATT_PROPERTY_READ | ATT_PROPERTY_DYNAMIC, permission,
      permission, NULL, 0U);
  track_changed_handle = att_db_util_add_characteristic_uuid128(
      track_changed_uuid,
      ATT_PROPERTY_READ | ATT_PROPERTY_NOTIFY | ATT_PROPERTY_DYNAMIC,
      permission, permission, NULL, 0U);
  track_changed_cccd_handle = (uint16_t)(track_changed_handle + 1U);

  (void)ble_player_process();
  ble_player_status(status_value);
  att_set_db(att_db_util_get_address());
}

void ble_profile_init(void) {
  ble_profile_set_secure(false);
  att_server_init(att_db_util_get_address(), ble_profile_read,
                  ble_profile_write);
}

void ble_profile_connected(uint16_t handle) {
  ble_profile_connection_t *connection =
      ble_profile_connection_for_handle((hci_con_handle_t)handle);
  if (connection != NULL) {
    return;
  }

  for (size_t i = 0U; i < BLE_MAX_CONNECTIONS; ++i) {
    if (connections[i].connection == HCI_CON_HANDLE_INVALID) {
      ble_profile_connection_clear(&connections[i]);
      connections[i].connection = (hci_con_handle_t)handle;
      connections[i].notify_request.callback = ble_profile_notify_ready;
      connections[i].notify_request.context = &connections[i];
      return;
    }
  }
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
    for (size_t i = 0U; i < BLE_MAX_CONNECTIONS; ++i) {
      if (connections[i].connection != HCI_CON_HANDLE_INVALID) {
        connections[i].status_pending = true;
      }
    }
  }
  if ((changes & BLE_PLAYER_TRACK_CHANGED) != 0U) {
    for (size_t i = 0U; i < BLE_MAX_CONNECTIONS; ++i) {
      if (connections[i].connection != HCI_CON_HANDLE_INVALID) {
        connections[i].track_pending = true;
      }
    }
  }
  for (size_t i = 0U; i < BLE_MAX_CONNECTIONS; ++i) {
    ble_profile_request_notify(&connections[i]);
  }
}

static void ble_profile_notify_ready(void *context) {
  ble_profile_connection_t *connection = context;
  connection->notify_requested = false;
  if (connection->connection == HCI_CON_HANDLE_INVALID) {
    return;
  }
  if (connection->status_pending && connection->status_subscribed) {
    (void)att_server_notify(connection->connection, status_handle, status_value,
                            BLE_STATUS_LENGTH);
    connection->status_pending = false;
  } else if (connection->track_pending && connection->track_subscribed) {
    (void)att_server_notify(connection->connection, track_changed_handle,
                            &track_changed_value, 1U);
    connection->track_pending = false;
  }
  ble_profile_request_notify(connection);
}

bool ble_profile_status_subscribed(uint16_t handle) {
  ble_profile_connection_t *connection =
      ble_profile_connection_for_handle((hci_con_handle_t)handle);
  return connection != NULL && connection->status_subscribed;
}

bool ble_profile_track_subscribed(uint16_t handle) {
  ble_profile_connection_t *connection =
      ble_profile_connection_for_handle((hci_con_handle_t)handle);
  return connection != NULL && connection->track_subscribed;
}

void ble_profile_test_notify(uint16_t handle) {
  ble_profile_connection_t *connection =
      ble_profile_connection_for_handle((hci_con_handle_t)handle);
  if (connection == NULL) {
    return;
  }
  ble_player_status(status_value);
  connection->status_pending = true;
  connection->track_pending = true;
  ble_profile_request_notify(connection);
}
