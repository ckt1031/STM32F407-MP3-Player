#include "gpio/gpio_buttons.h"

#include "app_util.h"
#include "display/xpt2046.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* Buttons are active low. Accept a change after 30 ms without a sampled
 * level change or a falling-edge interrupt; sample while a button is active. */
#define BUTTON_DEBOUNCE_MS 30U
#define BUTTON_SAMPLE_MS 5U
#define BUTTON_SPEED_HOLD_MS 2000U
#define BUTTON_NEXT_HOLD_MS 2000U
#define BUTTON_COUNT APP_ARRAY_COUNT(button_pins)

enum { BUTTON_SPEED_INDEX = 1, BUTTON_NEXT_INDEX = 3 };

static const uint16_t button_pins[] = {GPIO_BUTTON_PLAY, GPIO_BUTTON_SPEED,
                                       GPIO_BUTTON_PREV, GPIO_BUTTON_NEXT};
static const char *const button_names[] = {"play", "speed", "previous", "next"};
/* Published by startup and read by EXTI; the ISR only wakes the Input task. */
static _Atomic(osThreadId_t) input_task;

void gpio_buttons_set_task(osThreadId_t task) {
  atomic_store(&input_task, task);
}

/*
 * EXTI only signals tasks; button debounce and touch SPI work stay in task
 * context.
 */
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
  osThreadId_t target = argument;
  struct button_state {
    bool sampled_down;
    bool pressed;
    uint32_t changed_at;
  } buttons[BUTTON_COUNT];
  uint32_t active = GPIO_BUTTONS_FLAGS;
  uint32_t speed_pressed_at = 0U;
  bool speed_hold_armed = false;
  uint32_t next_pressed_at = 0U;
  bool next_hold_armed = false;
  const uint32_t debounce_ticks = APP_MS_TO_TICKS(BUTTON_DEBOUNCE_MS);
  const uint32_t sample_ticks = APP_MS_TO_TICKS(BUTTON_SAMPLE_MS);
  const uint32_t hold_ticks = APP_MS_TO_TICKS(BUTTON_SPEED_HOLD_MS);
  const uint32_t next_hold_ticks = APP_MS_TO_TICKS(BUTTON_NEXT_HOLD_MS);
  uint32_t now = osKernelGetTickCount();

  /* A button held at startup must be released before its first press event. */
  for (size_t i = 0; i < BUTTON_COUNT; ++i) {
    bool down = HAL_GPIO_ReadPin(GPIOE, button_pins[i]) == GPIO_PIN_RESET;
    buttons[i].sampled_down = down;
    buttons[i].pressed = down;
    buttons[i].changed_at = now;
  }

  for (;;) {
    /* Sleep until an edge, or sample again while a button is active. */
    uint32_t edges = osThreadFlagsWait(
        GPIO_BUTTONS_FLAGS, osFlagsWaitAny,
        active != 0U ? sample_ticks : osWaitForever);
    if ((edges & osFlagsError) != 0U) {
      edges = 0U;
    }
    active |= edges;
    now = osKernelGetTickCount();
    uint32_t presses = 0U;

    for (size_t i = 0; i < BUTTON_COUNT; ++i) {
      uint16_t pin = button_pins[i];
      if ((active & pin) == 0U) {
        continue;
      }
      bool down = HAL_GPIO_ReadPin(GPIOE, pin) == GPIO_PIN_RESET;
      /* Restart debounce on a level change or another falling edge. */
      if (down != buttons[i].sampled_down || (edges & pin) != 0U) {
        buttons[i].sampled_down = down;
        buttons[i].changed_at = now;
        continue;
      }
      if (now - buttons[i].changed_at < debounce_ticks) {
        continue;
      }

      if (down && !buttons[i].pressed) {
        buttons[i].pressed = true;
        presses |= pin;
        if (pin == GPIO_BUTTON_SPEED) {
          speed_pressed_at = now;
          speed_hold_armed = true;
        } else if (pin == GPIO_BUTTON_NEXT) {
          next_pressed_at = now;
          next_hold_armed = true;
        }
      } else if (!down) {
        /* A stable release rearms the button and ends sampling. */
        buttons[i].pressed = false;
        active &= ~(uint32_t)pin;
        if (pin == GPIO_BUTTON_SPEED) {
          speed_hold_armed = false;
        } else if (pin == GPIO_BUTTON_NEXT) {
          next_hold_armed = false;
        }
      }
    }

    /* Send the speed hold once. A sampled release pauses the hold check. */
    if (speed_hold_armed && buttons[BUTTON_SPEED_INDEX].sampled_down &&
        now - speed_pressed_at >= hold_ticks) {
      presses |= GPIO_BUTTON_SPEED_HOLD;
      speed_hold_armed = false;
    }
    if (next_hold_armed && buttons[BUTTON_NEXT_INDEX].sampled_down &&
        now - next_pressed_at >= next_hold_ticks) {
      presses |= GPIO_BUTTON_NEXT_HOLD;
      next_hold_armed = false;
    }
    if (presses != 0U) {
      (void)osThreadFlagsSet(target, presses);

      for (size_t i = 0; i < BUTTON_COUNT; ++i) {
        if ((presses & button_pins[i]) != 0U) {
          printf("Button: %s pressed at %lu ticks\r\n", button_names[i],
                 (unsigned long)now);
        }
      }
      if ((presses & GPIO_BUTTON_SPEED_HOLD) != 0U) {
        printf("Button: speed held at %lu ticks\r\n", (unsigned long)now);
      }
    }
  }
}
