#ifndef DISPLAY_XPT2046_H
#define DISPLAY_XPT2046_H

#include "cmsis_os2.h"
#include "stm32f4xx_hal.h"
#include <stdbool.h>
#include <stdint.h>

/* UI thread flag set by either edge of the active-low touch IRQ. */
#define TOUCH_IRQ_FLAG (1U << 8)

typedef struct {
  uint16_t raw_x;
  uint16_t raw_y;
  uint16_t filtered_x;
  uint16_t filtered_y;
  int16_t x;
  int16_t y;
  bool sampled;
  bool pressed;
  bool irq_active;
} xpt2046_sample_t;

void xpt2046_init(void);
/* Publish the UI task handle so the touch EXTI can wake it. */
void xpt2046_set_task(osThreadId_t task);
/* Called from the HAL EXTI callback; only signals the UI task. */
void xpt2046_irq_handler(void);
HAL_StatusTypeDef xpt2046_poll(xpt2046_sample_t *sample);

#endif
