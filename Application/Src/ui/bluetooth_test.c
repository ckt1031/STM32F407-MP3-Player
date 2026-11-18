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

#define BT_REFRESH_MS 200U

static const ui_rect_t advertise_rect = {16U, 168U, 208U, 44U};
static const ui_rect_t disconnect_rect = {16U, 224U, 208U, 44U};
static ble_host_status_t bt_status;
static uint32_t bt_last_refresh;
static bool bt_status_valid;
static bool bt_drawn;
static bool bt_advertise_enabled;
static bool bt_disconnect_enabled;

static void bt_button_draw(ui_rect_t rect, const char *label, bool enabled) {
  ui_draw_fill(rect.x, rect.y, rect.width, rect.height, UI_THEME_PANEL);
  ui_draw_border(rect.x, rect.y, rect.width, rect.height, 2U,
                 enabled ? UI_THEME_BORDER : UI_THEME_PANEL);
  ui_draw_text(rect.x, (uint16_t)(rect.y + 14U), rect.width, label,
               enabled ? UI_THEME_TEXT : UI_THEME_MUTED, UI_THEME_PANEL,
               UI_ALIGN_CENTER);
}

static void bt_apply_status(void) {
  const char *status = "STARTING";
  if (bt_status_valid && bt_status.ready) {
    status = bt_status.connected ? "CONNECTED"
                                : bt_status.advertising ? "ADVERTISING" : "OFF";
  }
  bt_advertise_enabled = bt_status_valid && bt_status.ready &&
                         !bt_status.connected && !bt_status.advertising;
  bt_disconnect_enabled = bt_status_valid && bt_status.connected;
  ui_draw_text(16U, 140U, 208U, status, UI_THEME_TEXT, UI_THEME_BACKGROUND,
               UI_ALIGN_CENTER);
  bt_button_draw(advertise_rect, "ADVERTISE", bt_advertise_enabled);
  bt_button_draw(disconnect_rect, "DISCONNECT", bt_disconnect_enabled);
  bt_drawn = true;
}

static void bt_refresh(uint32_t now, bool force) {
  if (!force && now - bt_last_refresh < APP_MS_TO_TICKS(BT_REFRESH_MS)) {
    return;
  }
  bt_last_refresh = now;
  ble_host_status_t status;
  if (ble_host_debug_snapshot(&status)) {
    bool changed = !bt_status_valid || status.ready != bt_status.ready ||
                   status.connected != bt_status.connected ||
                   status.advertising != bt_status.advertising;
    bt_status = status;
    bt_status_valid = true;
    if (changed || !bt_drawn) {
      bt_apply_status();
      ui_draw_text(16U, 286U, 208U, "", UI_THEME_MUTED, UI_THEME_BACKGROUND,
                   UI_ALIGN_CENTER);
    }
  }
}

static void bt_draw(void) {
  ui_page_draw("Bluetooth");
  ui_draw_text(16U, 68U, 208U, "DEVICE NAME", UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
  ui_draw_text(16U, 88U, 208U, BLE_HOST_DEVICE_NAME, UI_THEME_TEXT,
               UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
  char address[22];
  snprintf(address, sizeof(address), "BT: %02X:%02X:%02X:%02X:%02X:%02X",
           ble_host_address[0], ble_host_address[1], ble_host_address[2],
           ble_host_address[3], ble_host_address[4], ble_host_address[5]);
  ui_draw_text(16U, 108U, 208U, address, UI_THEME_MUTED, UI_THEME_BACKGROUND,
               UI_ALIGN_CENTER);
  bt_drawn = false;
  bt_apply_status();
  bt_refresh(osKernelGetTickCount(), true);
}

static void bt_handle_input(const ui_input_t *input) {
  if (ui_page_back_pressed(input)) {
    ui_set_screen(&home_screen);
    return;
  }

  ble_host_command_t command;
  bool send = false;
  if (bt_advertise_enabled && ui_input_hit(input, advertise_rect)) {
    command = (ble_host_command_t){.type = BLE_HOST_COMMAND_ADVERTISE};
    send = true;
  } else if (bt_disconnect_enabled && ui_input_hit(input, disconnect_rect)) {
    command = (ble_host_command_t){
        .type = BLE_HOST_COMMAND_DISCONNECT,
        .connection_handle = bt_status.connection_handle,
    };
    send = true;
  }
  if (send) {
    const char *message = ble_host_debug_command(command) ? "REQUEST SENT"
                                                        : "PLEASE TRY AGAIN";
    ui_draw_text(16U, 286U, 208U, message, UI_THEME_MUTED, UI_THEME_BACKGROUND,
                 UI_ALIGN_CENTER);
  }
  bt_refresh(osKernelGetTickCount(), false);
}

static const ui_screen_t bluetooth_screen = {
    .draw = bt_draw,
    .handle_input = bt_handle_input,
};

void ui_open_bluetooth_test(void) {
  bt_status_valid = false;
  bt_drawn = false;
  bt_last_refresh = 0U;
  ui_set_screen(&bluetooth_screen);
}
