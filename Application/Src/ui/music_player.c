#include "music_internal.h"

#include "app_util.h"
#include "audio/audio.h"
#include "cmsis_os2.h"
#include "display/ili9341.h"
#include "ui/button.h"
#include "ui/draw.h"
#include "ui/font8x16.h"
#include "ui/page.h"
#include "ui/theme.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MUSIC_STATUS_MS 100U
#define PLAYER_CARD_COLOR ILI9341_RGB565(31, 48, 67)
#define PLAYER_ACCENT ILI9341_RGB565(115, 250, 173)
#define PLAYER_TITLE_WIDTH 208U
#define PLAYER_PROGRESS_WIDTH 208U

static ui_button_t player_play_button = {
    .rect = {88U, 151U, 64U, 56U},
    .face = PLAYER_ACCENT,
};
static ui_button_t player_speed_button = {
    .rect = {8U, 270U, 52U, 38U},
    .face = UI_THEME_PANEL,
};
static ui_button_t player_filter_button = {
    .rect = {64U, 270U, 52U, 38U},
    .face = UI_THEME_PANEL,
};
static ui_button_t player_eq_button = {
    .rect = {120U, 270U, 48U, 38U},
    .face = UI_THEME_PANEL,
};
static ui_button_t player_spectrum_button = {
    .rect = {172U, 270U, 60U, 38U},
    .face = UI_THEME_PANEL,
};
static ui_button_t player_previous_button = {
    .rect = {24U, 155U, 52U, 48U},
    .face = UI_THEME_PANEL,
};
static ui_button_t player_next_button = {
    .rect = {164U, 155U, 52U, 48U},
    .face = UI_THEME_PANEL,
};

static const char *const speed_labels[] = {
    "0.75X", "1.0X", "1.25X", "0.5X", "1.5X", "2.0X",
};
static const audio_speed_t next_speed[] = {
    AUDIO_SPEED_1_0X, AUDIO_SPEED_1_25X, AUDIO_SPEED_1_5X,
    AUDIO_SPEED_0_75X, AUDIO_SPEED_2_0X, AUDIO_SPEED_0_5X,
};
static const char *const filter_labels[] = {"FILTER", "LPF", "HPF"};
static const char *const repeat_labels[] = {"LOOP OFF", "LOOP ONE", "LOOP ALL"};

/* Panel cache: the value last drawn for each element, so the periodic refresh
 * repaints only text that changed. A _valid flag stays false until its element
 * has been painted, and music_player_refresh(MUSIC_PLAYER_ALL) forces all of
 * them. */
static int32_t displayed_volume;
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

static void music_player_draw(void);
static void music_player_handle_input(const ui_input_t *input);

static void music_skip_draw(ui_button_t *button, bool next) {
  const ui_rect_t rect = button->rect;
  const uint16_t icon_width = 13U;
  uint16_t x = rect.x + (rect.width - icon_width) / 2U;
  uint16_t y = rect.y + (rect.height - 16U) / 2U;
  uint16_t triangle_x = (uint16_t)(x + (next ? 0U : 5U));
  uint16_t bar_x = (uint16_t)(x + (next ? 10U : 0U));
  ui_button_draw_frame(button);
  ui_draw_triangle(triangle_x, y, next, UI_THEME_TEXT);
  ui_draw_fill(bar_x, y, 3U, 16U, UI_THEME_TEXT);
}

void music_player_refresh(unsigned parts) {
  const bool full = parts == MUSIC_PLAYER_ALL;
  const bool visible = ui_screen_is_visible(&music_player_screen);

  if ((parts & MUSIC_PLAYER_VOLUME) != 0U) {
    const int32_t value = audio_get_volume();
    if (visible && (full || value != displayed_volume)) {
      char text[8];
      snprintf(text, sizeof(text), "%u%%", (unsigned)value);
      ui_draw_text(152U, 16U, 38U, text, UI_THEME_TEXT, UI_THEME_BACKGROUND,
                   UI_ALIGN_RIGHT);
    }
    displayed_volume = value;
  }
  if (!visible) {
    return;
  }

  if ((parts & MUSIC_PLAYER_SPEED) != 0U) {
    const audio_speed_t speed = audio_get_speed();
    const char *label = (unsigned)speed < APP_ARRAY_COUNT(speed_labels)
                            ? speed_labels[speed]
                            : "1.0X";
    ui_button_draw(&player_speed_button, label, UI_THEME_TEXT);
  }
  if ((parts & MUSIC_PLAYER_FILTER) != 0U) {
    const audio_filter_t filter = audio_get_filter();
    const char *label = (unsigned)filter < APP_ARRAY_COUNT(filter_labels)
                            ? filter_labels[filter]
                            : "FILTER";
    ui_button_draw(&player_filter_button, label, UI_THEME_TEXT);
  }
  if ((parts & MUSIC_PLAYER_NAME) != 0U) {
    const size_t max_chars = sizeof(player_name_text) - 1U;
    const char *filename = music_state.selected_filename;
    size_t length = strlen(filename);
    if (length <= max_chars) {
      memcpy(player_name_text, filename, length + 1U);
    } else {
      memcpy(player_name_text, filename, max_chars - 3U);
      memcpy(player_name_text + max_chars - 3U, "...", 4U);
    }
    ui_draw_text(16U, 81U, PLAYER_TITLE_WIDTH, player_name_text, UI_THEME_TEXT,
                 PLAYER_CARD_COLOR, UI_ALIGN_CENTER);
  }

  const audio_state_t state = audio_get_state();
  if ((parts & MUSIC_PLAYER_STATUS) != 0U &&
      (full || !displayed_status_valid ||
       state != displayed_status_state ||
       music_state.command_busy != displayed_status_busy ||
       music_state.navigation_error != displayed_status_error)) {
    const char *status;
    switch (state) {
    case AUDIO_STOPPED:
      status = "STOPPED";
      break;
    case AUDIO_LOADING:
      status = "LOADING...";
      break;
    case AUDIO_PLAYING:
      status = "PLAYING";
      break;
    case AUDIO_PAUSED:
      status = "PAUSED";
      break;
    case AUDIO_FINISHED:
      status = "FINISHED";
      break;
    default:
      status = "PLAYBACK ERROR";
      break;
    }
    if (music_state.command_busy) {
      status = "PLAYER BUSY";
    } else if (music_state.navigation_error) {
      status = "LIBRARY READ ERROR";
    }
    ui_draw_text(16U, 105U, PLAYER_TITLE_WIDTH, status, UI_THEME_MUTED,
                 PLAYER_CARD_COLOR, UI_ALIGN_CENTER);
    displayed_status_state = state;
    displayed_status_busy = music_state.command_busy;
    displayed_status_error = music_state.navigation_error;
    displayed_status_valid = true;
  }

  if ((parts & MUSIC_PLAYER_PLAY) != 0U &&
      (full || !displayed_play_valid || state != displayed_play_state)) {
    const ui_rect_t rect = player_play_button.rect;
    uint16_t x = rect.x + rect.width / 2U;
    uint16_t y = rect.y + (rect.height - 16U) / 2U;
    ui_button_draw_frame(&player_play_button);
    if (state == AUDIO_PLAYING) {
      ui_draw_fill(x - 7U, y, 5U, 16U, UI_THEME_BACKGROUND);
      ui_draw_fill(x + 2U, y, 5U, 16U, UI_THEME_BACKGROUND);
    } else {
      ui_draw_triangle(x - 4U, y, true, UI_THEME_BACKGROUND);
    }
    displayed_play_state = state;
    displayed_play_valid = true;
  }

  if ((parts & MUSIC_PLAYER_PROGRESS) != 0U) {
    const unsigned position = audio_get_position_seconds();
    const unsigned duration = audio_get_duration_seconds();
    const bool finished = state == AUDIO_FINISHED;
    if (full || !displayed_progress_valid ||
        position != displayed_position_seconds ||
        duration != displayed_duration_seconds ||
        finished != displayed_progress_finished) {
      displayed_position_seconds = position;
      displayed_duration_seconds = duration;
      displayed_progress_finished = finished;
      displayed_progress_valid = true;

      uint16_t filled = 0U;
      if (finished || position >= duration) {
        filled = PLAYER_PROGRESS_WIDTH;
      } else {
        filled = (uint64_t)position * PLAYER_PROGRESS_WIDTH / duration;
      }
      ui_draw_fill(16U, 223U, PLAYER_PROGRESS_WIDTH, 5U, UI_THEME_PANEL);
      if (filled > 0U) {
        ui_draw_fill(16U, 223U, filled, 5U, PLAYER_ACCENT);
      }
      char time[16];
      snprintf(time, sizeof(time), "%u:%02u", position / 60U, position % 60U);
      ui_draw_text(16U, 236U, 100U, time, UI_THEME_TEXT, UI_THEME_BACKGROUND,
                   UI_ALIGN_LEFT);
      if (duration > 0U || finished) {
        snprintf(time, sizeof(time), "%u:%02u", duration / 60U,
                 duration % 60U);
      } else {
        snprintf(time, sizeof(time), "--:--");
      }
      ui_draw_text(124U, 236U, 100U, time, UI_THEME_MUTED, UI_THEME_BACKGROUND,
                   UI_ALIGN_RIGHT);
    }
  }

  if ((parts & MUSIC_PLAYER_SPEAKER) != 0U) {
    const char *label = audio_get_speaker_enabled() ? "SPK ON" : "SPK OFF";
    ui_draw_text(64U, 16U, 68U, label, UI_THEME_TEXT, UI_THEME_BACKGROUND,
                 UI_ALIGN_CENTER);
  }
  if ((parts & MUSIC_PLAYER_REPEAT) != 0U) {
    ui_draw_text(64U, 38U, 112U, repeat_labels[music_state.repeat_mode],
                 UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
  }
}

static void music_player_draw(void) {
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, ILI9341_HEIGHT, UI_THEME_BACKGROUND);
  ui_page_draw_back();
  music_settings_button_draw();
  ui_draw_fill(136U, 21U, 4U, 6U, UI_THEME_TEXT);
  ui_draw_fill(140U, 19U, 3U, 10U, UI_THEME_TEXT);
  ui_draw_fill(143U, 17U, 3U, 14U, UI_THEME_TEXT);
  ui_draw_fill(12U, 60U, 216U, 76U, PLAYER_CARD_COLOR);
  displayed_status_valid = false;
  displayed_play_valid = false;
  displayed_progress_valid = false;
  music_player_refresh(MUSIC_PLAYER_ALL);
  music_skip_draw(&player_previous_button, false);
  music_skip_draw(&player_next_button, true);
  ui_button_draw(&player_eq_button, "EQ", UI_THEME_TEXT);
  ui_button_draw(&player_spectrum_button, "FFT", UI_THEME_TEXT);
  last_player_tick = osKernelGetTickCount();
}

static void music_player_handle_input(const ui_input_t *input) {
  if (ui_page_back_clicked(input)) {
    music_library_open(music_state.selected_page);
    return;
  }
  if (music_settings_button_update(input)) {
    music_settings_open(&music_player_screen);
    return;
  } else if (ui_button_update(&player_play_button, input)) {
    music_controller_toggle_playback();
  } else if (ui_button_update(&player_speed_button, input)) {
    audio_set_speed(next_speed[audio_get_speed()]);
    music_player_refresh(MUSIC_PLAYER_SPEED);
  } else if (ui_button_update(&player_filter_button, input)) {
    audio_set_filter((audio_get_filter() + 1) % AUDIO_FILTER_COUNT);
    music_player_refresh(MUSIC_PLAYER_FILTER);
  } else if (ui_button_update(&player_eq_button, input)) {
    music_equalizer_open(&music_player_screen);
    return;
  } else if (ui_button_update(&player_spectrum_button, input)) {
    music_spectrum_open(&music_player_screen);
    return;
  } else if (ui_button_update(&player_previous_button, input)) {
    music_controller_navigate(true);
    return;
  } else if (ui_button_update(&player_next_button, input)) {
    music_controller_navigate(false);
    return;
  }
  if (osKernelGetTickCount() - last_player_tick >=
      APP_MS_TO_TICKS(MUSIC_STATUS_MS)) {
    last_player_tick = osKernelGetTickCount();
    music_player_refresh(MUSIC_PLAYER_STATUS | MUSIC_PLAYER_PLAY |
                         MUSIC_PLAYER_PROGRESS);
  }
}

const ui_screen_t music_player_screen = {
    .draw = music_player_draw,
    .handle_input = music_player_handle_input,
};
