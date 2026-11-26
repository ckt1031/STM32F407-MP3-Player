#include "ui/music.h"

#include "app_util.h"
#include "audio/audio.h"
#include "audio/audio_spectrum.h"
#include "ble/ble_player.h"
#include "cmsis_os2.h"
#include "display/ili9341.h"
#include "gpio/gpio_rotary_enc.h"
#include "storage.h"
#include "ui/ble_settings.h"
#include "ui/button.h"
#include "ui/draw.h"
#include "ui/font8x16.h"
#include "ui/gui_test.h"
#include "ui/page.h"
#include "ui/performance.h"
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
#define MUSIC_STATUS_MS 100U
#define PLAYER_CARD_COLOR ILI9341_RGB565(31, 48, 67)
#define PLAYER_ACCENT ILI9341_RGB565(115, 250, 173)
#define PLAYER_TITLE_WIDTH 208U
#define PLAYER_PROGRESS_WIDTH 208U
#define SPECTRUM_PLOT_X 8U
#define SPECTRUM_PLOT_Y 88U
#define SPECTRUM_PLOT_WIDTH 224U
#define SPECTRUM_PLOT_HEIGHT AUDIO_SPECTRUM_MAX_HEIGHT
#define SPECTRUM_BAR_WIDTH 4U
#define SPECTRUM_BAR_STEP 7U
#define SPECTRUM_TIMING_MS 1000U
#define SETTINGS_BUTTON_WIDTH 104U
#define SETTINGS_BUTTON_HEIGHT 52U

typedef enum {
  MUSIC_VIEW_NONE,
  MUSIC_VIEW_LIBRARY,
  MUSIC_VIEW_PLAYER,
  MUSIC_VIEW_EQUALIZER,
  MUSIC_VIEW_SPECTRUM,
  MUSIC_VIEW_SETTINGS,
} music_view_t;

static ui_button_t library_previous_button = {
    .rect = {8U, 268U, 64U, 40U},
    .face = UI_THEME_PANEL,
};
static ui_button_t library_next_button = {
    .rect = {168U, 268U, 64U, 40U},
    .face = UI_THEME_PANEL,
};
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
static const ui_rect_t equalizer_bars[3] = {
    {.x = 16U, .y = 100U, .width = 208U, .height = 16U},
    {.x = 16U, .y = 164U, .width = 208U, .height = 16U},
    {.x = 16U, .y = 228U, .width = 208U, .height = 16U},
};
static ui_button_t equalizer_reset_button = {
    .rect = {70U, 274U, 100U, 36U},
    .face = UI_THEME_PANEL,
};
static ui_button_t settings_button = {
    .rect = {196U, 8U, 36U, 40U},
    .face = UI_THEME_PANEL,
};
static ui_button_t settings_eq_button = {
    .rect = {12U, 88U, SETTINGS_BUTTON_WIDTH, SETTINGS_BUTTON_HEIGHT},
    .face = UI_THEME_PANEL,
};
static ui_button_t settings_spectrum_button = {
    .rect = {124U, 88U, SETTINGS_BUTTON_WIDTH, SETTINGS_BUTTON_HEIGHT},
    .face = UI_THEME_PANEL,
};
static ui_button_t settings_gui_test_button = {
    .rect = {12U, 168U, SETTINGS_BUTTON_WIDTH, SETTINGS_BUTTON_HEIGHT},
    .face = UI_THEME_PANEL,
};
static ui_button_t settings_files_button = {
    .rect = {124U, 168U, SETTINGS_BUTTON_WIDTH, SETTINGS_BUTTON_HEIGHT},
    .face = UI_THEME_PANEL,
};
static ui_button_t settings_ble_button = {
    .rect = {12U, 248U, SETTINGS_BUTTON_WIDTH, SETTINGS_BUTTON_HEIGHT},
    .face = UI_THEME_PANEL,
};
static ui_button_t settings_perf_button = {
    .rect = {124U, 248U, SETTINGS_BUTTON_WIDTH, SETTINGS_BUTTON_HEIGHT},
    .face = UI_THEME_PANEL,
};
static ui_button_t library_row_buttons[STORAGE_PAGE_SIZE];

static enum { REPEAT_OFF, REPEAT_ONE, REPEAT_ALL } repeat_mode;
static bool finish_handled;
static music_view_t music_view;
static uint32_t page;
static uint32_t selected_page;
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
static size_t selected_index;
static size_t selected_count;
static bool selected_has_next;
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
static uint8_t spectrum_drawn_height[AUDIO_SPECTRUM_BAR_COUNT];
static audio_spectrum_frame_t spectrum_frame;
static bool spectrum_frame_valid;
static uint32_t spectrum_timing_tick;
static bool spectrum_timing_valid;

static void music_library_draw(void);
static void music_player_draw(void);
static void music_eq_draw(void);
static void music_spectrum_draw(void);
static void music_settings_draw(void);
static void music_library_handle_input(const ui_input_t *input);
static void music_player_handle_input(const ui_input_t *input);
static void music_equalizer_handle_input(const ui_input_t *input);
static void music_spectrum_handle_input(const ui_input_t *input);
static void music_settings_handle_input(const ui_input_t *input);
static void music_settings_open(const ui_screen_t *return_screen);
static void music_equalizer_open(const ui_screen_t *return_screen);
static void music_spectrum_open(const ui_screen_t *return_screen);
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
static const ui_screen_t spectrum_screen = {
    .draw = music_spectrum_draw,
    .handle_input = music_spectrum_handle_input,
};
static const ui_screen_t settings_screen = {
    .draw = music_settings_draw,
    .handle_input = music_settings_handle_input,
};

static const ui_screen_t *settings_return_screen;
static const ui_screen_t *equalizer_return_screen;
static const ui_screen_t *spectrum_return_screen;

void music_screen_entered(const ui_screen_t *screen) {
  music_view = MUSIC_VIEW_NONE;
  if (screen == &library_screen) {
    music_view = MUSIC_VIEW_LIBRARY;
  } else if (screen == &player_screen) {
    music_view = MUSIC_VIEW_PLAYER;
  } else if (screen == &equalizer_screen) {
    music_view = MUSIC_VIEW_EQUALIZER;
  } else if (screen == &spectrum_screen) {
    music_view = MUSIC_VIEW_SPECTRUM;
  } else if (screen == &settings_screen) {
    music_view = MUSIC_VIEW_SETTINGS;
  }
}

static void music_bar_draw(ui_rect_t rect, int32_t value, int32_t minimum,
                           int32_t maximum) {
  if (value < minimum) {
    value = minimum;
  } else if (value > maximum) {
    value = maximum;
  }
  uint16_t filled = (uint16_t)(((uint32_t)(value - minimum) * rect.width) /
                               (uint32_t)(maximum - minimum));
  ui_draw_fill(rect.x, rect.y, rect.width, rect.height, UI_THEME_PANEL);
  if (filled > 0U) {
    ui_draw_fill(rect.x, rect.y, filled, rect.height, UI_THEME_FOCUS);
  }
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
  return minimum +
         (int32_t)(offset * (uint32_t)(maximum - minimum) / (rect.width - 1U));
}

static void music_settings_open(const ui_screen_t *return_screen) {
  settings_return_screen = return_screen;
  ui_show_screen(&settings_screen);
}

static void music_equalizer_open(const ui_screen_t *return_screen) {
  equalizer_return_screen = return_screen;
  ui_show_screen(&equalizer_screen);
}

static void music_spectrum_open(const ui_screen_t *return_screen) {
  spectrum_return_screen = return_screen;
  ui_show_screen(&spectrum_screen);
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

static void music_skip_draw(ui_button_t *button, bool next) {
  const ui_rect_t rect = button->rect;
  const uint16_t icon_width = 13U;
  uint16_t x = rect.x + (rect.width - icon_width) / 2U;
  uint16_t y = rect.y + (rect.height - 16U) / 2U;
  uint16_t triangle_x = (uint16_t)(x + (next ? 0U : 5U));
  uint16_t bar_x = (uint16_t)(x + (next ? 10U : 0U));
  ui_button_draw_frame(button);
  music_triangle_draw(triangle_x, y, next, UI_THEME_TEXT);
  ui_draw_fill(bar_x, y, 3U, 16U, UI_THEME_TEXT);
}

static void music_settings_button_draw(void) {
  ui_button_draw_frame(&settings_button);
  uint16_t x = settings_button.rect.x + 9U;
  uint16_t y = settings_button.rect.y + 11U;
  for (uint16_t bar = 0U; bar < 3U; ++bar) {
    ui_draw_fill(x, (uint16_t)(y + bar * 7U), 18U, 3U, UI_THEME_TEXT);
  }
}

static void music_player_play_draw(void) {
  if (music_view != MUSIC_VIEW_PLAYER) {
    return;
  }
  audio_state_t state = audio_get_state();
  if (displayed_play_valid && state == displayed_play_state) {
    return;
  }
  const ui_rect_t rect = player_play_button.rect;
  uint16_t x = rect.x + rect.width / 2U;
  uint16_t y = rect.y + (rect.height - 16U) / 2U;
  ui_button_draw_frame(&player_play_button);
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
  case AUDIO_SPEED_0_5X:
    text = "0.5X";
    break;
  case AUDIO_SPEED_0_75X:
    text = "0.75X";
    break;
  case AUDIO_SPEED_1_25X:
    text = "1.25X";
    break;
  case AUDIO_SPEED_1_5X:
    text = "1.5X";
    break;
  case AUDIO_SPEED_2_0X:
    text = "2.0X";
    break;
  default:
    text = "1.0X";
    break;
  }
  ui_button_draw(&player_speed_button, text, UI_THEME_TEXT);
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
  ui_button_draw(&player_filter_button, label, UI_THEME_TEXT);
}

static void music_volume_draw(void) {
  int32_t value = audio_get_volume();
  char text[8];
  snprintf(text, sizeof(text), "%u%%", (unsigned)value);
  ui_draw_text(152U, 16U, 38U, text, UI_THEME_TEXT, UI_THEME_BACKGROUND,
               UI_ALIGN_RIGHT);
  displayed_volume = value;
}

static void music_speaker_draw(void) {
  const char *label = audio_get_speaker_enabled() ? "SPK ON" : "SPK OFF";
  ui_draw_text(64U, 16U, 68U, label, UI_THEME_TEXT, UI_THEME_BACKGROUND,
               UI_ALIGN_CENTER);
}

static void music_player_progress_draw(void) {
  unsigned position = audio_get_position_seconds();
  unsigned duration = audio_get_duration_seconds();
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
    snprintf(time, sizeof(time), "%u:%02u", duration / 60U, duration % 60U);
  } else {
    snprintf(time, sizeof(time), "--:--");
  }
  ui_draw_text(124U, 236U, 100U, time, UI_THEME_MUTED, UI_THEME_BACKGROUND,
               UI_ALIGN_RIGHT);
}

static void music_eq_band_draw(size_t band) {
  static const char *const names[] = {"BASS", "MID", "TREBLE"};
  const audio_eq_t equalizer = audio_get_eq();
  const int gains[3] = {equalizer.bass, equalizer.mid, equalizer.treble};

  char text[24];
  snprintf(text, sizeof(text), "%s: %+d DB", names[band], gains[band]);
  ui_draw_text(0U, (uint16_t)(equalizer_bars[band].y - 24U), ILI9341_WIDTH,
               text, UI_THEME_TEXT, UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
  music_bar_draw(equalizer_bars[band], gains[band], AUDIO_EQ_GAIN_MIN_DB,
                 AUDIO_EQ_GAIN_MAX_DB);
}

static void music_eq_draw(void) {
  ui_page_draw("Equalizer");
  for (size_t band = 0U; band < 3U; ++band) {
    music_eq_band_draw(band);
  }
  ui_button_draw(&equalizer_reset_button, "RESET FLAT", UI_THEME_TEXT);
}

static void music_spectrum_plot_draw(void) {
  ui_draw_fill(SPECTRUM_PLOT_X, SPECTRUM_PLOT_Y, SPECTRUM_PLOT_WIDTH,
               SPECTRUM_PLOT_HEIGHT, UI_THEME_PANEL);
  ui_draw_fill(SPECTRUM_PLOT_X, SPECTRUM_PLOT_Y + SPECTRUM_PLOT_HEIGHT,
               SPECTRUM_PLOT_WIDTH, 1U, UI_THEME_ACCENT);
}

static void music_spectrum_timing_draw(void) {
  char text[40];
  if (!spectrum_timing_valid) {
    const audio_state_t state = audio_get_state();
    const char *label = state == AUDIO_PLAYING || state == AUDIO_PAUSED
                            ? "WAITING FOR AUDIO"
                            : "AUDIO STOPPED";
    ui_draw_text(0U, 260U, ILI9341_WIDTH, label, UI_THEME_MUTED,
                 UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
    return;
  }

  const uint32_t hundredths = (uint32_t)((uint64_t)spectrum_frame.fft_cycles *
                                         100000U / SystemCoreClock);
  const uint32_t sample_rate = spectrum_frame.sample_rate;
  snprintf(text, sizeof(text), "%lu.%lu KHZ  FFT %lu.%02lu MS",
           (unsigned long)(sample_rate / 1000U),
           (unsigned long)((sample_rate % 1000U) / 100U),
           (unsigned long)(hundredths / 100U),
           (unsigned long)(hundredths % 100U));
  ui_draw_text(0U, 260U, ILI9341_WIDTH, text, UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
}

static void music_spectrum_frame_draw(const audio_spectrum_frame_t *frame) {
  for (size_t bar = 0U; bar < AUDIO_SPECTRUM_BAR_COUNT; ++bar) {
    uint8_t height = frame->heights[bar];
    if (height > AUDIO_SPECTRUM_MAX_HEIGHT) {
      height = AUDIO_SPECTRUM_MAX_HEIGHT;
    }
    const uint8_t previous = spectrum_drawn_height[bar];
    const uint16_t x = SPECTRUM_PLOT_X + (uint16_t)bar * SPECTRUM_BAR_STEP;
    const uint16_t bottom = SPECTRUM_PLOT_Y + SPECTRUM_PLOT_HEIGHT;
    if (height > previous) {
      ui_draw_fill(x, (uint16_t)(bottom - height), SPECTRUM_BAR_WIDTH,
                   (uint16_t)(height - previous), PLAYER_ACCENT);
    } else if (height < previous) {
      ui_draw_fill(x, (uint16_t)(bottom - previous), SPECTRUM_BAR_WIDTH,
                   (uint16_t)(previous - height), UI_THEME_PANEL);
    }
    spectrum_drawn_height[bar] = height;
  }
}

static void music_spectrum_draw(void) {
  ui_page_draw("FFT Spectrum");
  ui_draw_text(8U, 68U, 100U, "40 HZ", UI_THEME_MUTED, UI_THEME_BACKGROUND,
               UI_ALIGN_LEFT);
  ui_draw_text(132U, 68U, 100U, "16 KHZ", UI_THEME_MUTED, UI_THEME_BACKGROUND,
               UI_ALIGN_RIGHT);
  music_spectrum_plot_draw();
  ui_draw_text(0U, 238U, ILI9341_WIDTH, "1024-PT HANN", UI_THEME_TEXT,
               UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
  ui_draw_text(0U, 292U, ILI9341_WIDTH, "CMSIS-DSP F32", UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
  memset(spectrum_drawn_height, 0, sizeof(spectrum_drawn_height));
  spectrum_frame_valid = false;
  spectrum_timing_valid = false;
  spectrum_timing_tick = osKernelGetTickCount();
  music_spectrum_timing_draw();
}

static void music_spectrum_handle_input(const ui_input_t *input) {
  if (ui_page_back_clicked(input)) {
    ui_show_screen(spectrum_return_screen);
    return;
  }

  audio_spectrum_frame_t frame;
  if (audio_spectrum_read(&frame)) {
    spectrum_frame = frame;
    spectrum_frame_valid = true;
    music_spectrum_frame_draw(&spectrum_frame);
    const uint32_t now = osKernelGetTickCount();
    if (!spectrum_timing_valid ||
        now - spectrum_timing_tick >= APP_MS_TO_TICKS(SPECTRUM_TIMING_MS)) {
      spectrum_timing_tick = now;
      spectrum_timing_valid = true;
      music_spectrum_timing_draw();
    }
  }

  const audio_state_t state = audio_get_state();
  if (spectrum_frame_valid && state != AUDIO_PLAYING && state != AUDIO_PAUSED) {
    music_spectrum_plot_draw();
    memset(spectrum_drawn_height, 0, sizeof(spectrum_drawn_height));
    spectrum_frame_valid = false;
    spectrum_timing_valid = false;
    music_spectrum_timing_draw();
  }
}

static bool music_library_result_valid(void) {
  const storage_result_t *result = storage_result();
  return !scan_pending && !scan_start_failed && result->page == page &&
         !result->error && result->count > 0U;
}

static void music_library_draw(void) {
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, ILI9341_HEIGHT, UI_THEME_BACKGROUND);
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, UI_PAGE_HEADER_HEIGHT, UI_THEME_HEADER);
  ui_draw_text(0U, 20U, ILI9341_WIDTH, "Music Player", UI_THEME_ACCENT,
               UI_THEME_HEADER, UI_ALIGN_CENTER);
  music_settings_button_draw();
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
    for (size_t i = 0U; i < STORAGE_PAGE_SIZE; ++i) {
      library_row_buttons[i].pressed = false;
      library_row_buttons[i].rect.height = 0U;
    }
    ui_draw_fill(MUSIC_ROW_X, MUSIC_ROW_TOP, MUSIC_ROW_WIDTH, MUSIC_ROW_HEIGHT,
                 UI_THEME_PANEL);
    ui_draw_text(MUSIC_ROW_X, MUSIC_ROW_TOP + 14U, MUSIC_ROW_WIDTH, message,
                 UI_THEME_TEXT, UI_THEME_PANEL, UI_ALIGN_CENTER);
  } else {
    for (size_t i = 0U; i < result->count; ++i) {
      uint16_t y = (uint16_t)(MUSIC_ROW_TOP + i * MUSIC_ROW_STEP);
      ui_button_t *row = &library_row_buttons[i];
      row->rect = (ui_rect_t){
          .x = MUSIC_ROW_X,
          .y = y,
          .width = MUSIC_ROW_WIDTH,
          .height = MUSIC_ROW_HEIGHT,
      };
      row->face = UI_THEME_PANEL;
      ui_button_draw_frame(row);
      ui_draw_text(MUSIC_ROW_X + 6U, (uint16_t)(y + 14U), MUSIC_ROW_WIDTH - 12U,
                   result->names[i], UI_THEME_TEXT, UI_THEME_PANEL,
                   UI_ALIGN_LEFT);
    }
    for (size_t i = result->count; i < STORAGE_PAGE_SIZE; ++i) {
      library_row_buttons[i].pressed = false;
      library_row_buttons[i].rect.height = 0U;
    }
  }

  ui_button_draw(&library_previous_button, "PREV", UI_THEME_TEXT);
  ui_button_draw(&library_next_button, "NEXT", UI_THEME_TEXT);
  char page_text[16];
  snprintf(page_text, sizeof(page_text), "PAGE %u", (unsigned)(page + 1U));
  ui_draw_text(72U, 280U, 96U, page_text, UI_THEME_MUTED, UI_THEME_BACKGROUND,
               UI_ALIGN_CENTER);
}

static void music_settings_draw(void) {
  ui_page_draw("Settings");
  ui_draw_text(12U, 68U, 216U, "AUDIO", UI_THEME_MUTED, UI_THEME_BACKGROUND,
               UI_ALIGN_LEFT);
  ui_button_draw(&settings_eq_button, "EQUALIZER", UI_THEME_TEXT);
  ui_button_draw(&settings_spectrum_button, "FFT", UI_THEME_TEXT);
  ui_draw_text(12U, 148U, 216U, "SYSTEM", UI_THEME_MUTED, UI_THEME_BACKGROUND,
               UI_ALIGN_LEFT);
  ui_button_draw(&settings_gui_test_button, "GUI TEST", UI_THEME_TEXT);
  ui_button_draw(&settings_files_button, "MUSIC FILES", UI_THEME_TEXT);
  ui_draw_text(12U, 228U, SETTINGS_BUTTON_WIDTH, "CONNECTIVITY", UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  ui_button_draw(&settings_ble_button, "BLE", UI_THEME_TEXT);
  ui_draw_text(124U, 228U, SETTINGS_BUTTON_WIDTH, "DIAGNOSTICS", UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  ui_button_draw(&settings_perf_button, "PERFORMANCE", UI_THEME_TEXT);
}

static void music_repeat_draw(void) {
  if (music_view == MUSIC_VIEW_PLAYER) {
    const char *labels[] = {"LOOP OFF", "LOOP ONE", "LOOP ALL"};
    ui_draw_text(64U, 38U, 112U, labels[repeat_mode], UI_THEME_MUTED,
                 UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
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
  music_player_name_draw();
  music_player_status_draw();
  music_player_play_draw();
  music_skip_draw(&player_previous_button, false);
  music_skip_draw(&player_next_button, true);
  music_player_progress_draw();
  music_player_speed_draw();
  music_player_filter_draw();
  ui_button_draw(&player_eq_button, "EQ", UI_THEME_TEXT);
  ui_button_draw(&player_spectrum_button, "FFT", UI_THEME_TEXT);
  music_speaker_draw();
  music_repeat_draw();
  music_volume_draw();
  last_player_tick = osKernelGetTickCount();
}

static void music_request_play(const char *filename) {
  command_busy = !audio_play(filename);
  if (!command_busy) {
    finish_handled = true;
  }
}

static void music_play_selection(const char *filename, size_t index) {
  music_request_play(filename);
  if (!command_busy) {
    selected_index = index;
    snprintf(selected_filename, sizeof(selected_filename), "%.*s",
             (int)(sizeof(selected_filename) - 1U), filename);
    ble_player_set_title(selected_filename);
  }
}

static void music_player_open(size_t index) {
  audio_state_t state = audio_get_state();
  const storage_result_t *result = storage_result();
  const char *filename = result->names[index];
  bool current_track = strcmp(selected_filename, filename) == 0 &&
                       (state == AUDIO_LOADING || state == AUDIO_PLAYING ||
                        state == AUDIO_PAUSED);
  navigation_error = false;
  selected_index = index;
  selected_page = page;
  memcpy(selected_names, result->names, sizeof(selected_names));
  selected_count = result->count;
  selected_has_next = result->has_next;
  snprintf(selected_filename, sizeof(selected_filename), "%.*s",
           (int)(sizeof(selected_filename) - 1U), filename);
  ble_player_set_title(selected_filename);
  encoder_partial_counts = 0;
  gpio_rotary_enc_snapshot();
  if (!current_track) {
    music_request_play(selected_filename);
  }
  ui_show_screen(&player_screen);
}

static void music_library_open(uint32_t requested_page) {
  page = requested_page;
  scan_start_failed = false;
  if (!scan_pending) {
    scan_page = requested_page;
    scan_pending = storage_request(requested_page);
    scan_start_failed = !scan_pending;
  }
  ui_show_screen(&library_screen);
}

static void music_library_handle_input(const ui_input_t *input) {
  if (ui_button_update(&settings_button, input)) {
    music_settings_open(&library_screen);
    return;
  }
  if (ui_button_update(&library_previous_button, input) && page > 0U) {
    music_library_open(page - 1U);
    return;
  }
  if (ui_button_update(&library_next_button, input) && !scan_pending &&
      !scan_start_failed && storage_result()->has_next &&
      page < UINT32_MAX - 1U) {
    music_library_open(page + 1U);
    return;
  }
  if (music_library_result_valid()) {
    for (size_t i = 0U; i < storage_result()->count; ++i) {
      if (ui_button_update(&library_row_buttons[i], input)) {
        music_player_open(i);
        return;
      }
    }
  } else {
    for (size_t i = 0U; i < STORAGE_PAGE_SIZE; ++i) {
      library_row_buttons[i].pressed = false;
    }
  }
}

static void music_toggle_playback(void) {
  audio_state_t state = audio_get_state();
  if (state == AUDIO_PLAYING || state == AUDIO_PAUSED) {
    command_busy = !audio_toggle_pause();
  } else if (selected_filename[0] != '\0') {
    music_request_play(selected_filename);
  }
  music_player_status_draw();
  music_player_play_draw();
}

static void music_cycle_speed(void) {
  switch (audio_get_speed()) {
  case AUDIO_SPEED_0_5X:
    audio_set_speed(AUDIO_SPEED_0_75X);
    break;
  case AUDIO_SPEED_0_75X:
    audio_set_speed(AUDIO_SPEED_1_0X);
    break;
  case AUDIO_SPEED_1_25X:
    audio_set_speed(AUDIO_SPEED_1_5X);
    break;
  case AUDIO_SPEED_1_5X:
    audio_set_speed(AUDIO_SPEED_2_0X);
    break;
  case AUDIO_SPEED_2_0X:
    audio_set_speed(AUDIO_SPEED_0_5X);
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

static void music_navigate(bool previous) {
  if (scan_pending || selected_count == 0U) {
    return;
  }
  navigation_error = false;
  if ((previous && selected_index > 0U) ||
      (!previous && selected_index + 1U < selected_count)) {
    size_t index = previous ? selected_index - 1U : selected_index + 1U;
    music_play_selection(selected_names[index], index);
    music_player_name_draw();
  } else if (selected_page == 0U && !selected_has_next) {
    size_t index = previous ? selected_count - 1U : 0U;
    music_play_selection(selected_names[index], index);
    music_player_name_draw();
  } else {
    if (previous) {
      scan_pending = selected_page == 0U ? storage_request_last()
                                         : storage_request(selected_page - 1U);
    } else if (!selected_has_next) {
      scan_pending = storage_request(0U);
    } else if (selected_page < UINT32_MAX - 1U) {
      scan_pending = storage_request(selected_page + 1U);
    } else {
      return;
    }
    navigation_pending = scan_pending;
    navigation_previous = previous;
    command_busy = !scan_pending;
  }
  music_player_status_draw();
  music_player_play_draw();
}

static void music_set_volume(int32_t value) {
  if (value < 0) {
    value = 0;
  } else if (value > (int32_t)AUDIO_MAX_VOLUME) {
    value = AUDIO_MAX_VOLUME;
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
  if (input->speaker_toggle &&
      audio_set_speaker_enabled(!audio_get_speaker_enabled()) &&
      music_view == MUSIC_VIEW_PLAYER) {
    music_speaker_draw();
  }
  if (input->previous) {
    music_navigate(true);
  }
  if (input->cycle_repeat) {
    repeat_mode = repeat_mode == REPEAT_ALL ? REPEAT_OFF : repeat_mode + 1;
    music_repeat_draw();
  }
  if (input->next) {
    music_navigate(false);
  }
  if (input->encoder_delta != 0) {
    int32_t value =
        gpio_rotary_enc_adjust(audio_get_volume(), input->encoder_delta,
                               &encoder_partial_counts, 0, AUDIO_MAX_VOLUME);
    music_set_volume(value);
  }
}

static void music_player_handle_input(const ui_input_t *input) {
  if (ui_page_back_clicked(input)) {
    music_library_open(selected_page);
    return;
  }
  if (ui_button_update(&settings_button, input)) {
    music_settings_open(&player_screen);
    return;
  } else if (ui_button_update(&player_play_button, input)) {
    music_toggle_playback();
  } else if (ui_button_update(&player_speed_button, input)) {
    music_cycle_speed();
  } else if (ui_button_update(&player_filter_button, input)) {
    music_cycle_filter();
  } else if (ui_button_update(&player_eq_button, input)) {
    music_equalizer_open(&player_screen);
    return;
  } else if (ui_button_update(&player_spectrum_button, input)) {
    music_spectrum_open(&player_screen);
    return;
  } else if (ui_button_update(&player_previous_button, input)) {
    music_navigate(true);
    return;
  } else if (ui_button_update(&player_next_button, input)) {
    music_navigate(false);
    return;
  }
  if (osKernelGetTickCount() - last_player_tick >=
      APP_MS_TO_TICKS(MUSIC_STATUS_MS)) {
    last_player_tick = osKernelGetTickCount();
    music_player_status_draw();
    music_player_play_draw();
    music_player_progress_draw();
  }
}

static void music_settings_handle_input(const ui_input_t *input) {
  if (ui_page_back_clicked(input)) {
    if (settings_return_screen == &library_screen) {
      music_library_open(page);
    } else {
      ui_show_screen(settings_return_screen);
    }
    return;
  }
  if (ui_button_update(&settings_eq_button, input)) {
    music_equalizer_open(&settings_screen);
    return;
  }
  if (ui_button_update(&settings_spectrum_button, input)) {
    music_spectrum_open(&settings_screen);
    return;
  }
  if (ui_button_update(&settings_gui_test_button, input)) {
    ui_open_gui_test(&settings_screen);
    return;
  }
  if (ui_button_update(&settings_files_button, input)) {
    uint32_t library_page =
        settings_return_screen == &library_screen ? page : selected_page;
    music_library_open(library_page);
    return;
  }
  if (ui_button_update(&settings_ble_button, input)) {
    ui_open_ble_settings(&settings_screen);
    return;
  }
  if (ui_button_update(&settings_perf_button, input)) {
    ui_open_performance(&settings_screen);
  }
}

static void music_eq_adjust(size_t band, int32_t value) {
  audio_eq_t equalizer = audio_get_eq();
  int8_t *gain = band == 0U ? &equalizer.bass
                            : (band == 1U ? &equalizer.mid : &equalizer.treble);
  if (*gain == value) {
    return;
  }
  *gain = (int8_t)value;
  if (audio_set_eq(equalizer)) {
    music_eq_band_draw(band);
  }
}

static void music_equalizer_handle_input(const ui_input_t *input) {
  if (ui_page_back_clicked(input)) {
    ui_show_screen(equalizer_return_screen);
    return;
  }
  if (ui_button_update(&equalizer_reset_button, input)) {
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
  if (result->error || result->count == 0U) {
    navigation_error = true;
    music_player_status_draw();
    return;
  }
  size_t index = navigation_previous ? result->count - 1U : 0U;
  music_play_selection(result->names[index], index);
  if (command_busy) {
    music_player_status_draw();
    return;
  }
  selected_page = result->page;
  selected_count = result->count;
  selected_has_next = result->has_next;
  memcpy(selected_names, result->names, sizeof(selected_names));
  music_player_name_draw();
  music_player_status_draw();
  music_player_play_draw();
}

void music_service(void) {
  ble_player_command_t command;
  /* Keep remote play/pause in order with an in-flight track change. */
  while (!navigation_pending && ble_player_take_command(&command)) {
    switch (command.opcode) {
    case 1U:
      if (selected_filename[0] != '\0') {
        command_busy = !audio_set_playing(true, selected_filename);
        finish_handled |= !command_busy;
      }
      break;
    case 2U:
      command_busy = !audio_set_playing(false, selected_filename);
      finish_handled |= !command_busy;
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
    case 0x13U:
      audio_set_speed((audio_speed_t)command.value[0]);
      if (music_view == MUSIC_VIEW_PLAYER) {
        music_player_speed_draw();
      }
      break;
    default:
      break;
    }
  }
  if (audio_get_state() != AUDIO_FINISHED) {
    finish_handled = false;
  } else if (!finish_handled && !scan_pending && selected_count != 0U) {
    finish_handled = true;
    if (repeat_mode == REPEAT_ONE) {
      music_request_play(selected_filename);
    } else if (repeat_mode == REPEAT_ALL) {
      music_navigate(false);
    }
  }
}

static void music_handle_storage_ready(void) {
  scan_pending = false;
  if (navigation_pending) {
    navigation_pending = false;
    music_navigation_ready(storage_result());
    if (music_view == MUSIC_VIEW_LIBRARY) {
      music_library_open(page);
    }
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

void music_open(void) { music_library_open(0U); }
