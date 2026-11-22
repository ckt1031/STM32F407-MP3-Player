#include "ui/native_ui.h"

#include "app_util.h"
#include "cmsis_os2.h"
#include "display/xpt2046.h"
#include "gpio/gpio_buttons.h"
#include "gpio/gpio_rotatary_enc.h"
#include "main.h"
#include "storage.h"
#include "ui/music.h"
#include "ui/screen.h"

#define UI_INPUT_FLAGS                                                         \
  (GPIO_BUTTONS_FLAGS | GPIO_BUTTON_SPEED_LONG | GPIO_ROTATARY_ENC_FLAG |      \
   STORAGE_READY_FLAG | TOUCH_IRQ_FLAG)

static const ui_screen_t *active_screen;
static bool touch_down;

void ui_set_screen(const ui_screen_t *screen) {
  active_screen = screen;
  music_screen_changed(screen);
  active_screen->draw();
}

#ifdef AUDIO_BENCHMARK_INTEGRATION
void ui_test_tap(int16_t x, int16_t y) {
  ui_input_t input = {
      .touch_x = x,
      .touch_y = y,
      .touch_pressed = true,
      .touch_active = true,
  };
  active_screen->handle_input(&input);
  input.touch_pressed = false;
  input.touch_active = false;
  active_screen->handle_input(&input);
}
#endif

_Noreturn void native_ui_run(void) {
  xpt2046_sample_t sample = {0};

  gpio_rotatary_enc_snapshot();
  music_open();

  /* Flags wake the UI for other inputs; the timeout also gives touch a
   * regular poll. All screen drawing and touch SPI activity stay here. */
  for (;;) {
    uint32_t flags = osThreadFlagsWait(UI_INPUT_FLAGS, osFlagsWaitAny,
                                       APP_MS_TO_TICKS(UI_TOUCH_PERIOD_MS));
    if ((flags & osFlagsError) != 0U) {
      flags = 0U;
    }

    if (xpt2046_poll(&sample) != HAL_OK) {
      Error_Handler();
    }
    /* Convert the sampled level into both a one-loop press edge and a held
     * state. Screens can choose between activation and continuous input. */
    bool pressed = sample.pressed;
    ui_input_t input = {
        .play = (flags & GPIO_BUTTON_PLAY) != 0U,
        .previous = (flags & GPIO_BUTTON_PREV) != 0U,
        .next = (flags & GPIO_BUTTON_NEXT) != 0U,
        .speed = (flags & GPIO_BUTTON_SPEED) != 0U,
        .speaker_toggle = (flags & GPIO_BUTTON_SPEED_LONG) != 0U,
        .storage_ready = (flags & STORAGE_READY_FLAG) != 0U,
        .encoder_delta = (flags & GPIO_ROTATARY_ENC_FLAG) != 0U
                             ? gpio_rotatary_enc_read_delta()
                             : 0,
        .touch_x = sample.x,
        .touch_y = sample.y,
        .touch_pressed = pressed && !touch_down,
        .touch_active = pressed,
    };
    touch_down = pressed;
    music_handle_controls(&input);
    music_service();
    active_screen->handle_input(&input);
  }
}
