#include "encoder.h"

#include <stdio.h>

#include "main.h"

#define ENCODER_COUNTS_PER_DETENT 4

static TIM_HandleTypeDef htim4;
static uint16_t last_count;
static int32_t count_remainder;

void encoder_init(void) {
  TIM_Encoder_InitTypeDef encoder_config = {0};

  __HAL_RCC_TIM4_CLK_ENABLE();

  htim4.Instance = TIM4;
  htim4.Init = (TIM_Base_InitTypeDef){
      .Prescaler = 0U,
      .Period = 0xFFFFU,
  };

  encoder_config.EncoderMode = TIM_ENCODERMODE_TI12;
  encoder_config.IC1Polarity = TIM_ICPOLARITY_RISING;
  encoder_config.IC1Selection = TIM_ICSELECTION_DIRECTTI;
  encoder_config.IC1Prescaler = TIM_ICPSC_DIV1;
  encoder_config.IC1Filter = 8U;
  encoder_config.IC2Polarity = TIM_ICPOLARITY_RISING;
  encoder_config.IC2Selection = TIM_ICSELECTION_DIRECTTI;
  encoder_config.IC2Prescaler = TIM_ICPSC_DIV1;
  encoder_config.IC2Filter = 8U;

  if (HAL_TIM_Encoder_Init(&htim4, &encoder_config) != HAL_OK ||
      HAL_TIM_Encoder_Start(&htim4, TIM_CHANNEL_ALL) != HAL_OK) {
    printf("TIM4 encoder init failed\r\n");
    Error_Handler();
  }

  last_count = (uint16_t)__HAL_TIM_GET_COUNTER(&htim4);
}

int32_t encoder_read_detents(void) {
  uint16_t count = (uint16_t)__HAL_TIM_GET_COUNTER(&htim4);
  int16_t delta = (int16_t)(uint16_t)(count - last_count);
  last_count = count;
  count_remainder += delta;

  int32_t detents = count_remainder / ENCODER_COUNTS_PER_DETENT;
  count_remainder %= ENCODER_COUNTS_PER_DETENT;
  return detents;
}
