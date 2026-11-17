#ifndef DISPLAY_SPI1_BUS_H
#define DISPLAY_SPI1_BUS_H

#include "stm32f4xx_hal.h"

/*
 * SPI1 is shared by the LCD and touch controller. These helpers own only the
 * bus-wide settings; each device owns its chip-select pin. Call from the UI
 * task after CubeMX has initialized SPI1.
 */
HAL_StatusTypeDef spi1_bus_init(void);
HAL_StatusTypeDef spi1_bus_set_prescaler(uint32_t prescaler);
void spi1_bus_deselect_all(void);

#endif
