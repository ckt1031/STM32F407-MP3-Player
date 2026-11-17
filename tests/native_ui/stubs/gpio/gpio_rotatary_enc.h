#ifndef TEST_GPIO_ROTATARY_ENC_H
#define TEST_GPIO_ROTATARY_ENC_H

#include <stdint.h>

void gpio_rotatary_enc_snapshot(void);
int32_t gpio_rotatary_enc_adjust(int32_t value, int32_t delta,
                                 int32_t *partial_counts, int32_t min,
                                 int32_t max);

#endif
