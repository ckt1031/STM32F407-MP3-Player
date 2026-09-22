# STM32CubeMX configuration

Configuration for the Group 32 project on **STM32F407ZGTx** (LQFP144),
generated with STM32CubeMX 6.18.1 and STM32CubeF4 1.28.3. The source of truth
for regeneration is [`ELEC3300-Project.ioc`](../ELEC3300-Project.ioc); the
generated initialization is in `Core/Src/main.c` and
`Core/Src/stm32f4xx_hal_msp.c`.

## Clock tree

- HSI is enabled at 16 MHz; HSE is not selected.
- SYSCLK source is HSI directly. AHB, APB1, and APB2 prescalers are all `/1`,
  so HCLK, PCLK1, and PCLK2 are 16 MHz. Flash latency is 0 wait states.
- The main PLL is configured from HSI with M=16, N=192, P=2, Q=4, but is not
  selected as SYSCLK. The configured PLL outputs are 96 MHz (PLLCLK) and
  48 MHz (PLLQ).
- I2S uses the separate PLLI2S: N=192, R=2 (96 MHz I2S clock source).

## Peripheral settings

| Peripheral | CubeMX configuration | Purpose |
| --- | --- | --- |
| SPI1 | Master, two-line, 8-bit, mode 0 (CPOL low, first edge), MSB first, software NSS, prescaler `/8`; 2.0 Mbit/s at 16 MHz PCLK2. | SPI display interface. |
| SDIO / FatFs | 1-bit bus, rising clock edge, clock bypass and power-save off, hardware flow control off, `ClockDiv=22`. | SD card and FAT filesystem. |
| I2S2 (SPI2) | Master transmit, Philips standard, 16-bit data, 44 kHz, MCLK off, low polarity, PLLI2S clock, full duplex off. CubeMX reports 44.117 kHz. | Audio output. |
| UART4 | Asynchronous TX/RX, 115200 baud, 8-N-1, no hardware flow control, oversampling 16. | Serial console and diagnostics. |
| GPIO | PB0, PB1, PB10 are push-pull outputs with no pulls and low speed; initial output level is low. | Display CS, DC, and reset control. |
| SysTick | HAL time base; priority 15. | HAL timing and delays. |

Peripheral pin assignments and signal purposes are listed in
[`PINS.md`](PINS.md). CubeMX regeneration preserves application calls placed
inside the `main.c` user sections; application behavior is implemented in
`Core/Src/app.c` and `Core/Src/lcd.c`.
