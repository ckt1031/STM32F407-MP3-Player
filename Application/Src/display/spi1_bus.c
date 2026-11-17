#include "display/spi1_bus.h"

#include "main.h"

extern SPI_HandleTypeDef hspi1;

static HAL_StatusTypeDef set_prescaler(uint32_t prescaler) {
  if (hspi1.Init.BaudRatePrescaler == prescaler) {
    return HAL_OK;
  }
  if (HAL_SPI_GetState(&hspi1) != HAL_SPI_STATE_READY) {
    return HAL_BUSY;
  }
  hspi1.Init.BaudRatePrescaler = prescaler;
  return HAL_SPI_Init(&hspi1);
}

HAL_StatusTypeDef spi1_bus_init(void) {
  spi1_bus_deselect_all();
  return set_prescaler(SPI_BAUDRATEPRESCALER_16);
}

HAL_StatusTypeDef spi1_bus_set_prescaler(uint32_t prescaler) {
  return set_prescaler(prescaler);
}

void spi1_bus_deselect_all(void) {
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(TOUCH_CS_GPIO_Port, TOUCH_CS_Pin, GPIO_PIN_SET);
}
