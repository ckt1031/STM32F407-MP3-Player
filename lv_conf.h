#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565
/* The ILI9341 driver uses LVGL's shared MIPI LCD command layer. */
#define LV_USE_GENERIC_MIPI 1
#define LV_USE_ILI9341 1

// LVGL heap lives in CCMRAM (CPU-only, no DMA) to preserve main SRAM for
// DMA buffers and the FreeRTOS heap. The startup code does not zero CCMRAM,
// but the TLSF pool is fully initialized by lv_mem_init(), so this is safe.
#define LV_MEM_SIZE (48U * 1024U)
#define LV_ATTRIBUTE_LARGE_RAM_ARRAY                                           \
  __attribute__((section(".ccmram"), aligned(8)))

// All LVGL access is confined to the UI task. Do not enable an LVGL OS here:
// that adds a separate software-rendering task and synchronization to every
// draw, which is unnecessary for this single-task display.
#define LV_USE_OS LV_OS_NONE

#define LV_THEME_DEFAULT_TRANSITION_TIME 0
#define LV_THEME_DEFAULT_GROW 0

/* Display and input-device periods are set in lcd.c. */
#define LV_USE_LOG 0
#define LV_USE_ASSERT 0
#define LV_USE_CANVAS 0

#endif
