#include "gpio/gpio_buttons.h"

/* Forward button edges; other EXTI owners can be routed here as needed. */
void HAL_GPIO_EXTI_Callback(uint16_t pin) {
  gpio_buttons_edge(pin);
}
