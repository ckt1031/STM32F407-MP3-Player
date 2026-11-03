  # Agent Instructions

## Project and scope

- Target STM32F407ZGTx (Cortex-M4), C11, STM32Cube HAL, and bare-metal or CMSIS-RTOS2 / FreeRTOS. Verify dependency versions in checked-in headers and pinned sources before using version-specific APIs.
- Preserve the 240 × 320 ILI9341 display logic; limit trace/arc design planning to 90-degree geometry unless asked otherwise.
- Implement only the requested behavior with the simplest cohesive code. Preserve unrelated changes; do not add speculative features, abstractions, protection, retries, fallbacks, or recovery machinery. Add robustness beyond what the requested behavior requires only when explicitly requested.
- Check the source before assuming behavior: the current application initializes the MP3 decoder and rotary encoder and runs the LCD in the UI task; Storage and Audio tasks are placeholders. See `docs/CONFIG.md` and `docs/PINS.md` for hardware configuration.

## Lean C and driver contracts

- Use straightforward C, two-space indentation, same-line braces, and `module_action` names for application APIs. Keep internal state and functions `static` where practical, with clear ownership.
- Use fixed-width types for hardware fields, `size_t` for sizes, and `bool` for boolean state. Respect HAL, RTOS, and library types and check narrowing at their boundaries. Name limits and units; document non-obvious constraints and public ownership contracts.
- Trust established internal contracts. Validate external input once at its owning boundary; do not add redundant null, negative-length, or pointer checks for trusted buffers or hooks such as `_write`.
- Do not duplicate driver busy or state checks, or add POSIX `errno` dependencies. Call HAL or middleware directly and handle returned statuses when required. Verify each API's actual checks; do not assume it validates pointers, initialization, lengths, or concurrency.
- Meet the affected API's required failure and ownership contracts without adding broader hardening. Prefer DMA for sustained transfers, bounded resources, and blocking tasks while idle. Support optimization claims with measurements; preserve clarity.

## Configuration and ownership

- `ELEC3300-Project.ioc` is the source of truth for pins, clocks, peripherals, DMA, and FreeRTOS. Change configuration in STM32CubeMX and review regenerated files, including IRQ and DMA routing. Do not hand-edit generated initialization or bypass CubeMX.
- Put application changes in `Application/Src/` and public headers in `Application/Inc/`. Keep generated task bodies small and application changes in generated files inside `USER CODE` sections. Do not edit vendored `Drivers/` or `Middlewares/Third_Party/`; prefer HAL/LL to direct registers.
- Use CMSIS-RTOS2 for application coordination unless a native API is needed. Use mutexes for task exclusion and flags, notifications, semaphores, queues, or atomics for appropriate signaling and handoff. Define queue-full behavior and buffer lifetime.
- Do not use global interrupt masking (`__disable_irq()` or PRIMASK) for routine concurrency. A justified hardware-critical section must be bounded and restore the prior interrupt state. `volatile` is not synchronization.
- Serialize each shared peripheral transaction through completion or abort, including device selection. Keep ISR callbacks bounded; never block or acquire a mutex in an ISR. Use ISR-permitted APIs, zero timeout for CMSIS queue operations, and FreeRTOS `FromISR` APIs with yield handling where needed.
- RTOS-calling IRQs require unshifted NVIC priority **5 or greater** under the current configuration; verify the actual setting when changing priorities. Keep logging, decoding, and filesystem work in tasks.
- CMSIS stack sizes are bytes; native FreeRTOS stack depths and high-water marks are `StackType_t` elements. Size from call chains and measured headroom. Use absolute-time delays for fixed periods and appropriate adaptive or event-driven waits elsewhere.

## Memory, DMA, and display

- STM32F407ZG has 1 MiB flash, 128 KiB main SRAM, and 64 KiB CPU-only CCM. Check the linker script and map for placement and budgets. DMA buffers cannot reside in CCM; `.ccmram` is not initialized by startup and must be initialized explicitly.
- Budget RTOS, LVGL, decoder state, stacks, and DMA buffers separately. Avoid per-transfer allocation. Set pending state before DMA, handle failed starts and completion/error/timeout/stop, and account for stale callbacks and tokens before restarting. Do not reuse a buffer until the transfer is quiescent.
- When changing FreeRTOS tasks or allocations, calculate the peak heap demand: dynamic task stacks and control blocks, RTOS objects, other heap users, allocator overhead, alignment, and headroom. Check it against `configTOTAL_HEAP_SIZE` and verify allocation results. Use measured stack high-water marks under representative load; do not treat them as proof of a worst-case bound.
- Check the linker map against each memory region's limits, including `.data`, `.bss`, static buffers, the linker-reserved C heap and main/interrupt stack. Count the FreeRTOS heap once in SRAM: dynamically allocated task stacks and objects consume that heap, not additional static RAM. Keep adequate stack and heap headroom and report unverified runtime usage.
- An RX-ready flag does not prevent DMA overwrite: hand off completed buffers explicitly. Check alignment and transfer-count units. USB CDC transfers likewise require initialized class state and a buffer valid through completion.
- Keep LVGL creation, mutation, and `lv_timer_handler()` in the UI task. Send it commands/data from other tasks; limit display DMA callbacks to signaling and hardware cleanup. Follow the pinned LVGL display-flush contract.

## Build and validation

- Build firmware changes with `cmake --preset Debug` and `cmake --build --preset Debug`. For build, dependency, or optimization changes, also build the Release preset used by CI. Preserve the ARM toolchain, C11, pinned dependencies, and ELF/HEX/BIN outputs; add handwritten build changes to the root target.
- Choose checks for the change: host tests for pure logic, firmware builds for integration, and hardware/debugger/signal measurements for peripheral behavior, timing, or DMA. Do not infer hardware correctness or deadlines from compilation.
- For instruction-only changes, check local links and run `git diff --check`; validate frontmatter when changing skills. Report what was verified and what remains untested.
