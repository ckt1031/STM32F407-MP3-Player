#include "ui/performance.h"

#include "audio/audio_perf.h"
#include "ui/draw.h"
#include "ui/page.h"
#include "ui/theme.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define PERF_PANEL_X 8U
#define PERF_PANEL_WIDTH 224U
#define PERF_SUMMARY_Y 64U
#define PERF_SUMMARY_HEIGHT 48U
#define PERF_TABLE_Y 120U
#define PERF_TABLE_HEIGHT 184U
#define PERF_TABLE_HEADER_HEIGHT 24U
#define PERF_ROW_TOP (PERF_TABLE_Y + PERF_TABLE_HEADER_HEIGHT)
#define PERF_ROW_HEIGHT 32U
#define PERF_STAGE_X 12U
#define PERF_STAGE_WIDTH 64U
#define PERF_CYCLES_X 81U
#define PERF_CYCLES_WIDTH 48U
#define PERF_TIME_X 134U
#define PERF_TIME_WIDTH 48U
#define PERF_HALF_X 187U
#define PERF_HALF_WIDTH 40U
#define PERF_VALUE_OFFSET 8U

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
  if (cycles >= 10000000U) {
    snprintf(text, size, "%luM", (unsigned long)(cycles / 1000000U));
  } else if (cycles >= 1000000U) {
    snprintf(text, size, "%lu.%01luM", (unsigned long)(cycles / 1000000U),
             (unsigned long)((cycles % 1000000U) / 100000U));
  } else {
    snprintf(text, size, "%lu.%01luk", (unsigned long)(cycles / 1000U),
             (unsigned long)((cycles % 1000U) / 100U));
  }
}

static void milliseconds_format(char *text, size_t size, uint32_t tenths) {
  if (tenths >= 1000U) {
    snprintf(text, size, "%lums", (unsigned long)(tenths / 10U));
  } else {
    snprintf(text, size, "%lu.%01lums", (unsigned long)(tenths / 10U),
             (unsigned long)(tenths % 10U));
  }
}

static void cpu_format(char *text, size_t size, uint32_t tenths) {
  if (tenths >= 1000U) {
    snprintf(text, size, "%lu%%", (unsigned long)(tenths / 10U));
  } else {
    snprintf(text, size, "%lu.%01lu%%", (unsigned long)(tenths / 10U),
             (unsigned long)(tenths % 10U));
  }
}

static void performance_summary_draw(void) {
  char cycles[16];
  char time[16];
  char cpu[16];
  char line[24];
  const uint32_t window_tenths = (snapshot.window_ms + 50U) / 100U;
  const uint32_t half_budget_tenths =
      milliseconds_x10(snapshot.half_cycle_budget);

  ui_draw_fill(PERF_PANEL_X, PERF_SUMMARY_Y, PERF_PANEL_WIDTH,
               PERF_SUMMARY_HEIGHT, UI_THEME_PANEL);
  ui_draw_fill(PERF_PANEL_X, PERF_SUMMARY_Y, 3U, PERF_SUMMARY_HEIGHT,
               UI_THEME_ACCENT);
  ui_draw_fill(120U, 70U, 1U, 36U, UI_THEME_BUTTON_BORDER);

  ui_draw_text(16U, 66U, 48U, "WINDOW", UI_THEME_MUTED, UI_THEME_PANEL,
               UI_ALIGN_LEFT);
  snprintf(line, sizeof(line), "%lu.%01lus",
           (unsigned long)(window_tenths / 10U),
           (unsigned long)(window_tenths % 10U));
  ui_draw_text(64U, 66U, 48U, line, UI_THEME_TEXT, UI_THEME_PANEL,
               UI_ALIGN_RIGHT);

  ui_draw_text(124U, 66U, 48U, "BUDGET", UI_THEME_MUTED, UI_THEME_PANEL,
               UI_ALIGN_LEFT);
  milliseconds_format(time, sizeof(time), half_budget_tenths);
  ui_draw_text(176U, 66U, 48U, time, UI_THEME_TEXT, UI_THEME_PANEL,
               UI_ALIGN_RIGHT);

  ui_draw_text(16U, 88U, 32U, "HALF", UI_THEME_MUTED, UI_THEME_PANEL,
               UI_ALIGN_LEFT);
  if (snapshot.half_count == 0U || snapshot.half_cycle_budget == 0U) {
    ui_draw_text(48U, 88U, 56U, "--", UI_THEME_MUTED, UI_THEME_PANEL,
                 UI_ALIGN_RIGHT);
    ui_draw_text(104U, 88U, 48U, "--", UI_THEME_MUTED, UI_THEME_PANEL,
                 UI_ALIGN_RIGHT);
    ui_draw_text(160U, 88U, 24U, "CPU", UI_THEME_MUTED, UI_THEME_PANEL,
                 UI_ALIGN_LEFT);
    ui_draw_text(184U, 88U, 44U, "--", UI_THEME_MUTED, UI_THEME_PANEL,
                 UI_ALIGN_RIGHT);
    return;
  }

  const uint32_t average_cycles = snapshot.half_cycles / snapshot.half_count;
  cycles_format(cycles, sizeof(cycles), average_cycles);
  milliseconds_format(time, sizeof(time), milliseconds_x10(average_cycles));

  ui_draw_text(48U, 88U, 48U, cycles, UI_THEME_TEXT, UI_THEME_PANEL,
               UI_ALIGN_RIGHT);
  ui_draw_text(104U, 88U, 48U, time, UI_THEME_TEXT, UI_THEME_PANEL,
               UI_ALIGN_RIGHT);
  ui_draw_text(160U, 88U, 24U, "CPU", UI_THEME_MUTED, UI_THEME_PANEL,
               UI_ALIGN_LEFT);

  cpu_format(cpu, sizeof(cpu),
             half_cpu_x10(snapshot.half_cycles, snapshot.half_count,
                          snapshot.half_cycle_budget));
  ui_draw_text(184U, 88U, 44U, cpu, UI_THEME_FOCUS, UI_THEME_PANEL,
               UI_ALIGN_RIGHT);
}

static void performance_table_draw(void) {
  ui_draw_fill(PERF_PANEL_X, PERF_TABLE_Y, PERF_PANEL_WIDTH, PERF_TABLE_HEIGHT,
               UI_THEME_PANEL);
  ui_draw_fill(PERF_PANEL_X, PERF_TABLE_Y + 22U, PERF_PANEL_WIDTH, 2U,
               UI_THEME_ACCENT);

  ui_draw_text(PERF_STAGE_X, 124U, PERF_STAGE_WIDTH, "STAGE", UI_THEME_MUTED,
               UI_THEME_PANEL, UI_ALIGN_LEFT);
  ui_draw_text(PERF_CYCLES_X, 124U, PERF_CYCLES_WIDTH, "CYCLES", UI_THEME_MUTED,
               UI_THEME_PANEL, UI_ALIGN_RIGHT);
  ui_draw_text(PERF_TIME_X, 124U, PERF_TIME_WIDTH, "TIME", UI_THEME_MUTED,
               UI_THEME_PANEL, UI_ALIGN_RIGHT);
  ui_draw_text(PERF_HALF_X, 124U, PERF_HALF_WIDTH, "HALF%", UI_THEME_MUTED,
               UI_THEME_PANEL, UI_ALIGN_RIGHT);

  for (size_t stage = 0U; stage < AUDIO_PERF_STAGE_COUNT; ++stage) {
    const uint16_t y = (uint16_t)(PERF_ROW_TOP + stage * PERF_ROW_HEIGHT);
    if (stage > 0U) {
      ui_draw_fill(PERF_PANEL_X, (uint16_t)(y - 1U), PERF_PANEL_WIDTH, 1U,
                   UI_THEME_BUTTON_BORDER);
    }
    ui_draw_text(PERF_STAGE_X, (uint16_t)(y + PERF_VALUE_OFFSET),
                 PERF_STAGE_WIDTH, stage_names[stage], UI_THEME_ACCENT,
                 UI_THEME_PANEL, UI_ALIGN_LEFT);
  }
}

static void performance_values_draw(void) {
  char cycles[16];
  char time[16];
  char cpu[16];
  performance_summary_draw();

  for (size_t stage = 0U; stage < AUDIO_PERF_STAGE_COUNT; ++stage) {
    const uint16_t y =
        (uint16_t)(PERF_ROW_TOP + stage * PERF_ROW_HEIGHT + PERF_VALUE_OFFSET);
    cycles_format(cycles, sizeof(cycles), snapshot.cycles[stage]);
    milliseconds_format(time, sizeof(time),
                        milliseconds_x10(snapshot.cycles[stage]));

    ui_draw_text(PERF_CYCLES_X, y, PERF_CYCLES_WIDTH, cycles, UI_THEME_TEXT,
                 UI_THEME_PANEL, UI_ALIGN_RIGHT);
    ui_draw_text(PERF_TIME_X, y, PERF_TIME_WIDTH, time, UI_THEME_TEXT,
                 UI_THEME_PANEL, UI_ALIGN_RIGHT);

    if (snapshot.half_count == 0U || snapshot.half_cycle_budget == 0U) {
      ui_draw_text(PERF_HALF_X, y, PERF_HALF_WIDTH, "--", UI_THEME_MUTED,
                   UI_THEME_PANEL, UI_ALIGN_RIGHT);
    } else {
      cpu_format(cpu, sizeof(cpu),
                 half_cpu_x10(snapshot.cycles[stage], snapshot.half_count,
                              snapshot.half_cycle_budget));
      ui_draw_text(PERF_HALF_X, y, PERF_HALF_WIDTH, cpu, UI_THEME_FOCUS,
                   UI_THEME_PANEL, UI_ALIGN_RIGHT);
    }
  }
}

static performance_view_t performance_view(void) {
  if (!snapshot_valid) {
    return PERFORMANCE_VIEW_EMPTY;
  }
  return snapshot.window_ms == 0U ? PERFORMANCE_VIEW_MEASURING
                                  : PERFORMANCE_VIEW_VALUES;
}

static void performance_status_draw(const char *title, const char *detail) {
  ui_draw_fill(24U, 136U, 192U, 72U, UI_THEME_PANEL);
  ui_draw_fill(24U, 136U, 192U, 2U, UI_THEME_ACCENT);
  ui_draw_text(32U, 150U, 176U, title, UI_THEME_TEXT, UI_THEME_PANEL,
               UI_ALIGN_CENTER);
  ui_draw_text(32U, 176U, 176U, detail, UI_THEME_MUTED, UI_THEME_PANEL,
               UI_ALIGN_CENTER);
}

static void performance_content_draw(void) {
  const performance_view_t view = performance_view();
  if (view == PERFORMANCE_VIEW_EMPTY) {
    performance_status_draw("PLAY A TRACK", "WAITING FOR DATA");
    return;
  }
  if (view == PERFORMANCE_VIEW_MEASURING) {
    performance_status_draw("MEASURING...", "1 SECOND WINDOW");
    return;
  }
  performance_table_draw();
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
