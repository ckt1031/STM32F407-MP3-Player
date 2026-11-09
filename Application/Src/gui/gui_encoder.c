#include "gui/gui_encoder.h"

#include "gpio/gpio_rotatary_enc.h"
#include "lvgl.h"
#include "main.h"

static lv_group_t *encoder_group;
static lv_indev_t *encoder_input;
static lv_style_t navigation_outline;
static lv_style_t editing_outline;
static int32_t encoder_partial_counts;
static int16_t pending_detents;
static bool select_pressed;

static void gui_encoder_read(lv_indev_t *indev, lv_indev_data_t *data) {
  (void)indev;
  data->key = LV_KEY_ENTER;
  data->state = select_pressed ? LV_INDEV_STATE_PRESSED
                               : LV_INDEV_STATE_RELEASED;
  data->enc_diff = pending_detents;
  pending_detents = 0;
}

static void gui_encoder_add_controls(lv_obj_t *parent, bool navigation_mode) {
  uint32_t count = lv_obj_get_child_count(parent);
  for (uint32_t i = 0; i < count; ++i) {
    lv_obj_t *child = lv_obj_get_child(parent, (int32_t)i);
    /* Song rows are clickable labels. Skip ordinary labels and containers. */
    bool is_control = lv_obj_check_type(child, &lv_button_class) ||
                      lv_obj_check_type(child, &lv_dropdown_class) ||
                      lv_obj_check_type(child, &lv_slider_class) ||
                      lv_obj_check_type(child, &lv_switch_class) ||
                      lv_obj_check_type(child, &lv_label_class);
    if (is_control && !lv_obj_check_type(child, &lv_slider_class)) {
      lv_obj_set_press_lock(child, false);
    }
    if (is_control && navigation_mode && lv_obj_is_clickable(child)) {
      lv_obj_add_style(child, &navigation_outline,
                       LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY);
      lv_obj_add_style(child, &editing_outline,
                       LV_STATE_FOCUSED | LV_STATE_EDITED);
      lv_obj_set_scroll_on_focus(child, true);
      lv_group_add_obj(encoder_group, child);
    }
    gui_encoder_add_controls(child, navigation_mode);
  }
}

void gui_encoder_refresh_controls(bool navigation_mode) {
  lv_group_set_editing(encoder_group, false);
  lv_group_remove_all_objs(encoder_group);
  encoder_partial_counts = 0;
  gui_encoder_add_controls(lv_screen_active(), navigation_mode);
}

void gui_encoder_rotate(int32_t counter_delta) {
  if (counter_delta == 0) {
    return;
  }
  /* Keep incomplete detents across UI wakeups. */
  pending_detents = (int16_t)gpio_rotatary_enc_adjust(
      0, counter_delta, &encoder_partial_counts, INT16_MIN, INT16_MAX);
  if (pending_detents != 0) {
    lv_indev_read(encoder_input);
  }
}

void gui_encoder_select(void) {
  lv_obj_t *selected = lv_group_get_focused(encoder_group);
  if (selected == NULL || lv_obj_is_hidden(selected) ||
      lv_obj_has_state(selected, LV_STATE_DISABLED)) {
    return;
  }
  if (lv_obj_check_type(selected, &lv_slider_class) &&
      lv_group_get_editing(encoder_group)) {
    lv_group_set_editing(encoder_group, false);
    return;
  }

  bool open_dropdown = lv_obj_check_type(selected, &lv_dropdown_class) &&
                       !lv_group_get_editing(encoder_group);
  /* PE0 supplies a debounced press event. Send one short Enter gesture. */
  select_pressed = true;
  lv_indev_read(encoder_input);
  select_pressed = false;
  lv_indev_read(encoder_input);
  if (open_dropdown && lv_group_get_editing(encoder_group)) {
    lv_dropdown_open(selected);
  }
}

void gui_encoder_init(void) {
  encoder_group = lv_group_create();
  encoder_input = lv_indev_create();
  if (encoder_group == NULL || encoder_input == NULL) {
    Error_Handler();
    return;
  }
  lv_group_set_wrap(encoder_group, false);
  lv_indev_set_type(encoder_input, LV_INDEV_TYPE_ENCODER);
  lv_indev_set_group(encoder_input, encoder_group);
  lv_indev_set_mode(encoder_input, LV_INDEV_MODE_EVENT);
  lv_indev_set_read_cb(encoder_input, gui_encoder_read);

  lv_style_init(&navigation_outline);
  lv_style_set_outline_width(&navigation_outline, 2);
  lv_style_set_outline_pad(&navigation_outline, -2);
  lv_style_set_outline_color(&navigation_outline,
                             lv_palette_main(LV_PALETTE_BLUE));
  lv_style_set_outline_opa(&navigation_outline, LV_OPA_COVER);
  lv_style_init(&editing_outline);
  lv_style_set_outline_color(&editing_outline,
                             lv_palette_main(LV_PALETTE_ORANGE));
}

