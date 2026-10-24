# Pin assignments

**STM32F407ZG (LQFP144), 3.3 V logic.** Existing assignments come from
[`ELEC3300-Project.ioc`](../ELEC3300-Project.ioc). † marks additional
PCM5102A wiring to already configured I2S pins. See [`CONFIG.md`](CONFIG.md)
for settings. Touchscreen and amplifier-control actions are not implemented.

| STM32 pin | Signal | Use |
| --- | --- | --- |
| PA0 | UART4_TX | Debug UART TX; no carrier PCB debug header. |
| PA1 | UART4_RX | Debug UART RX; no carrier PCB debug header. |
| PA2 | USART2_TX | Carrier connection to ESP32-S3 GPIO6; ESP firmware must configure it as UART RX. |
| PA3 | USART2_RX | Carrier connection to ESP32-S3 GPIO7; ESP firmware must configure it as UART TX. |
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

## ESP32-S3-DevKitC-1 v1.1

Reference: [board user guide](datasheets/ESP32-S3-DevKitC-1_v1.1.pdf),
section 1.1, especially Header Block (printed pages 7-8). Pin numbers below
refer to the board's **J1/J3 headers**.

| Board header | Signal / GPIO | Connection or purpose |
| --- | --- | --- |
| J1 pins 1, 2 | 3V3 | 3.3 V rail; do not connect 5 V here. |
| J1 pin 21 | 5V | 5 V supply input when not powered over USB. |
| J1 pin 22; J3 pins 1, 21, 22 | G / GND | Common ground with STM32. |
| J1 pin 3 | RST / EN | Reset; the onboard RESET button pulls this low. |
| J3 pin 3 | RX / GPIO44 | Current ESP firmware UART RX; unused by the carrier. |
| J3 pin 2 | TX / GPIO43 | Current ESP firmware UART TX; unused by the carrier. |
| J3 pin 20 | GPIO19 / USB D- | Routed to the native USB port for flashing and USB CDC. |
| J3 pin 19 | GPIO20 / USB D+ | Routed to the native USB port for flashing and USB CDC. |
| J3 pin 14 | GPIO0 | Onboard BOOT button for download-mode entry. |
| J3 pin 10 | GPIO38 | Onboard RGB LED on v1.1. |

The STM32 USART2 pins are configured at **115200 baud, 8-N-1**, without flow
control. The KiCad carrier routes PA2/PA3 to ESP32 GPIO6/GPIO7, respectively.
`ESP32-S3/src/main.cpp` currently configures `Serial1` at 115200 baud with
RX=GPIO44 and TX=GPIO43 and handles newline-delimited commands; USB CDC `Serial`
provides diagnostics. Set the ESP firmware to RX=GPIO6 and TX=GPIO7 for this
carrier. STM32 USART2 is initialized, but the application has no ESP32
communication task. Firmware changes on both MCUs are required before this link
can work. The onboard USB-to-UART bridge shares the board's TX/RX header pins;
if using those pins for jumper wiring instead, avoid simultaneous driving of RX
by the bridge and STM32 PA2.

- Power the board over USB for normal use; use 3.3 V UART logic and common ground.
  Do not combine USB power with an external supply on the 5V or 3V3 headers.
- Use the onboard BOOT/RESET buttons to enter download mode.
- GPIO35-GPIO37 are reserved on board variants with Octal SPI flash/PSRAM.

## Wiring notes

- The LCD and **XPT2046** share SPI1. Keep each device's CS inactive while using
  the other. PA15 and PE6 are configured; touch input still needs an application
  driver. SPI mode and clock must suit both devices.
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
  A → PB6, B → PB7. TIM4 starts during application initialization; encoder
  and button actions are unimplemented.
- All modules need common ground. LCD supply/backlight and module supply ranges
  depend on the breakout. Verify the **MAX98357A** board's SD_MODE wiring before
  connecting PD12. PD12 drives low for shutdown; setting its output high releases
  the open-drain pin so the module's external pull-up/channel-selection resistors
  determine SD_MODE. The MCU's internal pull-up is disabled.
- FatFs/FreeRTOS/TIM1/DSP virtual pins are software entries. Keep wiring,
  CubeMX settings, and HAL pin definitions in sync.
