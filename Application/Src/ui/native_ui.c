#include "ui/native_ui.h"

#include "app_util.h"
#include "cmsis_os2.h"
#include "display/xpt2046.h"
#include "gpio/gpio_buttons.h"
#include "gpio/gpio_rotatary_enc.h"
#include "main.h"
#include "storage.h"
#include "ui/home.h"
#include "ui/music.h"
#include "ui/screen.h"

#define UI_TOUCH_PERIOD_MS 20U
#define UI_INPUT_FLAGS                                                        \
  (GPIO_BUTTONS_FLAGS | GPIO_BUTTON_SPEED_HOLD | GPIO_BUTTON_NEXT_HOLD |      \
   GPIO_ROTATARY_ENC_FLAG |                                                   \
   STORAGE_READY_FLAG | STORAGE_INFO_READY_FLAG | TOUCH_IRQ_FLAG)

static const ui_screen_t *active_screen;
static bool touch_down;
static bool navigation_mode;

/* Use a press edge so a held finger does not repeatedly activate a button.
 * Half-open bounds let adjacent rectangles share an edge without overlap. */
bool ui_input_hit(const ui_input_t *input, ui_rect_t rect) {
  int16_t x = input->touch_x;
  int16_t y = input->touch_y;
  return x >= 0 && y >= 0 && (uint16_t)x >= rect.x &&
         (uint16_t)x < rect.x + rect.width && (uint16_t)y >= rect.y &&
         (uint16_t)y < rect.y + rect.height && input->touch_pressed;
}

void ui_set_screen(const ui_screen_t *screen) {
  active_screen = screen;
  active_screen->draw();
}

bool ui_navigation_mode(void) { return navigation_mode; }

void ui_navigation_toggle(void) {
  navigation_mode = !navigation_mode;
  active_screen->draw();
}

_Noreturn void native_ui_run(void) {
  xpt2046_sample_t sample = {0};

  gpio_rotatary_enc_snapshot();
  ui_set_screen(&home_screen);

  /* Flags wake the UI for other inputs; the timeout also gives touch a
   * regular poll. All screen drawing and touch SPI activity stay here. */
  for (;;) {
    uint32_t flags =
        osThreadFlagsWait(UI_INPUT_FLAGS, osFlagsWaitAny,
                          APP_MS_TO_TICKS(UI_TOUCH_PERIOD_MS));
    if ((flags & osFlagsError) != 0U) {
      flags = 0U;
    }

    if ((flags & GPIO_BUTTON_NEXT_HOLD) != 0U) {
      xpt2046_toggle_orientation();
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
        .speed_hold = (flags & GPIO_BUTTON_SPEED_HOLD) != 0U,
        .storage_ready = (flags & STORAGE_READY_FLAG) != 0U,
        .storage_info_ready = (flags & STORAGE_INFO_READY_FLAG) != 0U,
        .encoder_delta = (flags & GPIO_ROTATARY_ENC_FLAG) != 0U
                             ? gpio_rotatary_enc_read_delta()
                             : 0,
        .touch_x = sample.x,
        .touch_y = sample.y,
        .touch_raw_x = sample.raw_x,
        .touch_raw_y = sample.raw_y,
        .touch_filtered_x = sample.filtered_x,
        .touch_filtered_y = sample.filtered_y,
        .touch_sampled = sample.sampled,
        .touch_irq_active = sample.irq_active,
        .touch_pressed = pressed && !touch_down,
        .touch_active = pressed,
        .navigation_mode = navigation_mode,
    };
    touch_down = pressed;
    music_service();
    active_screen->handle_input(&input);
  }
}
