#include "app.h"

#include <stdio.h>

#include "audio.h"
#include "cmsis_os2.h"
#include "encoder.h"
#include "main.h"
#include "screen.h"

#define PAUSE_BUTTON_DEBOUNCE_MS 30U

static GPIO_PinState pause_button_state;
static GPIO_PinState pause_button_candidate;
static uint32_t pause_button_candidate_since;

static void process_pause_button(void) {
  const GPIO_PinState raw_state = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_15);
  const uint32_t now = HAL_GetTick();

  if (raw_state != pause_button_candidate) {
    pause_button_candidate = raw_state;
    pause_button_candidate_since = now;
  }

  if (pause_button_candidate != pause_button_state &&
      (uint32_t)(now - pause_button_candidate_since) >=
          PAUSE_BUTTON_DEBOUNCE_MS) {
    pause_button_state = pause_button_candidate;
    if (pause_button_state == GPIO_PIN_RESET) {
      screen_set_playback_paused(audio_toggle_pause());
    }
  }
}

void app_init(void) {
  encoder_init();
  audio_init();
  screen_init(audio_get_volume());

  pause_button_state = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_15);
  pause_button_candidate = pause_button_state;
  pause_button_candidate_since = HAL_GetTick();

  printf("__FPU_PRESENT = %d\r\n", __FPU_PRESENT);
}

void app_process(void) {
  process_pause_button();

  if (audio_adjust_volume(encoder_read_detents())) {
    uint8_t volume = audio_get_volume();
    screen_set_volume(volume);
    printf("Volume: %u%%\r\n", (unsigned int)volume);
  }

  screen_process();
  audio_check_error();
  osDelay(5);
}
