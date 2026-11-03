# STM32CubeMX configuration

**STM32F407ZGTx (LQFP144), Group 32.** CubeMX 6.18.1 / STM32CubeF4 1.28.3.
[`ELEC3300-Project.ioc`](../ELEC3300-Project.ioc) is the configuration source;
regenerate peripheral settings through CubeMX. Wiring: [`PINS.md`](PINS.md).

## Clock tree

- HSI 16 MHz → PLL M=16, N=192, P=2, Q=4 → SYSCLK/HCLK 96 MHz, PLLQ 48 MHz.
- APB1 `/4`: 24 MHz bus, 48 MHz timers. APB2 `/2`: 48 MHz bus, 96 MHz timers.
- Voltage scale 1; flash latency 3. HSE unused.
- PLLI2S N=192, R=2 supplies a 96 MHz I2S clock.

## Peripheral settings

| Peripheral | CubeMX configuration | Purpose |
| --- | --- | --- |
| SPI1 | Master, two-line, 8-bit, mode 0 (CPOL low, first edge), MSB first, software NSS, prescaler `/32`; 1.5 Mbit/s at 48 MHz PCLK2. | Shared LCD and touch interface. |
| SDIO / FatFs | Four data pins, rising clock edge, clock bypass and power-save off, hardware flow control off, `ClockDiv=118`. SD initialization starts in 1-bit mode and switches to 4-bit mode after card setup. FatFs mutexes are enabled. | SD card and FAT filesystem. |
| I2S2 (SPI2) | Master transmit, Philips standard, 16-bit data, 48 kHz requested, MCLK off, low polarity, PLLI2S clock, full duplex off. CubeMX reports 47.619 kHz. | MAX98357A audio output. |
| UART4 | Asynchronous TX/RX, 115200 baud, 8-N-1, no hardware flow control, oversampling 16. | Serial console and diagnostics. |
| USART2 | Asynchronous TX/RX, 115200 baud, 8-N-1, no hardware flow control, oversampling 16. | PA2/PA3 serial interface; pin configuration retained. |
| TIM4 | Quadrature encoder mode on PB6/PB7 with internal pull-ups and input filters of 15. Initialized by CubeMX code and started during application initialization. | Rotary encoder quadrature inputs (A/B); application actions are not implemented. |
| Display GPIO | PB0 (CS) and PB1 (DC) are push-pull outputs at very high speed with no pulls; CS starts low and DC starts high. PB10 (RESET) is a high-speed push-pull output with a pull-up and starts low. | ILI9341 control signals. |
| Touch GPIO | PA15 (`TOUCH_CS`) is a low-speed push-pull output with pull-up, initially high. PE6 (`TOUCH_IRQ`) is a pull-up input with a falling-edge interrupt through EXTI9_5, priority 5, subpriority 0. | XPT2046 selection and touch detection. |
| Amplifier GPIO | PD12 (`AMP_SD_MODE`) is a low-speed open-drain output with no internal pull, initially low. | MAX98357A shutdown. Driving low holds shutdown; releasing the pin leaves channel selection to external module resistors. |
| Button GPIO | PE0–PE3 have pull-ups and interrupts on both rising and falling edges, with interrupt priority 5. | Play, speed, previous, and next buttons; application actions are not implemented. |
| TIM1 | HAL 1 ms time base from the 96 MHz APB2 timer clock, interrupt priority 15. | HAL timing and delays. |

## FreeRTOS and DMA

- CMSIS-RTOS2 / FreeRTOS: 1 kHz SysTick. `UserInterface` runs LVGL.
- `Storage`, `Audio`, and `ESP32` are placeholders that currently call
  `osDelay(1)`. Their stack allocations are 4 KiB, 24 KiB, and 4 KiB;
  `UserInterface` has 4 KiB. The FreeRTOS heap is 64 KiB.
- SPI1 TX: DMA2 Stream 5 / Channel 3, memory-to-peripheral, normal mode,
  byte alignment, memory increment on, peripheral increment off, FIFO off,
  low DMA priority. DMA IRQ priority **5**, subpriority **0**.
- I2S2 TX: DMA1 Stream 4 / Channel 0, circular, 16-bit. SDIO uses DMA2 Stream 3.
- TIM1 supplies HAL's millisecond tick independently of SysTick.

## LCD application

[`lcd.c`](../Application/Src/lcd.c) drives a **240 × 320 ILI9341** and its
touch input. [`gui.c`](../Application/Src/gui.c) initializes the UI; the home
page lists a hardware test page with left and right touch buttons and a back
button.
[`lv_conf.h`](../lv_conf.h) selects `LV_OS_FREERTOS` and a 16 KiB LVGL heap.

- Two aligned RGB565 buffers: **10 rows / 4,800 bytes each**, partial rendering.
- Commands use polling; pixels use DMA with RGB565 byte swapping and the full
  byte count. CS stays low during transfers; DC is low for commands, high for data.
- Completion/error IRQs release CS and signal a semaphore. The flush-wait
  callback blocks the task, then LVGL clears flushing. New commands wait for DMA.
- `HAL_GetTick()` supplies LVGL time. Delays yield through `osDelay()` with
  milliseconds rounded up to ticks; the loop uses 5 ms for zero/no-timer results.
- Missing DMA, transfer failures, or a **1-second** completion timeout enter
  `Error_Handler()`. Logging and aborts run in task context.
- LVGL polls PENIRQ and reads XPT2046 coordinates in the UI task, waiting for
  LCD DMA before selecting touch. The 200–3900 raw coordinate limits and axis
  directions are starting assumptions: measure and adjust them for the panel
  before relying on touch accuracy. The configured EXTI is not used for input.

**SPI1 error path:** **SPI1 global IRQ** is enabled at priority **5**,
subpriority **0**. `SPI1_IRQHandler` calls `HAL_SPI_IRQHandler(&hspi1)` so
peripheral errors reach `HAL_SPI_ErrorCallback`. TX DMA and its completion IRQ
are generated separately; priority 5 permits the callback to release the RTOS
semaphore.

Playback, encoder/button actions, and storage application behavior are not
implemented. `audio_init()` explicitly clears and initializes the private
decoder state in CCMRAM. TIM4 is started but its count is not yet consumed.
Panel output and touch have not been verified on hardware.

References: [LVGL DMA driver contract](https://lvgl.io/docs/open/integration/external_display_controllers/gen_mipi#usage),
[flush-wait callback](https://lvgl.io/docs/open/main-modules/display/setup#flush-wait-callback).
GPIO behavior: [XPT2046 datasheet](https://files.waveshare.com/wiki/common/XPT2046_Datasheet.pdf)
(2007.5, pin descriptions and PENIRQ output, pp. 9 and 24-25),
[MAX98357A datasheet](datasheets/MAX98357A.pdf)
(Rev 16, SD_MODE and Shutdown Operation, Table 5 and Figure 4, pp. 17-18).
