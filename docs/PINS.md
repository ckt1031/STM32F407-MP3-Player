# Pin assignments

**STM32F407ZG (LQFP144).** Assignments from
[`ELEC3300-Project.ioc`](../ELEC3300-Project.ioc); use **3.3 V logic**.
Display labels generate the HAL pin macros. Settings: [`CONFIG.md`](CONFIG.md).

| STM32 pin | Signal | Use |
| --- | --- | --- |
| PA0 | UART4_TX | UART output to the USB-to-serial adapter's RX. |
| PA1 | UART4_RX | UART input from the adapter's TX. |
| PA5 | SPI1_SCK | Clock for the SPI display. |
| PA6 | SPI1_MISO | SPI input; configured, but unused by the write-only display. |
| PA7 | SPI1_MOSI | Display command and pixel data. |
| PA13 | SYS_JTMS-SWDIO | SWD debug data. |
| PA14 | SYS_JTCK-SWCLK | SWD debug clock. |
| PB0 | LCD_CS / GPIO_Output | Display chip select (CS), active low. |
| PB1 | LCD_DCX / GPIO_Output | Display data/command (DC): low for commands, high for data. |
| PB6 | TIM4_CH1 | Rotary encoder channel A. |
| PB7 | TIM4_CH2 | Rotary encoder channel B. |
| PB10 | LCD_RESET / GPIO_Output | Display reset (RESET), active low. |
| PB12 | I2S2_WS | MAX98357A LRC / left-right clock. |
| PB13 | I2S2_CK | MAX98357A BCLK / bit clock. |
| PB15 | I2S2_SD | MAX98357A DIN / audio data. |
| PC8 | SDIO_D0 | SD-card data bit 0. |
| PC9 | SDIO_D1 | SD-card data bit 1. |
| PC10 | SDIO_D2 | SD-card data bit 2. |
| PC11 | SDIO_D3 | SD-card data bit 3. |
| PC12 | SDIO_CK | SD-card clock. |
| PD2 | SDIO_CMD | SD-card command line. |
| PE0 | BTN_PLAY / EXTI0 | Play button. |
| PE1 | BTN_SPEED / EXTI1 | Speed button. |
| PE2 | BTN_PREV / EXTI2 | Previous button. |
| PE3 | BTN_NEXT / EXTI3 | Next button. |

## Wiring notes

- UART: **115200, 8-N-1**; MCU TX → adapter RX, MCU RX → adapter TX.
- LCD supply/backlight requirements depend on the module. All peripherals
  must share ground with the MCU. MAX98357A SD_MODE has no assigned MCU pin.
- Buttons PE0–PE3 use pull-ups and interrupts on both edges; actions are unimplemented.
- Bare EC11 encoder: **C → GND, A → PB6, B → PB7**. Both signals have pull-ups;
  TIM4 is not started. The bare encoder needs no supply; any push switch is separate.
  Check the encoder's terminal labels before wiring.
- PA13/PA14 use Serial Wire debugging. PA15, PD12, and PE6 are unassigned.
  FatFs/FreeRTOS/TIM1/DSP virtual pins are software entries.

Keep wiring, CubeMX settings, and HAL pin definitions in sync. See
[`CONFIG.md`](CONFIG.md) for LCD DMA behavior and the remaining SPI1 IRQ setting.
