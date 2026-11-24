#include "display/xpt2046.h"
#include "gpio/gpio_buttons.h"

/* Route shared EXTI sources to their owning task handlers. Button debounce and
 * touch SPI access run in task context. */
void HAL_GPIO_EXTI_Callback(uint16_t pin) {
  if ((pin & TOUCH_IRQ_Pin) != 0U) {
    xpt2046_irq_handler();
  }

  if ((pin & GPIO_BUTTONS_FLAGS) != 0U) {
    gpio_buttons_irq_handler(pin);
  }
}
