# STM32F407 MP3 player carrier PCB

Open `STM32F407-MP3-Player-PCB.kicad_pro` in KiCad 10. Project library tables load
custom symbols and footprints from `../../docs`.

The routed board has 12 footprints and an 84 x 80 mm outline. U1 (STM32) and
U4 (ESP32) mount underneath; U4's antenna overhangs the notched right edge.
J7 UART_DEBUG is schematic-only and excluded from the PCB and BOM.

- Audio: U3 PCM5102A → U2 TPA6132 → J5 headphones.
- UART: STM32 TX → ESP GPIO44/RX; STM32 RX ← GPIO43/TX.
- ESP32 supply: pad 21 = 5V; pads 22/23/24/44 = GND; 3V3 pins unconnected.

See [hardware pin assignments and wiring](../../docs/PINS.md) and the
[module footprint library](../../docs/footprints/STM32F4-Music-Player.pretty/).

KiCad CLI 10 checks pass: ERC, DRC, connectivity, and schematic parity.
DRC reports 83 excluded mechanical violations; these are documented exceptions,
not clean-rule results, and require the specified mounting clearance. Review
the exclusion report after board edits so new exclusions do not go unnoticed.

Recheck after editing:

```sh
kicad-cli sch erc --exit-code-violations -o /tmp/stm32f4-music-player-erc.rpt STM32F407-MP3-Player-PCB.kicad_sch
kicad-cli pcb drc --refill-zones --schematic-parity --exit-code-violations -o /tmp/stm32f4-music-player-drc.rpt STM32F407-MP3-Player-PCB.kicad_pcb
kicad-cli pcb drc --severity-exclusions -o /tmp/stm32f4-music-player-drc-exclusions.rpt STM32F407-MP3-Player-PCB.kicad_pcb
```

## Library attribution

Espressif Systems provided the original `ESP32-S3-DevKitC` symbol and footprint in the [Espressif KiCad Library](https://github.com/espressif/kicad-libraries). This project points the symbol to its local footprint and adapts the footprint to the measured header spacing, mounting clearances, and antenna overhang.

The adapted [symbol](../../docs/symbols/Espressif.kicad_sym) and [footprint](../../docs/footprints/STM32F4-Music-Player.pretty/ESP32-S3-DevKitC.kicad_mod) are available under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) with the design-use exception in the [Espressif library license](https://github.com/espressif/kicad-libraries/blob/d5b68fd9269c639b3a60681e00b91df33b4db4a3/LICENSE.md).
