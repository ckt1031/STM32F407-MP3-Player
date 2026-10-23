---
name: embedded-stm32
description: Write or review STM32 HAL peripheral drivers, DMA transfers, and interrupt callbacks. Use for STM32 hardware integration and peripheral failures; use the RTOS skill for scheduling and synchronization design.
license: Apache-2.0
metadata:
  source: https://github.com/mindrally/skills/tree/7682ca77710e0971eab4e0ae5dddfa281aea0ba5/embedded-stm32
---

# STM32 HAL integration

Modified from Mindrally's embedded-stm32 skill: condensed the guidance and
replaced the unsafe UART DMA example with explicit buffer handoff rules.
See [attribution and license](../NOTICE.md).

Read the repository's AGENTS.md, peripheral configuration, and current caller
before choosing a driver pattern. Keep project-specific configuration there.

## Trace the hardware path

- Follow application call → HAL handle → generated initialization → DMA/IRQ
  handler → completion/error callback.
- Confirm pins, clocks, transfer units, DMA mappings, and IRQ routing against the
  configuration and the exact MCU documentation.
- Use HAL/LL and generated initialization where available. Read the installed
  HAL implementation when callback ordering or abort behavior is unclear.
- Keep hardware policy separate from transfer mechanics when the distinction
  clarifies ownership; reuse the existing directory structure.

## DMA ownership and completion

- Identify who owns each buffer while idle, in flight, completed, and aborted.
  The task must not modify TX data or consume unstable RX data during DMA.
- Publish pending state before starting a transfer; completion can arrive
  immediately. Handle a failed start without waiting for a nonexistent callback.
- For RX, hand off a completed buffer before allowing DMA to reuse it. Use a
  separate buffer, a completed-data copy, or a circular buffer with an explicit
  producer/consumer protocol. A ready flag alone does not protect the bytes.
- Define completion, error, timeout, and shutdown paths. Quiesce DMA and account
  for late callbacks before recycling buffers or starting a replacement transfer.
- Verify memory accessibility, alignment, and transfer-count units for the
  selected MCU and peripheral. Apply cache maintenance only when the core and
  memory attributes require it.

## Interrupt and error paths

- Capture bounded state and signal task-context work using an ISR-safe primitive.
  Check its result and ensure the interrupt priority permits RTOS calls.
- Keep blocking transfers, sleeps, allocation, parsing, and logging out of ISRs.
- Check HAL status returns and define what happens after busy/error/timeout.
  Keep waits bounded unless indefinite waiting is an intentional contract.
- Preserve interrupt-mask state when a critical section is required; do not
  unconditionally enable interrupts on exit.

## Verify the claim

Build the affected firmware. Check normal completion and relevant failure or
abort paths. Use a debugger or signal capture for timing and peripheral behavior;
a successful build alone does not establish correct hardware operation.
