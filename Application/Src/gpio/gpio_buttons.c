#include "gpio/gpio_buttons.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

/* Buttons are active low. Accept a change after 30 ms without a sampled
 * level change or a falling-edge interrupt; sample while a button is active. */
#define BUTTON_DEBOUNCE_MS 30U
#define BUTTON_SAMPLE_MS 5U
#define BUTTON_SPEED_HOLD_MS 2000U
#define BUTTON_COUNT (sizeof(button_pins) / sizeof(button_pins[0]))

static const uint16_t button_pins[] = {GPIO_BUTTON_PLAY, GPIO_BUTTON_SPEED,
                                       GPIO_BUTTON_PREV, GPIO_BUTTON_NEXT};
/* Published by startup and read by EXTI; the ISR only wakes the Input task. */
static _Atomic(osThreadId_t) input_task;

void gpio_buttons_set_task(osThreadId_t task) {
  atomic_store(&input_task, task);
}

/* Called by the shared EXTI callback in interrupt context. */
void gpio_buttons_edge(uint16_t pin) {
  if ((pin & GPIO_BUTTONS_FLAGS) == 0U) {
    return;
  }
  osThreadId_t task = atomic_load(&input_task);
  if (task != NULL) {
    (void)osThreadFlagsSet(task, pin);
  }
}

void gpio_buttons_run(void *argument) {
  osThreadId_t target = argument;
  /* Per-button candidate timing and bitmasks are owned by the Input task.
   * sampled_pressed is the last observed level; pressed is the last accepted
   * state. active includes buttons still debouncing or held down. */
  uint32_t stable_since[BUTTON_COUNT] = {0};
  uint32_t sampled_pressed = 0U;
  uint32_t pressed = 0U;
  uint32_t active = GPIO_BUTTONS_FLAGS;
  uint32_t speed_pressed_at = 0U;
  bool speed_hold_armed = false;
  const uint32_t tick_freq = osKernelGetTickFreq();
  const uint32_t debounce_ticks =
      (uint32_t)(((uint64_t)BUTTON_DEBOUNCE_MS * tick_freq + 999U) / 1000U);
  const uint32_t sample_ticks =
      (uint32_t)(((uint64_t)BUTTON_SAMPLE_MS * tick_freq + 999U) / 1000U);
  const uint32_t hold_ticks =
      (uint32_t)(((uint64_t)BUTTON_SPEED_HOLD_MS * tick_freq + 999U) / 1000U);
  uint32_t now = osKernelGetTickCount();

  /* A button held at startup must be released before its first press event. */
  for (size_t i = 0; i < BUTTON_COUNT; ++i) {
    stable_since[i] = now;
    if (HAL_GPIO_ReadPin(GPIOE, button_pins[i]) == GPIO_PIN_RESET) {
      sampled_pressed |= button_pins[i];
      pressed |= button_pins[i];
    }
  }

  for (;;) {
    /* Falling EXTI wakes an idle task. A held or changing button needs
     * periodic samples because release (rising) does not interrupt. */
    uint32_t flags = osThreadFlagsWait(GPIO_BUTTONS_FLAGS, osFlagsWaitAny,
                                       active != 0U ? sample_ticks : osWaitForever);
    if ((flags & osFlagsError) != 0U) {
      flags = 0U;
    }
    active |= flags;
    now = osKernelGetTickCount();
    uint32_t presses = 0U;
    for (size_t i = 0; i < BUTTON_COUNT; ++i) {
      uint16_t pin = button_pins[i];
      if ((active & pin) == 0U) {
        continue;
      }
      bool down = HAL_GPIO_ReadPin(GPIOE, pin) == GPIO_PIN_RESET;
      bool was_down = (sampled_pressed & pin) != 0U;
      /* A falling edge restarts the interval even if a brief high level was
       * missed between samples. Rising edges are observed by sampling. */
      if (down != was_down || (flags & pin) != 0U) {
        stable_since[i] = now;
        if (down) {
          sampled_pressed |= pin;
        } else {
          sampled_pressed &= ~(uint32_t)pin;
        }
      /* Unsigned subtraction also handles a wrapping RTOS tick counter. */
      } else if (now - stable_since[i] >= debounce_ticks) {
        if (down) {
          /* Report a press only on the transition from accepted release. */
          if ((pressed & pin) == 0U) {
            pressed |= pin;
            presses |= pin;
            if (pin == GPIO_BUTTON_SPEED) {
              speed_pressed_at = now;
              speed_hold_armed = true;
            }
          }
        } else {
          /* A stable release rearms the button and ends its sampling. */
          pressed &= ~(uint32_t)pin;
          active &= ~(uint32_t)pin;
          if (pin == GPIO_BUTTON_SPEED) {
            speed_hold_armed = false;
          }
        }
      }
    }
    if (speed_hold_armed && (sampled_pressed & GPIO_BUTTON_SPEED) != 0U &&
        now - speed_pressed_at >= hold_ticks) {
      presses |= GPIO_BUTTON_SPEED_HOLD;
      speed_hold_armed = false;
    }
    if (presses != 0U) {
      (void)osThreadFlagsSet(target, presses);
    }
  }
}
