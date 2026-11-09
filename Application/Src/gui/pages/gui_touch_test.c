#include "gui/pages/gui_touch_test.h"

#include "lcd.h"

#define TOUCH_TEST_PERIOD_MS 50U
#define TOUCH_MARKER_SIZE 10

static lv_obj_t *touch_test_screen;
static lv_obj_t *raw_label;
static lv_obj_t *filtered_label;
static lv_obj_t *pixel_label;
static lv_obj_t *state_label;
static lv_obj_t *irq_label;
static lv_obj_t *marker;

static void gui_touch_test_home(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_touch_test_update(lv_timer_t *timer) {
  (void)timer;
  if (lv_screen_active() != touch_test_screen) {
    return;
  }

  lcd_touch_sample_t sample = lcd_touch_get_sample();
  lv_label_set_text_fmt(raw_label, "Raw:      X %u  Y %u",
                        (unsigned)sample.raw_x, (unsigned)sample.raw_y);
  lv_label_set_text_fmt(filtered_label, "Filtered: X %u  Y %u",
                        (unsigned)sample.filtered_x,
                        (unsigned)sample.filtered_y);
  lv_label_set_text_fmt(pixel_label, "Pixel:    X %d  Y %d", (int)sample.x,
                        (int)sample.y);
  lv_label_set_text_static(state_label, sample.pressed ? "Touch: Pressed"
                                                       : "Touch: Released");
  lv_label_set_text_static(irq_label,
                           sample.irq_active ? "IRQ: Active" : "IRQ: Inactive");

  if (!sample.sampled) {
    return;
  }

  lv_obj_set_hidden(marker, false);
  lv_obj_set_pos(marker, sample.x - TOUCH_MARKER_SIZE / 2,
                 sample.y - TOUCH_MARKER_SIZE / 2);
}

void gui_touch_test_create(lv_obj_t *screen, lv_obj_t *home) {
  touch_test_screen = screen;

  lv_obj_t *home_button = lv_button_create(screen);
  lv_obj_set_size(home_button, 40, 40);
  lv_obj_set_pos(home_button, 8, 8);
  lv_obj_t *home_label = lv_label_create(home_button);
  lv_label_set_text_static(home_label, LV_SYMBOL_HOME);
  lv_obj_center(home_label);
  lv_obj_add_event_cb(home_button, gui_touch_test_home, LV_EVENT_CLICKED, home);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text_static(title, "Touch Test");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

  raw_label = lv_label_create(screen);
  lv_label_set_text_static(raw_label, "Raw:      X --  Y --");
  lv_obj_set_pos(raw_label, 12, 64);

  filtered_label = lv_label_create(screen);
  lv_label_set_text_static(filtered_label, "Filtered: X --  Y --");
  lv_obj_set_pos(filtered_label, 12, 88);

  pixel_label = lv_label_create(screen);
  lv_label_set_text_static(pixel_label, "Pixel:    X --  Y --");
  lv_obj_set_pos(pixel_label, 12, 112);

  state_label = lv_label_create(screen);
  lv_label_set_text_static(state_label, "Touch: Released");
  lv_obj_set_pos(state_label, 12, 136);

  irq_label = lv_label_create(screen);
  lv_label_set_text_static(irq_label, "IRQ: Inactive");
  lv_obj_set_pos(irq_label, 12, 160);

  marker = lv_obj_create(screen);
  lv_obj_remove_style_all(marker);
  lv_obj_set_size(marker, TOUCH_MARKER_SIZE, TOUCH_MARKER_SIZE);
  lv_obj_set_style_radius(marker, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(marker, lv_palette_main(LV_PALETTE_RED), 0);
  lv_obj_set_style_bg_opa(marker, LV_OPA_COVER, 0);
  lv_obj_set_clickable(marker, false);
  lv_obj_set_hidden(marker, true);

  lv_timer_create(gui_touch_test_update, TOUCH_TEST_PERIOD_MS, NULL);
}
