#include "ui/bluetooth_test.h"

#include "app_util.h"
#include "ble/ble_host.h"
#include "cmsis_os2.h"
#include "display/ili9341.h"
#include "ui/draw.h"
#include "ui/home.h"
#include "ui/page.h"
#include "ui/screen.h"
#include "ui/theme.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define BT_SUMMARY_COUNT 5U
#define BT_SUMMARY_SIZE 32U
#define BT_DEVICE_ROW_X 8U
#define BT_DEVICE_ROW_Y 142U
#define BT_DEVICE_ROW_WIDTH 224U
#define BT_DEVICE_ROW_HEIGHT 34U
#define BT_DEVICE_ROW_STEP 37U
#define BT_DEVICE_TEXT_X 12U
#define BT_DEVICE_TEXT_WIDTH 152U
#define BT_DEVICE_BUTTON_X 168U
#define BT_DEVICE_BUTTON_WIDTH 56U
#define BT_DEVICE_BUTTON_INSET 2U
#define BT_DEVICE_BUTTON_HEIGHT 30U
#define BT_REFRESH_MS 200U
#define BT_MESSAGE_MS 1500U

#define BT_OK_COLOR ILI9341_RGB565(80, 220, 120)
#define BT_WARN_COLOR ILI9341_RGB565(255, 190, 64)
#define BT_ERROR_COLOR ILI9341_RGB565(255, 96, 96)

typedef enum {
  BT_SUMMARY_HCI,
  BT_SUMMARY_DEVICE,
  BT_SUMMARY_ADDRESS,
  BT_SUMMARY_DEVICES,
  BT_SUMMARY_UART,
} bt_summary_t;

typedef struct {
  uint16_t x;
  uint16_t y;
  uint16_t width;
  ui_align_t alignment;
} bt_summary_layout_t;

static const bt_summary_layout_t bt_summary_layout[BT_SUMMARY_COUNT] = {
    {8U, 62U, 156U, UI_ALIGN_LEFT},     {8U, 82U, 224U, UI_ALIGN_LEFT},
    {8U, 102U, 224U, UI_ALIGN_LEFT},    {8U, 122U, 108U, UI_ALIGN_LEFT},
    {120U, 122U, 112U, UI_ALIGN_RIGHT},
};
static const ui_rect_t advertise_rect = {
    .x = 168U,
    .y = 58U,
    .width = 64U,
    .height = 24U,
};
static const ui_rect_t security_rect = {168U, 80U, 64U, 24U};
static const ui_rect_t reject_rect = {24U, 220U, 88U, 36U};
static const ui_rect_t accept_rect = {128U, 220U, 88U, 36U};
static bool bt_pair_drawn;
static uint32_t bt_pair_drawn_id;
static bool bt_security_valid;
static bool bt_security_drawn;
static char bt_summary_text[BT_SUMMARY_COUNT][BT_SUMMARY_SIZE];
static uint16_t bt_summary_color[BT_SUMMARY_COUNT];
static char bt_message[BT_SUMMARY_SIZE];
static uint32_t bt_message_tick;
static uint32_t bt_last_refresh;
static bool bt_status_valid;
static ble_host_status_t bt_status;
static char bt_adv_label[8];
static bool bt_adv_enabled;
static bool bt_adv_valid;
static bool bt_devices_valid;
static uint16_t bt_cached_handles[BLE_HOST_MAX_CONNECTIONS];
static uint8_t bt_cached_addresses[BLE_HOST_MAX_CONNECTIONS][6];
static uint8_t bt_cached_flags[BLE_HOST_MAX_CONNECTIONS];
static uint8_t bt_cached_count;
static char bt_footer[BT_SUMMARY_SIZE];

static ui_rect_t bt_device_row_rect(size_t index) {
  return (ui_rect_t){
      .x = BT_DEVICE_ROW_X,
      .y = (uint16_t)(BT_DEVICE_ROW_Y + index * BT_DEVICE_ROW_STEP),
      .width = BT_DEVICE_ROW_WIDTH,
      .height = BT_DEVICE_ROW_HEIGHT,
  };
}

static ui_rect_t bt_device_button_rect(size_t index) {
  ui_rect_t row = bt_device_row_rect(index);
  return (ui_rect_t){
      .x = BT_DEVICE_BUTTON_X,
      .y = (uint16_t)(row.y + BT_DEVICE_BUTTON_INSET),
      .width = BT_DEVICE_BUTTON_WIDTH,
      .height = BT_DEVICE_BUTTON_HEIGHT,
  };
}

static void bt_summary_draw(size_t index) {
  const bt_summary_layout_t *layout = &bt_summary_layout[index];
  ui_draw_text(layout->x, layout->y, layout->width, bt_summary_text[index],
               bt_summary_color[index], UI_THEME_BACKGROUND, layout->alignment);
}

static void bt_summary_draw_all(void) {
  for (size_t i = 0U; i < BT_SUMMARY_COUNT; ++i) {
    bt_summary_draw(i);
  }
}

static void bt_summary_update(size_t index, const char *text, uint16_t color) {
  if (bt_summary_color[index] == color &&
      strcmp(bt_summary_text[index], text) == 0) {
    return;
  }
  snprintf(bt_summary_text[index], sizeof(bt_summary_text[index]), "%s", text);
  bt_summary_color[index] = color;
  bt_summary_draw(index);
}

static void bt_address_text(char *text, size_t size, const uint8_t address[6]) {
  snprintf(text, size, "%02X:%02X:%02X:%02X:%02X:%02X", address[0], address[1],
           address[2], address[3], address[4], address[5]);
}

static void bt_adv_button_draw(void) {
  ui_draw_fill(advertise_rect.x, advertise_rect.y, advertise_rect.width,
               advertise_rect.height, UI_THEME_PANEL);
  ui_draw_border(advertise_rect.x, advertise_rect.y, advertise_rect.width,
                 advertise_rect.height, 2U,
                 bt_adv_enabled ? UI_THEME_BORDER : UI_THEME_PANEL);
  ui_draw_text(advertise_rect.x, (uint16_t)(advertise_rect.y + 4U),
               advertise_rect.width, bt_adv_label,
               bt_adv_enabled ? UI_THEME_TEXT : UI_THEME_MUTED, UI_THEME_PANEL,
               UI_ALIGN_CENTER);
}

static void bt_adv_button_update(const char *label, bool enabled) {
  if (bt_adv_valid && enabled == bt_adv_enabled &&
      strcmp(bt_adv_label, label) == 0) {
    return;
  }
  snprintf(bt_adv_label, sizeof(bt_adv_label), "%s", label);
  bt_adv_enabled = enabled;
  bt_adv_valid = true;
  bt_adv_button_draw();
}

static uint8_t bt_device_flags(const ble_host_connection_t *connection) {
  return (connection->status_subscribed ? 0x01U : 0U) |
         (connection->track_subscribed ? 0x02U : 0U);
}

static bool bt_devices_changed(void) {
  if (!bt_devices_valid || bt_cached_count != bt_status.connection_count) {
    return true;
  }
  for (size_t i = 0U; i < bt_cached_count; ++i) {
    const ble_host_connection_t *connection = &bt_status.connections[i];
    if (bt_cached_handles[i] != connection->connection_handle ||
        bt_cached_flags[i] != bt_device_flags(connection) ||
        memcmp(bt_cached_addresses[i], connection->peer_address, 6U) != 0) {
      return true;
    }
  }
  return false;
}

static void bt_devices_draw(void) {
  ui_draw_fill(BT_DEVICE_ROW_X, BT_DEVICE_ROW_Y, BT_DEVICE_ROW_WIDTH,
               (uint16_t)(ILI9341_HEIGHT - BT_DEVICE_ROW_Y - 30U),
               UI_THEME_BACKGROUND);
  bt_cached_count = bt_status.connection_count;
  for (size_t i = 0U; i < bt_cached_count; ++i) {
    const ble_host_connection_t *connection = &bt_status.connections[i];
    ui_rect_t row = bt_device_row_rect(i);
    ui_rect_t button = bt_device_button_rect(i);
    char address[18];
    char details[20];

    ui_draw_fill(row.x, row.y, row.width, row.height, UI_THEME_PANEL);
    ui_draw_border(row.x, row.y, row.width, row.height, 2U, UI_THEME_BORDER);
    bt_address_text(address, sizeof(address), connection->peer_address);
    ui_draw_text(BT_DEVICE_TEXT_X, (uint16_t)(row.y + 1U), BT_DEVICE_TEXT_WIDTH,
                 address, UI_THEME_TEXT, UI_THEME_PANEL, UI_ALIGN_LEFT);
    snprintf(details, sizeof(details), "ST:%s TR:%s H:%03X",
             connection->status_subscribed ? "ON" : "OFF",
             connection->track_subscribed ? "ON" : "OFF",
             (unsigned)(connection->connection_handle & 0x0FFFU));
    ui_draw_text(BT_DEVICE_TEXT_X, (uint16_t)(row.y + 17U),
                 BT_DEVICE_TEXT_WIDTH, details, UI_THEME_MUTED, UI_THEME_PANEL,
                 UI_ALIGN_LEFT);
    ui_draw_fill(button.x, button.y, button.width, button.height,
                 UI_THEME_BACKGROUND);
    ui_draw_border(button.x, button.y, button.width, button.height, 2U,
                   UI_THEME_BORDER);
    ui_draw_text(button.x, (uint16_t)(button.y + 7U), button.width, "DISC",
                 UI_THEME_TEXT, UI_THEME_BACKGROUND, UI_ALIGN_CENTER);

    bt_cached_handles[i] = connection->connection_handle;
    bt_cached_flags[i] = bt_device_flags(connection);
    memcpy(bt_cached_addresses[i], connection->peer_address, 6U);
  }
  if (bt_cached_count == 0U) {
    ui_draw_text(0U, 162U, ILI9341_WIDTH, "NO DEVICES CONNECTED",
                 UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
  }
  bt_devices_valid = true;
}

static void bt_devices_update(void) {
  if (bt_devices_changed()) {
    bt_devices_draw();
  }
}

static void bt_footer_update(uint32_t now) {
  const char *text;
  if (bt_message[0] != '\0' &&
      now - bt_message_tick < APP_MS_TO_TICKS(BT_MESSAGE_MS)) {
    text = bt_message;
  } else if (!bt_status_valid) {
    text = "WAITING FOR BLE HOST";
  } else if (bt_status.connection_count >= BLE_HOST_MAX_CONNECTIONS) {
    text = "MAX DEVICES - DISC ONE";
  } else if (bt_status.connection_count != 0U) {
    text = "TAP CARD:NOTIFY  DISC:DROP";
  } else if (bt_status.advertising) {
    text = "SCAN: ELEC3300 MUSIC 32";
  } else {
    text = "WAITING FOR BLE ADVERTISING";
  }
  if (strcmp(bt_footer, text) == 0) {
    return;
  }
  snprintf(bt_footer, sizeof(bt_footer), "%s", text);
  ui_draw_text(0U, 300U, ILI9341_WIDTH, bt_footer, UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
}

static void bt_show_message(const char *text, uint32_t now) {
  snprintf(bt_message, sizeof(bt_message), "%s", text);
  bt_message_tick = now;
  bt_footer_update(now);
}

static void bt_apply_status(void) {
  char text[BT_SUMMARY_SIZE];
  const char *hci_text;
  uint16_t hci_color;
  switch (bt_status.hci_state) {
  case BLE_HOST_HCI_WORKING:
    hci_text = "WORKING";
    hci_color = BT_OK_COLOR;
    break;
  case BLE_HOST_HCI_INITIALIZING:
    hci_text = "INITIALIZING";
    hci_color = BT_WARN_COLOR;
    break;
  case BLE_HOST_HCI_OFF:
    hci_text = "OFF";
    hci_color = BT_ERROR_COLOR;
    break;
  case BLE_HOST_HCI_HALTING:
    hci_text = "HALTING";
    hci_color = BT_WARN_COLOR;
    break;
  case BLE_HOST_HCI_SLEEPING:
    hci_text = "SLEEPING";
    hci_color = UI_THEME_MUTED;
    break;
  case BLE_HOST_HCI_FALLING_ASLEEP:
    hci_text = "SLEEP PENDING";
    hci_color = BT_WARN_COLOR;
    break;
  default:
    hci_text = "UNKNOWN";
    hci_color = BT_ERROR_COLOR;
    break;
  }
  snprintf(text, sizeof(text), "HCI %s", hci_text);
  bt_summary_update(BT_SUMMARY_HCI, text, hci_color);
  snprintf(text, sizeof(text), "SECURITY: %s", bt_status.secure ? "ON" : "OFF");
  bt_summary_update(BT_SUMMARY_DEVICE, text, UI_THEME_TEXT);
  char address[18];
  bt_address_text(address, sizeof(address), bt_status.local_address);
  snprintf(text, sizeof(text), "ADDR %s", address);
  bt_summary_update(BT_SUMMARY_ADDRESS, text, UI_THEME_TEXT);
  snprintf(text, sizeof(text), "DEVICES %u/%u",
           (unsigned)bt_status.connection_count,
           (unsigned)BLE_HOST_MAX_CONNECTIONS);
  bt_summary_update(BT_SUMMARY_DEVICES, text,
                    bt_status.connection_count != 0U ? BT_OK_COLOR
                                                     : UI_THEME_MUTED);
  snprintf(text, sizeof(text), "E:%lu O:%lu",
           (unsigned long)bt_status.uart_errors,
           (unsigned long)bt_status.uart_overruns);
  bt_summary_update(
      BT_SUMMARY_UART, text,
      (bt_status.uart_errors != 0U || bt_status.uart_overruns != 0U)
          ? BT_ERROR_COLOR
          : UI_THEME_MUTED);

  if (bt_status.hci_state != BLE_HOST_HCI_WORKING) {
    bt_adv_button_update("ADV --", false);
  } else if (bt_status.connection_count >= BLE_HOST_MAX_CONNECTIONS) {
    bt_adv_button_update("FULL", false);
  } else if (bt_status.advertising) {
    bt_adv_button_update("ADV ON", true);
  } else {
    bt_adv_button_update("ADV OFF", true);
  }
  if (!bt_security_valid || bt_security_drawn != bt_status.secure) {
    bt_security_valid = true;
    bt_security_drawn = bt_status.secure;
    ui_draw_fill(security_rect.x, security_rect.y, security_rect.width,
                 security_rect.height, UI_THEME_PANEL);
    ui_draw_border(security_rect.x, security_rect.y, security_rect.width,
                   security_rect.height, 2U, UI_THEME_BORDER);
    ui_draw_text(security_rect.x, (uint16_t)(security_rect.y + 4U),
                 security_rect.width, bt_status.secure ? "ON" : "OFF",
                 UI_THEME_TEXT, UI_THEME_PANEL, UI_ALIGN_CENTER);
  }
  if (bt_status.pairing_pending) {
    if (!bt_pair_drawn || bt_pair_drawn_id != bt_status.pairing_id) {
      bt_pair_drawn = true;
      bt_pair_drawn_id = bt_status.pairing_id;
      bt_devices_valid = false;
      ui_draw_fill(8U, BT_DEVICE_ROW_Y, 224U, 148U, UI_THEME_BACKGROUND);
      ui_draw_text(0U, 152U, ILI9341_WIDTH, "COMPARE WITH DEVICE",
                   UI_THEME_TEXT, UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
      snprintf(text, sizeof(text), "%06lu",
               (unsigned long)bt_status.pairing_code);
      ui_draw_text(0U, 180U, ILI9341_WIDTH, text, BT_WARN_COLOR,
                   UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
      ui_draw_text(0U, 202U, ILI9341_WIDTH, "DO THE CODES MATCH?",
                   UI_THEME_TEXT, UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
      for (size_t i = 0U; i < bt_status.connection_count; ++i) {
        if (bt_status.connections[i].connection_handle ==
            bt_status.pairing_handle) {
          bt_address_text(text, sizeof(text),
                          bt_status.connections[i].peer_address);
          ui_draw_text(0U, 270U, ILI9341_WIDTH, text, UI_THEME_MUTED,
                       UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
          break;
        }
      }
      ui_draw_fill(reject_rect.x, reject_rect.y, reject_rect.width,
                   reject_rect.height, UI_THEME_PANEL);
      ui_draw_border(reject_rect.x, reject_rect.y, reject_rect.width,
                     reject_rect.height, 2U, UI_THEME_BORDER);
      ui_draw_text(reject_rect.x, 230U, reject_rect.width, "NO", UI_THEME_TEXT,
                   UI_THEME_PANEL, UI_ALIGN_CENTER);
      ui_draw_fill(accept_rect.x, accept_rect.y, accept_rect.width,
                   accept_rect.height, UI_THEME_PANEL);
      ui_draw_border(accept_rect.x, accept_rect.y, accept_rect.width,
                     accept_rect.height, 2U, UI_THEME_BORDER);
      ui_draw_text(accept_rect.x, 230U, accept_rect.width, "YES", UI_THEME_TEXT,
                   UI_THEME_PANEL, UI_ALIGN_CENTER);
    }
  } else {
    bt_pair_drawn = false;
    bt_devices_update();
  }
}

static void bt_refresh(uint32_t now, bool force) {
  if (force || now - bt_last_refresh >= APP_MS_TO_TICKS(BT_REFRESH_MS)) {
    if (ble_host_debug_snapshot(&bt_status)) {
      bt_status_valid = true;
      bt_last_refresh = now;
      bt_apply_status();
    }
  }
  bt_footer_update(now);
}

static void bt_draw(void) {
  ui_page_draw("Bluetooth Test");
  bt_summary_draw_all();
  bt_adv_valid = false;
  bt_adv_button_update("ADV --", false);
  bt_devices_valid = false;
  bt_security_valid = false;
  bt_pair_drawn = false;
  bt_footer[0] = '\0';
  bt_footer_update(osKernelGetTickCount());
  bt_refresh(osKernelGetTickCount(), true);
}

static void bt_send_command(ble_host_command_type_t type,
                            uint16_t connection_handle, const char *message,
                            uint32_t now) {
  ble_host_command_t command = {
      .type = type,
      .connection_handle = connection_handle,
  };
  if (!ble_host_debug_command(command)) {
    bt_show_message("COMMAND QUEUE FULL", now);
    return;
  }
  bt_show_message(message, now);
}

static void bt_handle_device_touch(size_t index, uint32_t now) {
  const ble_host_connection_t *connection = &bt_status.connections[index];
  if (connection->status_subscribed || connection->track_subscribed) {
    char message[BT_SUMMARY_SIZE];
    snprintf(message, sizeof(message), "NOTIFY 0x%04X",
             (unsigned)connection->connection_handle);
    bt_send_command(BLE_HOST_COMMAND_TEST_NOTIFY, connection->connection_handle,
                    message, now);
  } else {
    bt_show_message("SUBSCRIBE FIRST", now);
  }
}

static void bt_handle_input(const ui_input_t *input) {
  if (ui_page_back_pressed(input)) {
    ui_set_screen(&home_screen);
    return;
  }

  uint32_t now = osKernelGetTickCount();
  if (bt_status.pairing_pending) {
    bool accept = ui_input_hit(input, accept_rect);
    if (accept || ui_input_hit(input, reject_rect)) {
      ble_host_command_t command = {
          .type = accept ? BLE_HOST_COMMAND_PAIR_ACCEPT
                         : BLE_HOST_COMMAND_PAIR_REJECT,
          .connection_handle = bt_status.pairing_handle,
          .value = bt_status.pairing_id,
      };
      bt_show_message(ble_host_debug_command(command) ? "RESPONSE SENT"
                                                      : "COMMAND QUEUE FULL",
                      now);
    }
    bt_refresh(now, false);
    return;
  }
  if (bt_status_valid && ui_input_hit(input, security_rect)) {
    if (bt_status.connection_count != 0U) {
      bt_show_message("DISCONNECT DEVICES FIRST", now);
    } else {
      ble_host_command_t command = {.type = BLE_HOST_COMMAND_SET_SECURITY,
                                    .value = !bt_status.secure};
      bt_show_message(ble_host_debug_command(command)
                          ? "SECURITY CHANGE REQUESTED"
                          : "COMMAND QUEUE FULL",
                      now);
    }
  }
  if (ui_input_hit(input, advertise_rect) && bt_adv_enabled) {
    bt_send_command(BLE_HOST_COMMAND_ADVERTISE, 0U, "ADVERTISE REQUESTED", now);
  }
  for (size_t i = 0U; i < bt_status.connection_count; ++i) {
    if (ui_input_hit(input, bt_device_button_rect(i))) {
      char message[BT_SUMMARY_SIZE];
      snprintf(message, sizeof(message), "DISCONNECT 0x%04X",
               (unsigned)bt_status.connections[i].connection_handle);
      bt_send_command(BLE_HOST_COMMAND_DISCONNECT,
                      bt_status.connections[i].connection_handle, message, now);
      break;
    }
    ui_rect_t row = bt_device_row_rect(i);
    ui_rect_t test = {
        .x = row.x,
        .y = row.y,
        .width = (uint16_t)(BT_DEVICE_BUTTON_X - BT_DEVICE_ROW_X),
        .height = row.height,
    };
    if (ui_input_hit(input, test)) {
      bt_handle_device_touch(i, now);
      break;
    }
  }
  bt_refresh(now, false);
}

static const ui_screen_t bluetooth_test_screen = {
    .draw = bt_draw,
    .handle_input = bt_handle_input,
};

void ui_open_bluetooth_test(void) {
  memset(bt_summary_text, 0, sizeof(bt_summary_text));
  memset(bt_summary_color, 0, sizeof(bt_summary_color));
  memset(bt_message, 0, sizeof(bt_message));
  memset(bt_footer, 0, sizeof(bt_footer));
  memset(&bt_status, 0, sizeof(bt_status));
  bt_message_tick = 0U;
  bt_last_refresh = 0U;
  bt_status_valid = false;
  bt_adv_valid = false;
  bt_devices_valid = false;
  bt_cached_count = 0U;
  ui_set_screen(&bluetooth_test_screen);
}
