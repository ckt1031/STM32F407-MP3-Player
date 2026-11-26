#include "music_internal.h"

#include "app_util.h"
#include "audio/audio.h"
#include "audio/audio_spectrum.h"
#include "cmsis_os2.h"
#include "display/ili9341.h"
#include "ui/draw.h"
#include "ui/page.h"
#include "ui/theme.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SPECTRUM_PLOT_X 8U
#define SPECTRUM_PLOT_Y 88U
#define SPECTRUM_PLOT_WIDTH 224U
#define SPECTRUM_PLOT_HEIGHT AUDIO_SPECTRUM_MAX_HEIGHT
#define SPECTRUM_BAR_WIDTH 4U
#define SPECTRUM_BAR_STEP 7U
#define SPECTRUM_TIMING_MS 1000U

static uint8_t spectrum_drawn_height[AUDIO_SPECTRUM_BAR_COUNT];
static audio_spectrum_frame_t spectrum_frame;
static bool spectrum_frame_valid;
static uint32_t spectrum_timing_tick;
static bool spectrum_timing_valid;
static const ui_screen_t *spectrum_return_screen;

static void music_spectrum_draw(void);
static void music_spectrum_handle_input(const ui_input_t *input);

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
                   (uint16_t)(height - previous), ILI9341_RGB565(115, 250, 173));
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

static const ui_screen_t spectrum_screen = {
    .draw = music_spectrum_draw,
    .handle_input = music_spectrum_handle_input,
};

void music_spectrum_open(const ui_screen_t *return_screen) {
  spectrum_return_screen = return_screen;
  ui_show_screen(&spectrum_screen);
}
