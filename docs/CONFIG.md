# STM32CubeMX configuration

> This document describes the CubeMX configuration for the STM32F407ZGTx microcontroller used in the ELEC3300 project.
> But this does NOT describe the application behavior.

**STM32F407ZGTx (LQFP144), Group 32.** CubeMX 6.18.1 / STM32CubeF4 1.28.3.
[`ELEC3300-Project.ioc`](../ELEC3300-Project.ioc) is the configuration source;
regenerate peripheral settings through CubeMX. Wiring: [`PINS.md`](PINS.md).

## Clock tree

- HSE 8 MHz → PLL M=8, N=336, P=2, Q=7 → SYSCLK/HCLK 168 MHz, PLLQ 48 MHz.
- APB1 `/4`: 42 MHz bus, 84 MHz timers. APB2 `/2`: 84 MHz bus, 168 MHz timers.
- Voltage scale 1; flash latency 5.
- PLLI2S N=336, R=2 supplies a 168 MHz I2S clock.

## Peripheral settings

| Peripheral | CubeMX configuration | Purpose |
| --- | --- | --- |
| SPI1 | Master, two-line, 8-bit, mode 0 (CPOL low, first edge), MSB first, software NSS, prescaler `/8` initially; 10.5 Mbit/s at 84 MHz PCLK2. | Shared LCD and touch interface. The ILI9341 write clock is limited to 10 MHz, so the standalone driver switches to `/16` (5.25 MHz) for the LCD and `/64` (1.3125 MHz) for touch. |
| SDIO / FatFs | Four data pins, rising clock edge, clock bypass and power-save off, hardware flow control off, `ClockDiv=118`. FatFs mutexes are enabled. | SD card and FAT filesystem. |
| I2S2 (SPI2) | Master transmit, Philips standard, 16-bit data, 48 kHz requested, MCLK off, low polarity, PLLI2S clock, full duplex off. CubeMX reports 48.165 kHz. | MAX98357A and PCM5102A audio output. |
| USART1 | Asynchronous TX/RX, 115200 baud, 8-N-1, no hardware flow control; global interrupt priority 5. | PA9 console output; RX is unused. |
| USART2 | Asynchronous TX/RX, 115200 baud, 8-N-1, no hardware flow control, oversampling 16; RX uses circular DMA1 Stream 5 / Channel 4. | PA2/PA3 serial interface. |
| TIM4 | Quadrature encoder mode on PB6/PB7 with internal pull-ups, input filters of 15, and global interrupt priority 5. | Rotary encoder quadrature inputs (A/B). |
| Display GPIO | PB0 (CS) and PB1 (DC) are push-pull outputs at very high speed with no pulls; CS starts low and DC starts high. PB10 (RESET) is a high-speed push-pull output with a pull-up and starts low. | ILI9341 control signals. |
| Touch GPIO | PA15 (`TOUCH_CS`) is a low-speed push-pull output with pull-up, initially high. PE6 (`TOUCH_IRQ`) is a pull-up input; no EXTI line is configured. | XPT2046 selection and touch detection. The UI task polls PE6 before reading coordinates. |
| Amplifier GPIO | PD12 (`AMP_SD_MODE`) is a low-speed open-drain output with no internal pull, initially low. | MAX98357A shutdown. |
| Button GPIO | PE0–PE3 have pull-ups and interrupts on falling edges, with interrupt priority 5. | Play, speed, previous, and next buttons. |
| TIM1 | HAL 1 ms time base from the 168 MHz APB2 timer clock, interrupt priority 15. | HAL timing and delays. |

## FreeRTOS and DMA

- CMSIS-RTOS2 / FreeRTOS: 1 kHz SysTick and a 64 KiB heap.
- Task stacks: `UserInterface` 8 KiB, `Storage` 4 KiB, `Audio` 24 KiB,
  `ESP32` 4 KiB, `Input` 1 KiB; all dynamically allocated.
- SPI1 TX: DMA2 Stream 5 / Channel 3, memory-to-peripheral, normal mode,
  byte alignment, memory increment on, peripheral increment off, FIFO off,
  low DMA priority. DMA IRQ priority **5**, subpriority **0**.
- I2S2 TX: DMA1 Stream 4 / Channel 0, circular, 16-bit. SDIO uses DMA2 Stream 3.
- SPI1 and SDIO global IRQs: priority 5, subpriority 0.
- USART2 and DMA1 Stream 5 IRQs: priority 5, subpriority 0. UART IDLE
  events delimit received DMA bursts.
- TIM1 supplies HAL's millisecond tick independently of SysTick.

## Runtime music sample rates

CubeMX initializes I2S2 for 48 kHz. The application also accepts 44.1 kHz
tracks. Before each track starts, with the previous DMA transfer stopped,
`audio_output.c` sets `hi2s2.Init.AudioFreq` to the decoded rate and calls
`HAL_I2S_Init()`. The pinned HAL recomputes the I2S divider from the existing
168 MHz PLLI2S clock. No PLL, pin, DMA or IRQ settings are changed.

With 16-bit stereo slots and MCLK disabled, RM0090 Rev 19, section 28.4.4,
gives `Fs = I2SCLK / (32 * (2 * I2SDIV + ODD))`. The HAL's integer-divider
selection gives the following derived rates, not board measurements:

| Requested | I2SDIV | ODD | Derived output rate | Error |
| --- | ---: | ---: | ---: | ---: |
| 44100 Hz | 59 | 1 | 44117.647 Hz | +0.0400% |
| 48000 Hz | 54 | 1 | 48165.138 Hz | +0.3440% |

The MAX98357A supports 44.1/48 kHz (datasheet LRCLK section); the PCM5102A
supports both with its existing three-wire BCK PLL setup (SLAS859C, Table 11).
See the checked-in [MAX98357A](datasheets/MAX98357A.pdf),
[PCM5102A](datasheets/PCM5102A.pdf), and
[STM32 reference manual](datasheets/stm32f407-reference-sheet.pdf).
