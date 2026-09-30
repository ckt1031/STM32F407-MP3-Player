# Pin assignments

Pinout for the STM32F407ZG (Group 32 project). Signal names follow the
STM32 alternate-function names. Connect peripherals to 3.3 V logic.

| STM32 pin | Signal | Use |
| --- | --- | --- |
| PA0 | UART4 TX | UART output to the USB-to-serial adapter's RX. |
| PA1 | UART4 RX | UART input from the adapter's TX. |
| PA5 | SPI1 SCK | Clock for the SPI display. |
| PA6 | SPI1 MISO | SPI input; configured, but unused by the write-only display. |
| PA7 | SPI1 MOSI | Display command and pixel data. |
| PA15 | GPIO input | Pause/resume button KEY_PA15; connects the pin to ground when pressed. |
| PB0 | GPIO output | Display chip select (CS). |
| PB1 | GPIO output | Display data/command (DC). |
| PB6 | TIM4_CH1 | Rotary encoder channel A. |
| PB7 | TIM4_CH2 | Rotary encoder channel B. |
| PB10 | GPIO output | Display reset (RESET). |
| PB12 | I2S2 WS | MAX98357A LRC / left-right clock. |
| PB13 | I2S2 CK | MAX98357A BCLK / bit clock. |
| PB15 | I2S2 SD | MAX98357A DIN / audio data. |
| PC8 | SDIO D0 | SD-card data bit 0. |
| PC9 | SDIO D1 | SD-card data bit 1. |
| PC10 | SDIO D2 | SD-card data bit 2. |
| PC11 | SDIO D3 | SD-card data bit 3. |
| PC12 | SDIO CK | SD-card clock. |
| PD2 | SDIO CMD | SD-card command line. |
| PD12 | GPIO output | LED blinking test. |
| PE6 | GPIO input | Playback speed button KEY_PE6; connects the pin to ground when pressed. Cycles 0.5x, 1.0x, 1.5x, 2.0x (default 1.0x). |

UART uses 115200 baud, 8 data bits, no parity, and one stop bit. The display's
LED/backlight and supply pins are module-specific; power them according to the
display board's requirements. The MAX98357A SD_MODE pin is not assigned to an
STM32 pin in this configuration. SD card, display, and amplifier grounds must
share ground with the MCU.

PA15 and PE6 use internal pull-ups, so each button reads high when released and
low when pressed. PA15 also has a JTAG function; select **Serial Wire** under
CubeMX **System Core → SYS → Debug** to retain SWD debugging while using PA15
as a button input.

The CubeMX pin assignments and peripheral settings are summarized in
[`CONFIG.md`](CONFIG.md). Keep those settings and any changed pin definitions
in the application (for example, `Application/Src/lcd.c`) in sync when rewiring.

For a bare EC11-style mechanical encoder, connect its **C** (common) terminal
to MCU ground, **A** to PB6, and **B** to PB7. CubeMX configures TIM4 in encoder
alternate-function mode and enables internal pull-ups on both signal pins;
`Application/Src/encoder.c` initializes TIM4's encoder mode. No encoder supply
connection is needed for the bare mechanical part. The optional push-switch
terminals, if present, are separate from A/C/B. Pin layouts vary by encoder model, so follow
the printed terminal labels or that model's datasheet.
