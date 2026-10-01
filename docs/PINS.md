# Pin assignments

Physical pin assignments for the STM32F407ZG (LQFP144), taken from
[`ELEC3300-Project.ioc`](../ELEC3300-Project.ioc). The uses below describe the
project wiring; the `.ioc` does not label the display GPIO outputs. Connect
peripherals to 3.3 V logic.

| STM32 pin | Signal | Use |
| --- | --- | --- |
| PA0 | UART4_TX | UART output to the USB-to-serial adapter's RX. |
| PA1 | UART4_RX | UART input from the adapter's TX. |
| PA5 | SPI1_SCK | Clock for the SPI display. |
| PA6 | SPI1_MISO | SPI input; configured, but unused by the write-only display. |
| PA7 | SPI1_MOSI | Display command and pixel data. |
| PA13 | SYS_JTMS-SWDIO | SWD debug data. |
| PA14 | SYS_JTCK-SWCLK | SWD debug clock. |
| PB0 | GPIO_Output | Display chip select (CS). |
| PB1 | GPIO_Output | Display data/command (DC). |
| PB6 | TIM4_CH1 | Rotary encoder channel A. |
| PB7 | TIM4_CH2 | Rotary encoder channel B. |
| PB10 | GPIO_Output | Display reset (RESET). |
| PB12 | I2S2_WS | MAX98357A LRC / left-right clock. |
| PB13 | I2S2_CK | MAX98357A BCLK / bit clock. |
| PB15 | I2S2_SD | MAX98357A DIN / audio data. |
| PC8 | SDIO_D0 | SD-card data bit 0. |
| PC9 | SDIO_D1 | SD-card data bit 1. |
| PC10 | SDIO_D2 | SD-card data bit 2. |
| PC11 | SDIO_D3 | SD-card data bit 3. |
| PC12 | SDIO_CK | SD-card clock. |
| PD2 | SDIO_CMD | SD-card command line. |

UART uses 115200 baud, 8 data bits, no parity, and one stop bit. The display's
LED/backlight and supply pins are module-specific; power them according to the
display board's requirements. The MAX98357A SD_MODE pin is not assigned to an
STM32 pin in this configuration. SD card, display, and amplifier grounds must
share ground with the MCU.

PA13 and PA14 are configured for **Serial Wire** debugging. PA15, PD12, and
PE6 have no assignments in the current `.ioc`. Virtual pins for FatFs,
FreeRTOS, the TIM1 time base, and the DSP library are software configuration
entries and are not physical connections.

The CubeMX pin assignments and peripheral settings are summarized in
[`CONFIG.md`](CONFIG.md). Keep those settings and any changed pin definitions
in future application code in sync when rewiring. The current application
contains no peripheral behavior.

For a bare EC11-style mechanical encoder, connect its **C** (common) terminal
to MCU ground, **A** to PB6, and **B** to PB7. CubeMX assigns the TIM4
alternate functions and enables internal pull-ups on both signal pins. The
current application does not initialize or start TIM4. No encoder supply
connection is needed for the bare mechanical part. The optional push-switch
terminals, if present, are separate from A/C/B. Pin layouts vary by encoder model, so follow
the printed terminal labels or that model's datasheet.
