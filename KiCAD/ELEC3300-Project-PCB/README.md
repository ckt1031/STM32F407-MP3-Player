# ELEC3300 carrier PCB

Open `ELEC3300-Project-PCB.kicad_pro` in KiCad 10. Project library tables load
custom symbols and footprints directly from `../../docs`; keep these tables
under version control. Standard connectors and switches use KiCad's standard
libraries.

The audio path is U3 (GY-PCM5102A DAC) → U2 (TPA6132 module) → J5 (headphones).
U3 combines the former J8 I2S/power header and J9 analog-output header into one
15-pad module. U2 uses the supplied eight-pad module footprint and matching
symbol. The previous unwired duplicate amplifier was removed. The STM32 carrier's physical pad layout is retained. U4 uses the imported
`Espressif:ESP32-S3-DevKitC` symbol and matching local footprint, replacing the
former ESP32_C6/J6 three-pin header. J7 UART_DEBUG remains in the schematic for
reference but is excluded from the PCB, placement output, and BOM.

The PCB contains an initial placement of all 13 on-board schematic footprints with their
nets and schematic UUIDs assigned. It has no copper routing or board outline.
Placement and enclosure dimensions can therefore be adjusted before routing.
The custom PCM5102 and TPA6132 module dimensions still need physical checking;
see the [pad maps and assembly settings](../../docs/footprints/ELEC3300-Group32.pretty/README.md).

Validation with KiCad CLI 10.0.7:

- Schematic ERC: zero violations.
- PCB/schematic parity: zero issues.
- PCB DRC: one missing-outline violation and 65 unrouted connections; no other
  reported violations, including silkscreen clearances and courtyard overlap.
- Module pad numbering checked against the symbols and footprints; SCK and
  both DAC AGND pads connect to GND.
- ESP32-S3 UART: USART2_TX → U4 pad 6 / GPIO6 (ESP RX), USART2_RX ← U4 pad 7 /
  GPIO7 (ESP TX). Set the ESP firmware UART pin mapping accordingly. U4 pad 21
  connects to +5V; pads 22/23/24/44 connect to GND. Both 3V3 pins, onboard EN,
  and unused GPIOs have no carrier connection.

Recheck after editing:

```sh
kicad-cli sch erc --exit-code-violations -o /tmp/elec3300-erc.rpt ELEC3300-Project-PCB.kicad_sch
kicad-cli pcb drc --schematic-parity -o /tmp/elec3300-drc.rpt ELEC3300-Project-PCB.kicad_pcb
```
