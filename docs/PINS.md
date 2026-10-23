# Pin assignments

**STM32F407ZG (LQFP144), 3.3 V logic.** Existing assignments come from
[`ELEC3300-Project.ioc`](../ELEC3300-Project.ioc). † marks proposed additional
PCM5102A wiring to already configured I2S pins. See [`CONFIG.md`](CONFIG.md)
for settings. Touchscreen and amplifier-control actions are not implemented.

| STM32 pin | Signal | Use |
| --- | --- | --- |
| PA0 | UART4_TX | USB-to-serial adapter RX. |
| PA1 | UART4_RX | USB-to-serial adapter TX. |
| PA2 | USART2_TX | USART2 serial interface TX. |
| PA3 | USART2_RX | USART2 serial interface RX. |
| PA5 | SPI1_SCK | LCD SCK and **XPT2046** T_CLK. |
| PA6 | SPI1_MISO | **XPT2046** T_DO. |
| PA7 | SPI1_MOSI | LCD MOSI and **XPT2046** T_DIN. |
| PA13 | SYS_JTMS-SWDIO | SWD debug data. |
| PA14 | SYS_JTCK-SWCLK | SWD debug clock. |
| PA15 | TOUCH_CS / GPIO_Output | **XPT2046** T_CS, active low; push-pull with pull-up, starts high (inactive). |
| PB0 | LCD_CS / GPIO_Output | LCD chip select, active low. |
| PB1 | LCD_DCX / GPIO_Output | LCD data/command. |
| PB6 | TIM4_CH1 | Rotary encoder A. |
| PB7 | TIM4_CH2 | Rotary encoder B. |
| PB10 | LCD_RESET / GPIO_Output | LCD reset, active low. |
| PB12 | I2S2_WS | **MAX98357A** LRC and shared **PCM5102A** LCK†. |
| PB13 | I2S2_CK | **MAX98357A** BCLK and shared **PCM5102A** BCK†. |
| PB15 | I2S2_SD | **MAX98357A** DIN and shared **PCM5102A** DIN†. |
| PD12 | AMP_SD_MODE / GPIO_Output | **MAX98357A** SD_MODE; open-drain, starts low (shutdown). |
| PE0 | BTN_PLAY / EXTI0 | Play button. |
| PE1 | BTN_SPEED / EXTI1 | Speed button. |
| PE2 | BTN_PREV / EXTI2 | Previous button. |
| PE3 | BTN_NEXT / EXTI3 | Next button. |
| PE6 | TOUCH_IRQ / EXTI6 | **XPT2046** T_IRQ; pull-up, falling edge, EXTI9_5 IRQ priority 5. |

## Onboard SD-card slot

The board schematic routes these SDIO pins directly to the onboard TF-card
socket. No jumper wiring is needed for that slot.

| STM32 pin | Signal | SD-card connection |
| --- | --- | --- |
| PC8 | SDIO_D0 | Data 0. |
| PC9 | SDIO_D1 | Data 1. |
| PC10 | SDIO_D2 | Data 2. |
| PC11 | SDIO_D3 | Data 3. |
| PC12 | SDIO_CK | Clock. |
| PD2 | SDIO_CMD | Command. |

The socket's CD contact is marked not connected in the schematic. PF1 is assigned
in CubeMX as a software-only FatFs detect placeholder; its internal pull-down
makes the driver always report “card present.” PF1 is **not wired to the socket's
CD contact**, so this configuration does not detect card insertion or removal.

## Wiring notes

- The LCD and **XPT2046** share SPI1. Keep each device's CS inactive while using
  the other. PA15 and PE6 are configured; touch input still needs an application
  driver. SPI mode and clock must suit both devices.
- The **PCM5102A** and **MAX98357A** are I2S receivers and can share PB12/PB13/PB15.
  Both then play the same audio. Leave **PCM5102A** SCK unconnected if supported by
  the breakout. Check its supply requirements. Line out needs an amplifier or
  powered speaker.
- PA2/PA3 remain configured for USART2. PA0/PA1 remain the debug UART.
- Buttons PE0–PE3 use pull-ups and interrupts on both edges. EC11: C → GND,
  A → PB6, B → PB7. TIM4 starts during application initialization; encoder
  and button actions are unimplemented.
- All modules need common ground. LCD supply/backlight and module supply ranges
  depend on the breakout. Verify the **MAX98357A** board's SD_MODE wiring before
  connecting PD12. PD12 drives low for shutdown; setting its output high releases
  the open-drain pin so the module's external pull-up/channel-selection resistors
  determine SD_MODE. The MCU's internal pull-up is disabled.
- FatFs/FreeRTOS/TIM1/DSP virtual pins are software entries. Keep wiring,
  CubeMX settings, and HAL pin definitions in sync.
