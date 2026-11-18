#include "ui/music.h"

#include "app_util.h"
#include "audio/audio.h"
#include "ble/ble_player.h"
#include "cmsis_os2.h"
#include "display/ili9341.h"
#include "gpio/gpio_rotatary_enc.h"
#include "storage.h"
#include "ui/draw.h"
#include "ui/font8x16.h"
#include "ui/home.h"
#include "ui/page.h"
#include "ui/screen.h"
#include "ui/theme.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MUSIC_ROW_X 12U
#define MUSIC_ROW_WIDTH 216U
#define MUSIC_ROW_HEIGHT 44U
#define MUSIC_ROW_STEP 48U
#define MUSIC_ROW_TOP 64U
#define MUSIC_NAVIGATION_CAPACITY 8U
#define MUSIC_STATUS_MS 100U
#define PLAYER_CARD_COLOR ILI9341_RGB565(31, 48, 67)
#define PLAYER_ACCENT ILI9341_RGB565(115, 250, 173)
#define PLAYER_TITLE_WIDTH 208U
#define PLAYER_PROGRESS_WIDTH 208U

typedef enum {
  MUSIC_VIEW_NONE,
  MUSIC_VIEW_LIBRARY,
  MUSIC_VIEW_PLAYER,
  MUSIC_VIEW_EQUALIZER,
} music_view_t;

static const ui_rect_t library_previous_rect = {
    .x = 8U,
    .y = 268U,
    .width = 64U,
    .height = 40U,
};
static const ui_rect_t library_next_rect = {
    .x = 168U,
    .y = 268U,
    .width = 64U,
    .height = 40U,
};
static const ui_rect_t player_play_rect = {
    .x = 88U,
    .y = 151U,
    .width = 64U,
    .height = 56U,
};
static const ui_rect_t player_speed_rect = {
    .x = 12U,
    .y = 270U,
    .width = 64U,
    .height = 38U,
};
static const ui_rect_t player_filter_rect = {
    .x = 84U,
    .y = 270U,
    .width = 72U,
    .height = 38U,
};
static const ui_rect_t player_eq_rect = {
    .x = 164U,
    .y = 270U,
    .width = 64U,
    .height = 38U,
};
static const ui_rect_t player_volume_rect = {
    .x = 108U,
    .y = 8U,
    .width = 120U,
    .height = 44U,
};
static const ui_rect_t player_previous_rect = {
    .x = 24U,
    .y = 155U,
    .width = 52U,
    .height = 48U,
};
static const ui_rect_t player_next_rect = {
    .x = 164U,
    .y = 155U,
    .width = 52U,
    .height = 48U,
};
static const ui_rect_t equalizer_bars[3] = {
    {.x = 16U, .y = 100U, .width = 208U, .height = 16U},
    {.x = 16U, .y = 164U, .width = 208U, .height = 16U},
    {.x = 16U, .y = 228U, .width = 208U, .height = 16U},
};
static const ui_rect_t equalizer_reset_rect = {
    .x = 70U,
    .y = 274U,
    .width = 100U,
    .height = 36U,
};

static music_view_t music_view;
static uint32_t page;
static uint32_t selected_page;
/* Skipping tracks can scan another page before changing the current page. */
static uint32_t scan_page;
static bool scan_pending;
static bool scan_start_failed;
static char selected_filename[STORAGE_NAME_SIZE];
static char selected_names[STORAGE_PAGE_SIZE][STORAGE_NAME_SIZE];
static int32_t encoder_partial_counts;
static bool command_busy;
static bool navigation_pending;
static bool navigation_error;
static bool navigation_previous;
static bool navigation_queue[MUSIC_NAVIGATION_CAPACITY];
static size_t navigation_head;
static size_t navigation_count;
static size_t selected_index;
static size_t selected_count;
static bool selected_has_next;
static int32_t displayed_volume = -1;
static char player_name_text[PLAYER_TITLE_WIDTH / UI_FONT8X16_WIDTH + 1U];
static uint32_t last_player_tick;
static audio_state_t displayed_status_state;
static bool displayed_status_busy;
static bool displayed_status_error;
static bool displayed_status_valid;
static audio_state_t displayed_play_state;
static bool displayed_play_valid;
static uint32_t displayed_position_seconds;
static uint32_t displayed_duration_seconds;
static bool displayed_progress_finished;
static bool displayed_progress_valid;

static void music_library_draw(void);
static void music_player_draw(void);
static void music_eq_draw(void);
static void music_library_handle_input(const ui_input_t *input);
static void music_player_handle_input(const ui_input_t *input);
static void music_equalizer_handle_input(const ui_input_t *input);
static void music_player_open_screen(void);
static void music_equalizer_open(void);
static void music_handle_storage_ready(void);

static const ui_screen_t library_screen = {
    .draw = music_library_draw,
    .handle_input = music_library_handle_input,
};
static const ui_screen_t player_screen = {
    .draw = music_player_draw,
    .handle_input = music_player_handle_input,
};
static const ui_screen_t equalizer_screen = {
    .draw = music_eq_draw,
    .handle_input = music_equalizer_handle_input,
};

void music_screen_changed(const ui_screen_t *screen) {
  music_view = MUSIC_VIEW_NONE;
  if (screen == &library_screen) {
    music_view = MUSIC_VIEW_LIBRARY;
  } else if (screen == &player_screen) {
    music_view = MUSIC_VIEW_PLAYER;
  } else if (screen == &equalizer_screen) {
    music_view = MUSIC_VIEW_EQUALIZER;
  }
}

static void music_bar_draw(ui_rect_t rect, int32_t value, int32_t minimum,
                           int32_t maximum) {
  if (value < minimum) {
    value = minimum;
  } else if (value > maximum) {
    value = maximum;
  }
  uint16_t filled =
      (uint16_t)(((uint32_t)(value - minimum) * rect.width) /
                 (uint32_t)(maximum - minimum));
  ui_draw_fill(rect.x, rect.y, rect.width, rect.height, UI_THEME_PANEL);
  if (filled > 0U) {
    ui_draw_fill(rect.x, rect.y, filled, rect.height, UI_THEME_FOCUS);
  }
  ui_draw_border(rect.x, rect.y, rect.width, rect.height, 1U,
                 UI_THEME_BORDER);
}

static int32_t music_bar_value(ui_rect_t rect, int16_t x, int32_t minimum,
                               int32_t maximum) {
  if (x <= (int16_t)rect.x) {
    return minimum;
  }
  if (x >= (int16_t)(rect.x + rect.width)) {
    return maximum;
  }
  uint32_t offset = (uint16_t)(x - (int16_t)rect.x);
  return minimum + (int32_t)(offset * (uint32_t)(maximum - minimum) /
                             (rect.width - 1U));
}

static const char *audio_status_text(audio_state_t state) {
  switch (state) {
  case AUDIO_STOPPED:
    return "STOPPED";
  case AUDIO_LOADING:
    return "LOADING...";
  case AUDIO_PLAYING:
    return "PLAYING";
  case AUDIO_PAUSED:
    return "PAUSED";
  case AUDIO_FINISHED:
    return "FINISHED";
  default:
    return "PLAYBACK ERROR";
  }
}

static void music_name_format(void) {
  const size_t max_chars = sizeof(player_name_text) - 1U;
  size_t length = strlen(selected_filename);
  if (length <= max_chars) {
    memcpy(player_name_text, selected_filename, length + 1U);
    return;
  }
  memcpy(player_name_text, selected_filename, max_chars - 3U);
  memcpy(player_name_text + max_chars - 3U, "...", 4U);
}

static void music_player_name_draw(void) {
  music_name_format();
  if (music_view != MUSIC_VIEW_PLAYER) {
    return;
  }
  ui_draw_text(16U, 81U, PLAYER_TITLE_WIDTH, player_name_text, UI_THEME_TEXT,
               PLAYER_CARD_COLOR, UI_ALIGN_CENTER);
}

static void music_player_status_draw(void) {
  if (music_view != MUSIC_VIEW_PLAYER) {
    return;
  }
  audio_state_t state = audio_get_state();
  if (displayed_status_valid && state == displayed_status_state &&
      command_busy == displayed_status_busy &&
      navigation_error == displayed_status_error) {
    return;
  }
  const char *status = audio_status_text(state);
  if (command_busy) {
    status = "PLAYER BUSY";
  } else if (navigation_error) {
    status = "LIBRARY READ ERROR";
  }
  ui_draw_text(16U, 105U, PLAYER_TITLE_WIDTH, status, UI_THEME_MUTED,
               PLAYER_CARD_COLOR, UI_ALIGN_CENTER);
  displayed_status_state = state;
  displayed_status_busy = command_busy;
  displayed_status_error = navigation_error;
  displayed_status_valid = true;
}

/* Pixel triangles make the transport icons without a font or bitmap asset. */
static void music_triangle_draw(uint16_t x, uint16_t y, bool right,
                                uint16_t color) {
  for (uint16_t column = 0U; column < 8U; ++column) {
    uint16_t inset = right ? column : 7U - column;
    ui_draw_fill(x + column, y + inset, 1U, 16U - 2U * inset, color);
  }
}

static void music_skip_draw(ui_rect_t rect, bool next) {
  uint16_t x = rect.x + (rect.width - 13U) / 2U;
  uint16_t y = rect.y + (rect.height - 16U) / 2U;
  ui_draw_fill(rect.x, rect.y, rect.width, rect.height, UI_THEME_PANEL);
  music_triangle_draw(x + (next ? 0U : 5U), y, next, UI_THEME_TEXT);
  ui_draw_fill(x + (next ? 10U : 0U), y, 3U, 16U, UI_THEME_TEXT);
}

static void music_player_play_draw(void) {
  if (music_view != MUSIC_VIEW_PLAYER) {
    return;
  }
  audio_state_t state = audio_get_state();
  if (displayed_play_valid && state == displayed_play_state) {
    return;
  }
  uint16_t x = player_play_rect.x + player_play_rect.width / 2U;
  uint16_t y = player_play_rect.y + (player_play_rect.height - 16U) / 2U;
  ui_draw_fill(player_play_rect.x, player_play_rect.y, player_play_rect.width,
               player_play_rect.height, PLAYER_ACCENT);
  if (state == AUDIO_PLAYING) {
    ui_draw_fill(x - 7U, y, 5U, 16U, UI_THEME_BACKGROUND);
    ui_draw_fill(x + 2U, y, 5U, 16U, UI_THEME_BACKGROUND);
  } else {
    music_triangle_draw(x - 4U, y, true, UI_THEME_BACKGROUND);
  }
  displayed_play_state = state;
  displayed_play_valid = true;
}

static void music_player_speed_draw(void) {
  if (music_view != MUSIC_VIEW_PLAYER) {
    return;
  }
  const char *text;
  switch (audio_get_speed()) {
  case AUDIO_SPEED_0_75X:
    text = "0.75X";
    break;
  case AUDIO_SPEED_1_25X:
    text = "1.25X";
    break;
  default:
    text = "1.0X";
    break;
  }
  ui_draw_button(player_speed_rect, text);
}

static void music_player_filter_draw(void) {
  const char *label;
  switch (audio_get_filter()) {
  case AUDIO_FILTER_LOW_PASS:
    label = "LPF";
    break;
  case AUDIO_FILTER_HIGH_PASS:
    label = "HPF";
    break;
  default:
    label = "FILTER";
    break;
  }
  ui_draw_button(player_filter_rect, label);
}

static void music_volume_draw(void) {
  int32_t value = audio_get_volume();
  char text[8];
  snprintf(text, sizeof(text), "%u%%", (unsigned)value);
  ui_draw_text(172U, 16U, 56U, text,
               UI_THEME_TEXT, UI_THEME_BACKGROUND, UI_ALIGN_RIGHT);
  ui_rect_t track = player_volume_rect;
  track.y = 38U;
  track.height = 6U;
  music_bar_draw(track, value, 0, 100);
  displayed_volume = value;
}

static void music_player_progress_draw(void) {
  unsigned long position = audio_get_position_seconds();
  unsigned long duration = audio_get_duration_seconds();
  bool finished = audio_get_state() == AUDIO_FINISHED;
  if (displayed_progress_valid && position == displayed_position_seconds &&
      duration == displayed_duration_seconds &&
      finished == displayed_progress_finished) {
    return;
  }
  displayed_position_seconds = position;
  displayed_duration_seconds = duration;
  displayed_progress_finished = finished;
  displayed_progress_valid = true;

  uint16_t filled = 0U;
  if (finished) {
    filled = PLAYER_PROGRESS_WIDTH;
  } else if (duration > 0U) {
    filled = position >= duration
                 ? PLAYER_PROGRESS_WIDTH - 1U
                 : (uint64_t)position * PLAYER_PROGRESS_WIDTH / duration;
  }
  ui_draw_fill(16U, 223U, PLAYER_PROGRESS_WIDTH, 5U, UI_THEME_PANEL);
  if (filled > 0U) {
    ui_draw_fill(16U, 223U, filled, 5U, PLAYER_ACCENT);
  }
  char time[16];
  snprintf(time, sizeof(time), "%lu:%02lu", position / 60U, position % 60U);
  ui_draw_text(16U, 236U, 100U, time, UI_THEME_TEXT, UI_THEME_BACKGROUND,
               UI_ALIGN_LEFT);
  if (duration > 0U || finished) {
    snprintf(time, sizeof(time), "%s%lu:%02lu", finished ? "" : "~",
             duration / 60U, duration % 60U);
  } else {
    snprintf(time, sizeof(time), "--:--");
  }
  ui_draw_text(124U, 236U, 100U, time, UI_THEME_MUTED, UI_THEME_BACKGROUND,
               UI_ALIGN_RIGHT);
}

static void music_eq_band_draw(size_t band) {
  const char *name = band == 0U ? "BASS" : (band == 1U ? "MID" : "TREBLE");
  const audio_eq_t equalizer = audio_get_eq();
  const int32_t gains[3] = {equalizer.bass, equalizer.mid, equalizer.treble};
  char text[24];
  snprintf(text, sizeof(text), "%s: %+ld DB", name, (long)gains[band]);
  ui_draw_text(0U, (uint16_t)(equalizer_bars[band].y - 24U),
               ILI9341_WIDTH, text, UI_THEME_TEXT, UI_THEME_BACKGROUND,
               UI_ALIGN_CENTER);
  music_bar_draw(equalizer_bars[band], gains[band], AUDIO_EQ_GAIN_MIN_DB,
                 AUDIO_EQ_GAIN_MAX_DB);
}

static void music_eq_draw(void) {
  ui_page_draw("Equalizer");
  for (size_t band = 0U; band < 3U; ++band) {
    music_eq_band_draw(band);
  }
  ui_draw_button(equalizer_reset_rect, "RESET FLAT");
}

static bool music_library_result_valid(void) {
  const storage_result_t *result = storage_result();
  return !scan_pending && !scan_start_failed && result->page == page &&
         !result->error && !result->folder_missing && result->count > 0U;
}

static void music_library_draw(void) {
  ui_page_draw("Music Player");
  const storage_result_t *result = storage_result();
  const char *message = NULL;
  if (scan_pending) {
    message = "LOADING MUSIC...";
  } else if (scan_start_failed) {
    message = "UNABLE TO START SD SCAN";
  } else if (result->folder_missing) {
    message = "MUSIC FOLDER NOT FOUND";
  } else if (result->error) {
    message = result->restart_required ? "SD READ ERROR - RESTART"
                                       : "UNABLE TO READ SD CARD";
  } else if (result->count == 0U) {
    message = "NO MP3 FILES IN MUSIC";
  }

  if (message != NULL) {
    ui_draw_fill(MUSIC_ROW_X, MUSIC_ROW_TOP, MUSIC_ROW_WIDTH, MUSIC_ROW_HEIGHT,
                 UI_THEME_PANEL);
    ui_draw_border(MUSIC_ROW_X, MUSIC_ROW_TOP, MUSIC_ROW_WIDTH, MUSIC_ROW_HEIGHT,
                   2U, UI_THEME_BORDER);
    ui_draw_text(MUSIC_ROW_X, MUSIC_ROW_TOP + 14U, MUSIC_ROW_WIDTH,
                 message, UI_THEME_TEXT, UI_THEME_PANEL,
                 UI_ALIGN_CENTER);
  } else {
    for (size_t i = 0U; i < result->count; ++i) {
      uint16_t y = (uint16_t)(MUSIC_ROW_TOP + i * MUSIC_ROW_STEP);
      ui_draw_fill(MUSIC_ROW_X, y, MUSIC_ROW_WIDTH, MUSIC_ROW_HEIGHT,
                   UI_THEME_PANEL);
      ui_draw_border(MUSIC_ROW_X, y, MUSIC_ROW_WIDTH, MUSIC_ROW_HEIGHT, 2U,
                     UI_THEME_BORDER);
      ui_draw_text(MUSIC_ROW_X + 6U, (uint16_t)(y + 14U),
                   MUSIC_ROW_WIDTH - 12U, result->names[i], UI_THEME_TEXT,
                   UI_THEME_PANEL, UI_ALIGN_LEFT);
    }
  }

  ui_draw_button(library_previous_rect, "PREV");
  ui_draw_button(library_next_rect, "NEXT");
  char page_text[16];
  snprintf(page_text, sizeof(page_text), "PAGE %lu",
           (unsigned long)(page + 1UL));
  ui_draw_text(72U, 280U, 96U, page_text, UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
}

static void music_player_draw(void) {
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, ILI9341_HEIGHT, UI_THEME_BACKGROUND);
  ui_page_draw_back();
  ui_draw_fill(157U, 21U, 4U, 6U, UI_THEME_TEXT);
  ui_draw_fill(161U, 19U, 3U, 10U, UI_THEME_TEXT);
  ui_draw_fill(164U, 17U, 3U, 14U, UI_THEME_TEXT);
  ui_draw_fill(12U, 60U, 216U, 76U, PLAYER_CARD_COLOR);
  displayed_status_valid = false;
  displayed_play_valid = false;
  displayed_progress_valid = false;
  music_player_name_draw();
  music_player_status_draw();
  music_player_play_draw();
  music_skip_draw(player_previous_rect, false);
  music_skip_draw(player_next_rect, true);
  music_player_progress_draw();
  music_player_speed_draw();
  music_player_filter_draw();
  ui_draw_button(player_eq_rect, "EQ");
  music_volume_draw();
  last_player_tick = osKernelGetTickCount();
}

static void music_play_selection(const char *filename, size_t index) {
  command_busy = !audio_play(filename);
  if (!command_busy) {
    selected_index = index;
    snprintf(selected_filename, sizeof(selected_filename), "%s", filename);
    ble_player_set_title(selected_filename);
  }
}

static void music_player_open(const char *filename, size_t index) {
  audio_state_t state = audio_get_state();
  const storage_result_t *result = storage_result();
  bool current_track =
      strcmp(selected_filename, filename) == 0 &&
      (state == AUDIO_LOADING || state == AUDIO_PLAYING ||
       state == AUDIO_PAUSED);
  navigation_error = false;
  selected_index = index;
  selected_page = page;
  memcpy(selected_names, result->names, sizeof(selected_names));
  selected_count = result->count;
  selected_has_next = result->has_next;
  snprintf(selected_filename, sizeof(selected_filename), "%s", filename);
  ble_player_set_title(selected_filename);
  encoder_partial_counts = 0;
  gpio_rotatary_enc_snapshot();
  displayed_volume = -1;
  if (!current_track) {
    command_busy = !audio_play(selected_filename);
  }
  music_player_open_screen();
}

static void music_library_open(uint32_t requested_page) {
  bool already_scanning = scan_pending;
  music_view = MUSIC_VIEW_LIBRARY;
  page = requested_page;
  scan_start_failed = false;
  scan_pending = true;
  ui_set_screen(&library_screen);
  /* Let the outstanding scan finish before requesting another page. */
  if (already_scanning) {
    return;
  }
  scan_page = requested_page;
  if (!storage_request(requested_page)) {
    scan_pending = false;
    scan_start_failed = true;
    music_library_draw();
  }
}

static void music_player_open_screen(void) {
  music_view = MUSIC_VIEW_PLAYER;
  displayed_volume = -1;
  ui_set_screen(&player_screen);
}

static void music_equalizer_open(void) {
  music_view = MUSIC_VIEW_EQUALIZER;
  ui_set_screen(&equalizer_screen);
}

static void music_library_select(size_t index) {
  if (!music_library_result_valid() || index >= storage_result()->count) {
    return;
  }
  music_player_open(storage_result()->names[index], index);
}

static void music_library_handle_input(const ui_input_t *input) {
  if (ui_page_back_pressed(input)) {
    ui_set_screen(&home_screen);
    return;
  }
  if (ui_input_hit(input, library_previous_rect) && page > 0U) {
    music_library_open(page - 1U);
    return;
  }
  if (ui_input_hit(input, library_next_rect) && !scan_pending &&
      !scan_start_failed && storage_result()->has_next &&
      page < UINT32_MAX - 1U) {
    music_library_open(page + 1U);
    return;
  }
  if (input->touch_pressed && music_library_result_valid()) {
    for (size_t i = 0U; i < storage_result()->count; ++i) {
      ui_rect_t rect = {
          .x = MUSIC_ROW_X,
          .y = (uint16_t)(MUSIC_ROW_TOP + i * MUSIC_ROW_STEP),
          .width = MUSIC_ROW_WIDTH,
          .height = MUSIC_ROW_HEIGHT,
      };
      if (ui_input_hit(input, rect)) {
        music_library_select(i);
        return;
      }
    }
  }
}

static void music_toggle_playback(void) {
  audio_state_t state = audio_get_state();
  if (state == AUDIO_PLAYING || state == AUDIO_PAUSED) {
    command_busy = !audio_toggle_pause();
  } else if (selected_filename[0] != '\0') {
    command_busy = !audio_play(selected_filename);
  }
  music_player_status_draw();
  music_player_play_draw();
}

static void music_cycle_speed(void) {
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
  music_player_speed_draw();
}

static void music_cycle_filter(void) {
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
  music_player_filter_draw();
}

static void music_navigate_start(bool previous) {
  navigation_error = false;
  if ((previous && selected_index > 0U) ||
      (!previous && selected_index + 1U < selected_count)) {
    size_t index = previous ? selected_index - 1U : selected_index + 1U;
    music_play_selection(selected_names[index], index);
    music_player_name_draw();
    music_player_status_draw();
    music_player_play_draw();
    return;
  }
  if (selected_page == 0U && !selected_has_next && selected_count > 0U) {
    size_t index = previous ? selected_count - 1U : 0U;
    music_play_selection(selected_names[index], index);
    music_player_name_draw();
    music_player_status_draw();
    music_player_play_draw();
    return;
  }

  bool last = previous && selected_page == 0U;
  if (!previous && selected_has_next && selected_page == UINT32_MAX - 1U) {
    return;
  }
  scan_page = previous ? (last ? 0U : selected_page - 1U)
                       : (selected_has_next ? selected_page + 1U : 0U);
  scan_pending = last ? storage_request_last() : storage_request(scan_page);
  if (scan_pending) {
    navigation_pending = true;
    navigation_previous = previous;
  } else {
    command_busy = true;
  }
}

static void music_navigate_pending(void) {
  while (!scan_pending && navigation_count > 0U) {
    bool previous = navigation_queue[navigation_head];
    navigation_head = (navigation_head + 1U) % MUSIC_NAVIGATION_CAPACITY;
    --navigation_count;
    music_navigate_start(previous);
    if (command_busy) {
      navigation_count = 0U;
      break;
    }
  }
}

static void music_navigate(bool previous) {
  if (selected_count == 0U) {
    return;
  }
  if (navigation_count == MUSIC_NAVIGATION_CAPACITY) {
    command_busy = true;
  } else {
    size_t tail =
        (navigation_head + navigation_count) % MUSIC_NAVIGATION_CAPACITY;
    navigation_queue[tail] = previous;
    ++navigation_count;
    command_busy = false;
    music_navigate_pending();
  }
  music_player_status_draw();
  music_player_play_draw();
}

static void music_set_volume(int32_t value) {
  if (value < 0) {
    value = 0;
  } else if (value > 100) {
    value = 100;
  }
  audio_set_volume((uint8_t)value);
  if (value != displayed_volume && music_view == MUSIC_VIEW_PLAYER) {
    music_volume_draw();
  }
  displayed_volume = value;
}

void music_handle_controls(const ui_input_t *input) {
  if (input->storage_ready) {
    music_handle_storage_ready();
  }
  if (input->play) {
    music_toggle_playback();
  }
  if (input->speed) {
    music_cycle_speed();
  }
  if (input->previous) {
    music_navigate(true);
  }
  if (input->next) {
    music_navigate(false);
  }
  if (input->encoder_delta != 0) {
    int32_t value = gpio_rotatary_enc_adjust(
        audio_get_volume(), input->encoder_delta, &encoder_partial_counts,
        0, 100);
    music_set_volume(value);
  }
}

static void music_player_handle_input(const ui_input_t *input) {
  if (ui_page_back_pressed(input)) {
    music_library_open(selected_page);
    return;
  }
  if (ui_input_hit(input, player_play_rect)) {
    music_toggle_playback();
  } else if (ui_input_hit(input, player_speed_rect)) {
    music_cycle_speed();
  } else if (ui_input_hit(input, player_filter_rect)) {
    music_cycle_filter();
  } else if (ui_input_hit(input, player_eq_rect)) {
    music_equalizer_open();
    return;
  } else if (ui_input_hit(input, player_previous_rect)) {
    music_navigate(true);
    return;
  } else if (ui_input_hit(input, player_next_rect)) {
    music_navigate(false);
    return;
  }
  if (input->touch_active &&
      input->touch_x >= (int16_t)player_volume_rect.x &&
      input->touch_x < (int16_t)(player_volume_rect.x +
                                 player_volume_rect.width) &&
      input->touch_y >= (int16_t)player_volume_rect.y &&
      input->touch_y < (int16_t)(player_volume_rect.y +
                                 player_volume_rect.height)) {
    music_set_volume(music_bar_value(player_volume_rect, input->touch_x, 0,
                                     100));
  }
  if (osKernelGetTickCount() - last_player_tick >=
      APP_MS_TO_TICKS(MUSIC_STATUS_MS)) {
    last_player_tick = osKernelGetTickCount();
    music_player_status_draw();
    music_player_play_draw();
    music_player_progress_draw();
  }
}

static void music_eq_adjust(size_t band, int32_t value) {
  audio_eq_t equalizer = audio_get_eq();
  int8_t *gain = band == 0U ? &equalizer.bass
                            : (band == 1U ? &equalizer.mid
                                          : &equalizer.treble);
  if (*gain == value) {
    return;
  }
  *gain = (int8_t)value;
  if (audio_set_eq(equalizer)) {
    music_eq_band_draw(band);
  }
}

static void music_equalizer_handle_input(const ui_input_t *input) {
  if (ui_page_back_pressed(input)) {
    music_player_open_screen();
    return;
  }
  if (ui_input_hit(input, equalizer_reset_rect)) {
    const audio_eq_t flat = {0};
    if (audio_set_eq(flat)) {
      music_eq_draw();
    }
    return;
  }
  if (input->touch_active) {
    for (size_t band = 0U; band < 3U; ++band) {
      ui_rect_t rect = equalizer_bars[band];
      if (input->touch_x >= (int16_t)rect.x &&
          input->touch_x < (int16_t)(rect.x + rect.width) &&
          input->touch_y >= (int16_t)(rect.y - 8U) &&
          input->touch_y < (int16_t)(rect.y + rect.height + 8U)) {
        music_eq_adjust(band, music_bar_value(rect, input->touch_x,
                                             AUDIO_EQ_GAIN_MIN_DB,
                                             AUDIO_EQ_GAIN_MAX_DB));
        return;
      }
    }
  }
}

static void music_navigation_ready(const storage_result_t *result) {
  if (result->error || result->folder_missing || result->count == 0U) {
    navigation_error = true;
    navigation_count = 0U;
    music_player_status_draw();
    return;
  }
  size_t index = navigation_previous ? result->count - 1U : 0U;
  music_play_selection(result->names[index], index);
  if (command_busy) {
    navigation_count = 0U;
    music_player_status_draw();
    return;
  }
  selected_page = scan_page;
  selected_count = result->count;
  selected_has_next = result->has_next;
  memcpy(selected_names, result->names, sizeof(selected_names));
  music_player_name_draw();
  music_player_status_draw();
  music_player_play_draw();
  music_navigate_pending();
}

void music_service(void) {
  ble_player_command_t command;
  while (!navigation_pending && ble_player_take_command(&command)) {
    switch (command.opcode) {
    case 1U:
      if (selected_filename[0] != '\0') {
        command_busy = !audio_set_playing(true, selected_filename);
      }
      break;
    case 2U:
      command_busy = !audio_set_playing(false, selected_filename);
      break;
    case 3U:
    case 4U:
      music_navigate(command.opcode == 3U);
      break;
    case 0x10U:
      music_set_volume(command.value[0]);
      break;
    case 0x11U:
      audio_set_filter((audio_filter_t)command.value[0]);
      if (music_view == MUSIC_VIEW_PLAYER) {
        music_player_filter_draw();
      }
      break;
    case 0x12U: {
      audio_eq_t equalizer = {(int8_t)command.value[0],
                              (int8_t)command.value[1],
                              (int8_t)command.value[2]};
      (void)audio_set_eq(equalizer);
      if (music_view == MUSIC_VIEW_EQUALIZER) {
        music_eq_draw();
      }
      break;
    }
    default:
      break;
    }
  }
}

static void music_handle_storage_ready(void) {
  scan_pending = false;
  const storage_result_t *result = storage_result();
  if (navigation_pending) {
    navigation_pending = false;
    if (navigation_previous && scan_page == 0U && !result->error) {
      scan_page = result->page;
    }
    music_navigation_ready(result);
    if (music_view == MUSIC_VIEW_LIBRARY && !scan_pending) {
      music_library_open(page);
    }
    return;
  }
  music_navigate_pending();
  if (scan_pending) {
    return;
  }
  if (music_view == MUSIC_VIEW_LIBRARY) {
    if (page != scan_page) {
      music_library_open(page);
    } else {
      music_library_draw();
    }
  }
}

void ui_open_music(void) {
  if (selected_filename[0] != '\0') {
    music_player_open_screen();
    return;
  }
  music_library_open(0U);
}
