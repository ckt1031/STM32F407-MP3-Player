#include "music_internal.h"

#include "audio/audio.h"
#include "ui/button.h"
#include "ui/draw.h"
#include "ui/page.h"
#include "ui/theme.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

static const ui_rect_t equalizer_bars[3] = {
    {.x = 16U, .y = 100U, .width = 208U, .height = 16U},
    {.x = 16U, .y = 164U, .width = 208U, .height = 16U},
    {.x = 16U, .y = 228U, .width = 208U, .height = 16U},
};
static ui_button_t equalizer_reset_button = {
    .rect = {70U, 274U, 100U, 36U},
    .face = UI_THEME_PANEL,
};
static const ui_screen_t *equalizer_return_screen;

static void music_equalizer_draw(void);
static void music_equalizer_handle_input(const ui_input_t *input);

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

static void music_equalizer_draw(void) {
  ui_page_draw("Equalizer");
  for (size_t band = 0U; band < 3U; ++band) {
    music_eq_band_draw(band);
  }
  ui_button_draw(&equalizer_reset_button, "RESET FLAT", UI_THEME_TEXT);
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
      music_equalizer_draw();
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

const ui_screen_t music_equalizer_screen = {
    .draw = music_equalizer_draw,
    .handle_input = music_equalizer_handle_input,
};

void music_equalizer_open(const ui_screen_t *return_screen) {
  equalizer_return_screen = return_screen;
  ui_show_screen(&music_equalizer_screen);
}
