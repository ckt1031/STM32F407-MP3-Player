#include "../../Application/Src/ui/gui_test.c"

#include "ui/font8x16.h"
#include "unity.h"
#include <string.h>

static const ui_screen_t *active_test_screen;
static void dummy_draw(void) {}
static const ui_screen_t dummy_screen = {.draw = dummy_draw};
static bool saw_irq_low;
static bool saw_irq_high;
static bool saw_pressed;
static bool saw_released;
static bool saw_coordinates;
static bool back_clicked;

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
  if (strcmp(text, "TOUCH IRQ: LOW (ACTIVE)") == 0) {
    saw_irq_low = true;
  } else if (strcmp(text, "TOUCH IRQ: HIGH (IDLE)") == 0) {
    saw_irq_high = true;
  } else if (strcmp(text, "TOUCH: PRESSED") == 0) {
    saw_pressed = true;
  } else if (strcmp(text, "TOUCH: RELEASED") == 0) {
    saw_released = true;
  } else if (strcmp(text, "X: 12   Y: 34") == 0) {
    saw_coordinates = true;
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

void setUp(void) {
  active_test_screen = NULL;
  saw_irq_low = false;
  saw_irq_high = false;
  saw_pressed = false;
  saw_released = false;
  saw_coordinates = false;
  back_clicked = false;
}

void tearDown(void) {}

static void test_gui_page_shows_irq_and_touch_state(void) {
  ui_open_gui_test(&dummy_screen);
  TEST_ASSERT_TRUE(active_test_screen == &gui_test_screen);
  TEST_ASSERT_TRUE(saw_irq_high);
  TEST_ASSERT_TRUE(saw_released);

  const ui_input_t pressed = {
      .touch_x = 12,
      .touch_y = 34,
      .touch_active = true,
      .touch_irq_active = true,
  };
  gui_test_handle_input(&pressed);
  TEST_ASSERT_TRUE(saw_irq_low);
  TEST_ASSERT_TRUE(saw_pressed);
  TEST_ASSERT_TRUE(saw_coordinates);

  const ui_input_t released = {.touch_x = 12, .touch_y = 34};
  gui_test_handle_input(&released);
  TEST_ASSERT_TRUE(saw_released);
}

static void test_gui_page_back_returns_to_parent(void) {
  ui_open_gui_test(&dummy_screen);
  back_clicked = true;
  gui_test_handle_input(&(const ui_input_t){0});
  TEST_ASSERT_TRUE(active_test_screen == &dummy_screen);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_gui_page_shows_irq_and_touch_state);
  RUN_TEST(test_gui_page_back_returns_to_parent);
  return UNITY_END();
}
