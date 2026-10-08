#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565
/* The ILI9341 driver uses LVGL's shared MIPI LCD command layer. */
#define LV_USE_GENERIC_MIPI 1
#define LV_USE_ILI9341 1

// LVGL heap lives in CCMRAM (CPU-only, no DMA) to preserve main SRAM for
// DMA buffers and the FreeRTOS heap. The startup code does not zero CCMRAM,
// but the TLSF pool is fully initialized by lv_mem_init(), so this is safe.
#define LV_MEM_SIZE (16U * 1024U)
#define LV_ATTRIBUTE_LARGE_RAM_ARRAY                                           \
  __attribute__((section(".ccmram"), aligned(8)))

// https://lvgl.io/docs/open/integration/rtos/freertos
#define LV_USE_OS LV_OS_FREERTOS

#endif
