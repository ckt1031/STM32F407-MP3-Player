#include "app.h"

#include <stdio.h>

#include "audio.h"
#include "cmsis_os2.h"
#include "config.h"
#include "encoder.h"
#include "main.h"
#include "screen.h"

void app_init(void) {
  config_load();
  encoder_init();
  audio_init();
  screen_init((uint8_t)config_ref()->volume);

  printf("__FPU_PRESENT = %d\r\n", __FPU_PRESENT);
}

void app_process(void) {
  if (audio_adjust_volume(encoder_read_detents())) {
    uint8_t volume = (uint8_t)config_ref()->volume;
    screen_set_volume(volume);
    printf("Volume: %u%%\r\n", (unsigned int)volume);
    config_save();
  }

  screen_process();
  audio_check_error();
  osDelay(5);
}
