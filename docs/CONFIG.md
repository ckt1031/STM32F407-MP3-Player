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
| SPI1 | Master, two-line, 8-bit, mode 0 (CPOL low, first edge), MSB first, software NSS, prescaler `/8`; 6.0 Mbit/s at 48 MHz PCLK2. | SPI display interface. |
| SDIO / FatFs | Four data pins, rising clock edge, clock bypass and power-save off, hardware flow control off, `ClockDiv=118`. SD initialization starts in 1-bit mode and switches to 4-bit mode after card setup. FatFs mutexes are enabled. | SD card and FAT filesystem. |
| I2S2 (SPI2) | Master transmit, Philips standard, 16-bit data, 48 kHz requested, MCLK off, low polarity, PLLI2S clock, full duplex off. CubeMX reports 47.619 kHz. | MAX98357A audio output. |
| UART4 | Asynchronous TX/RX, 115200 baud, 8-N-1, no hardware flow control, oversampling 16. | Serial console and diagnostics. |
| USART2 | Asynchronous TX/RX, 115200 baud, 8-N-1, no hardware flow control, oversampling 16. | ESP32-C6 ESP-AT command interface. |
| TIM4 | PB6/PB7 have internal pull-ups and TIM4 alternate functions assigned in the `.ioc`; TIM4 is not initialized or started. | Rotary encoder quadrature inputs (A/B). |
| Display GPIO | PB0 (CS) and PB1 (DC) are push-pull outputs at very high speed with no pulls; CS starts low and DC starts high. PB10 (RESET) is a high-speed push-pull output with a pull-up and starts low. | ILI9341 control signals. |
| Button GPIO | PE0–PE3 have pull-ups and interrupts on both rising and falling edges, with interrupt priority 5. | Play, speed, previous, and next buttons; application actions are not implemented. |
| TIM1 | HAL 1 ms time base from the 96 MHz APB2 timer clock, interrupt priority 15. | HAL timing and delays. |

## FreeRTOS and DMA

- CMSIS-RTOS2 / FreeRTOS: 1 kHz SysTick. `UserInterface` runs LVGL and applies
  queued status updates; `EspAT` sends explicit commands over USART2:
  `AT+RST` (wait for `ready`), `ATE0`, then the BLE advertising sequence in
  [`esp_ble.c`](../Application/Src/esp_ble.c). It probes with `AT` every 2 seconds
  and posts communication status through `UserInterfaceQueue`. A failed command
  triggers another reset on the next iteration. This status indicates ESP-AT
  communication, not a Wi-Fi or internet connection.
- [`esp_at.c`](../Application/Src/esp_at.c) receives one byte per interrupt into
  a static 512-byte ring buffer. Only `EspAT` transmits and parses complete
  response lines: `OK`, `ERROR`, `FAIL`, `busy...`, and reset's `ready`.
  Commands wait up to 2 seconds (10 seconds for reboot), yielding between reads.
  UART errors and buffer overflow fail the current command. There are no extra
  UART worker tasks or dynamic allocations. Wi-Fi settings are left as saved;
  no credentials, automatic Wi-Fi join, or factory restore are configured.
  The module must run official ESP-AT firmware at 115200 baud.
- SPI1 TX: DMA2 Stream 5 / Channel 3, memory-to-peripheral, normal mode,
  byte alignment, memory increment on, peripheral increment off, FIFO off,
  low DMA priority. DMA IRQ priority **5**, subpriority **0**.
- I2S2 TX: DMA1 Stream 4 / Channel 0, circular, 16-bit. SDIO uses DMA2 Stream 3.
- TIM1 supplies HAL's millisecond tick independently of SysTick.

## LCD application

[`lcd.c`](../Application/Src/lcd.c) drives a **240 × 320 ILI9341** and shows
the player title with the ESP32-C6 ESP-AT response status below it.
[`lv_conf.h`](../lv_conf.h) selects `LV_OS_FREERTOS` and a 32 KB LVGL heap.

- Two aligned RGB565 buffers: **20 rows / 9,600 bytes each**, partial rendering.
- Commands use polling; pixels use DMA with RGB565 byte swapping and the full
  byte count. CS stays low during transfers; DC is low for commands, high for data.
- Completion/error IRQs release CS and signal a semaphore. The flush-wait
  callback blocks the task, then LVGL clears flushing. New commands wait for DMA.
- `HAL_GetTick()` supplies LVGL time. Delays yield through `osDelay()` with
  milliseconds rounded up to ticks; the loop uses 5 ms for zero/no-timer results.
- Missing DMA, transfer failures, or a **1-second** completion timeout enter
  `Error_Handler()`. Logging and aborts run in task context.

**Remaining CubeMX setting:** enable **SPI1 global IRQ**, priority **5**,
subpriority **0**, and regenerate. Its handler must call
`HAL_SPI_IRQHandler(&hspi1)` for peripheral errors. TX DMA and its completion
IRQ are already generated; priority 5 permits RTOS semaphore signaling.

Audio, encoder, button actions, and storage application behavior are not
implemented. The MP3 decoder is retained for future use. Panel output has
not been verified on hardware.

References: [LVGL DMA driver contract](https://lvgl.io/docs/open/integration/external_display_controllers/gen_mipi#usage),
[flush-wait callback](https://lvgl.io/docs/open/main-modules/display/setup#flush-wait-callback),
[ESP-AT basic commands](https://docs.espressif.com/projects/esp-at/en/latest/esp32c6/AT_Command_Set/Basic_AT_Commands.html).
