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
  /* All of this state belongs to the Input task. Each bit is a GPIO pin:
   * sampled_down is the latest reading, debounced_down is the accepted state,
   * and active selects buttons that still need sampling. last_change_at[i]
   * records when button i last changed level or raised a falling edge.
   *
   * Example: a Play falling edge wakes the task. Once Play has stayed low for
   * 30 ms, its press flag is sent. Sampling continues until it stays high for
   * 30 ms, so the next press can be reported. */
  uint32_t last_change_at[BUTTON_COUNT] = {0};
  uint32_t sampled_down = 0U;
  uint32_t debounced_down = 0U;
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
    last_change_at[i] = now;
    if (HAL_GPIO_ReadPin(GPIOE, button_pins[i]) == GPIO_PIN_RESET) {
      sampled_down |= button_pins[i];
      debounced_down |= button_pins[i];
    }
  }

  for (;;) {
    /* Falling EXTI wakes an idle task. A held or changing button needs
     * periodic samples because release (rising) does not interrupt. */
    uint32_t edge_flags = osThreadFlagsWait(GPIO_BUTTONS_FLAGS, osFlagsWaitAny,
                                           active != 0U ? sample_ticks : osWaitForever);
    if ((edge_flags & osFlagsError) != 0U) {
      edge_flags = 0U;
    }
    active |= edge_flags;
    now = osKernelGetTickCount();
    uint32_t presses = 0U;
    for (size_t i = 0; i < BUTTON_COUNT; ++i) {
      uint16_t pin = button_pins[i];
      if ((active & pin) == 0U) {
        continue;
      }
      bool down = HAL_GPIO_ReadPin(GPIOE, pin) == GPIO_PIN_RESET;
      bool was_down = (sampled_down & pin) != 0U;
      /* A falling edge restarts the interval even if a brief high level was
       * missed between samples. Rising edges are observed by sampling. */
      if (down != was_down || (edge_flags & pin) != 0U) {
        last_change_at[i] = now;
        if (down) {
          sampled_down |= pin;
        } else {
          sampled_down &= ~(uint32_t)pin;
        }
      /* Unsigned subtraction also handles a wrapping RTOS tick counter. */
      } else if (now - last_change_at[i] >= debounce_ticks) {
        if (down) {
          /* Report a press only on the transition from accepted release. */
          if ((debounced_down & pin) == 0U) {
            debounced_down |= pin;
            presses |= pin;
            if (pin == GPIO_BUTTON_SPEED) {
              speed_pressed_at = now;
              speed_hold_armed = true;
            }
          }
        } else {
          /* A stable release rearms the button and ends its sampling. */
          debounced_down &= ~(uint32_t)pin;
          active &= ~(uint32_t)pin;
          if (pin == GPIO_BUTTON_SPEED) {
            speed_hold_armed = false;
          }
        }
      }
    }
    /* Speed sends its normal press first, then one hold flag after 2 seconds.
     * A sampled release pauses the hold check; a debounced release cancels it. */
    if (speed_hold_armed && (sampled_down & GPIO_BUTTON_SPEED) != 0U &&
        now - speed_pressed_at >= hold_ticks) {
      presses |= GPIO_BUTTON_SPEED_HOLD;
      speed_hold_armed = false;
    }
    if (presses != 0U) {
      (void)osThreadFlagsSet(target, presses);
    }
  }
}
