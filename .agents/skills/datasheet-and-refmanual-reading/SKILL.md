---
name: datasheet-and-refmanual-reading
description: Verify MCU pins, electrical limits, clock trees, DMA mappings, register behavior, and errata using datasheets and reference manuals. Use for hardware integration decisions or peripheral behavior that needs authoritative evidence.
license: MIT
metadata:
  source: https://github.com/mohitmishra786/low-level-dev-skills/tree/bdc58472fa9f309ed1b3f7d985a0d8e9bd8f4608/skills/baremetal/datasheet-and-refmanual-reading
---

# Read hardware documentation

Modified from low-level-dev-skills: condensed the workflow and clarified
part/package, silicon-revision, and board-level checks.
See [attribution and license](../NOTICE.md).

Start with AGENTS.md and the exact component, package, board schematic,
configuration, and observed symptom. Load only documentation relevant to the
question; a similar peripheral name does not establish register compatibility.

## Choose the authoritative source

- Datasheet: available pins/functions, operating conditions, electrical limits,
  and package-specific capabilities.
- Reference manual: peripheral modes, bus/memory access, DMA routing, transfer
  units, status flags, and clock relationships.
- Programming manual: core exceptions, NVIC, MPU, and processor behavior.
- Errata: limitations and workarounds for the actual device and silicon revision.
- Board/module schematic: wiring, pull-ups, level conversion, power rails, and
  breakout-specific behavior that the chip datasheet cannot establish.

Record the document identifier/revision and relevant section or table for a
hardware conclusion. Use primary manufacturer documentation.

## Cross-check the full path

- Follow schematic net → package pin → alternate function → peripheral instance.
  Compare the result with the project's configuration and generated definitions.
- Derive peripheral and timer clocks from the actual clock tree and bus
  prescalers; do not substitute the maximum advertised core frequency.
- Verify DMA controller/stream/channel routing, accessible memory, alignment,
  increment modes, and the API's transfer-count units.
- For a register operation, check access type, reset value, side effects,
  write-one-to-clear behavior, and reserved-bit requirements before proposing
  a read-modify-write.
- Use operating limits for the selected voltage, temperature, and load.
  Absolute maximum ratings are not normal operating conditions.
- Distinguish the chip's requirements from a breakout board's supply and signal
  requirements. Compare bus timing with every attached device.

## Errata and uncertainty

Read the device/revision identification fields when a workaround depends on
silicon revision; a unique device ID alone does not identify the silicon revision.
Check errata applicability and the documented workaround before changing a driver.

State missing facts and distinguish configured, derived, and measured values.
Keep configuration changes in the project's supported generation workflow.
Use a debugger or instrument when documentation alone cannot explain the symptom.
