---
name: freertos
description: Design or debug FreeRTOS task coordination, ISR handoff, queues, mutexes, timeouts, and stack usage, including CMSIS-RTOS2 integrations. Use when concurrency or scheduling behavior changes.
license: MIT
metadata:
  source: https://github.com/mohitmishra786/low-level-dev-skills/tree/bdc58472fa9f309ed1b3f7d985a0d8e9bd8f4608/skills/embedded/freertos
---

# FreeRTOS coordination

Modified from low-level-dev-skills: condensed the skill, removed generic
configuration templates, and corrected priority and API-layer guidance.
See [attribution and license](../NOTICE.md).

Read AGENTS.md, the installed kernel/wrapper headers, and the active configuration.
Keep the project's API layer and kernel version; do not replace generated
scheduler startup or import configuration values from examples.

## Ownership and communication

- Give mutable state and peripheral operations an explicit owner. Pick task
  boundaries from deadlines and independent work, rather than one task per helper.
- Use queues for data or commands, semaphores/notifications for wakeups, and
  mutexes for task-to-task resource exclusion with priority inheritance.
- Define whether a queued pointer is borrowed or transferred, when it becomes
  invalid, and how a full queue is handled. A wakeup does not transfer ownership.
- A binary semaphore or shared check-and-clear bit does not broadcast an event
  to every consumer or count repeated occurrences. Choose per-consumer delivery,
  a counter, or an event mechanism with documented consumption semantics.
- Keep lock scope small. For a shared asynchronous peripheral, protect the whole
  transaction through completion; consider a single owner task if long waits
  would otherwise hold up unrelated work.

## Interrupt handoff

- In an ISR, native FreeRTOS calls require their FromISR variants and appropriate
  yield-on-wakeup handling. CMSIS-RTOS2 has ISR-permitted APIs such as
  osSemaphoreRelease; verify the wrapper's restrictions instead of inventing
  FromISR suffixes. Queue operations in ISR context require zero timeout.
- Mutex acquisition and blocking waits belong in task context.
- On Cortex-M, smaller NVIC numbers mean higher urgency. Compare unshifted
  NVIC priorities with configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY; the derived
  configMAX_SYSCALL_INTERRUPT_PRIORITY is encoded for hardware priority bits.
- volatile does not provide mutual exclusion, atomic compound operations, or
  event delivery. Use synchronization appropriate to the sharing contract.

## Scheduling, memory, and recovery

- Block while waiting for work. Use absolute-time delays for fixed-period tasks;
  event-driven tasks and adaptive UI loops need their own timing contracts.
- Choose priority from deadlines and measured execution time. Defer expensive
  ISR work without automatically making every deferred task highest priority.
- Native task stack depths and high-water marks are in StackType_t elements;
  CMSIS-RTOS2 thread stack_size is in bytes. Check the wrapper when converting.
- Budget task stacks, queue storage, and heap independently. Measure worst-case
  stack headroom; do not use an arbitrary universal minimum.
- Handle allocation and synchronization failures. Trace success, timeout,
  cancellation, and restart, including stale signals and late callbacks.

Verify concurrency changes under relevant load and failure conditions. Report
host/build checks separately from target timing and stack measurements.
