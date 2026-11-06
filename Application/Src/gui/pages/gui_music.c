#include "gui_music.h"

#include "music_library.h"

#define MUSIC_TRACK_GAP_PX 3

static lv_obj_t *music_screen;
static lv_obj_t *track_labels[MUSIC_LIBRARY_PAGE_SIZE];
static lv_obj_t *previous_button;
static lv_obj_t *next_button;
static lv_obj_t *page_label;
static uint32_t page;
static uint32_t scan_page;
static bool scan_pending;
static bool returning_from_player;

static void gui_music_clear_tracks(void) {
  for (size_t i = 0; i < MUSIC_LIBRARY_PAGE_SIZE; ++i) {
    lv_label_set_text(track_labels[i], "");
    lv_obj_set_clickable(track_labels[i], false);
    lv_obj_set_hidden(track_labels[i], true);
    lv_obj_set_style_bg_opa(track_labels[i], LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_color(track_labels[i], lv_color_black(), 0);
  }
}

static void gui_music_load(void) {
  gui_music_clear_tracks();
  lv_label_set_text(track_labels[0], "Loading music...");
  lv_obj_set_hidden(track_labels[0], false);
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
  if (!returning_from_player) {
    page = 0;
  }
  returning_from_player = false;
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
    lv_obj_set_hidden(track_labels[0], false);
    lv_label_set_text(track_labels[0], "Music folder not found on SD card");
    return;
  }
  if (result->error) {
    lv_obj_set_hidden(track_labels[0], false);
    lv_label_set_text(track_labels[0], result->restart_required
                                         ? "SD read error. Restart to retry."
                                         : "Unable to read SD card");
    return;
  }
  if (result->count == 0U) {
    lv_obj_set_hidden(track_labels[0], false);
    lv_label_set_text(track_labels[0], "No MP3 files in music folder");
  }
  for (size_t i = 0; i < result->count; ++i) {
    lv_label_set_text(track_labels[i], result->names[i]);
    lv_obj_set_hidden(track_labels[i], false);
    lv_obj_set_clickable(track_labels[i], true);
    lv_obj_set_style_bg_opa(track_labels[i], LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(track_labels[i], lv_color_white(), 0);
  }
  if (page > 0U) {
    lv_obj_remove_state(previous_button, LV_STATE_DISABLED);
  }
  if (result->has_next && page < UINT32_MAX - 1U) {
    lv_obj_remove_state(next_button, LV_STATE_DISABLED);
  }
}

static void gui_music_player_back(lv_event_t *event) {
  lv_obj_t *player = lv_event_get_user_data(event);
  returning_from_player = true;
  lv_screen_load(music_screen);
  lv_obj_delete_async(player);
}

static void gui_music_select(lv_event_t *event) {
  lv_obj_t *track = lv_event_get_target(event);
  size_t index = 0;
  while (index < MUSIC_LIBRARY_PAGE_SIZE && track_labels[index] != track) {
    ++index;
  }
  if (index == MUSIC_LIBRARY_PAGE_SIZE) {
    return;
  }
  lv_obj_t *player = lv_obj_create(NULL);
  if (player == NULL) {
    return;
  }
  lv_obj_set_scrollable(player, false);

  lv_obj_t *back = lv_button_create(player);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_music_player_back, LV_EVENT_CLICKED, player);

  lv_obj_t *name = lv_label_create(player);
  lv_obj_set_width(name, 210);
  lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(name, music_library_result()->names[index]);
  lv_obj_align(name, LV_ALIGN_TOP_MID, 0, 85);

  lv_obj_t *duration = lv_label_create(player);
  lv_label_set_text(duration, "--:-- / --:--");
  lv_obj_align(duration, LV_ALIGN_TOP_MID, 0, 135);

  lv_obj_t *status = lv_label_create(player);
  lv_label_set_text(status, "Playback unavailable");
  lv_obj_align(status, LV_ALIGN_TOP_MID, 0, 165);

  static const char *const labels[] = {LV_SYMBOL_LEFT, "Play", LV_SYMBOL_RIGHT};
  static const int32_t positions[] = {20, 80, 175};
  static const int32_t widths[] = {45, 80, 45};
  for (size_t i = 0; i < 3U; ++i) {
    lv_obj_t *button = lv_button_create(player);
    lv_obj_set_size(button, widths[i], 40);
    lv_obj_set_pos(button, positions[i], 215);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, labels[i]);
    lv_obj_center(label);
    lv_obj_add_state(button, LV_STATE_DISABLED);
  }
  lv_screen_load(player);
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
    lv_obj_set_height(track_labels[i], 30);
    lv_obj_set_style_pad_all(track_labels[i], 6, 0);
    lv_obj_set_style_radius(track_labels[i], 4, 0);
    lv_obj_set_style_bg_color(track_labels[i],
                              lv_palette_darken(LV_PALETTE_GREY, 3), 0);
    lv_obj_set_style_bg_opa(track_labels[i], LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_color(track_labels[i], lv_color_black(), 0);
    lv_label_set_long_mode(track_labels[i], LV_LABEL_LONG_DOT);
    lv_obj_set_clickable(track_labels[i], false);
    lv_obj_set_hidden(track_labels[i], true);
    lv_obj_add_event_cb(track_labels[i], gui_music_select, LV_EVENT_CLICKED, NULL);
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
