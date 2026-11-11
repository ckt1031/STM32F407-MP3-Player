#include "gui/gui_page.h"

#include "main.h"

#define GUI_PAGE_BACK_WIDTH 52
#define GUI_PAGE_BACK_HEIGHT 44
#define GUI_PAGE_BACK_X 8
#define GUI_PAGE_BACK_Y 8
#define GUI_PAGE_TITLE_X -12
#define GUI_PAGE_TITLE_Y 20

static void gui_page_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

void gui_page_create_header(lv_obj_t *screen, lv_obj_t *home,
                            const char *title) {
  lv_obj_t *back = lv_button_create(screen);
  if (back == NULL) {
    Error_Handler();
    return;
  }
  lv_obj_set_size(back, GUI_PAGE_BACK_WIDTH, GUI_PAGE_BACK_HEIGHT);
  lv_obj_set_pos(back, GUI_PAGE_BACK_X, GUI_PAGE_BACK_Y);
  lv_obj_t *back_label = lv_label_create(back);
  if (back_label == NULL) {
    Error_Handler();
    return;
  }
  lv_label_set_text_static(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_page_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title_label = lv_label_create(screen);
  if (title_label == NULL) {
    Error_Handler();
    return;
  }
  lv_label_set_text(title_label, title);
  lv_obj_align(title_label, LV_ALIGN_TOP_RIGHT, GUI_PAGE_TITLE_X,
               GUI_PAGE_TITLE_Y);
}
