#include "ui/ble_settings.h"

#include "app_util.h"
#include "ble/ble_host.h"
#include "cmsis_os2.h"
#include "display/ili9341.h"
#include "ui/button.h"
#include "ui/draw.h"
#include "ui/page.h"
#include "ui/theme.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define BLE_SETTINGS_X 12U
#define BLE_SETTINGS_WIDTH 216U
#define BLE_SETTINGS_CARD_HEIGHT 44U
#define BLE_SETTINGS_STATUS_MS 100U

static ui_button_t disconnect_button = {
    .rect = {BLE_SETTINGS_X, 252U, BLE_SETTINGS_WIDTH, 52U},
    .face = UI_THEME_PANEL,
};

static const ui_screen_t *ble_settings_return_screen;
static ble_host_status_t displayed_status;
static bool displayed_status_valid;
static bool disconnect_pending;
static uint32_t disconnect_generation;
static uint32_t status_tick;

static void ble_settings_draw(void);
static void ble_settings_handle_input(const ui_input_t *input);

static const ui_screen_t ble_settings_screen = {
    .draw = ble_settings_draw,
    .handle_input = ble_settings_handle_input,
};

static const char *ble_settings_state_text(ble_host_state_t state) {
  switch (state) {
  case BLE_HOST_STATE_CONNECTED:
    return "CONNECTED";
  case BLE_HOST_STATE_ADVERTISING:
    return "ADVERTISING";
  default:
    return "STARTING";
  }
}

static const char *ble_settings_button_text(const ble_host_status_t *status) {
  if (disconnect_pending) {
    return "DISCONNECTING...";
  }
  return status->state == BLE_HOST_STATE_CONNECTED ? "DISCONNECT"
                                                   : "NOT CONNECTED";
}

static bool ble_settings_status_equal(const ble_host_status_t *left,
                                      const ble_host_status_t *right) {
  return left->state == right->state &&
         left->connection_generation == right->connection_generation &&
         left->address_available == right->address_available &&
         (!left->address_available ||
          strcmp(left->address, right->address) == 0);
}

static void ble_settings_render(const ble_host_status_t *status) {
  ui_page_draw("BLE");

  uint16_t y = 72U;
  if (status->address_available) {
    ui_draw_text(BLE_SETTINGS_X, y, BLE_SETTINGS_WIDTH, "DEVICE ADDRESS",
                 UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
    ui_draw_fill(BLE_SETTINGS_X, (uint16_t)(y + 20U), BLE_SETTINGS_WIDTH,
                 BLE_SETTINGS_CARD_HEIGHT, UI_THEME_PANEL);
    ui_draw_text((uint16_t)(BLE_SETTINGS_X + 4U), (uint16_t)(y + 34U),
                 (uint16_t)(BLE_SETTINGS_WIDTH - 8U), status->address,
                 UI_THEME_TEXT, UI_THEME_PANEL, UI_ALIGN_CENTER);
    y = (uint16_t)(y + 84U);
  }

  ui_draw_text(BLE_SETTINGS_X, y, BLE_SETTINGS_WIDTH, "CONNECTION",
               UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  ui_draw_fill(BLE_SETTINGS_X, (uint16_t)(y + 20U), BLE_SETTINGS_WIDTH,
               BLE_SETTINGS_CARD_HEIGHT, UI_THEME_PANEL);
  uint16_t status_color = status->state == BLE_HOST_STATE_CONNECTED
                              ? UI_THEME_ACCENT
                              : UI_THEME_TEXT;
  ui_draw_text((uint16_t)(BLE_SETTINGS_X + 4U), (uint16_t)(y + 34U),
               (uint16_t)(BLE_SETTINGS_WIDTH - 8U),
               ble_settings_state_text(status->state), status_color,
               UI_THEME_PANEL, UI_ALIGN_CENTER);

  disconnect_button.disabled =
      status->state != BLE_HOST_STATE_CONNECTED || disconnect_pending;
  ui_button_draw(&disconnect_button, ble_settings_button_text(status),
                 UI_THEME_TEXT);

  displayed_status = *status;
  displayed_status_valid = true;
}

static void ble_settings_draw(void) {
  ble_host_status_t status = {.state = BLE_HOST_STATE_STARTING};
  if (!ble_host_status_get(&status) && displayed_status_valid) {
    status = displayed_status;
  }
  ble_settings_render(&status);
}

static void ble_settings_refresh(void) {
  const uint32_t now = osKernelGetTickCount();
  if (now - status_tick < APP_MS_TO_TICKS(BLE_SETTINGS_STATUS_MS)) {
    return;
  }
  status_tick = now;

  ble_host_status_t status;
  if (!ble_host_status_get(&status)) {
    return;
  }
  if (displayed_status_valid &&
      ble_settings_status_equal(&status, &displayed_status)) {
    return;
  }
  if (disconnect_pending &&
      (status.state != BLE_HOST_STATE_CONNECTED ||
       status.connection_generation != disconnect_generation)) {
    disconnect_pending = false;
  }
  ble_settings_render(&status);
}

static void ble_settings_handle_input(const ui_input_t *input) {
  if (ui_page_back_clicked(input)) {
    ui_show_screen(ble_settings_return_screen);
    return;
  }

  if (ui_button_update(&disconnect_button, input)) {
    if (ble_host_disconnect()) {
      disconnect_pending = true;
      disconnect_generation = displayed_status.connection_generation;
      ble_settings_render(&displayed_status);
    }
    return;
  }

  ble_settings_refresh();
}

void ui_open_ble_settings(const ui_screen_t *return_screen) {
  ble_settings_return_screen = return_screen;
  displayed_status_valid = false;
  disconnect_pending = false;
  status_tick = osKernelGetTickCount();
  ui_show_screen(&ble_settings_screen);
}
