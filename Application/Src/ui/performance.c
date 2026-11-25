#include "ui/performance.h"

#include "audio/audio_perf.h"
#include "display/ili9341.h"
#include "ui/draw.h"
#include "ui/page.h"
#include "ui/theme.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define PERF_TEXT_X 8U
#define PERF_TEXT_WIDTH 224U
#define PERF_WINDOW_Y 64U
#define PERF_HALF_Y 84U
#define PERF_COLUMN_Y 104U
#define PERF_STAGE_TOP 120U
#define PERF_STAGE_STEP 36U
#define PERF_VALUE_OFFSET 18U

static const char *const stage_names[AUDIO_PERF_STAGE_COUNT] = {
    "DECODE", "DSP", "SD READ", "PCM COPY", "SPECTRUM",
};
static const ui_screen_t *performance_return_screen;
static audio_perf_snapshot_t snapshot;
static bool snapshot_valid;

typedef enum {
  PERFORMANCE_VIEW_EMPTY,
  PERFORMANCE_VIEW_MEASURING,
  PERFORMANCE_VIEW_VALUES,
} performance_view_t;

static performance_view_t displayed_view;

static uint32_t milliseconds_x10(uint32_t cycles) {
  return (uint32_t)(((uint64_t)cycles * 10000U) / SystemCoreClock);
}

static uint32_t half_cpu_x10(uint32_t cycles, uint32_t half_count,
                             uint32_t half_cycle_budget) {
  if (half_count == 0U || half_cycle_budget == 0U) {
    return 0U;
  }
  return (uint32_t)(((uint64_t)cycles * 1000U) /
                    ((uint64_t)half_count * half_cycle_budget));
}

static void cycles_format(char *text, size_t size, uint32_t cycles) {
  if (cycles >= 1000000U) {
    snprintf(text, size, "%lu.%01luMcy", (unsigned long)(cycles / 1000000U),
             (unsigned long)((cycles % 1000000U) / 100000U));
  } else {
    snprintf(text, size, "%lu.%01lukcy", (unsigned long)(cycles / 1000U),
             (unsigned long)((cycles % 1000U) / 100U));
  }
}

static void performance_labels_draw(void) {
  ui_draw_text(PERF_TEXT_X, PERF_COLUMN_Y, PERF_TEXT_WIDTH, "CYCLES  TIME  HALF%",
               UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_LEFT);

  for (size_t stage = 0U; stage < AUDIO_PERF_STAGE_COUNT; ++stage) {
    const uint16_t y = (uint16_t)(PERF_STAGE_TOP + stage * PERF_STAGE_STEP);
    ui_draw_text(PERF_TEXT_X, y, PERF_TEXT_WIDTH, stage_names[stage],
                 UI_THEME_ACCENT, UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  }
}

static void performance_half_draw(void) {
  char line[48];
  if (snapshot.half_count == 0U) {
    ui_draw_text(PERF_TEXT_X, PERF_HALF_Y, PERF_TEXT_WIDTH, "HALF --",
                 UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
    return;
  }

  const uint32_t average_cycles = snapshot.half_cycles / snapshot.half_count;
  char cycles[16];
  cycles_format(cycles, sizeof(cycles), average_cycles);
  const uint32_t milliseconds = milliseconds_x10(average_cycles);
  const uint32_t half_cpu =
      half_cpu_x10(snapshot.half_cycles, snapshot.half_count,
                   snapshot.half_cycle_budget);
  snprintf(line, sizeof(line), "HALF %s %lu.%01lums %lu.%01lu%%", cycles,
           (unsigned long)(milliseconds / 10U),
           (unsigned long)(milliseconds % 10U), (unsigned long)(half_cpu / 10U),
           (unsigned long)(half_cpu % 10U));
  ui_draw_text(PERF_TEXT_X, PERF_HALF_Y, PERF_TEXT_WIDTH, line,
               UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
}

static void performance_values_draw(void) {
  char line[48];
  const uint32_t window_tenths = (snapshot.window_ms + 50U) / 100U;
  const uint32_t half_budget_tenths =
      milliseconds_x10(snapshot.half_cycle_budget);
  snprintf(line, sizeof(line), "WINDOW %lu.%01lus  BUDGET %lu.%01lums",
           (unsigned long)(window_tenths / 10U),
           (unsigned long)(window_tenths % 10U),
           (unsigned long)(half_budget_tenths / 10U),
           (unsigned long)(half_budget_tenths % 10U));
  ui_draw_text(PERF_TEXT_X, PERF_WINDOW_Y, PERF_TEXT_WIDTH, line,
               UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  performance_half_draw();

  for (size_t stage = 0U; stage < AUDIO_PERF_STAGE_COUNT; ++stage) {
    const uint16_t y = (uint16_t)(PERF_STAGE_TOP + stage * PERF_STAGE_STEP);
    char cycles[16];
    cycles_format(cycles, sizeof(cycles), snapshot.cycles[stage]);
    const uint32_t milliseconds = milliseconds_x10(snapshot.cycles[stage]);
    const uint32_t half_cpu =
        half_cpu_x10(snapshot.cycles[stage], snapshot.half_count,
                     snapshot.half_cycle_budget);
    snprintf(line, sizeof(line), "%s %lu.%01lums %lu.%01lu%%", cycles,
             (unsigned long)(milliseconds / 10U),
             (unsigned long)(milliseconds % 10U),
             (unsigned long)(half_cpu / 10U), (unsigned long)(half_cpu % 10U));
    ui_draw_text(PERF_TEXT_X, (uint16_t)(y + PERF_VALUE_OFFSET), PERF_TEXT_WIDTH,
                 line, UI_THEME_TEXT, UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  }
}

static performance_view_t performance_view(void) {
  if (!snapshot_valid) {
    return PERFORMANCE_VIEW_EMPTY;
  }
  return snapshot.window_ms == 0U ? PERFORMANCE_VIEW_MEASURING
                                  : PERFORMANCE_VIEW_VALUES;
}

static void performance_content_draw(void) {
  const performance_view_t view = performance_view();
  if (!snapshot_valid) {
    ui_draw_text(0U, 120U, ILI9341_WIDTH, "PLAY A TRACK", UI_THEME_TEXT,
                 UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
    ui_draw_text(0U, 144U, ILI9341_WIDTH, "WAITING FOR DATA", UI_THEME_MUTED,
                 UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
    return;
  }
  if (view == PERFORMANCE_VIEW_MEASURING) {
    ui_draw_text(0U, 120U, ILI9341_WIDTH, "MEASURING...", UI_THEME_TEXT,
                 UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
    ui_draw_text(0U, 144U, ILI9341_WIDTH, "1 SECOND WINDOW", UI_THEME_MUTED,
                 UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
    return;
  }
  performance_labels_draw();
  performance_values_draw();
}

static void performance_draw(void) {
  ui_page_draw("Audio Timing");
  performance_content_draw();
  displayed_view = performance_view();
}

static void performance_handle_input(const ui_input_t *input) {
  if (ui_page_back_clicked(input)) {
    ui_show_screen(performance_return_screen);
    return;
  }

  audio_perf_snapshot_t latest;
  if (audio_perf_read(&latest)) {
    snapshot = latest;
    snapshot_valid = true;
    const performance_view_t view = performance_view();
    if (view != displayed_view) {
      performance_draw();
    } else if (view == PERFORMANCE_VIEW_VALUES) {
      performance_values_draw();
    }
  }
}

static const ui_screen_t performance_screen = {
    .draw = performance_draw,
    .handle_input = performance_handle_input,
};

void ui_open_performance(const ui_screen_t *parent) {
  performance_return_screen = parent;
  audio_perf_snapshot_t latest;
  if (audio_perf_read(&latest)) {
    snapshot = latest;
    snapshot_valid = true;
  }
  ui_show_screen(&performance_screen);
}
