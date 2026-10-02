#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565
/* The ILI9341 driver uses LVGL's shared MIPI LCD command layer. */
#define LV_USE_GENERIC_MIPI 1
#define LV_USE_ILI9341 1

// Set memory size to 32KB
#define LV_MEM_SIZE (32U * 1024U)

// https://lvgl.io/docs/open/integration/rtos/freertos
#define LV_USE_OS LV_OS_FREERTOS

#endif
