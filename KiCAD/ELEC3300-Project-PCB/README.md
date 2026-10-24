# ELEC3300 carrier PCB

Open `ELEC3300-Project-PCB.kicad_pro` in KiCad 10. Project library tables load
custom symbols and footprints from `../../docs`.

The routed board has 12 footprints and an 84 x 80 mm outline. U1 (STM32) and
U4 (ESP32) mount underneath; U4's antenna overhangs the notched right edge.
J7 UART_DEBUG is schematic-only and excluded from the PCB and BOM.

- Audio: U3 PCM5102A → U2 TPA6132 → J5 headphones.
- UART: STM32 TX → ESP GPIO44/RX; STM32 RX ← GPIO43/TX.
- ESP32 supply: pad 21 = 5V; pads 22/23/24/44 = GND; 3V3 pins unconnected.

See [assembly requirements](../../docs/PCB_ASSEMBLY.md) and
[module pad maps](../../docs/footprints/ELEC3300-Group32.pretty/README.md).

KiCad CLI 10.0.7 checks pass: ERC, DRC, connectivity, and schematic parity.
The 83 documented mechanical exceptions require the specified mounting clearance.

Recheck after editing:

```sh
kicad-cli sch erc --exit-code-violations -o /tmp/elec3300-erc.rpt ELEC3300-Project-PCB.kicad_sch
kicad-cli pcb drc --refill-zones --schematic-parity --exit-code-violations -o /tmp/elec3300-drc.rpt ELEC3300-Project-PCB.kicad_pcb
```
