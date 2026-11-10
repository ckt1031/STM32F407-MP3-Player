#ifndef GPIO_BUTTONS_H
#define GPIO_BUTTONS_H

#include "main.h"
#include "cmsis_os2.h"

/* UI thread flags 0-3 correspond to the configured button pins. */
#define GPIO_BUTTON_PLAY BTN_PLAY_Pin
#define GPIO_BUTTON_SPEED BTN_SPEED_Pin
#define GPIO_BUTTON_PREV BTN_PREV_Pin
#define GPIO_BUTTON_NEXT BTN_NEXT_Pin
#define GPIO_BUTTON_SPEED_HOLD (1U << 7)
#define GPIO_BUTTONS_FLAGS \
  (GPIO_BUTTON_PLAY | GPIO_BUTTON_SPEED | GPIO_BUTTON_PREV | GPIO_BUTTON_NEXT)

/* Input task sends stable press and Speed hold flags to the target task.
 * Flags coalesce if the receiving task has not consumed a previous press. */
void gpio_buttons_run(void *argument);
void gpio_buttons_set_task(osThreadId_t task);
/* Called by the shared EXTI callback in interrupt context. */
void gpio_buttons_edge(uint16_t pin);

#endif
