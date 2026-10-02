#include "app.h"

#include "cmsis_os2.h"
#include "minimp3.h"
#include "stdio.h"

extern mp3dec_t mp3d_decoder;

void app_run(void) {
  for (;;) {
    osDelay(1);
  }
}

void initialize_app(void) {
  // Initialize MP3 encoder
  mp3dec_init(&mp3d_decoder);
  printf("MP3 decoder initialized.\n");
}
