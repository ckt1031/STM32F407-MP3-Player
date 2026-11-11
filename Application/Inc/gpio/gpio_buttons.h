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

/* Run as the Input task, passing the receiving task's osThreadId_t as argument.
 * Buttons are active low. A press is reported after 30 ms of debounce; release
 * is not reported, but must be stable for 30 ms before another press. A button
 * held at startup must first be released. Speed also sends SPEED_HOLD once,
 * 2 seconds after its debounced press. Flags coalesce until consumed.
 *
 * For example, the receiver can test a returned thread flag mask with:
 *   if ((flags & GPIO_BUTTON_PLAY) != 0U) { handle_play(); }
 *   if ((flags & GPIO_BUTTON_SPEED_HOLD) != 0U) { handle_speed_hold(); }
 * The normal GPIO_BUTTON_SPEED press is sent before the hold event. */
void gpio_buttons_run(void *argument);
/* Publish the Input task handle so falling-edge interrupts can wake it. */
void gpio_buttons_set_task(osThreadId_t task);
/* Called by the shared EXTI callback in interrupt context. */
void gpio_buttons_edge(uint16_t pin);

#endif
