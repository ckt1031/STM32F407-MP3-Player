#include "gui_music.h"

#include "music_library.h"

#define MUSIC_TRACK_GAP_PX 20

static lv_obj_t *music_screen;
static lv_obj_t *track_labels[MUSIC_LIBRARY_PAGE_SIZE];
static lv_obj_t *previous_button;
static lv_obj_t *next_button;
static lv_obj_t *page_label;
static uint32_t page;
static uint32_t scan_page;
static bool scan_pending;

static void gui_music_clear_tracks(void) {
  for (size_t i = 0; i < MUSIC_LIBRARY_PAGE_SIZE; ++i) {
    lv_label_set_text(track_labels[i], "");
  }
}

static void gui_music_load(void) {
  gui_music_clear_tracks();
  lv_label_set_text(track_labels[0], "Loading music...");
  lv_obj_add_state(previous_button, LV_STATE_DISABLED);
  lv_obj_add_state(next_button, LV_STATE_DISABLED);
  lv_label_set_text_fmt(page_label, "Page %lu", (unsigned long)page + 1UL);
  if (!scan_pending) {
    scan_page = page;
    scan_pending = music_library_request(scan_page);
    if (!scan_pending) {
      lv_label_set_text(track_labels[0], "Unable to start SD card scan");
    }
  }
}

static void gui_music_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_music_enter(lv_event_t *event) {
  (void)event;
  page = 0;
  gui_music_load();
}

static void gui_music_previous(lv_event_t *event) {
  (void)event;
  --page;
  gui_music_load();
}

static void gui_music_next(lv_event_t *event) {
  (void)event;
  ++page;
  gui_music_load();
}

void gui_music_ready(void) {
  const music_library_result_t *result = music_library_result();
  scan_pending = false;
  if (lv_screen_active() != music_screen) {
    return;
  }
  if (page != scan_page) {
    gui_music_load();
    return;
  }
  gui_music_clear_tracks();
  if (result->folder_missing) {
    lv_label_set_text(track_labels[0], "Music folder not found on SD card");
    return;
  }
  if (result->error) {
    lv_label_set_text(track_labels[0], result->restart_required
                                         ? "SD read error. Restart to retry."
                                         : "Unable to read SD card");
    return;
  }
  if (result->count == 0U) {
    lv_label_set_text(track_labels[0], "No MP3 files in music folder");
  }
  for (size_t i = 0; i < result->count; ++i) {
    lv_label_set_text(track_labels[i], result->names[i]);
  }
  if (page > 0U) {
    lv_obj_remove_state(previous_button, LV_STATE_DISABLED);
  }
  if (result->has_next && page < UINT32_MAX - 1U) {
    lv_obj_remove_state(next_button, LV_STATE_DISABLED);
  }
}

void gui_music_create(lv_obj_t *screen, lv_obj_t *home) {
  music_screen = screen;
  lv_obj_set_scrollable(screen, false);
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

  lv_obj_t *track_list = lv_obj_create(screen);
  lv_obj_remove_style_all(track_list);
  lv_obj_set_size(track_list, 216, 200);
  lv_obj_set_pos(track_list, 12, 60);
  lv_obj_set_scrollable(track_list, false);
  lv_obj_set_flex_flow(track_list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(track_list, MUSIC_TRACK_GAP_PX, 0);

  for (size_t i = 0; i < MUSIC_LIBRARY_PAGE_SIZE; ++i) {
    track_labels[i] = lv_label_create(track_list);
    lv_obj_set_width(track_labels[i], 216);
    lv_obj_set_height(track_labels[i], lv_font_get_line_height(
                                           lv_obj_get_style_text_font(
                                               track_labels[i], LV_PART_MAIN)));
    lv_label_set_long_mode(track_labels[i], LV_LABEL_LONG_DOT);
  }

  previous_button = lv_button_create(screen);
  lv_obj_set_size(previous_button, 45, 40);
  lv_obj_set_pos(previous_button, 20, 270);
  lv_obj_t *previous_icon = lv_label_create(previous_button);
  lv_label_set_text(previous_icon, LV_SYMBOL_LEFT);
  lv_obj_center(previous_icon);
  lv_obj_add_event_cb(previous_button, gui_music_previous, LV_EVENT_CLICKED, NULL);

  page_label = lv_label_create(screen);
  lv_obj_align(page_label, LV_ALIGN_BOTTOM_MID, 0, -22);

  next_button = lv_button_create(screen);
  lv_obj_set_size(next_button, 45, 40);
  lv_obj_set_pos(next_button, 175, 270);
  lv_obj_t *next_icon = lv_label_create(next_button);
  lv_label_set_text(next_icon, LV_SYMBOL_RIGHT);
  lv_obj_center(next_icon);
  lv_obj_add_event_cb(next_button, gui_music_next, LV_EVENT_CLICKED, NULL);

  lv_obj_add_event_cb(screen, gui_music_enter, LV_EVENT_SCREEN_LOAD_START, NULL);
}
