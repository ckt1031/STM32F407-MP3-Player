#include "app.h"

#include <stdio.h>

#include "audio.h"
#include "cmsis_os2.h"
#include "encoder.h"
#include "main.h"
#include "screen.h"

void app_init(void) {
  encoder_init();
  audio_init();
  screen_init(audio_get_volume());

  printf("__FPU_PRESENT = %d\r\n", __FPU_PRESENT);
}

void app_process(void) {
  if (audio_adjust_volume(encoder_read_detents())) {
    uint8_t volume = audio_get_volume();
    screen_set_volume(volume);
    printf("Volume: %u%%\r\n", (unsigned int)volume);
  }

  screen_process();
  audio_check_error();
  osDelay(5);
}
