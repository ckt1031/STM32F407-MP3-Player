#ifndef TEST_MAIN_H
#define TEST_MAIN_H

#include "stm32f4xx_hal.h"

#define TOUCH_IRQ_Pin (1U << 6)
#define TOUCH_IRQ_GPIO_Port ((GPIO_TypeDef *)0x40021000U)
#define LCD_CS_Pin (1U << 0)
#define LCD_CS_GPIO_Port ((GPIO_TypeDef *)0x40020400U)
#define TOUCH_CS_Pin (1U << 15)
#define TOUCH_CS_GPIO_Port ((GPIO_TypeDef *)0x40020000U)

#endif
