# Agent Instructions for ELEC3300-Project

## Project overview

- Target: STM32F407ZGTx (Cortex-M4), configured in `ELEC3300-Project.ioc`.
- Firmware: STM32Cube HAL, CMSIS-RTOS v2 / FreeRTOS, FatFs, LVGL, and minimp3.
- Build: CMake presets with Ninja and the ARM GNU toolchain (`arm-none-eabi-gcc`).
- Hardware configuration and pin assignments are documented in `docs/CONFIG.md` and `docs/PINS.md`.

## Editing boundaries

- Treat `ELEC3300-Project.ioc` as the source of truth for pins, clocks, peripherals, DMA, and FreeRTOS configuration. Change these settings in STM32CubeMX, then review regenerated files before keeping them.
- In CubeMX-generated files such as `Core/Src/main.c`, keep application changes inside `/* USER CODE BEGIN ... */` / `/* USER CODE END ... */` sections. Do not hand-edit generated initialization such as `SystemClock_Config()` or `MX_GPIO_Init()` outside those sections.
- Keep application behavior in `Application/Src/` with public headers in `Application/Inc/`. `app.c` coordinates the audio, encoder, screen, and storage modules; `lcd.c` drives the display, and `minimp3.c` integrates the decoder. The root `CMakeLists.txt` registers these files alongside the generated CMake target.
- Do not edit vendored code in `Drivers/` or `Middlewares/Third_Party/` for application changes.
- Use HAL/LL APIs where available instead of direct register writes. Check HAL return values where the API reports failures.
- Never call blocking functions such as `HAL_Delay()` or long `HAL_UART_Transmit()` operations from an ISR or a FreeRTOS critical section. Use a task, DMA, callback, or flag as appropriate.

## Build and CubeMX checks

```bash
cmake --preset Debug
cmake --build --preset Debug
```

## Directory map

- `Application/Src`, `Application/Inc`: application code and its headers.
- `Core/Src`, `Core/Inc`: generated startup and peripheral code.
- `FATFS/`: CubeMX-generated FatFs integration and SD card glue.
- `Drivers/`, `Middlewares/Third_Party/`: checked-in STM32Cube and third-party dependencies.
- `cmake/stm32cubemx/`: CubeMX-generated CMake sources; root `CMakeLists.txt` adds application and fetched dependencies.
