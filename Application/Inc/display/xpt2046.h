#ifndef DISPLAY_XPT2046_H
#define DISPLAY_XPT2046_H

#include "stm32f4xx_hal.h"
#include <stdbool.h>
#include <stdint.h>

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
HAL_StatusTypeDef xpt2046_poll(xpt2046_sample_t *sample);

#endif
