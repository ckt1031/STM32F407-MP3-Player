#include "gui_audio_test.h"

#include "audio.h"

static void gui_audio_test_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_audio_test_enter(lv_event_t *event) {
  lv_obj_t *status = lv_event_get_user_data(event);
  lv_label_set_text(status, audio_test_start() ? "Test tone started" :
                                                "Could not start audio");
}

static void gui_audio_test_leave(lv_event_t *event) {
  (void)event;
  audio_test_stop();
}

void gui_audio_test_create(lv_obj_t *screen, lv_obj_t *home) {
  lv_obj_t *back = lv_button_create(screen);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_audio_test_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text(title, "Sine Wave Test");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

  lv_obj_t *status = lv_label_create(screen);
  lv_obj_align(status, LV_ALIGN_TOP_MID, 0, 80);
  lv_obj_t *description = lv_label_create(screen);
  lv_label_set_text(description, "Approx. 1 kHz\nLow level, both channels");
  lv_obj_align(description, LV_ALIGN_TOP_MID, 0, 115);

  lv_obj_add_event_cb(screen, gui_audio_test_enter, LV_EVENT_SCREEN_LOAD_START,
                      status);
  lv_obj_add_event_cb(screen, gui_audio_test_leave, LV_EVENT_SCREEN_UNLOAD_START,
                      NULL);
}
