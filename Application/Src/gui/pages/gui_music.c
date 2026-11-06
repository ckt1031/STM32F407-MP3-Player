#include "gui_music.h"

#include "music_library.h"

static lv_obj_t *music_list;
static bool scan_pending;

static void gui_music_message(const char *text) {
  lv_obj_t *label = lv_label_create(music_list);
  lv_obj_set_width(label, lv_pct(100));
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
  lv_label_set_text(label, text);
}

static void gui_music_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_music_enter(lv_event_t *event) {
  (void)event;
  lv_obj_clean(music_list);
  gui_music_message("Loading music...");
  if (!scan_pending) {
    scan_pending = music_library_request();
    if (!scan_pending) {
      lv_obj_clean(music_list);
      gui_music_message("Unable to start SD card scan");
    }
  }
}

void gui_music_ready(void) {
  const music_library_result_t *result = music_library_result();
  scan_pending = false;
  lv_obj_clean(music_list);
  if (result->folder_missing) {
    gui_music_message("Music folder not found on SD card");
    return;
  }
  if (result->error) {
    gui_music_message(result->restart_required
                          ? "SD card read error. Restart to retry."
                          : "Unable to read SD card");
    return;
  }
  if (result->count == 0U) {
    gui_music_message("No MP3 files in music folder");
  }
  for (size_t i = 0; i < result->count; ++i) {
    gui_music_message(result->names[i]);
  }
  if (result->truncated) {
    gui_music_message("Some tracks or names are truncated");
  }
  lv_obj_scroll_to_y(music_list, 0, LV_ANIM_OFF);
}

void gui_music_create(lv_obj_t *screen, lv_obj_t *home) {
  lv_obj_t *back = lv_button_create(screen);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_music_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text(title, "Music Player");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

  music_list = lv_obj_create(screen);
  lv_obj_set_size(music_list, 224, 250);
  lv_obj_set_pos(music_list, 8, 60);
  lv_obj_set_scroll_dir(music_list, LV_DIR_VER);
  lv_obj_set_flex_flow(music_list, LV_FLEX_FLOW_COLUMN);
  lv_obj_add_event_cb(screen, gui_music_enter, LV_EVENT_SCREEN_LOAD_START, NULL);
}
