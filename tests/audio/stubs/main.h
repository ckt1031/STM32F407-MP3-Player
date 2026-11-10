#ifndef TEST_MAIN_H
#define TEST_MAIN_H
#include <stdint.h>
typedef enum { HAL_OK, HAL_ERROR } HAL_StatusTypeDef;
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
typedef struct {
  uint32_t remaining;
} DMA_HandleTypeDef;
typedef struct {
  DMA_HandleTypeDef *hdmatx;
  struct {
    uint32_t AudioFreq;
  } Init;
} I2S_HandleTypeDef;
#define AMP_SD_MODE_GPIO_Port ((void *)1)
#define AMP_SD_MODE_Pin 1U
#define __HAL_DMA_GET_COUNTER(dma) ((dma)->remaining)
void HAL_GPIO_WritePin(void *port, uint16_t pin, GPIO_PinState value);
HAL_StatusTypeDef HAL_I2S_Init(I2S_HandleTypeDef *i2s);
HAL_StatusTypeDef HAL_I2S_Transmit_DMA(I2S_HandleTypeDef *i2s,
                                       uint16_t *samples, uint16_t count);
HAL_StatusTypeDef HAL_I2S_DMAStop(I2S_HandleTypeDef *i2s);
HAL_StatusTypeDef HAL_I2S_DMAPause(I2S_HandleTypeDef *i2s);
HAL_StatusTypeDef HAL_I2S_DMAResume(I2S_HandleTypeDef *i2s);
#endif
