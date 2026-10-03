#include "stm32f4xx_hal.h"

extern TIM_HandleTypeDef htim4;

void rotary_encoder_init(void) {
  // Initialize the rotary encoder
  HAL_TIM_Encoder_Start(&htim4, TIM_CHANNEL_ALL);
}
