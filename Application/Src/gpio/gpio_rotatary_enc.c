#include "gpio/gpio_rotatary_enc.h"

#include "cmsis_os2.h"

extern TIM_HandleTypeDef htim4;
extern osThreadId_t UserInterfaceHandle;

// MAX: 65535, MIN: 0
static uint16_t previous_count;

HAL_StatusTypeDef gpio_rotatary_enc_init(void) {
  return HAL_TIM_Encoder_Start_IT(&htim4, TIM_CHANNEL_ALL);
}

void gpio_rotatary_enc_snapshot(void) {
  previous_count = (uint16_t)__HAL_TIM_GET_COUNTER(&htim4);
}

int32_t gpio_rotatary_enc_read_delta(void) {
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
  (void)osThreadFlagsSet(UserInterfaceHandle, GPIO_ROTATARY_ENC_FLAG);
}
