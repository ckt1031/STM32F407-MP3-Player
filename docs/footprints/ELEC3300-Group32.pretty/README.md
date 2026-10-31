# Module footprints

Library: `ELEC3300-Group32`. Coordinates are in millimetres, viewed from the
component side. See [assembly requirements](../../PCB_ASSEMBLY.md) for mounting.

## PCM5102A GY module

`PCM5102.kicad_mod` pairs with `ELEC3300_PCM5102:PCM5102A_GY_Module`.
Nominal body: 31.6 x 17.0 mm; jack extends to y=10.0 mm.
Pads: 1.7 mm, with 1.0 mm drills.

| Pad | Module label | Position (x, y) | Schematic connection |
| --- | --- | --- | --- |
| 1 | SCK | (-14.305, -6.35) | GND, three-wire I2S |
| 2 | BCK | (-14.305, -3.81) | I2S2_CK |
| 3 | DIN | (-14.305, -1.27) | I2S2_SD |
| 4 | LCK / LRCK | (-14.305, 1.27) | I2S2_WS |
| 5 | GND | (-14.305, 3.81) | GND |
| 6 | VIN | (-14.305, 6.35) | +5V, module regulator input |
| 7 | FLT | (-7.955, -6.985) | GND |
| 8 | DEMP | (-5.415, -6.985) | GND |
| 9 | XSMT | (-2.875, -6.985) | A3V3 |
| 10 | FMT | (-0.335, -6.985) | GND |
| 11 | A3V3 | (2.205, -6.985) | XSMT; module 3.3 V rail |
| 12 | AGND | (4.745, -6.985) | GND |
| 13 | ROUT | (7.285, -6.985) | DAC_R → U2 IN_R |
| 14 | AGND | (9.825, -6.985) | GND |
| 15 | LOUT | (12.365, -6.985) | DAC_L → U2 IN_L |

With the six-pin row on the left, pad 7 (FLT) starts the top row and pad 15
(LOUT) ends it. Underside photos show the mirrored order.

The schematic grounds SCK for three-wire I2S and connects the control straps:

| Pad | Setting | Use |
| --- | --- | --- |
| FMT | GND | I2S format |
| DEMP | GND | De-emphasis off |
| FLT | GND | Normal filter |
| XSMT | A3V3 | Output enabled |

A3V3 is the module's 3.3 V rail, not the 5 V VIN. With power off, check the
module's existing straps before connecting it; remove any conflicting straps.
The checked-in PCB has not yet been updated for these strap connections.
[PCM510xA datasheet](https://www.ti.com/lit/ds/symlink/pcm5102a.pdf).

## TPA6132 module

`TPA6132_Red_Module_18x13.kicad_mod` pairs with
`ELEC3300_TPA6132:TPA6132_Red_Module_18x13`.
Nominal body: 18 x 13 mm. Pads: 1.8 mm, with 1.0 mm drills.

| Pad | Module label | Position (x, y) | Carrier connection |
| --- | --- | --- | --- |
| 1 | OUT_L | (0, 0) | HP_L |
| 2 | OUT_GND | (2.54, 0) | GND |
| 3 | OUT_R | (5.08, 0) | HP_R |
| 4 | IN_L | (10.16, 0) | DAC_L |
| 5 | IN_GND | (12.70, 0) | GND |
| 6 | IN_R | (15.24, 0) | DAC_R |
| 7 | VCC / + | (0, -6.73) | +3.3V |
| 8 | PWR_GND / − | (0, -4.19) | GND |

All three grounds connect to carrier GND.
[TPA6132A2 datasheet](https://www.ti.com/lit/ds/symlink/tpa6132a2.pdf).

## J5 headphone jack

| Contact | Carrier net | Use |
| --- | --- | --- |
| T | HP_L | Left audio from U2 OUT_L |
| R1 | HP_R | Right audio from U2 OUT_R |
| R2 | GND | Ground from U2 OUT_GND; CTIA headset ground |
| S | Unconnected | CTIA microphone; unused |

With power off, verify continuity from the plug's ground contact to U2 OUT_GND.
An open headphone ground can suppress centered vocals. Plug and jack contact
geometry varies; verify the actual plug, especially for TRS or non-CTIA headsets.

## EC11 module

`ELEC3300_E11` combines the signal and power headers used by J6.
Pad 1 is the local origin; nominal outline is 27 x 24 mm.

| Pad | Label | Position (x, y) | Intended connection |
| --- | --- | --- | --- |
| 1 | A | (0, 0) | ENC_A |
| 2 | C | (0, 2.54) | GND, encoder common |
| 3 | B | (0, 5.08) | ENC_B |
| 4 | VCC | (21.12, 1.00) | +3.3V |
| 5 | GND | (21.12, 3.54) | GND |

## STM32 carrier

`STM32F407ZGT6_Luxiaoban_Carrier` retains the 116 header pads and mounting
holes. Mechanical drawings are on F.Fab; the carrier mounts it on B.Cu.

## ESP32-S3-DevKitC

`ESP32-S3-DevKitC.kicad_mod` pairs with `Espressif:ESP32-S3-DevKitC`.
It has 44 pads, 24.86 mm row spacing, 2.54 mm pin pitch, 1.0 mm holes, and
1.8 x 2.0 mm pads. Full GPIO labels are on F.Fab; power and UART labels are
on silkscreen. U4 mounts underneath with its antenna over the right edge.

| Pad | Module signal | Carrier connection |
| --- | --- | --- |
| 42 | GPIO44 / U0RXD | USART2_TX → ESP UART RX |
| 43 | GPIO43 / U0TXD | USART2_RX ← ESP UART TX |
| 21 | 5V | +5V |
| 22, 23, 24, 44 | GND | GND |
| 1, 2 | 3V3 | No carrier connection |
| Remaining pads | EN and other GPIOs | No carrier connection |

Firmware uses RX=GPIO44 and TX=GPIO43. Use one supply method: USB, 5V header,
or 3V3 header. The carrier uses 5V.
[Espressif board guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.0.html).
