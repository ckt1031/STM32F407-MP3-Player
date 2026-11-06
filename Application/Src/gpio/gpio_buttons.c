#include "gpio/gpio_buttons.h"

#include "app_tasks.h"

#define BUTTON_DEBOUNCE_MS 30U

static const uint16_t button_pins[] = {GPIO_BUTTON_PLAY, GPIO_BUTTON_SPEED,
                                       GPIO_BUTTON_PREV, GPIO_BUTTON_NEXT};
/* ISR-owned timestamps; both edges restart each button's debounce interval. */
static uint32_t last_edge_tick[sizeof(button_pins) / sizeof(button_pins[0])];

void HAL_GPIO_EXTI_Callback(uint16_t pin) {
  size_t button = 0;

  while (button < sizeof(button_pins) / sizeof(button_pins[0]) &&
         button_pins[button] != pin) {
    ++button;
  }

  if (button == sizeof(button_pins) / sizeof(button_pins[0])) {
    return;
  }

  osKernelState_t state = osKernelGetState();
  if (state != osKernelRunning && state != osKernelLocked) {
    return;
  }

  uint32_t now = osKernelGetTickCount();
  uint32_t elapsed = now - last_edge_tick[button];
  last_edge_tick[button] = now;
  uint32_t debounce_ticks =
      (uint32_t)(((uint64_t)BUTTON_DEBOUNCE_MS * osKernelGetTickFreq() + 999U) /
                 1000U);
  if (elapsed < debounce_ticks) {
    return;
  }

  if (HAL_GPIO_ReadPin(GPIOE, pin) == GPIO_PIN_RESET) {
    (void)osThreadFlagsSet(UserInterfaceHandle, pin);
  }
}
