# Pin assignments

**STM32F407ZG (LQFP144), 3.3 V logic.** Existing assignments come from
[`ELEC3300-Project.ioc`](../ELEC3300-Project.ioc). † marks proposed additions
that still need CubeMX configuration. See [`CONFIG.md`](CONFIG.md) for settings.

| STM32 pin | Signal | Use |
| --- | --- | --- |
| PA0 | UART4_TX | Debug UART TX; no carrier PCB debug header. |
| PA1 | UART4_RX | Debug UART RX; no carrier PCB debug header. |
| PA2 | USART2_TX | ESP32-S3 GPIO6, configured as UART RX. |
| PA3 | USART2_RX | ESP32-S3 GPIO7, configured as UART TX. |
| PA5 | SPI1_SCK | LCD SCK and **XPT2046** T_CLK†. |
| PA6 | SPI1_MISO | **XPT2046** T_DO†. |
| PA7 | SPI1_MOSI | LCD MOSI and **XPT2046** T_DIN†. |
| PA13 | SYS_JTMS-SWDIO | SWD debug data. |
| PA14 | SYS_JTCK-SWCLK | SWD debug clock. |
| PA15† | GPIO | **XPT2046** T_CS, active low. |
| PB0 | LCD_CS / GPIO_Output | LCD chip select, active low. |
| PB1 | LCD_DCX / GPIO_Output | LCD data/command. |
| PB6 | TIM4_CH1 | Rotary encoder A. |
| PB7 | TIM4_CH2 | Rotary encoder B. |
| PB10 | LCD_RESET / GPIO_Output | LCD reset, active low. |
| PB12 | I2S2_WS | **MAX98357A** LRC and shared **PCM5102A** LCK†. |
| PB13 | I2S2_CK | **MAX98357A** BCLK and shared **PCM5102A** BCK†. |
| PB15 | I2S2_SD | **MAX98357A** DIN and shared **PCM5102A** DIN†. |
| PD12† | GPIO | **MAX98357A** SD_MODE for speaker shutdown control. |
| PE0 | BTN_PLAY / EXTI0 | Play button. |
| PE1 | BTN_SPEED / EXTI1 | Speed button. |
| PE2 | BTN_PREV / EXTI2 | Previous button. |
| PE3 | BTN_NEXT / EXTI3 | Next button. |
| PE6† | GPIO | **XPT2046** T_IRQ. |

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
  the other. PA15 and PE6 need CubeMX setup. SPI mode and clock must suit both.
- The **PCM5102A** and **MAX98357A** are I2S receivers and can share PB12/PB13/PB15.
  Both then play the same audio. The KiCad carrier connects the GY-PCM5102A
  module's SCK to GND for three-wire I2S, VIN to +5V, and both AGND pads to GND.
  Set the module straps to FMT=L, DEMP=L, FLT=L, XSMT=H. Its L/R line outputs feed
  the TPA6132 module, powered from +3.3V, which drives the headphone jack. See
  [module pad maps and physical checks](footprints/ELEC3300-Group32.pretty/README.md).
- PA2/PA3 remain configured for USART2. The carrier uses the ESP32-S3-DevKitC
  module (U4): GPIO6=ESP RX and GPIO7=ESP TX, requiring that mapping in ESP
  firmware. U4 gets +5V on pad 21 and common GND on pads 22/23/24/44; its 3V3
  header pads are unconnected. PA0/PA1 remain the debug UART in STM32 firmware,
  but J7 UART_DEBUG is excluded from the carrier PCB and BOM.
- Buttons PE0–PE3 use pull-ups and interrupts on both edges. EC11: C → GND,
  A → PB6, B → PB7. TIM4 is not started. Button actions are unimplemented.
- All modules need common ground. LCD supply/backlight and module supply ranges
  depend on the breakout. Verify the **MAX98357A** board's SD_MODE wiring before
  connecting PD12.
- FatFs/FreeRTOS/TIM1/DSP virtual pins are software entries. Keep wiring,
  CubeMX settings, and HAL pin definitions in sync.
