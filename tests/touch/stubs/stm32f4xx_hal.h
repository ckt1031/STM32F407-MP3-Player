#ifndef TEST_STM32F4XX_HAL_H
#define TEST_STM32F4XX_HAL_H

#include <stdint.h>

typedef enum { HAL_OK, HAL_ERROR } HAL_StatusTypeDef;
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
typedef struct {
  uint32_t unused;
} GPIO_TypeDef;
typedef struct {
  uint32_t unused;
} SPI_HandleTypeDef;

#define SPI_BAUDRATEPRESCALER_8 0x10U
#define SPI_BAUDRATEPRESCALER_64 0x40U

GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin);
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state);
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *spi,
                                          const uint8_t *tx, uint8_t *rx,
                                          uint16_t size, uint32_t timeout);

#endif
