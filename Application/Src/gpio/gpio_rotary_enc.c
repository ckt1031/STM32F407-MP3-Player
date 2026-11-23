#include "gpio/gpio_rotary_enc.h"

#include "app_tasks.h"

extern TIM_HandleTypeDef htim4;

/**
 * TIM channel natively to debouncing for E11 Rotary
 */

// MAX: 65535, MIN: 0
static uint16_t previous_count;

/* One step per quadrature cycle; check against the module's detents. */
#define ENCODER_COUNTS_PER_STEP 4

HAL_StatusTypeDef gpio_rotary_enc_init(void) {
  return HAL_TIM_Encoder_Start_IT(&htim4, TIM_CHANNEL_ALL);
}

void gpio_rotary_enc_snapshot(void) {
  previous_count = (uint16_t)__HAL_TIM_GET_COUNTER(&htim4);
}

int32_t gpio_rotary_enc_read_delta(void) {
  /* The encoder sends two digital signals to TIM4: A on CH1 (PB6) and B on
   * CH2 (PB7).
   *
   * As the shaft turns, their levels follow a quadrature sequence, for example
   * AB: 00 -> 01 -> 11 -> 10 -> 00.
   *
   * Turning the other way reverses the sequence.
   *
   * TIM4's encoder mode observes transitions on both inputs and uses
   * the other input's level to choose whether to count up or down.
   *
   * The CPU reads that hardware counter, not the pins directly. The difference
   * is net movement since the previous read or snapshot; correct for 16-bit
   * wrap if reads are less than 32768 counts apart. */

  uint16_t count = (uint16_t)__HAL_TIM_GET_COUNTER(&htim4);
  int32_t delta = (int32_t)count - previous_count;
  previous_count = count;

  if (delta > INT16_MAX) {
    delta -= 65536;
  } else if (delta < INT16_MIN) {
    delta += 65536;
  }

  return delta;
}

int32_t gpio_rotary_enc_adjust(int32_t value, int32_t delta,
                               int32_t *partial_counts, int32_t min,
                               int32_t max) {
  *partial_counts += delta;
  value += *partial_counts / ENCODER_COUNTS_PER_STEP;
  *partial_counts %= ENCODER_COUNTS_PER_STEP;

  if (value < min) {
    value = min;
  } else if (value > max) {
    value = max;
  }
  if ((value == min && *partial_counts < 0) ||
      (value == max && *partial_counts > 0)) {
    *partial_counts = 0;
  }
  return value;
}

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim) {
  if (htim->Instance != TIM4) {
    return;
  }

  /* The encoder starts before the scheduler and UI thread are initialized. */
  osKernelState_t state = osKernelGetState();
  if (state != osKernelRunning && state != osKernelLocked) {
    return;
  }

  /* Priority 5 permits this ISR-safe call. The counter retains net movement
   * when multiple wakeups merge. */
  (void)osThreadFlagsSet(UserInterfaceHandle, GPIO_ROTARY_ENC_FLAG);
}
