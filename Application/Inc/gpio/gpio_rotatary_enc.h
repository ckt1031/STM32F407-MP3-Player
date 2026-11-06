#ifndef GPIO_ROTATARY_ENC_H
#define GPIO_ROTATARY_ENC_H

#include "stm32f4xx_hal.h"
#include <stdint.h>

/* UI thread flag 4 signals that the TIM4 counter may have changed. */
#define GPIO_ROTATARY_ENC_FLAG (1U << 4)

HAL_StatusTypeDef gpio_rotatary_enc_init(void);
/* The UI task owns the snapshot and reads; reads must be less than 32768 net
 * counts apart to distinguish the direction across the 16-bit counter wrap. */
void gpio_rotatary_enc_snapshot(void);
int32_t gpio_rotatary_enc_read_delta(void);

/* Apply encoder movement to a value, clamping it to the inclusive limits.
 * value: current value, within min..max.
 * delta: signed counter movement returned by gpio_rotatary_enc_read_delta().
 * partial_counts: caller-owned partial quadrature cycle; initialize to zero
 *   and reset when starting a new interaction.
 * min, max: inclusive lower and upper limits.
 * Returns the adjusted value. Outward movement at either limit is discarded. */
int32_t gpio_rotatary_enc_adjust(int32_t value, int32_t delta,
                                 int32_t *partial_counts, int32_t min,
                                 int32_t max);

#endif
