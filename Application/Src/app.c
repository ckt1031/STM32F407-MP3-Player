#include "app.h"

#include <stdio.h>

#include "audio.h"
#include "cmsis_os2.h"
#include "encoder.h"
#include "main.h"
#include "screen.h"

#define BUTTON_DEBOUNCE_MS 30U

typedef struct {
  GPIO_PinState state;
  GPIO_PinState candidate;
  uint32_t candidate_since;
} Button;

static Button pause_button;
static Button speed_button;

static void button_init(Button *button, GPIO_TypeDef *port, uint16_t pin) {
  button->state = HAL_GPIO_ReadPin(port, pin);
  button->candidate = button->state;
  button->candidate_since = HAL_GetTick();
}

/* Report one press after a stable low input; holding the button never repeats.
 */
static bool button_pressed(Button *button, GPIO_TypeDef *port, uint16_t pin) {
  const GPIO_PinState raw_state = HAL_GPIO_ReadPin(port, pin);
  const uint32_t now = HAL_GetTick();

  if (raw_state != button->candidate) {
    button->candidate = raw_state;
    button->candidate_since = now;
  }

  if (button->candidate != button->state &&
      (uint32_t)(now - button->candidate_since) >= BUTTON_DEBOUNCE_MS) {
    button->state = button->candidate;
    return button->state == GPIO_PIN_RESET;
  }
  return false;
}

void app_init(void) {
  encoder_init();
  audio_init();
  screen_init(audio_get_volume(), audio_get_speed());

  button_init(&pause_button, GPIOA, GPIO_PIN_15);
  button_init(&speed_button, GPIOE, GPIO_PIN_6);

  printf("__FPU_PRESENT = %d\r\n", __FPU_PRESENT);
}

void app_process(void) {
  if (button_pressed(&pause_button, GPIOA, GPIO_PIN_15)) {
    screen_set_playback_paused(audio_toggle_pause());
  }
  if (button_pressed(&speed_button, GPIOE, GPIO_PIN_6)) {
    screen_set_playback_speed(audio_toggle_speed());
  }

  if (audio_adjust_volume(encoder_read_detents())) {
    uint8_t volume = audio_get_volume();
    screen_set_volume(volume);
    printf("Volume: %u%%\r\n", (unsigned int)volume);
  }

  screen_process();
  audio_check_error();
  osDelay(5);
}
