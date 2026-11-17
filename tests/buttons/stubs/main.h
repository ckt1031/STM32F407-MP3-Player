#ifndef MAIN_H
#define MAIN_H
#include <stdint.h>
#define BTN_PLAY_Pin (1U << 0)
#define BTN_SPEED_Pin (1U << 1)
#define BTN_PREV_Pin (1U << 2)
#define BTN_NEXT_Pin (1U << 3)
#define TOUCH_IRQ_Pin (1U << 6)
#define GPIOE ((void *)1)
#define GPIO_PIN_RESET 0
#define GPIO_PIN_SET 1
int HAL_GPIO_ReadPin(void *port, uint16_t pin);
#endif
