# STM32CubeMX configuration

Configuration for the Group 32 project on **STM32F407ZGTx** (LQFP144),
generated with STM32CubeMX 6.18.1 and STM32CubeF4 1.28.3. The source of truth
for regeneration is [`ELEC3300-Project.ioc`](../ELEC3300-Project.ioc); the
generated initialization is in `Core/Src/main.c` and
`Core/Src/stm32f4xx_hal_msp.c`.

## Clock tree

- HSI is enabled at 16 MHz; HSE is not selected.
- SYSCLK source is PLLCLK at 96 MHz. The main PLL runs from HSI with
  M=16, N=192, P=2, Q=4, so PLLCLK is 96 MHz and PLLQ is 48 MHz.
- AHB prescaler is `/1`, so HCLK is 96 MHz. APB1 prescaler is `/4`, so
  PCLK1 is 24 MHz (APB1 timers run at 48 MHz). APB2 prescaler is `/2`, so
  PCLK2 is 48 MHz (APB2 timers run at 96 MHz). Voltage scale is 1 with
  3 flash wait states.
- I2S uses the separate PLLI2S: N=192, R=2 (96 MHz I2S clock source).

## Peripheral settings

| Peripheral | CubeMX configuration | Purpose |
| --- | --- | --- |
| SPI1 | Master, two-line, 8-bit, mode 0 (CPOL low, first edge), MSB first, software NSS, prescaler `/8`; 6.0 Mbit/s at 48 MHz PCLK2. | SPI display interface. |
| SDIO / FatFs | Four data pins, rising clock edge, clock bypass and power-save off, hardware flow control off, `ClockDiv=118`. SD initialization starts in 1-bit mode and switches to 4-bit mode after card setup. FatFs mutexes are enabled. | SD card and FAT filesystem. |
| I2S2 (SPI2) | Master transmit, Philips standard, 16-bit data, 48 kHz requested, MCLK off, low polarity, PLLI2S clock, full duplex off. CubeMX reports 47.619 kHz. | MAX98357A audio output. |
| UART4 | Asynchronous TX/RX, 115200 baud, 8-N-1, no hardware flow control, oversampling 16. | Serial console and diagnostics. |
| TIM4 | Initialized by `Application/Src/encoder.c` in encoder mode TI12, prescaler 0, period 65535; PB6/PB7 have internal pull-ups and TIM4 alternate functions assigned in the `.ioc`. | Rotary encoder quadrature inputs (A/B). |
| GPIO | PB0, PB1, and PB10 are push-pull outputs with no pulls and low speed; initial output level is low. | Display CS, DC, and reset. |
| TIM1 | HAL 1 ms time base from the 96 MHz APB2 timer clock, interrupt priority 15. | HAL timing and delays. |

## FreeRTOS and DMA

- FreeRTOS uses CMSIS-RTOS v2 with a 1 kHz SysTick. `mainAppTask` has normal
  priority and a 4096-byte stack. It runs `app_init()` once, then repeatedly
  calls `app_process()` to service LVGL and delay for 5 ms.
- I2S2 TX uses DMA1 Stream 4, Channel 0, in circular mode with 16-bit transfers.
  `audio_init()` starts DMA once, so audio continues while the application task
  handles the display and SD card. SDIO has a separate DMA2 Stream 3 request.
- The application and SD card initialization run inside `mainAppTask`, after
  the scheduler starts. SysTick drives the FreeRTOS tick; TIM1 supplies the
  separate HAL time base.

Peripheral pin assignments and signal purposes are listed in
[`PINS.md`](PINS.md). CubeMX regeneration preserves application calls placed
inside the `main.c` user sections; `Application/Src/app.c` coordinates audio,
encoder, screen, and storage modules. Their headers are in `Application/Inc`.
The display driver is `Application/Src/lcd.c`. CubeMX generated the PB6/PB7
TIM4 alternate-function GPIO setup. The `.ioc` does not enable TIM4 as a
generated peripheral, so `Application/Src/encoder.c` initializes and starts
encoder mode after GPIO setup.
