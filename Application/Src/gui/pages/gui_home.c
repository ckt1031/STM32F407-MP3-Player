#include "gui/pages/gui_home.h"

#include "app_util.h"

#define HOME_MARGIN 8
#define HOME_GAP 8
#define HOME_MENU_TOP 40
#define HOME_ROWS 4

static void gui_home_open_page(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

void gui_home_create(lv_obj_t *screen, lv_obj_t *hardware_test,
                     lv_obj_t *firmware, lv_obj_t *esp32_test,
                     lv_obj_t *sd_info, lv_obj_t *music, lv_obj_t *touch_test) {
  lv_obj_set_scrollable(screen, false);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text_static(title, "Cool Music Player");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 12);

  lv_display_t *display = lv_obj_get_display(screen);
  int32_t menu_width =
      lv_display_get_horizontal_resolution(display) - 2 * HOME_MARGIN;
  int32_t menu_height =
      lv_display_get_vertical_resolution(display) - HOME_MENU_TOP - HOME_MARGIN;
  int32_t column_width = (menu_width - HOME_GAP) / 2;
  int32_t row_height = (menu_height - (HOME_ROWS - 1) * HOME_GAP) / HOME_ROWS;

  /* Coordinates are in menu cells, with Music spanning the first two rows. */
  const struct {
    const char *label;
    lv_obj_t *screen;
    uint8_t column;
    uint8_t row;
    uint8_t columns;
    uint8_t rows;
  } entries[] = {
      {"Music\nPlayer", music, 0, 0, 1, 2},
      {"SD Info", sd_info, 1, 0, 1, 1},
      {"STM32 Info", firmware, 1, 1, 1, 1},
      {"ESP32 Test", esp32_test, 0, 2, 2, 1},
      {"Hardware\nTest", hardware_test, 0, 3, 1, 1},
      {"Touch\nTest", touch_test, 1, 3, 1, 1},
  };

  for (size_t i = 0; i < APP_ARRAY_COUNT(entries); ++i) {
    int32_t x = HOME_MARGIN + entries[i].column * (column_width + HOME_GAP);
    int32_t y = HOME_MENU_TOP + entries[i].row * (row_height + HOME_GAP);
    int32_t width = entries[i].columns == 2 ? menu_width : column_width;
    int32_t height = entries[i].rows * (row_height + HOME_GAP) - HOME_GAP;

    lv_obj_t *tile = lv_button_create(screen);
    lv_obj_set_size(tile, width, height);
    lv_obj_set_pos(tile, x, y);
    lv_obj_set_style_pad_all(tile, 0, 0);

    lv_obj_t *label = lv_label_create(tile);
    lv_obj_set_width(label, width - 16);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text_static(label, entries[i].label);
    lv_obj_center(label);

    lv_obj_add_event_cb(tile, gui_home_open_page, LV_EVENT_CLICKED,
                        entries[i].screen);
  }
}
