#ifndef TEST_STM32F4XX_HAL_H
#define TEST_STM32F4XX_HAL_H

#include <stdint.h>

typedef enum { HAL_OK, HAL_ERROR } HAL_StatusTypeDef;
typedef struct {
  const void *Instance;
  uint16_t counter;
} TIM_HandleTypeDef;

extern uint32_t SystemCoreClock;

extern const uint8_t test_tim4;
#define TIM4 (&test_tim4)
#define TIM_CHANNEL_ALL 0x3cU
#define __HAL_TIM_GET_COUNTER(timer) ((timer)->counter)

HAL_StatusTypeDef HAL_TIM_Encoder_Start_IT(TIM_HandleTypeDef *timer,
                                           uint32_t channel);
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *timer);

#endif
