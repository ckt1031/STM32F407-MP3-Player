#include "gpio/gpio_buttons.h"

#include "app_util.h"
#include "display/xpt2046.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

/* Sample an active button every 5 ms so a release is detected without a
 * rising-edge interrupt. A press or release must remain stable for 30 ms. */
#define BUTTON_DEBOUNCE_MS 30U
#define BUTTON_SAMPLE_MS 5U
#define SPEED_LONG_PRESS_MS 1000U
#define BUTTON_COUNT APP_ARRAY_COUNT(button_pins)

static const uint16_t button_pins[] = {GPIO_BUTTON_PLAY, GPIO_BUTTON_SPEED,
                                       GPIO_BUTTON_PREV, GPIO_BUTTON_NEXT};

/* Set once at startup and read by the EXTI callback. The callback only wakes
 * this Input task. */
static _Atomic(osThreadId_t) input_task;

void gpio_buttons_set_task(osThreadId_t task) {
  atomic_store(&input_task, task);
}

/* EXTI only wakes the owning task. Button debounce and touch SPI access run in
 * task context. */
void HAL_GPIO_EXTI_Callback(uint16_t pin) {
  if ((pin & TOUCH_IRQ_Pin) != 0U) {
    xpt2046_irq_handler();
  }

  if ((pin & GPIO_BUTTONS_FLAGS) == 0U) {
    return;
  }

  osThreadId_t task = atomic_load(&input_task);
  if (task != NULL) {
    (void)osThreadFlagsSet(task, pin);
  }
}

void gpio_buttons_run(void *argument) {
  osThreadId_t ui_task = argument;
  struct button_state {
    bool sampled_down;
    bool pressed;
    uint32_t debounce_started_at;
  } buttons[BUTTON_COUNT];

  uint32_t sampling_mask = GPIO_BUTTONS_FLAGS;

  const uint32_t debounce_ticks = APP_MS_TO_TICKS(BUTTON_DEBOUNCE_MS);
  const uint32_t sample_ticks = APP_MS_TO_TICKS(BUTTON_SAMPLE_MS);
  const uint32_t speed_hold_ticks = APP_MS_TO_TICKS(SPEED_LONG_PRESS_MS);
  bool speed_pending = false;
  uint32_t speed_pressed_at = 0U;
  uint32_t now = osKernelGetTickCount();

  /* A button held at startup must be released before its first press event. */
  for (size_t i = 0; i < BUTTON_COUNT; ++i) {
    bool down = HAL_GPIO_ReadPin(GPIOE, button_pins[i]) == GPIO_PIN_RESET;
    buttons[i].sampled_down = down;
    buttons[i].pressed = down;
    buttons[i].debounce_started_at = now;
  }

  for (;;) {
    /* Block until an EXTI wake-up, or sample again while a button is active. */
    uint32_t woken_flags =
        osThreadFlagsWait(GPIO_BUTTONS_FLAGS, osFlagsWaitAny,
                          sampling_mask != 0U ? sample_ticks : osWaitForever);
    if ((woken_flags & osFlagsError) != 0U) {
      woken_flags = 0U;
    }
    sampling_mask |= woken_flags;
    now = osKernelGetTickCount();
    uint32_t press_flags = 0U;

    for (size_t i = 0; i < BUTTON_COUNT; ++i) {
      uint16_t pin = button_pins[i];
      if ((sampling_mask & pin) == 0U) {
        continue;
      }

      bool down = HAL_GPIO_ReadPin(GPIOE, pin) == GPIO_PIN_RESET;

      /* A new level or additional falling edge restarts debounce. */
      if (down != buttons[i].sampled_down || (woken_flags & pin) != 0U) {
        buttons[i].sampled_down = down;
        buttons[i].debounce_started_at = now;
        continue;
      }

      if (now - buttons[i].debounce_started_at < debounce_ticks) {
        continue;
      }

      if (down && !buttons[i].pressed) {
        buttons[i].pressed = true;
        if (pin == GPIO_BUTTON_SPEED) {
          speed_pressed_at = buttons[i].debounce_started_at;
          speed_pending = true;
        } else {
          press_flags |= pin;
        }
      } else if (!down) {
        /* On a stable release, rearm the button and clear its sampling bit so
         * the next wait blocks until another falling edge.
         *
         * sampling_mask: 00000011
         * pin:           00000010
         * result:        00000001
         */
        buttons[i].pressed = false;
        sampling_mask &= ~(uint32_t)pin;
      }

      if (pin == GPIO_BUTTON_SPEED && speed_pending) {
        /* A debounced release uses the release edge time, excluding debounce.
         */
        uint32_t held_until = down ? now : buttons[i].debounce_started_at;
        if (held_until - speed_pressed_at >= speed_hold_ticks) {
          press_flags |= GPIO_BUTTON_SPEED_LONG;
          speed_pending = false;
        } else if (!down) {
          press_flags |= GPIO_BUTTON_SPEED;
          speed_pending = false;
        }
      }
    }

    if (press_flags != 0U) {
      (void)osThreadFlagsSet(ui_task, press_flags);
    }
  }
}
