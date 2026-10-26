# Agent Instructions for ELEC3300-Project

## Project overview

- Target: STM32F407ZGTx (Cortex-M4), configured in `ELEC3300-Project.ioc`.
- Firmware: C11, STM32Cube HAL, CMSIS-RTOS2 / FreeRTOS 10.3.1, FatFs, LVGL 9.6.0, and minimp3. Verify versions against checked-in headers and pinned dependencies before using version-specific APIs.
- Build: CMake presets with Ninja and the ARM GNU toolchain (`arm-none-eabi-gcc`).
- Hardware configuration and pin assignments are documented in `docs/CONFIG.md` and `docs/PINS.md`.
- The current application initializes the MP3 decoder and rotary encoder, and runs the LCD from the UI task. Storage and Audio tasks are placeholders; check the source before assuming playback or storage behavior exists.

## Readability and efficiency

- Do not over-engineer the solution, you might not try to write perfect code the first time unless it is explicitly required.
- Prefer straightforward C with explicit control flow, meaningful names, and cohesive functions. Optimize for code another contributor can understand without tracing unnecessary wrappers.
- Follow the surrounding application style: two-space indentation, braces on the same line, and `module_action` names for new application APIs. Preserve required HAL callback names and generated conventions.
- Keep internal functions and state `static` where practical. Give mutable state a clear owner; expose small APIs for cross-module operations. CubeMX HAL handles may remain `extern`.
- Use fixed-width integers for hardware/protocol fields, `size_t` for object sizes and buffer lengths, and `bool` for boolean state. Preserve types required by HAL, RTOS, and standard-library interfaces; check narrowing conversions at those boundaries.
- Name meaningful limits and timing values, and make their units clear. Comment hardware constraints, ownership, and non-obvious reasoning. Keep public header contracts concise: context, units, ownership, and failure behavior where relevant.
- Check status-returning HAL/RTOS operations and handle failures where recovery or escalation is defined. Validate externally supplied input and lengths at boundaries; avoid repeating checks that an internal contract already guarantees.
- Introduce an abstraction when it clarifies ownership, enables useful testing, or serves actual reuse. Avoid blanket HAL wrappers, speculative frameworks, and unrelated style rewrites.
- Design for deadlines and bounded resource use. Prefer DMA for sustained transfers and block tasks while waiting for work. Keep copies that make ownership clear until measurement justifies a more complex approach.
- Support optimization claims with relevant evidence: compiler output, ELF/map sizes, stack measurements, or target timing. Do not trade clarity for packing, inlining, register access, or wider architectural changes without a concrete benefit.

## Editing boundaries

- Treat `ELEC3300-Project.ioc` as the source of truth for pins, clocks, peripherals, DMA, and FreeRTOS configuration. Change these settings in STM32CubeMX, then review regenerated files before keeping them.
- In CubeMX-generated files such as `Core/Src/main.c`, keep application changes inside `/* USER CODE BEGIN ... */` / `/* USER CODE END ... */` sections. Do not hand-edit generated initialization such as `SystemClock_Config()` or `MX_GPIO_Init()` outside those sections.
- Keep application behavior in `Application/Src/` with public headers in `Application/Inc/`. `app.c` handles application initialization, `lcd.c` owns the display driver, `audio.c` holds decoder state, and `minimp3.c` supplies the decoder implementation. Keep generated task bodies as small entry points into application modules. The root `CMakeLists.txt` discovers application sources alongside the generated CMake target.
- Do not edit vendored code in `Drivers/` or `Middlewares/Third_Party/` for application changes.
- Use HAL/LL APIs where available instead of direct register writes. Check HAL return values where the API reports failures.
- Never call blocking functions such as `HAL_Delay()` or long `HAL_UART_Transmit()` operations from an ISR or a FreeRTOS critical section. Use a task, DMA, callback, or flag as appropriate.

## Tasks, interrupts, and peripheral ownership

- Use CMSIS-RTOS2 for application task/object coordination unless a native FreeRTOS API is needed and its interaction with the wrapper is understood. Keep scheduler startup and generated task configuration in CubeMX.
- Give each peripheral transaction a clear owner through completion or abort. For shared buses, serialize the entire transaction, including device selection and asynchronous completion.
- Use mutexes for task-to-task exclusion and semaphores/queues/flags for signaling or data transfer according to their delivery semantics. Define queue-full behavior and pointer lifetime when passing buffers.
- In ISR context, use only ISR-permitted operations. `osSemaphoreRelease()` is permitted; CMSIS queue operations require zero timeout. Native FreeRTOS calls require the appropriate `FromISR` API and yield handling. Never acquire a mutex in an ISR.
- Current RTOS-calling IRQs must have an unshifted NVIC numerical priority of **5 or greater**, as configured by `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY`. Smaller numbers mean higher urgency. Check the actual configuration when changing priorities; do not compare unshifted values with the encoded `configMAX_SYSCALL_INTERRUPT_PRIORITY`.
- Keep interrupt callbacks bounded: capture status and wake a task. Logging, decoding, filesystem work, and blocking HAL calls belong in task context. `volatile` is not synchronization.
- Native FreeRTOS task stack depths/high-water marks use `StackType_t` elements; CMSIS-RTOS2 `stack_size` uses bytes. Size stacks from call chains and measured headroom rather than copying example values.
- Use absolute-time delays for fixed-period work. Keep adaptive LVGL timing and event-driven tasks appropriate to their contracts rather than converting every loop into a fixed-rate task.

## Memory, DMA, and LVGL

- STM32F407ZG has 1 MiB flash, 128 KiB main SRAM, and 64 KiB CCM. Check `STM32F407xx_FLASH.ld` and the map when changing placement or budgets; CCM is CPU-only and cannot hold buffers passed to SPI, I2S, or SD DMA.
- The current startup does not initialize `.ccmram`. Objects there must be explicitly initialized before use; a section attribute alone does not arrange startup copying or zeroing.
- Preserve separate budgets for FreeRTOS, LVGL, decoder state, task stacks, and DMA buffers. Bounded allocation is allowed where designed, including RTOS object creation and the LVGL pool. Avoid per-transfer allocation in time-critical paths and check allocation failures.
- Set pending state before starting DMA, handle a failed start, and define completion/error/timeout/stop paths. Do not reuse buffers until the transfer is quiescent; account for late callbacks and stale completion tokens before a restart.
- An RX-ready flag does not protect a buffer from DMA overwrite. Use an explicit completed-buffer handoff or producer/consumer protocol. Check alignment and transfer-count units in the selected HAL API.
- Keep LVGL object creation, mutation, and `lv_timer_handler()` in the UI task. Send UI commands/data from other tasks. Keep display DMA completion callbacks limited to signaling and required hardware cleanup.
- Use the pinned LVGL version's API and display-flush contract. Do not copy older-version rendering or mask examples without checking the fetched source.

## Build and validation

```bash
cmake --preset Debug
cmake --build --preset Debug
```

- For build-system, dependency, or optimization changes, also run the Release preset used by CI. Keep the ARM toolchain, C11 baseline, pinned dependencies, and ELF/HEX/BIN outputs intact; add handwritten build changes to the root CMake target rather than regenerated integration.
- Review regenerated files against the `.ioc`, including IRQ handlers and DMA routing. Do not hand-patch generated configuration to bypass CubeMX.
- Choose checks for the behavior changed: host tests for pure logic where useful, firmware builds for integration, and hardware/debugger/signal measurements for timing, DMA, memory access, or peripheral behavior. Exercise relevant failure and recovery paths.
- For instructions or skill-only changes, validate skill frontmatter, local links, and `git diff --check`. Additional firmware builds can check the baseline, but do not demonstrate that the instructions improve runtime behavior.
- State what was actually verified and what remains untested. Do not infer hardware correctness, deadline compliance, or absence of leaks from compilation alone.

## Project-local skills

Project-specific rules and configuration belong in this file. Skills under `.agents/skills/` provide focused, reusable methods; load only the ones relevant to the task and follow this project's rules when generic guidance differs.

| Skill | Use when |
| --- | --- |
| [embedded-stm32](.agents/skills/embedded-stm32/SKILL.md) | Implementing or debugging HAL drivers, DMA ownership, or peripheral callbacks. |
| [freertos](.agents/skills/freertos/SKILL.md) | Changing task coordination, synchronization, ISR handoff, or stack usage. |
| [cmake](.agents/skills/cmake/SKILL.md) | Maintaining targets, dependencies, presets, or cross-compilation. |
| [datasheet-and-refmanual-reading](.agents/skills/datasheet-and-refmanual-reading/SKILL.md) | Verifying pins, clocks, DMA mappings, electrical limits, or errata. |

These are locally corrected adaptations. Preserve their [upstream attribution and licenses](.agents/skills/NOTICE.md), and review upstream changes before replacing local guidance. They do not require extra approval phases, subagents, or persistent memory updates.

## Directory map

- `Application/Src`, `Application/Inc`: application code and its headers.
- `Core/Src`, `Core/Inc`: generated startup and peripheral code.
- `FATFS/`: CubeMX-generated FatFs integration and SD card glue.
- `Drivers/`, `Middlewares/Third_Party/`: checked-in STM32Cube and third-party dependencies.
- `cmake/stm32cubemx/`: CubeMX-generated CMake sources; root `CMakeLists.txt` adds application and fetched dependencies.
- `.agents/skills/`: project-local skills and their source/license notices.
