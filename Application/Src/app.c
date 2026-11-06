#include "app.h"
#include "audio/audio.h"
#include "gpio/gpio_rotatary_enc.h"
#include "main.h"
#include <stdio.h>

void initialize_app(void) {
  audio_init();
  printf("MP3 decoder initialized.\r\n");

  // Initialize the rotary encoder
  if (gpio_rotatary_enc_init() != HAL_OK) {
    Error_Handler();
  }
}
