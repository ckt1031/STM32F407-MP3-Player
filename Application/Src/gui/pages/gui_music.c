#include "gui/pages/gui_music.h"

#include "audio/audio.h"
#include "ble/ble_player.h"
#include "gui/gui_page.h"
#include "gpio/gpio_buttons.h"
#include "gpio/gpio_rotatary_enc.h"
#include "storage.h"
#include <string.h>

#define MUSIC_TRACK_GAP_PX 6
#define MUSIC_NAVIGATION_CAPACITY 8U

static lv_obj_t *music_screen;
static lv_obj_t *track_labels[STORAGE_PAGE_SIZE];
static lv_obj_t *previous_button;
static lv_obj_t *next_button;
static lv_obj_t *page_label;
static lv_obj_t *player_screen;
static lv_obj_t *player_name;
static lv_obj_t *player_status;
static lv_obj_t *play_label;
static lv_obj_t *speed_label;
static lv_obj_t *filter_label;
static lv_obj_t *filter_value_label;
static lv_obj_t *volume_slider;
static lv_obj_t *volume_label;
static lv_obj_t *equalizer_screen;
static lv_obj_t *eq_sliders[3];
static lv_obj_t *eq_labels[3];
/* Library and playback state belong to the UI task. */
static uint32_t page;
static uint32_t scan_page;
static bool scan_pending;
static bool returning_from_player;
static char selected_filename[STORAGE_NAME_SIZE];
/* Storage reuses its result buffer on the next scan. */
static char selected_names[STORAGE_PAGE_SIZE][STORAGE_NAME_SIZE];
static int32_t encoder_partial_counts;
static bool command_busy;
static bool navigation_pending;
static bool navigation_error;
static bool navigation_previous;
/* UI-owned FIFO: preserve repeated skips while the current scan completes. */
static bool navigation_queue[MUSIC_NAVIGATION_CAPACITY];
static size_t navigation_head;
static size_t navigation_count;
static size_t selected_index;
static size_t selected_count;
static bool selected_has_next;
static int32_t displayed_volume = -1;

static void gui_music_player_update(lv_timer_t *timer) {
  (void)timer;
  audio_state_t state = audio_get_state();
  const char *status;
  switch (state) {
  case AUDIO_STOPPED:
    status = "Stopped";
    break;
  case AUDIO_LOADING:
    status = "Loading...";
    break;
  case AUDIO_PLAYING:
    status = "Playing";
    break;
  case AUDIO_PAUSED:
    status = "Paused";
    break;
  case AUDIO_FINISHED:
    status = "Finished";
    break;
  default:
    status = "Playback error. See console.";
    break;
  }
  if (command_busy) {
    status = "Player busy. Try again.";
  } else if (navigation_error) {
    status = "Unable to read music library";
  }
  if (strcmp(lv_label_get_text(player_status), status) != 0) {
    lv_label_set_text_static(player_status, status);
  }
  const char *play_text =
      state == AUDIO_PLAYING ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY;
  if (strcmp(lv_label_get_text(play_label), play_text) != 0) {
    lv_label_set_text_static(play_label, play_text);
  }
}

static void gui_music_set_volume(int32_t value) {
  if (value == displayed_volume) {
    return;
  }
  audio_set_volume((uint8_t)value);
  lv_slider_set_value(volume_slider, value, LV_ANIM_OFF);
  lv_label_set_text_fmt(volume_label, "Volume: %d%%", (int)value);
  displayed_volume = value;
}

static void gui_music_volume_changed(lv_event_t *event) {
  gui_music_set_volume(lv_slider_get_value(lv_event_get_target(event)));
}

static void gui_music_update_speed(void) {
  const char *text;
  switch (audio_get_speed()) {
  case AUDIO_SPEED_0_75X:
    text = "0.75x";
    break;
  case AUDIO_SPEED_1_25X:
    text = "1.25x";
    break;
  default:
    text = "1.0x";
    break;
  }
  lv_label_set_text_static(speed_label, text);
}

static void gui_music_cycle_speed(lv_event_t *event) {
  (void)event;
  switch (audio_get_speed()) {
  case AUDIO_SPEED_0_75X:
    audio_set_speed(AUDIO_SPEED_1_0X);
    break;
  case AUDIO_SPEED_1_25X:
    audio_set_speed(AUDIO_SPEED_0_75X);
    break;
  default:
    audio_set_speed(AUDIO_SPEED_1_25X);
    break;
  }
  gui_music_update_speed();
}

static void gui_music_update_filter(void) {
  const char *name;
  const char *button_text;
  switch (audio_get_filter()) {
  case AUDIO_FILTER_LOW_PASS:
    name = "low-pass";
    button_text = "LPF";
    break;
  case AUDIO_FILTER_HIGH_PASS:
    name = "high-pass";
    button_text = "HPF";
    break;
  default:
    name = "off";
    button_text = "Filter";
    break;
  }
  lv_label_set_text_static(filter_label, button_text);
  lv_label_set_text_fmt(filter_value_label, "Filter: %s", name);
}

static void gui_music_cycle_filter(lv_event_t *event) {
  (void)event;
  switch (audio_get_filter()) {
  case AUDIO_FILTER_BYPASS:
    audio_set_filter(AUDIO_FILTER_LOW_PASS);
    break;
  case AUDIO_FILTER_LOW_PASS:
    audio_set_filter(AUDIO_FILTER_HIGH_PASS);
    break;
  default:
    audio_set_filter(AUDIO_FILTER_BYPASS);
    break;
  }
  gui_music_update_filter();
}

static void gui_music_eq_update_label(size_t band, int32_t value) {
  const char *name = band == 0U ? "Bass" : (band == 1U ? "Mid" : "Treble");
  lv_label_set_text_fmt(eq_labels[band], "%s: %+d dB", name, (int)value);
}

static void gui_music_eq_refresh(void) {
  audio_eq_t equalizer = audio_get_eq();
  const int32_t gains[3] = {equalizer.bass, equalizer.mid,
                            equalizer.treble};
  for (size_t band = 0U; band < 3U; ++band) {
    lv_slider_set_value(eq_sliders[band], gains[band], LV_ANIM_OFF);
    gui_music_eq_update_label(band, gains[band]);
  }
}

static void gui_music_eq_changed(lv_event_t *event) {
  size_t band = (size_t)(uintptr_t)lv_event_get_user_data(event);
  int32_t value = lv_slider_get_value(lv_event_get_target(event));
  audio_eq_t equalizer = audio_get_eq();
  if (band == 0U) {
    equalizer.bass = (int8_t)value;
  } else if (band == 1U) {
    equalizer.mid = (int8_t)value;
  } else {
    equalizer.treble = (int8_t)value;
  }
  if (audio_set_eq(equalizer)) {
    gui_music_eq_update_label(band, value);
  }
}

static void gui_music_eq_reset(lv_event_t *event) {
  (void)event;
  const audio_eq_t flat = {0};
  if (audio_set_eq(flat)) {
    gui_music_eq_refresh();
  }
}

static void gui_music_open_equalizer(lv_event_t *event) {
  (void)event;
  gui_music_eq_refresh();
  lv_screen_load(equalizer_screen);
}

static void gui_music_equalizer_back(lv_event_t *event) {
  (void)event;
  lv_screen_load(player_screen);
}

static void gui_music_toggle_playback(lv_event_t *event) {
  (void)event;
  audio_state_t state = audio_get_state();
  if (state == AUDIO_PLAYING || state == AUDIO_PAUSED) {
    command_busy = !audio_toggle_pause();
  } else {
    command_busy = !audio_play(selected_filename);
  }
  gui_music_player_update(NULL);
}

static void gui_music_play_selection(const char *filename, size_t index) {
  command_busy = !audio_play(filename);
  if (!command_busy) {
    selected_index = index;
    strcpy(selected_filename, filename);
    ble_player_set_title(selected_filename);
  }
}

static void gui_music_navigate_start(bool previous) {
  navigation_error = false;

  /* Use the selected page while the target track is on it. */
  if ((previous && selected_index > 0U) ||
      (!previous && selected_index + 1U < selected_count)) {
    size_t index = previous ? selected_index - 1U : selected_index + 1U;
    gui_music_play_selection(selected_names[index], index);
    return;
  }
  /* Both ends of a single-page library are already available. */
  if (page == 0U && !selected_has_next) {
    size_t index = previous ? selected_count - 1U : 0U;
    gui_music_play_selection(selected_names[index], index);
    return;
  }

  bool last = previous && page == 0U;
  if (!previous && selected_has_next && page == UINT32_MAX - 1U) {
    return;
  }
  scan_page = previous ? (last ? 0U : page - 1U)
                       : (selected_has_next ? page + 1U : 0U);
  scan_pending = last ? storage_request_last() : storage_request(scan_page);
  if (scan_pending) {
    navigation_pending = true;
    navigation_previous = previous;
  } else {
    command_busy = true;
  }
}

static void gui_music_navigate_pending(void) {
  while (!scan_pending && navigation_count > 0U) {
    bool previous = navigation_queue[navigation_head];
    navigation_head = (navigation_head + 1U) % MUSIC_NAVIGATION_CAPACITY;
    --navigation_count;
    gui_music_navigate_start(previous);
    if (command_busy) {
      navigation_count = 0U;
      break;
    }
  }
}

/* Playback and navigation above change state; refresh the player once after
 * processing the request. All of this runs in the UI task. */
static void gui_music_refresh_player(void) {
  if (strcmp(lv_label_get_text(player_name), selected_filename) != 0) {
    lv_label_set_text(player_name, selected_filename);
  }
  gui_music_player_update(NULL);
}

static void gui_music_navigate(bool previous) {
  if (navigation_count == MUSIC_NAVIGATION_CAPACITY) {
    command_busy = true;
  } else {
    size_t tail = (navigation_head + navigation_count) % MUSIC_NAVIGATION_CAPACITY;
    navigation_queue[tail] = previous;
    ++navigation_count;
    /* A previous command may have reported busy; try the new request. */
    command_busy = false;
    gui_music_navigate_pending();
  }
  gui_music_refresh_player();
}

static void gui_music_player_previous(lv_event_t *event) {
  (void)event;
  gui_music_navigate(true);
}

static void gui_music_player_next(lv_event_t *event) {
  (void)event;
  gui_music_navigate(false);
}

void gui_music_handle_input(uint32_t flags, int32_t encoder_delta) {
  if (lv_screen_active() != player_screen) {
    return;
  }
  if ((flags & GPIO_BUTTON_PLAY) != 0U) {
    gui_music_toggle_playback(NULL);
  }
  if ((flags & GPIO_BUTTON_PREV) != 0U) {
    gui_music_navigate(true);
  }
  if ((flags & GPIO_BUTTON_NEXT) != 0U) {
    gui_music_navigate(false);
  }
  if ((flags & GPIO_BUTTON_SPEED) != 0U) {
    gui_music_cycle_speed(NULL);
  }
  if ((flags & GPIO_ROTATARY_ENC_FLAG) != 0U) {
    int32_t value = gpio_rotatary_enc_adjust(audio_get_volume(), encoder_delta,
                                             &encoder_partial_counts, 0, 100);
    gui_music_set_volume(value);
  }
}

/* BLE requests are applied here, in the UI task which owns navigation and LVGL. */
static void gui_music_remote_process(lv_timer_t *timer) {
  (void)timer;
  ble_player_command_t command;
  /* Leave later commands in FIFO order until the selected track is known. */
  while (!navigation_pending && ble_player_take_command(&command)) {
    switch (command.opcode) {
    case 1:
      if (selected_filename[0] != '\0') {
        command_busy = !audio_set_playing(true, selected_filename);
      }
      break;
    case 2:
      command_busy = !audio_set_playing(false, selected_filename);
      break;
    case 3:
    case 4:
      if (lv_screen_active() == player_screen) {
        gui_music_navigate(command.opcode == 3);
      }
      break;
    case 0x10:
      gui_music_set_volume(command.value[0]);
      break;
    case 0x11:
      audio_set_filter((audio_filter_t)command.value[0]);
      gui_music_update_filter();
      break;
    case 0x12: {
      audio_eq_t eq = {(int8_t)command.value[0], (int8_t)command.value[1],
                       (int8_t)command.value[2]};
      (void)audio_set_eq(eq);
      gui_music_eq_refresh();
      break;
    }
    }
  }
}

static void gui_music_clear_tracks(void) {
  for (size_t i = 0; i < STORAGE_PAGE_SIZE; ++i) {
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
    scan_pending = storage_request(scan_page);
    if (!scan_pending) {
      lv_label_set_text(track_labels[0], "Unable to start SD card scan");
    }
  }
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

/* Complete a navigation scan and process any skips that arrived during it. */
static void gui_music_navigation_ready(const storage_result_t *result) {
  if (result->error || result->folder_missing || result->count == 0U) {
    navigation_error = true;
    navigation_count = 0U;
    return;
  }

  size_t index = navigation_previous ? result->count - 1U : 0U;
  gui_music_play_selection(result->names[index], index);
  if (command_busy) {
    navigation_count = 0U;
    return;
  }
  page = scan_page;
  selected_count = result->count;
  selected_has_next = result->has_next;
  memcpy(selected_names, result->names, sizeof(selected_names));
  gui_music_navigate_pending();
}

void gui_music_ready(void) {
  const storage_result_t *result = storage_result();
  scan_pending = false;
  if (navigation_pending) {
    navigation_pending = false;
    if (navigation_previous && scan_page == 0U && !result->error) {
      scan_page = result->page;
    }
    gui_music_navigation_ready(result);
    gui_music_refresh_player();
    if (lv_screen_active() == music_screen) {
      gui_music_load();
    }
    return;
  }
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
  (void)event;
  returning_from_player = true;
  lv_screen_load(music_screen);
}

static void gui_music_player_stop(lv_event_t *event) {
  (void)event;
  command_busy = !audio_stop();
  if (!command_busy) {
    navigation_pending = false;
    navigation_count = 0U;
  }
  gui_music_player_update(NULL);
}

static void gui_music_select(lv_event_t *event) {
  lv_obj_t *track = lv_event_get_target(event);
  size_t index = 0U;
  while (index < STORAGE_PAGE_SIZE && track_labels[index] != track) {
    ++index;
  }
  if (index == STORAGE_PAGE_SIZE) {
    return;
  }
  audio_state_t state = audio_get_state();
  bool current_track =
      strcmp(selected_filename, storage_result()->names[index]) == 0 &&
      (state == AUDIO_LOADING || state == AUDIO_PLAYING || state == AUDIO_PAUSED);
  navigation_error = false;
  selected_index = index;
  memcpy(selected_names, storage_result()->names, sizeof(selected_names));
  selected_count = storage_result()->count;
  selected_has_next = storage_result()->has_next;
  strcpy(selected_filename, storage_result()->names[index]);
  lv_label_set_text(player_name, selected_filename);
  ble_player_set_title(selected_filename);
  encoder_partial_counts = 0;
  gpio_rotatary_enc_snapshot();
  gui_music_set_volume(audio_get_volume());
  gui_music_update_speed();
  gui_music_update_filter();
  if (!current_track) {
    command_busy = !audio_play(selected_filename);
  }
  gui_music_player_update(NULL);
  lv_screen_load(player_screen);
}

static void gui_music_equalizer_create(void) {
  equalizer_screen = lv_obj_create(NULL);
  lv_obj_set_scrollable(equalizer_screen, false);

  lv_obj_t *back = lv_button_create(equalizer_screen);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_music_equalizer_back, LV_EVENT_CLICKED, NULL);

  lv_obj_t *title = lv_label_create(equalizer_screen);
  lv_label_set_text(title, "Equalizer");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

  for (size_t band = 0U; band < 3U; ++band) {
    int32_t y = 62 + (int32_t)band * 58;
    eq_labels[band] = lv_label_create(equalizer_screen);
    lv_obj_align(eq_labels[band], LV_ALIGN_TOP_MID, 0, y);
    eq_sliders[band] = lv_slider_create(equalizer_screen);
    lv_obj_set_size(eq_sliders[band], 190, 12);
    lv_obj_align(eq_sliders[band], LV_ALIGN_TOP_MID, 0, y + 24);
    lv_slider_set_range(eq_sliders[band], AUDIO_EQ_GAIN_MIN_DB,
                        AUDIO_EQ_GAIN_MAX_DB);
    lv_obj_add_event_cb(eq_sliders[band], gui_music_eq_changed,
                        LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)band);
  }

  lv_obj_t *reset = lv_button_create(equalizer_screen);
  lv_obj_set_size(reset, 100, 36);
  lv_obj_align(reset, LV_ALIGN_BOTTOM_MID, 0, -16);
  lv_obj_t *reset_label = lv_label_create(reset);
  lv_label_set_text(reset_label, "Reset flat");
  lv_obj_center(reset_label);
  lv_obj_add_event_cb(reset, gui_music_eq_reset, LV_EVENT_CLICKED, NULL);

  gui_music_eq_refresh();
}

static void gui_music_player_create(void) {
  player_screen = lv_obj_create(NULL);
  lv_obj_set_scrollable(player_screen, false);

  lv_obj_t *back = lv_button_create(player_screen);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_music_player_back, LV_EVENT_CLICKED, NULL);

  lv_obj_t *stop = lv_button_create(player_screen);
  lv_obj_set_size(stop, 40, 40);
  lv_obj_set_pos(stop, 192, 8);
  lv_obj_t *stop_label = lv_label_create(stop);
  lv_label_set_text_static(stop_label, LV_SYMBOL_STOP);
  lv_obj_center(stop_label);
  lv_obj_add_event_cb(stop, gui_music_player_stop, LV_EVENT_CLICKED, NULL);

  player_name = lv_label_create(player_screen);
  lv_obj_set_width(player_name, 210);
  lv_label_set_long_mode(player_name, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(player_name, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(player_name, LV_ALIGN_TOP_MID, 0, 58);

  player_status = lv_label_create(player_screen);
  lv_obj_set_width(player_status, 220);
  lv_obj_set_style_text_align(player_status, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(player_status, LV_ALIGN_TOP_MID, 0, 98);

  lv_obj_t *play = lv_button_create(player_screen);
  lv_obj_set_size(play, 50, 40);
  lv_obj_set_pos(play, 8, 135);
  play_label = lv_label_create(play);
  lv_label_set_text_static(play_label, LV_SYMBOL_PLAY);
  lv_obj_center(play_label);
  lv_obj_add_event_cb(play, gui_music_toggle_playback, LV_EVENT_CLICKED, NULL);

  lv_obj_t *speed = lv_button_create(player_screen);
  lv_obj_set_size(speed, 50, 40);
  lv_obj_set_pos(speed, 64, 135);
  speed_label = lv_label_create(speed);
  lv_obj_center(speed_label);
  lv_obj_add_event_cb(speed, gui_music_cycle_speed, LV_EVENT_CLICKED, NULL);
  gui_music_update_speed();

  lv_obj_t *filter_button = lv_button_create(player_screen);
  lv_obj_set_size(filter_button, 50, 40);
  lv_obj_set_pos(filter_button, 120, 135);
  filter_label = lv_label_create(filter_button);
  lv_obj_center(filter_label);
  lv_obj_add_event_cb(filter_button, gui_music_cycle_filter, LV_EVENT_CLICKED,
                      NULL);

  lv_obj_t *equalizer_button = lv_button_create(player_screen);
  lv_obj_set_size(equalizer_button, 50, 40);
  lv_obj_set_pos(equalizer_button, 176, 135);
  lv_obj_t *equalizer_label = lv_label_create(equalizer_button);
  lv_label_set_text(equalizer_label, "EQ");
  lv_obj_center(equalizer_label);
  lv_obj_add_event_cb(equalizer_button, gui_music_open_equalizer,
                      LV_EVENT_CLICKED, NULL);

  filter_value_label = lv_label_create(player_screen);
  lv_obj_align(filter_value_label, LV_ALIGN_TOP_MID, 0, 183);
  gui_music_update_filter();

  volume_label = lv_label_create(player_screen);
  lv_obj_align(volume_label, LV_ALIGN_TOP_MID, 0, 211);
  volume_slider = lv_slider_create(player_screen);
  lv_obj_set_size(volume_slider, 190, 12);
  lv_obj_align(volume_slider, LV_ALIGN_TOP_MID, 0, 239);
  lv_slider_set_range(volume_slider, 0, 100);
  lv_obj_add_event_cb(volume_slider, gui_music_volume_changed,
                      LV_EVENT_VALUE_CHANGED, NULL);
  gui_music_set_volume(audio_get_volume());
  lv_obj_t *previous = lv_button_create(player_screen);
  lv_obj_set_size(previous, 80, 40);
  lv_obj_set_pos(previous, 28, 270);
  lv_obj_t *previous_label = lv_label_create(previous);
  lv_label_set_text_static(previous_label, LV_SYMBOL_PREV);
  lv_obj_center(previous_label);
  lv_obj_add_event_cb(previous, gui_music_player_previous, LV_EVENT_CLICKED, NULL);

  lv_obj_t *next = lv_button_create(player_screen);
  lv_obj_set_size(next, 80, 40);
  lv_obj_set_pos(next, 132, 270);
  lv_obj_t *next_label = lv_label_create(next);
  lv_label_set_text_static(next_label, LV_SYMBOL_NEXT);
  lv_obj_center(next_label);
  lv_obj_add_event_cb(next, gui_music_player_next, LV_EVENT_CLICKED, NULL);
  lv_timer_create(gui_music_player_update, 100U, NULL);
  lv_timer_create(gui_music_remote_process, 100U, NULL);
}

void gui_music_create(lv_obj_t *screen, lv_obj_t *home) {
  music_screen = screen;
  gui_music_player_create();
  gui_music_equalizer_create();
  lv_obj_set_scrollable(screen, false);
  gui_page_create_header(screen, home, "Music Player");

  lv_obj_t *track_list = lv_obj_create(screen);
  lv_obj_remove_style_all(track_list);
  lv_obj_set_size(track_list, 216, 200);
  lv_obj_set_pos(track_list, 12, 60);
  lv_obj_set_scrollable(track_list, false);
  lv_obj_set_flex_flow(track_list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(track_list, MUSIC_TRACK_GAP_PX, 0);

  for (size_t i = 0; i < STORAGE_PAGE_SIZE; ++i) {
    track_labels[i] = lv_label_create(track_list);
    lv_obj_set_width(track_labels[i], 216);
    lv_obj_set_height(track_labels[i], 45);
    lv_obj_set_style_pad_all(track_labels[i], 6, 0);
    lv_obj_set_style_pad_top(track_labels[i], 13, 0);
    lv_obj_set_style_radius(track_labels[i], 4, 0);
    lv_obj_set_style_bg_color(track_labels[i],
                              lv_palette_darken(LV_PALETTE_GREY, 3), 0);
    lv_obj_set_style_bg_opa(track_labels[i], LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(track_labels[i],
                              lv_palette_main(LV_PALETTE_GREY),
                              LV_STATE_PRESSED);
    lv_obj_set_style_text_color(track_labels[i], lv_color_black(), 0);
    lv_label_set_long_mode(track_labels[i], LV_LABEL_LONG_DOT);
    lv_obj_set_scrollable(track_labels[i], false);
    lv_obj_set_clickable(track_labels[i], false);
    lv_obj_set_hidden(track_labels[i], true);
    lv_obj_add_event_cb(track_labels[i], gui_music_select, LV_EVENT_CLICKED,
                        NULL);
  }

  previous_button = lv_button_create(screen);
  lv_obj_set_size(previous_button, 64, 48);
  lv_obj_set_pos(previous_button, 12, 264);
  lv_obj_t *previous_icon = lv_label_create(previous_button);
  lv_label_set_text(previous_icon, LV_SYMBOL_LEFT);
  lv_obj_center(previous_icon);
  lv_obj_add_event_cb(previous_button, gui_music_previous, LV_EVENT_CLICKED,
                      NULL);

  page_label = lv_label_create(screen);
  lv_obj_align(page_label, LV_ALIGN_BOTTOM_MID, 0, -24);

  next_button = lv_button_create(screen);
  lv_obj_set_size(next_button, 64, 48);
  lv_obj_set_pos(next_button, 164, 264);
  lv_obj_t *next_icon = lv_label_create(next_button);
  lv_label_set_text(next_icon, LV_SYMBOL_RIGHT);
  lv_obj_center(next_icon);
  lv_obj_add_event_cb(next_button, gui_music_next, LV_EVENT_CLICKED, NULL);

  lv_obj_add_event_cb(screen, gui_music_enter, LV_EVENT_SCREEN_LOAD_START,
                      NULL);
}
