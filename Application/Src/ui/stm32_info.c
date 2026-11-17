#include "ui/stm32_info.h"

#include "FreeRTOS.h"
#include "cmsis_os2.h"
#include "display/ili9341.h"
#include "main.h"
#include "stm32f4xx_hal.h"
#include "task.h"
#include "ui/draw.h"
#include "ui/home.h"
#include "ui/page.h"
#include "ui/screen.h"
#include "ui/theme.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define INFO_ROW_COUNT 10U
#define INFO_ROW_X 8U
#define INFO_ROW_WIDTH 224U
#define INFO_NAME_WIDTH 116U
#define INFO_VALUE_WIDTH 108U
#define INFO_FIRST_Y 64U
#define INFO_ROW_STEP 20U

static const char *const info_names[INFO_ROW_COUNT] = {
    "CPU clock", "Device ID", "Revision ID", "STM32 HAL", "FreeRTOS",
    "Native UI", "FPU",       "Uptime",    "RTOS heap",  "Draw buffer",
};
static const ui_rect_t reboot_rect = {
    .x = 40U,
    .y = 270U,
    .width = 160U,
    .height = 36U,
};
static char info_values[INFO_ROW_COUNT][24];
static uint32_t last_info_tick;

static void info_value_draw(size_t index) {
  ui_draw_text(INFO_ROW_X + INFO_NAME_WIDTH,
               (uint16_t)(INFO_FIRST_Y + index * INFO_ROW_STEP),
               INFO_VALUE_WIDTH, info_values[index], UI_THEME_TEXT,
               UI_THEME_BACKGROUND, UI_ALIGN_RIGHT);
}

static void info_value_update(size_t index, const char *text) {
  if (strcmp(info_values[index], text) == 0) {
    return;
  }
  snprintf(info_values[index], sizeof(info_values[index]), "%s", text);
  info_value_draw(index);
}

static void info_refresh(void) {
  char text[24];
  uint32_t hal_version = HAL_GetHalVersion();
  uint32_t seconds = osKernelGetTickCount() / osKernelGetTickFreq();
  size_t rtos_used = configTOTAL_HEAP_SIZE - xPortGetFreeHeapSize();

  snprintf(text, sizeof(text), "%lu MHz",
           (unsigned long)(SystemCoreClock / 1000000U));
  info_value_update(0U, text);
  snprintf(text, sizeof(text), "0x%03lX", (unsigned long)HAL_GetDEVID());
  info_value_update(1U, text);
  snprintf(text, sizeof(text), "0x%04lX", (unsigned long)HAL_GetREVID());
  info_value_update(2U, text);
  snprintf(text, sizeof(text), "%lu.%lu.%lu",
           (unsigned long)((hal_version >> 24) & 0xffU),
           (unsigned long)((hal_version >> 16) & 0xffU),
           (unsigned long)((hal_version >> 8) & 0xffU));
  info_value_update(3U, text);
  info_value_update(4U, tskKERNEL_VERSION_NUMBER);
  info_value_update(5U, "Native");
  info_value_update(6U, __FPU_USED ? "Enabled" : "Disabled");
  snprintf(text, sizeof(text), "%lu:%02lu:%02lu",
           (unsigned long)(seconds / 3600U),
           (unsigned long)((seconds / 60U) % 60U),
           (unsigned long)(seconds % 60U));
  info_value_update(7U, text);
  snprintf(text, sizeof(text), "%lu/%lu KiB", (unsigned long)(rtos_used / 1024U),
           (unsigned long)(configTOTAL_HEAP_SIZE / 1024U));
  info_value_update(8U, text);
  info_value_update(9U, "3840 B");
  last_info_tick = osKernelGetTickCount();
}

static void stm32_info_draw(void) {
  ui_page_draw("STM32 Info");
  for (size_t i = 0U; i < INFO_ROW_COUNT; ++i) {
    uint16_t y = (uint16_t)(INFO_FIRST_Y + i * INFO_ROW_STEP);
    ui_draw_text(INFO_ROW_X, y, INFO_NAME_WIDTH, info_names[i],
                 UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
    info_value_draw(i);
  }
  ui_draw_fill(reboot_rect.x, reboot_rect.y, reboot_rect.width,
               reboot_rect.height, UI_THEME_PANEL);
  ui_draw_border(reboot_rect.x, reboot_rect.y, reboot_rect.width,
                 reboot_rect.height, 2U, UI_THEME_BORDER);
  ui_draw_text(reboot_rect.x, (uint16_t)(reboot_rect.y + 10U),
               reboot_rect.width, "REBOOT STM32", UI_THEME_TEXT,
               UI_THEME_PANEL, UI_ALIGN_CENTER);
  info_refresh();
}

static void stm32_info_handle_input(const ui_input_t *input) {
  if (ui_page_back_pressed(input)) {
    ui_set_screen(&home_screen);
    return;
  }
  if (ui_input_hit(input, reboot_rect)) {
    NVIC_SystemReset();
  }
  if (osKernelGetTickCount() - last_info_tick >= osKernelGetTickFreq()) {
    info_refresh();
  }
}

static const ui_screen_t stm32_info_screen = {
    .draw = stm32_info_draw,
    .handle_input = stm32_info_handle_input,
};

void ui_open_stm32_info(void) {
  memset(info_values, 0, sizeof(info_values));
  last_info_tick = 0U;
  ui_set_screen(&stm32_info_screen);
}
