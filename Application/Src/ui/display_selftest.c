#include "ui/display_selftest.h"

#include "app_util.h"
#include "cmsis_os2.h"
#include "display/ili9341.h"
#include "display/xpt2046.h"
#include "main.h"
#include "ui/font8x16.h"
#include "ui/gfx.h"
#include <stdio.h>

#define SELFTEST_REFRESH_MS 100U
#define SELFTEST_HEADER_HEIGHT 32U
#define SELFTEST_BARS_HEIGHT 64U
#define SELFTEST_TEXT_TOP (SELFTEST_HEADER_HEIGHT + SELFTEST_BARS_HEIGHT)
#define SELFTEST_LINE_SPACING 18U

static uint8_t line_pixels[ILI9341_WIDTH * UI_FONT8X16_HEIGHT * 2U];

static void require_ok(HAL_StatusTypeDef status) {
  if (status != HAL_OK) {
    Error_Handler();
  }
}

static void draw_line(uint16_t y, const char *text, uint16_t foreground,
                      uint16_t background) {
  gfx_surface_t surface = {
      .pixels = line_pixels,
      .width = ILI9341_WIDTH,
      .height = UI_FONT8X16_HEIGHT,
  };
  gfx_fill(surface, background);
  gfx_text(surface, 8, 0, text, foreground, 1U);
  require_ok(ili9341_write_rgb565(0U, y, ILI9341_WIDTH, UI_FONT8X16_HEIGHT,
                                  line_pixels, sizeof(line_pixels)));
}

static void draw_static_screen(void) {
  static const uint16_t bar_colors[] = {
      ILI9341_RGB565(255, 0, 0),   ILI9341_RGB565(0, 255, 0),
      ILI9341_RGB565(0, 0, 255),   ILI9341_RGB565(255, 255, 0),
      ILI9341_RGB565(0, 255, 255), ILI9341_RGB565(255, 0, 255),
      ILI9341_RGB565(255, 255, 255), ILI9341_RGB565(96, 96, 96),
  };

  require_ok(ili9341_fill_rect(0U, 0U, ILI9341_WIDTH, ILI9341_HEIGHT,
                               ILI9341_RGB565(0, 0, 0)));
  require_ok(ili9341_fill_rect(0U, 0U, ILI9341_WIDTH, SELFTEST_HEADER_HEIGHT,
                               ILI9341_RGB565(0, 48, 112)));
  draw_line(0U, "ILI9341 DISPLAY TEST", ILI9341_RGB565(255, 255, 0),
            ILI9341_RGB565(0, 48, 112));

  for (size_t i = 0; i < APP_ARRAY_COUNT(bar_colors); ++i) {
    require_ok(ili9341_fill_rect((uint16_t)(i * 30U), SELFTEST_HEADER_HEIGHT,
                                 30U, SELFTEST_BARS_HEIGHT, bar_colors[i]));
  }

  draw_line(SELFTEST_TEXT_TOP, "XPT2046 LIVE DATA",
            ILI9341_RGB565(0, 255, 0), ILI9341_RGB565(24, 24, 24));
}

static void draw_sample(const xpt2046_sample_t *sample) {
  char text[32];
  static const uint16_t background = ILI9341_RGB565(0, 0, 0);
  static const uint16_t foreground = ILI9341_RGB565(220, 220, 220);
  uint16_t y = SELFTEST_TEXT_TOP + SELFTEST_LINE_SPACING;

  snprintf(text, sizeof(text), "RAW X:%4u Y:%4u", (unsigned)sample->raw_x,
           (unsigned)sample->raw_y);
  draw_line(y, text, foreground, background);
  y += SELFTEST_LINE_SPACING;

  snprintf(text, sizeof(text), "FILTER X:%4u Y:%4u",
           (unsigned)sample->filtered_x, (unsigned)sample->filtered_y);
  draw_line(y, text, foreground, background);
  y += SELFTEST_LINE_SPACING;

  snprintf(text, sizeof(text), "PIXEL X:%3d Y:%3d", (int)sample->x,
           (int)sample->y);
  draw_line(y, text, foreground, background);
  y += SELFTEST_LINE_SPACING;

  snprintf(text, sizeof(text), "IRQ:%s PEN:%s",
           sample->irq_active ? "LOW " : "HIGH",
           sample->pressed ? "DOWN" : "UP  ");
  draw_line(y, text, sample->pressed ? ILI9341_RGB565(255, 220, 0)
                                     : foreground,
            background);
  y += SELFTEST_LINE_SPACING;

  draw_line(y, sample->sampled ? "LAST TOUCH RETAINED" : "TOUCH THE PANEL",
            ILI9341_RGB565(128, 200, 255), background);
}

_Noreturn void display_selftest_run(void) {
  xpt2046_sample_t sample = {0};

  draw_static_screen();
  draw_sample(&sample);
  for (;;) {
    require_ok(xpt2046_poll(&sample));
    draw_sample(&sample);
    osDelay(APP_MS_TO_TICKS(SELFTEST_REFRESH_MS));
  }
}
