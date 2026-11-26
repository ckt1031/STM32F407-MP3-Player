#include "music_internal.h"

#include "ui/ble_settings.h"
#include "ui/button.h"
#include "ui/draw.h"
#include "ui/gui_test.h"
#include "ui/page.h"
#include "ui/performance.h"
#include "ui/theme.h"

#define SETTINGS_BUTTON_WIDTH 104U
#define SETTINGS_BUTTON_HEIGHT 52U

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
static ui_button_t settings_ble_button = {
    .rect = {12U, 248U, SETTINGS_BUTTON_WIDTH, SETTINGS_BUTTON_HEIGHT},
    .face = UI_THEME_PANEL,
};
static ui_button_t settings_perf_button = {
    .rect = {124U, 248U, SETTINGS_BUTTON_WIDTH, SETTINGS_BUTTON_HEIGHT},
    .face = UI_THEME_PANEL,
};
static const ui_screen_t *settings_return_screen;

static const ui_screen_t settings_screen;
static void music_settings_draw(void);
static void music_settings_handle_input(const ui_input_t *input);

void music_settings_button_draw(void) {
  ui_button_draw_frame(&settings_button);
  uint16_t x = settings_button.rect.x + 9U;
  uint16_t y = settings_button.rect.y + 11U;
  for (uint16_t bar = 0U; bar < 3U; ++bar) {
    ui_draw_fill(x, (uint16_t)(y + bar * 7U), 18U, 3U, UI_THEME_TEXT);
  }
}

bool music_settings_button_update(const ui_input_t *input) {
  return ui_button_update(&settings_button, input);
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
  ui_draw_text(12U, 228U, SETTINGS_BUTTON_WIDTH, "CONNECTIVITY", UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  ui_button_draw(&settings_ble_button, "BLE", UI_THEME_TEXT);
  ui_draw_text(124U, 228U, SETTINGS_BUTTON_WIDTH, "DIAGNOSTICS", UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  ui_button_draw(&settings_perf_button, "PERFORMANCE", UI_THEME_TEXT);
}

static void music_settings_handle_input(const ui_input_t *input) {
  if (ui_page_back_clicked(input)) {
    if (settings_return_screen == &music_library_screen) {
      music_library_open(music_state.page);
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
  if (ui_button_update(&settings_ble_button, input)) {
    ui_open_ble_settings(&settings_screen);
    return;
  }
  if (ui_button_update(&settings_perf_button, input)) {
    ui_open_performance(&settings_screen);
  }
}

static const ui_screen_t settings_screen = {
    .draw = music_settings_draw,
    .handle_input = music_settings_handle_input,
};

void music_settings_open(const ui_screen_t *return_screen) {
  settings_return_screen = return_screen;
  ui_show_screen(&settings_screen);
}
