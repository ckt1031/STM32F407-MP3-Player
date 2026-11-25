#include "../../Application/Src/ui/ble_settings.c"

#include "ui/font8x16.h"
#include "unity.h"
#include <stdio.h>
#include <string.h>

static ble_host_status_t host_status;
static bool host_status_ready;
static bool disconnect_result;
static unsigned disconnect_calls;
static const ui_screen_t *active_test_screen;
static bool back_clicked;
static uint32_t tick;
static bool saw_device_address;
static bool saw_address;
static bool saw_connected;
static bool saw_advertising;
static bool saw_disconnect;
static bool saw_disconnecting;
static bool saw_not_connected;

uint32_t osKernelGetTickCount(void) { return tick; }
uint32_t osKernelGetTickFreq(void) { return 1000U; }

void ui_draw_fill(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                  uint16_t color) {
  TEST_ASSERT_TRUE((uint32_t)x + width <= ILI9341_WIDTH);
  TEST_ASSERT_TRUE((uint32_t)y + height <= ILI9341_HEIGHT);
  (void)color;
}

void ui_draw_text(uint16_t x, uint16_t y, uint16_t width, const char *text,
                  uint16_t foreground, uint16_t background,
                  ui_align_t alignment) {
  TEST_ASSERT_TRUE((uint32_t)x + width <= ILI9341_WIDTH);
  TEST_ASSERT_TRUE((uint32_t)y + UI_FONT8X16_HEIGHT <= ILI9341_HEIGHT);
  if (strcmp(text, "DEVICE ADDRESS") == 0) {
    saw_device_address = true;
  } else if (strcmp(text, "11:22:33:44:55:66") == 0 ||
             strcmp(text, "AA:BB:CC:DD:EE:FF") == 0) {
    saw_address = true;
  } else if (strcmp(text, "CONNECTED") == 0) {
    saw_connected = true;
  } else if (strcmp(text, "ADVERTISING") == 0) {
    saw_advertising = true;
  } else if (strcmp(text, "DISCONNECT") == 0) {
    saw_disconnect = true;
  } else if (strcmp(text, "DISCONNECTING...") == 0) {
    saw_disconnecting = true;
  } else if (strcmp(text, "NOT CONNECTED") == 0) {
    saw_not_connected = true;
  }
  (void)x;
  (void)y;
  (void)width;
  (void)foreground;
  (void)background;
  (void)alignment;
}

void ui_page_draw(const char *title) { (void)title; }

bool ui_page_back_clicked(const ui_input_t *input) {
  (void)input;
  return back_clicked;
}

void ui_show_screen(const ui_screen_t *screen) {
  active_test_screen = screen;
  screen->draw();
}

bool ble_host_status_get(ble_host_status_t *status) {
  if (!host_status_ready) {
    return false;
  }
  *status = host_status;
  return true;
}

bool ble_host_disconnect(void) {
  ++disconnect_calls;
  return disconnect_result;
}

static void reset_text_flags(void) {
  saw_device_address = false;
  saw_address = false;
  saw_connected = false;
  saw_advertising = false;
  saw_disconnect = false;
  saw_disconnecting = false;
  saw_not_connected = false;
}

static void dummy_draw(void) {}
static const ui_screen_t parent_screen = {.draw = dummy_draw};

void setUp(void) {
  host_status = (ble_host_status_t){.state = BLE_HOST_STATE_ADVERTISING};
  host_status_ready = true;
  disconnect_result = true;
  disconnect_calls = 0U;
  active_test_screen = NULL;
  back_clicked = false;
  tick = 0U;
  reset_text_flags();
}

void tearDown(void) {}

static ui_input_t button_press(const ui_button_t *button) {
  return (ui_input_t){
      .touch_x = (int16_t)(button->rect.x + button->rect.width / 2U),
      .touch_y = (int16_t)(button->rect.y + button->rect.height / 2U),
      .touch_pressed = true,
      .touch_active = true,
  };
}

static ui_input_t button_release(const ui_button_t *button) {
  return (ui_input_t){
      .touch_x = (int16_t)(button->rect.x + button->rect.width / 2U),
      .touch_y = (int16_t)(button->rect.y + button->rect.height / 2U),
  };
}

static void test_connected_page_shows_address_and_disconnects(void) {
  host_status = (ble_host_status_t){
      .state = BLE_HOST_STATE_CONNECTED,
      .connection_generation = 1U,
      .address_available = true,
      .address = "AA:BB:CC:DD:EE:FF",
  };
  ui_open_ble_settings(&parent_screen);

  TEST_ASSERT_TRUE(active_test_screen == &ble_settings_screen);
  TEST_ASSERT_TRUE(saw_device_address);
  TEST_ASSERT_TRUE(saw_address);
  TEST_ASSERT_TRUE(saw_connected);
  TEST_ASSERT_TRUE(saw_disconnect);
  TEST_ASSERT_TRUE(!disconnect_button.disabled);

  const ui_input_t press = button_press(&disconnect_button);
  ble_settings_handle_input(&press);
  TEST_ASSERT_EQUAL_UINT(0U, disconnect_calls);
  reset_text_flags();
  const ui_input_t release = button_release(&disconnect_button);
  ble_settings_handle_input(&release);
  TEST_ASSERT_EQUAL_UINT(1U, disconnect_calls);
  TEST_ASSERT_TRUE(disconnect_pending);
  TEST_ASSERT_TRUE(disconnect_button.disabled);
  TEST_ASSERT_TRUE(saw_disconnecting);

  host_status.state = BLE_HOST_STATE_ADVERTISING;
  host_status.connection_generation = 2U;
  tick = BLE_SETTINGS_STATUS_MS;
  reset_text_flags();
  ble_settings_handle_input(&(const ui_input_t){0});
  TEST_ASSERT_TRUE(!disconnect_pending);
  TEST_ASSERT_TRUE(saw_advertising);
  TEST_ASSERT_TRUE(saw_not_connected);
}

static void test_disconnect_pending_clears_after_fast_reconnect(void) {
  host_status = (ble_host_status_t){
      .state = BLE_HOST_STATE_CONNECTED,
      .connection_generation = 1U,
  };
  ui_open_ble_settings(&parent_screen);

  const ui_input_t press = button_press(&disconnect_button);
  ble_settings_handle_input(&press);
  const ui_input_t release = button_release(&disconnect_button);
  ble_settings_handle_input(&release);
  TEST_ASSERT_TRUE(disconnect_pending);

  /* Disconnect and reconnect can both complete before the next UI poll. */
  host_status.connection_generation = 3U;
  tick = BLE_SETTINGS_STATUS_MS;
  reset_text_flags();
  ble_settings_handle_input(&(const ui_input_t){0});

  TEST_ASSERT_TRUE(!disconnect_pending);
  TEST_ASSERT_TRUE(!disconnect_button.disabled);
  TEST_ASSERT_TRUE(saw_connected);
  TEST_ASSERT_TRUE(saw_disconnect);
  TEST_ASSERT_TRUE(!saw_disconnecting);
}

static void test_page_uses_status_button_when_address_is_unavailable(void) {
  ui_open_ble_settings(&parent_screen);

  TEST_ASSERT_TRUE(active_test_screen == &ble_settings_screen);
  TEST_ASSERT_TRUE(!saw_device_address);
  TEST_ASSERT_TRUE(saw_advertising);
  TEST_ASSERT_TRUE(saw_not_connected);
  TEST_ASSERT_TRUE(disconnect_button.disabled);
}

static void test_page_refreshes_address_when_ble_publishes_it(void) {
  host_status.state = BLE_HOST_STATE_CONNECTED;
  host_status.address_available = true;
  snprintf(host_status.address, sizeof(host_status.address), "%s",
           "11:22:33:44:55:66");
  ui_open_ble_settings(&parent_screen);
  TEST_ASSERT_TRUE(saw_address);

  snprintf(host_status.address, sizeof(host_status.address), "%s",
           "AA:BB:CC:DD:EE:FF");
  tick = BLE_SETTINGS_STATUS_MS;
  reset_text_flags();
  ble_settings_handle_input(&(const ui_input_t){0});
  TEST_ASSERT_TRUE(saw_address);
}

static void test_page_back_returns_to_settings(void) {
  ui_open_ble_settings(&parent_screen);
  back_clicked = true;
  ble_settings_handle_input(&(const ui_input_t){0});
  TEST_ASSERT_TRUE(active_test_screen == &parent_screen);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_connected_page_shows_address_and_disconnects);
  RUN_TEST(test_disconnect_pending_clears_after_fast_reconnect);
  RUN_TEST(test_page_uses_status_button_when_address_is_unavailable);
  RUN_TEST(test_page_refreshes_address_when_ble_publishes_it);
  RUN_TEST(test_page_back_returns_to_settings);
  return UNITY_END();
}
