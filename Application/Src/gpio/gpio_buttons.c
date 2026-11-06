#include "gpio/gpio_buttons.h"

#include "cmsis_os2.h"

extern osThreadId_t UserInterfaceHandle;

void HAL_GPIO_EXTI_Callback(uint16_t pin) {
  if ((pin & GPIO_BUTTONS_FLAGS) == 0U) {
    return;
  }

  osKernelState_t state = osKernelGetState();
  if (state != osKernelRunning && state != osKernelLocked) {
    return;
  }

  if (HAL_GPIO_ReadPin(GPIOE, pin) == GPIO_PIN_RESET) {
    (void)osThreadFlagsSet(UserInterfaceHandle, pin);
  }
}
