#ifndef GPIO_BUTTONS_H
#define GPIO_BUTTONS_H

#include "main.h"

/* UI thread flags 0-3 correspond to the configured button pins. */
#define GPIO_BUTTON_PLAY BTN_PLAY_Pin
#define GPIO_BUTTON_SPEED BTN_SPEED_Pin
#define GPIO_BUTTON_PREV BTN_PREV_Pin
#define GPIO_BUTTON_NEXT BTN_NEXT_Pin
#define GPIO_BUTTONS_FLAGS \
  (GPIO_BUTTON_PLAY | GPIO_BUTTON_SPEED | GPIO_BUTTON_PREV | GPIO_BUTTON_NEXT)

#endif
