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

#define BT_ROW_COUNT 8U
#define BT_ROW_X 8U
#define BT_LABEL_WIDTH 64U
#define BT_VALUE_WIDTH 160U
#define BT_FIRST_Y 64U
#define BT_ROW_STEP 20U
#define BT_VALUE_SIZE 24U
#define BT_FOOTER_SIZE 32U
#define BT_REFRESH_MS 200U
#define BT_MESSAGE_MS 1500U

#define BT_OK_COLOR ILI9341_RGB565(80, 220, 120)
#define BT_WARN_COLOR ILI9341_RGB565(255, 190, 64)
#define BT_ERROR_COLOR ILI9341_RGB565(255, 96, 96)

typedef enum {
  BT_ROW_HCI,
  BT_ROW_DEVICE,
  BT_ROW_ADDRESS,
  BT_ROW_LINK,
  BT_ROW_PEER,
  BT_ROW_HANDLE,
  BT_ROW_NOTIFY,
  BT_ROW_UART,
} bt_row_t;

static const char *const bt_row_names[BT_ROW_COUNT] = {
    "HCI", "DEVICE", "ADDRESS", "LINK",
    "PEER", "HANDLE", "NOTIFY", "UART",
};
static const ui_rect_t disconnect_rect = {
    .x = 8U,
    .y = 224U,
    .width = 108U,
    .height = 32U,
};
static const ui_rect_t advertise_rect = {
    .x = 124U,
    .y = 224U,
    .width = 108U,
    .height = 32U,
};
static const ui_rect_t notify_rect = {
    .x = 8U,
    .y = 264U,
    .width = 224U,
    .height = 32U,
};
static char bt_values[BT_ROW_COUNT][BT_VALUE_SIZE];
static uint16_t bt_colors[BT_ROW_COUNT];
static char bt_message[BT_VALUE_SIZE];
static uint32_t bt_message_tick;
static uint32_t bt_last_refresh;
static bool bt_status_valid;
static ble_host_status_t bt_status;
static bool bt_buttons_valid;
static bool bt_disconnect_enabled;
static bool bt_advertise_enabled;
static bool bt_notify_enabled;
static char bt_footer[BT_FOOTER_SIZE];

static void bt_value_draw(size_t index) {
  ui_draw_text(BT_ROW_X + BT_LABEL_WIDTH,
               (uint16_t)(BT_FIRST_Y + index * BT_ROW_STEP), BT_VALUE_WIDTH,
               bt_values[index], bt_colors[index], UI_THEME_BACKGROUND,
               UI_ALIGN_RIGHT);
}

static void bt_value_update(size_t index, const char *text, uint16_t color) {
  if (bt_colors[index] == color && strcmp(bt_values[index], text) == 0) {
    return;
  }
  snprintf(bt_values[index], sizeof(bt_values[index]), "%s", text);
  bt_colors[index] = color;
  bt_value_draw(index);
}

static void bt_address_text(char *text, size_t size,
                            const uint8_t address[6]) {
  snprintf(text, size, "%02X:%02X:%02X:%02X:%02X:%02X", address[0],
           address[1], address[2], address[3], address[4], address[5]);
}

static void bt_button_draw(ui_rect_t rect, const char *text, bool enabled) {
  ui_draw_fill(rect.x, rect.y, rect.width, rect.height, UI_THEME_PANEL);
  ui_draw_border(rect.x, rect.y, rect.width, rect.height, 2U,
                 enabled ? UI_THEME_BORDER : UI_THEME_PANEL);
  ui_draw_text(rect.x, (uint16_t)(rect.y + 8U), rect.width, text,
               enabled ? UI_THEME_TEXT : UI_THEME_MUTED, UI_THEME_PANEL,
               UI_ALIGN_CENTER);
}

static void bt_buttons_update(bool disconnect_enabled,
                              bool advertise_enabled, bool notify_enabled) {
  if (bt_buttons_valid && disconnect_enabled == bt_disconnect_enabled &&
      advertise_enabled == bt_advertise_enabled &&
      notify_enabled == bt_notify_enabled) {
    return;
  }
  bt_disconnect_enabled = disconnect_enabled;
  bt_advertise_enabled = advertise_enabled;
  bt_notify_enabled = notify_enabled;
  bt_buttons_valid = true;
  bt_button_draw(disconnect_rect, "DISCONNECT", disconnect_enabled);
  bt_button_draw(advertise_rect, "ADVERTISE", advertise_enabled);
  bt_button_draw(notify_rect, "SEND TEST NOTIFY", notify_enabled);
}

static void bt_footer_update(uint32_t now) {
  const char *text;
  if (bt_message[0] != '\0' &&
      now - bt_message_tick < APP_MS_TO_TICKS(BT_MESSAGE_MS)) {
    text = bt_message;
  } else if (bt_status_valid && bt_status.connected) {
    text = "LINK ACTIVE - TEST NOTIFY";
  } else if (bt_status_valid && bt_status.advertising) {
    text = "SCAN: ELEC3300 MUSIC 32";
  } else {
    text = "WAITING FOR BLE HOST";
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
  char text[BT_VALUE_SIZE];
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
  bt_value_update(BT_ROW_HCI, hci_text, hci_color);
  bt_value_update(BT_ROW_DEVICE, BLE_HOST_DEVICE_NAME, UI_THEME_TEXT);
  bt_address_text(text, sizeof(text), bt_status.local_address);
  bt_value_update(BT_ROW_ADDRESS, text, UI_THEME_TEXT);

  const char *link_text;
  uint16_t link_color;
  if (bt_status.connected) {
    link_text = "CONNECTED";
    link_color = BT_OK_COLOR;
  } else if (bt_status.hci_state == BLE_HOST_HCI_WORKING &&
             bt_status.advertising) {
    link_text = "ADVERTISING";
    link_color = UI_THEME_FOCUS;
  } else if (bt_status.hci_state == BLE_HOST_HCI_WORKING) {
    link_text = "IDLE";
    link_color = UI_THEME_MUTED;
  } else {
    link_text = "OFFLINE";
    link_color = BT_ERROR_COLOR;
  }
  bt_value_update(BT_ROW_LINK, link_text, link_color);

  if (bt_status.connected) {
    bt_address_text(text, sizeof(text), bt_status.peer_address);
    bt_value_update(BT_ROW_PEER, text, UI_THEME_TEXT);
    snprintf(text, sizeof(text), "0x%04X",
             (unsigned)bt_status.connection_handle);
    bt_value_update(BT_ROW_HANDLE, text, UI_THEME_TEXT);
  } else {
    bt_value_update(BT_ROW_PEER, "---", UI_THEME_MUTED);
    bt_value_update(BT_ROW_HANDLE, "---", UI_THEME_MUTED);
  }

  snprintf(text, sizeof(text), "STATUS:%s TRACK:%s",
           bt_status.status_subscribed ? "ON" : "OFF",
           bt_status.track_subscribed ? "ON" : "OFF");
  bt_value_update(BT_ROW_NOTIFY, text,
                  (bt_status.status_subscribed || bt_status.track_subscribed)
                      ? BT_OK_COLOR
                      : UI_THEME_MUTED);
  snprintf(text, sizeof(text), "ERR:%lu OVR:%lu",
           (unsigned long)bt_status.uart_errors,
           (unsigned long)bt_status.uart_overruns);
  bt_value_update(BT_ROW_UART, text,
                  (bt_status.uart_errors != 0U || bt_status.uart_overruns != 0U)
                      ? BT_ERROR_COLOR
                      : UI_THEME_MUTED);

  bt_buttons_update(bt_status.connected,
                    bt_status.hci_state == BLE_HOST_HCI_WORKING &&
                        !bt_status.connected && !bt_status.advertising,
                    bt_status.connected &&
                        (bt_status.status_subscribed ||
                         bt_status.track_subscribed));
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

static void bluetooth_test_draw(void) {
  ui_page_draw("Bluetooth Test");
  bt_buttons_valid = false;
  bt_footer[0] = '\0';
  for (size_t i = 0U; i < BT_ROW_COUNT; ++i) {
    uint16_t y = (uint16_t)(BT_FIRST_Y + i * BT_ROW_STEP);
    ui_draw_text(BT_ROW_X, y, BT_LABEL_WIDTH, bt_row_names[i],
                 UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
    bt_value_draw(i);
  }
  bt_buttons_update(false, false, false);
  bt_footer_update(osKernelGetTickCount());
  bt_refresh(osKernelGetTickCount(), true);
}

static void bt_send_command(ble_host_command_t command, const char *message,
                            uint32_t now) {
  if (!ble_host_debug_command(command)) {
    bt_show_message("COMMAND QUEUE FULL", now);
    return;
  }
  bt_show_message(message, now);
}

static void bluetooth_test_handle_input(const ui_input_t *input) {
  if (ui_page_back_pressed(input)) {
    ui_set_screen(&home_screen);
    return;
  }

  uint32_t now = osKernelGetTickCount();
  if (ui_input_hit(input, disconnect_rect) && bt_disconnect_enabled) {
    bt_send_command(BLE_HOST_COMMAND_DISCONNECT, "DISCONNECT REQUESTED", now);
  } else if (ui_input_hit(input, advertise_rect) && bt_advertise_enabled) {
    bt_send_command(BLE_HOST_COMMAND_ADVERTISE, "ADVERTISE REQUESTED", now);
  } else if (ui_input_hit(input, notify_rect) && bt_notify_enabled) {
    bt_send_command(BLE_HOST_COMMAND_TEST_NOTIFY, "NOTIFY REQUESTED", now);
  }
  bt_refresh(now, false);
}

static const ui_screen_t bluetooth_test_screen = {
    .draw = bluetooth_test_draw,
    .handle_input = bluetooth_test_handle_input,
};

void ui_open_bluetooth_test(void) {
  memset(bt_values, 0, sizeof(bt_values));
  memset(bt_colors, 0, sizeof(bt_colors));
  memset(bt_message, 0, sizeof(bt_message));
  memset(bt_footer, 0, sizeof(bt_footer));
  bt_message_tick = 0U;
  bt_last_refresh = 0U;
  bt_status_valid = false;
  bt_buttons_valid = false;
  bt_disconnect_enabled = false;
  bt_advertise_enabled = false;
  bt_notify_enabled = false;
  ui_set_screen(&bluetooth_test_screen);
}
