#include "app.h"
#include "audio.h"
#include "main.h"
#include <stdio.h>

extern TIM_HandleTypeDef htim4;

void initialize_app(void) {
  audio_init();
  printf("MP3 decoder initialized.\r\n");

  // Initialize the rotary encoder
  if (HAL_TIM_Encoder_Start_IT(&htim4, TIM_CHANNEL_ALL) != HAL_OK) {
    Error_Handler();
  }
}
