# Pin assignments

STM32F407ZG (LQFP144), 3.3 V logic. Configuration source:
[`ELEC3300-Project.ioc`](../ELEC3300-Project.ioc). Peripheral settings:
[`CONFIG.md`](CONFIG.md).

> This document describes the pin assignments for the STM32F407ZG microcontroller and its connected peripherals, including the ESP32-S3-DevKitC-1, LCD, touch controller, SD card, and audio modules.
It provides a clear mapping of each pin's function and usage in the project.
> But this does NOT include CubeMX configuration, clock, DMA, or interrupt settings. See [`CONFIG.md`](CONFIG.md) for those details.

| STM32 pin | Signal | Use |
| --- | --- | --- |
| PA0 | USART2_CTS | ESP32 GPIO6 (RTS), jumper wire |
| PA1 | USART2_RTS | ESP32 GPIO7 (CTS), jumper wire |
| PA2 | USART2_TX | ESP32 GPIO44 UART RX |
| PA3 | USART2_RX | ESP32 GPIO43 UART TX |
| PA5 | SPI1_SCK | LCD SCK and touch T_CLK |
| PA6 | SPI1_MISO | Touch T_DO |
| PA7 | SPI1_MOSI | LCD MOSI and touch T_DIN |
| PA9 | USART1_TX | Console output |
| PA10 | USART1_RX | USART1 RX (not used by console) |
| PA13 | SYS_JTMS-SWDIO | SWD data |
| PA14 | SYS_JTCK-SWCLK | SWD clock |
| PA15 | TOUCH_CS | Touch T_CS, active low |
| PB0 | LCD_CS | LCD chip select, active low |
| PB1 | LCD_DCX | LCD data/command |
| PB6 | TIM4_CH1 | Rotary encoder A |
| PB7 | TIM4_CH2 | Rotary encoder B |
| PB10 | LCD_RESET | LCD reset, active low |
| PB12 | I2S2_WS | MAX98357A LRC and PCM5102A LCK |
| PB13 | I2S2_CK | MAX98357A BCLK and PCM5102A BCK |
| PB15 | I2S2_SD | MAX98357A DIN and PCM5102A DIN |
| PD12 | AMP_SD_MODE | MAX98357A SD_MODE, open drain |
| PE0 | BTN_PLAY | Play button |
| PE1 | BTN_SPEED | Speed button |
| PE2 | BTN_PREV | Previous button |
| PE3 | BTN_NEXT | Next button |
| PE6 | TOUCH_IRQ | Touch T_IRQ, pull-up input, polled |

## SD card

The onboard TF socket connects directly to SDIO.

| STM32 pin | Signal | Connection |
| --- | --- | --- |
| PC8 | SDIO_D0 | Data 0 |
| PC9 | SDIO_D1 | Data 1 |
| PC10 | SDIO_D2 | Data 2 |
| PC11 | SDIO_D3 | Data 3 |
| PC12 | SDIO_CK | Clock |
| PD2 | SDIO_CMD | Command |

The socket CD contact is unconnected. PF1 is a FatFs card-detect input with an
internal pull-down and reports the card as present.

## PCM5102A

The PCM5102A shares I2S2 with the MAX98357A and feeds the TPA6132 headphone
amplifier.

| Module pin | Connection | Use |
| --- | --- | --- |
| SCK | GND | Selects 3-wire I2S |
| BCK | PB13 / I2S2_CK | Bit clock |
| DIN | PB15 / I2S2_SD | Audio data |
| LCK/LRCK | PB12 / I2S2_WS | Left/right word clock |
| GND | GND | Module ground |
| VIN | 5 V | Regulator input |
| FMT | GND | I2S input format |
| DEMP | GND | De-emphasis off |
| FLT | GND | Normal filter |
| XSMT | A3V3 | Output enabled |
| A3V3 | XSMT | Module 3.3 V rail |
| AGND, pads 12 and 14 | GND | Analog ground |
| ROUT | TPA6132 IN_R | Right channel output |
| LOUT | TPA6132 IN_L | Left channel output |

`A3V3` is the module's regulated 3.3 V rail, not a 5 V input. Connect `XSMT`
high to enable the output. Ground `DEMP`, `FLT`, and `FMT` for no de-emphasis,
the normal filter, and I2S format. See the
[module pad maps and physical checks](footprints/ELEC3300-Group32.pretty/README.md)
and [PCM510xA datasheet](datasheets/PCM5102A.pdf).

## ESP32-S3-DevKitC-1 v1.1

- 5V: power input
- G: common ground
- GPIO44: UART RX to STM32 PA2
- GPIO43: UART TX to STM32 PA3
- GPIO6: UART RTS to STM32 PA0
- GPIO7: UART CTS from STM32 PA1
- GPIO48: RGB LED, not used by the HCI controller firmware

UART: 921600 baud, 8-N-1, RTS/CTS hardware flow control. Power the board from
USB or the 5V pin, not both.

## Wiring

- LCD and touch share SPI1. Select one device at a time. The UI task waits for
  LCD DMA completion before switching buses. The standalone display driver uses
  `/8` (10.5 MHz) for the LCD, slightly above the ILI9341 nominal 10 MHz
  write-clock limit, and `/64` (1.3125 MHz) for touch. Both chip selects are
  high while the prescaler changes. Touch is polled through PE6.
- MAX98357A and PCM5102A share I2S2 and receive the same audio.
- Carrier U4: 5 V on pad 21, GND on pads 22/23/24/44, GPIO44 to PA2, GPIO43 to
  PA3, 3V3 unconnected.
- Buttons PE0-PE3 use pull-ups. EC11 C to GND, A to PB6, B to PB7.
- All modules need common ground. Verify module supply limits and MAX98357A
  SD_MODE wiring. PD12 low holds the amplifier in shutdown. Release it to use
  the module pull-ups for channel selection.
