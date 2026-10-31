# PCB assembly

84 x 80 mm, two copper layers, 1.6 mm thick.

## Mounting

- **Bottom (B.Cu):** STM32 U1 and ESP32 U4. Use sockets or standoffs with
  **at least 5 mm PCB-to-PCB clearance**; trim solder tails to fit.
- **Top (F.Cu):** other modules, sockets, buttons, and headphone jack.
- J1 (MAX98357A socket) overlaps U1's underside courtyard intentionally.
  Its seven PTH exclusions require the clearance above; trim J1 solder tails
  clear of U1 components and exposed conductors and verify the assembled gap.
- ESP32 antenna points over the **right edge**, extending about **4.7 mm**;
  USB connectors point left. The edge notch and both-layer copper keepout
  clear the antenna. Keep enclosure metal and cables away from it.
- Leave the two STM32 alignment holes beneath the DAC free of projecting
  screws or standoffs.

| Header | Geometry |
| --- | --- |
| ESP32 | 24.86 mm row spacing; 2.54 mm pitch; 1.0 mm finished holes |
| Encoder | PWR first pad is 21.12 mm right and 1.00 mm below CONTROL first pad |

## Wiring

- STM32 PA2/TX → ESP GPIO44/RX; PA3/RX ← GPIO43/TX, at 115200 baud.
  Avoid simultaneous USB-UART and STM32 transmission into ESP RX.
- ESP32 uses the 5V header input. Follow the module's USB/header power rules.
- PCM5102 straps: FMT=L, DEMP=L, FLT=L, XSMT=H. The schematic includes these
  connections; the checked-in PCB requires an update. Check for conflicting
  module straps before connecting them.
- LCD VCC and LED use 3.3V; the module needs suitable backlight current limiting.

See the [pin maps](PINS.md), [module footprints](footprints/ELEC3300-Group32.pretty/README.md),
and [Espressif antenna guidance](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/pcb-layout-design.html#general-principles-of-pcb-layout-for-modules-positioning-a-module-on-a-base-board).

## Ordering

KiCad 10.0.7: DRC reports zero unexcluded board violations or unrouted connections.
Schematic parity reports seven mounting-hole warnings: four extra footprints and
three duplicate-reference warnings for `REF**`. DRC also reports 83 excluded mechanical violations
(81 PTH and 2 alignment holes); these documented exceptions require the mounting
arrangement above. Review the exclusion report after board edits. Assembled
operation and radio range remain to be tested. Re-export Gerbers and drills after
any PCB edit.
