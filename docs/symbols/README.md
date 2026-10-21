# ELEC3300 custom symbols

The KiCad project's `sym-lib-table` loads these libraries from `docs/symbols`
using `${KIPRJMOD}` paths. Footprints use the `ELEC3300-Group32` library in
`docs/footprints/ELEC3300-Group32.pretty`, registered in `fp-lib-table`.
No machine-specific library setup is needed for these assets.

| Library | Symbol | Footprint | Project use |
| --- | --- | --- | --- |
| `ELEC3300` | `STM32F407ZGT6_Luxiaoban_Carrier` | `STM32F407ZGT6_Luxiaoban_Carrier` | U1, existing 116-pin carrier |
| `ELEC3300_PCM5102` | `PCM5102A_GY_Module` | `PCM5102` | U3, complete 15-pad DAC module |
| `ELEC3300_TPA6132` | `TPA6132_Red_Module_18x13` | `TPA6132_Red_Module_18x13` | U2, assembled headphone amplifier module |
| `Espressif` | `ESP32-S3-DevKitC` | `ESP32-S3-DevKitC` | U4, imported 44-pin development board |
| `ELEC3300_E11` | `EC11_Module` | `ELEC3300_E11` | Available five-pin encoder module; the current schematic retains separate signal/power headers |

`ELEC3300.kicad_sym` also stores the existing LCD, speaker-amplifier, encoder,
power, and debug UART connector symbols previously embedded only in the
schematic. The obsolete custom ESP32_C6 connector was removed. The imported
`Espressif.kicad_sym` supplies U4; its ESP32-S3-DevKitC footprint field points to
the imported `ELEC3300-Group32:ESP32-S3-DevKitC` footprint. J7 UART_DEBUG remains
a schematic reference and is excluded from the PCB, placement output, and BOM.

The PCM5102A symbol replaces the former J8/J9 connector pair. Its pad numbers
follow the supplied module footprint, not the PCM5102A IC package. The TPA6132
symbol likewise uses module pad numbers; U2's former logical pin numbers were
remapped to the supplied footprint. The unwired duplicate amplifier was removed.
See the [footprint pin maps](../footprints/ELEC3300-Group32.pretty/README.md).

EC11 module pin map: 1=A, 2=C (encoder common), 3=B, 4=VCC, 5=GND.
A/B/C are passive; VCC/GND are power inputs. Verify that optional module's
pinout and dimensions against the physical part before replacing the headers.
