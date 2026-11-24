# STM32 configuration

The STM32F407ZGTx project uses STM32CubeMX 6.18.1 and STM32CubeF4 1.28.3. [`ELEC3300-Project.ioc`](../ELEC3300-Project.ioc) is the configuration source; use CubeMX to change peripheral settings. See [PINS.md](PINS.md) for wiring.

## Clocks

- The 8 MHz HSE feeds the main PLL: M=8, N=336, P=2, Q=7. SYSCLK and HCLK are 168 MHz; PLLQ supplies 48 MHz.
- APB1 runs at 42 MHz with 84 MHz timer clocks. APB2 runs at 84 MHz with 168 MHz timer clocks.
- Voltage scale is 1 and flash latency is 5 wait states. PLLI2S N=336, R=2 supplies the nominal 168 MHz I2S clock.

## Peripherals

| Peripheral | Configuration |
| --- | --- |
| SPI1 | Master, two-line, 8-bit, mode 0, MSB first, software NSS. The LCD uses `/8` (10.5 MHz); the UI task switches to `/64` (1.3125 MHz) for touch and restores `/8`. The LCD clock is above the ILI9341 nominal 10 MHz limit. |
| SDIO / FatFs | Rising edge, `ClockDiv=0`, clock bypass, power save and hardware flow control disabled. PLL48CLK is 48 MHz, so `SDIO_CK` is 48 / (0 + 2) = 24 MHz. The card driver initializes in one-bit mode, then selects four-bit mode. FatFs mutexes are enabled. |
| I2S2 | Master transmit, Philips standard, 16-bit, 48 kHz requested, MCLK off, low clock polarity and full duplex off. CubeMX reports 48.165 kHz. |
| USART1 | 115200 baud, 8-N-1, TX/RX, no flow control. PA9 supplies console output; RX is unused. |
| USART2 | 921600 baud, 8-N-1, TX/RX with RTS/CTS hardware flow control on PA1/PA0. RX and TX transfer BTstack blocks directly using normal DMA for the ESP32-S3 HCI H4 link. |
| TIM4 | Quadrature encoder on PB6/PB7, with pull-ups and input filters set to 15. |
| TIM1 | HAL 1 ms time base, separate from the FreeRTOS SysTick. |

LCD CS and DC are push-pull outputs; CS starts low and DC starts high. LCD reset is a push-pull output with a pull-up and starts low. Touch CS starts high. PE6 is a pull-up input with interrupts on both edges; the interrupt wakes the UI task, which polls the pin and reads touch coordinates. PD12 is an open-drain amplifier shutdown output and starts low. PE0–PE3 have pull-ups and falling-edge interrupts for the buttons.

## FreeRTOS, DMA and interrupts

FreeRTOS uses a 1 kHz tick and a 64 KiB heap. Application task stacks are dynamically allocated: UI 4 KiB, Storage 4 KiB, Audio 24 KiB, BLE 6 KiB and Input 1 KiB.

| Transfer | DMA | Mode and alignment |
| --- | --- | --- |
| SPI1 TX | DMA2 Stream 5, Channel 3 | Normal, byte |
| I2S2 TX | DMA1 Stream 4, Channel 0 | Circular, halfword |
| SDIO | DMA2 Stream 3, Channel 4 | Peripheral flow control, word |
| USART2 RX | DMA1 Stream 5, Channel 4 | Normal, byte |
| USART2 TX | DMA1 Stream 6, Channel 4 | Normal, byte |

The DMA, SPI1, SDIO, USART1, USART2, TIM4, button and touch interrupts use priority 5, subpriority 0. TIM1 and SysTick use priority 15.

## Music sample rates

CubeMX initializes I2S2 for 48 kHz. The audio task also accepts 44.1 kHz tracks and reinitializes the I2S divider for the decoded rate after stopping the previous DMA transfer. It leaves the PLL, pins, DMA and interrupts unchanged.

For 16-bit stereo with MCLK disabled, the reference manual gives `Fs = I2SCLK / (32 * (2 * I2SDIV + ODD))`. With the nominal 168 MHz I2S clock, the HAL selects these rates; they are calculated, not measured on the board:

| Requested | I2SDIV | ODD | Derived rate | Error |
| --- | ---: | ---: | ---: | ---: |
| 44,100 Hz | 59 | 1 | 44,117.647 Hz | +0.0400% |
| 48,000 Hz | 54 | 1 | 48,165.138 Hz | +0.3440% |

See the [STM32 reference manual](datasheets/stm32f407-reference-sheet.pdf), [MAX98357A datasheet](datasheets/MAX98357A.pdf) and [PCM5102A datasheet](datasheets/PCM5102A.pdf).

## Build options

`XPT2046_REVERSED_DEFAULT` selects the reversed XPT2046 axis mapping at startup. Pass `-DXPT2046_REVERSED_DEFAULT=ON` to CMake for panels that need it; the default orientation matches the current board.
