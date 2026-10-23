#include "app.h"
#include "minimp3.h"
#include "stdio.h"
#include <string.h>
#include "stm32f4xx_hal.h"

extern mp3dec_t mp3d_decoder;
extern TIM_HandleTypeDef htim4;

void initialize_app(void) {
  // Startup does not clear .ccmram, and mp3dec_init() only resets the
  // frame header. Clear the full decoder state before initializing it.
  memset(&mp3d_decoder, 0, sizeof(mp3d_decoder));
  mp3dec_init(&mp3d_decoder);
  printf("MP3 decoder initialized.\r\n");

  // Initialize the rotary encoder
  HAL_TIM_Encoder_Start(&htim4, TIM_CHANNEL_ALL);
}
