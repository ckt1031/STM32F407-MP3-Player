#ifndef GPIO_BUTTONS_H
#define GPIO_BUTTONS_H

#include "cmsis_os2.h"
#include "main.h"

/* Flags 0-3 correspond to the configured button pins. */
#define GPIO_BUTTON_PLAY ((uint32_t)BTN_PLAY_Pin)
#define GPIO_BUTTON_SPEED ((uint32_t)BTN_SPEED_Pin)
#define GPIO_BUTTON_PREV ((uint32_t)BTN_PREV_Pin)
#define GPIO_BUTTON_NEXT ((uint32_t)BTN_NEXT_Pin)
#define GPIO_BUTTON_SPEED_LONG (1U << 6)
#define GPIO_BUTTON_NEXT_LONG (1U << 7)
#define GPIO_BUTTONS_FLAGS                                                     \
  (GPIO_BUTTON_PLAY | GPIO_BUTTON_SPEED | GPIO_BUTTON_PREV | GPIO_BUTTON_NEXT)

/* Run as the Input task, passing the receiving task's osThreadId_t as argument.
 * Buttons are active low and debounced for 30 ms. SPEED and NEXT report a short
 * press on release or a long press after 1 s. Other buttons report on press.
 * A button held at startup must first be released. Flags coalesce until
 * consumed.
 *
 * For example, the receiver can test a returned thread flag mask with:
 *   if ((flags & GPIO_BUTTON_PLAY) != 0U) { handle_play(); }
 */
void gpio_buttons_run(void *argument);
/* Publish the Input task handle so falling-edge interrupts can wake it. */
void gpio_buttons_set_task(osThreadId_t task);
/* Wake the Input task from the shared HAL EXTI callback. */
void gpio_buttons_irq_handler(uint16_t pin);

#endif
