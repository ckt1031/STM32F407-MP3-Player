#include "gui/pages/gui_touch_test.h"

#include "lcd.h"
#include "main.h"

#define TOUCH_TEST_REFRESH_MS 50U
#define TOUCH_MARKER_SIZE 9

static lv_obj_t *touch_screen;
static lv_obj_t *touch_status;
static lv_obj_t *touch_marker;

static lv_obj_t *gui_touch_test_require_object(lv_obj_t *object) {
  if (object == NULL) {
    Error_Handler();
  }
  return object;
}

static void gui_touch_test_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_touch_test_update(lv_timer_t *timer) {
  (void)timer;
  if (lv_screen_active() != touch_screen) {
    return;
  }

  lcd_touch_sample_t sample = lcd_touch_get_sample();
  if (sample.sampled) {
    lv_label_set_text_fmt(touch_status,
                          "%s  IRQ: %s\n\nX: %ld   Y: %ld\n\nRaw: %u, %u\nFiltered: %u, %u",
                          sample.pressed ? "PRESSED" : "RELEASED",
                          sample.irq_active ? "LOW" : "HIGH",
                          (long)sample.x, (long)sample.y,
                          (unsigned)sample.raw_x, (unsigned)sample.raw_y,
                          (unsigned)sample.filtered_x,
                          (unsigned)sample.filtered_y);
  } else {
    lv_label_set_text_static(touch_status,
                             "Waiting for touch\nIRQ: HIGH\n\nX: --   Y: --\n\nRaw: --, --\nFiltered: --, --");
  }

  if (sample.sampled) {
    lv_obj_set_pos(touch_marker, sample.x - TOUCH_MARKER_SIZE / 2,
                    sample.y - TOUCH_MARKER_SIZE / 2);
    lv_obj_set_hidden(touch_marker, false);
  }
}

void gui_touch_test_create(lv_obj_t *screen, lv_obj_t *home) {
  touch_screen = screen;
  lv_obj_set_scrollable(screen, false);

  lv_obj_t *back = gui_touch_test_require_object(lv_button_create(screen));
  lv_obj_set_size(back, 52, 44);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = gui_touch_test_require_object(lv_label_create(back));
  lv_label_set_text_static(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_touch_test_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title = gui_touch_test_require_object(lv_label_create(screen));
  lv_label_set_text_static(title, "Touch Coordinate Test");
  lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -12, 20);

  touch_status = gui_touch_test_require_object(lv_label_create(screen));
  lv_obj_set_pos(touch_status, 12, 64);
  lv_obj_set_width(touch_status, 216);

  lv_obj_t *instructions = gui_touch_test_require_object(lv_label_create(screen));
  lv_obj_set_width(instructions, 216);
  lv_obj_set_pos(instructions, 12, 205);
  lv_label_set_text_static(instructions,
                           "Touch and drag anywhere.\nX: 0-239, Y: 0-319\nDot stays after release.");

  touch_marker = gui_touch_test_require_object(lv_obj_create(screen));
  lv_obj_remove_style_all(touch_marker);
  lv_obj_set_size(touch_marker, TOUCH_MARKER_SIZE, TOUCH_MARKER_SIZE);
  lv_obj_set_style_bg_color(touch_marker, lv_palette_main(LV_PALETTE_RED), 0);
  lv_obj_set_style_bg_opa(touch_marker, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(touch_marker, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_clickable(touch_marker, false);
  lv_obj_set_hidden(touch_marker, true);

  if (lv_timer_create(gui_touch_test_update, TOUCH_TEST_REFRESH_MS, NULL) == NULL) {
    Error_Handler();
  }
}
