# ELEC3300 module footprints

The project's `fp-lib-table` registers this folder as `ELEC3300-Group32` using
a project-relative path. All coordinates below are in millimetres, viewed from
the component side with the module mounted above the carrier PCB.

## PCM5102A GY module

`PCM5102.kicad_mod` pairs with
`ELEC3300_PCM5102:PCM5102A_GY_Module`. It represents the purple DAC module
with the six-pin I2S/power header, nine-pin analog/control row, and onboard
3.5 mm line-output jack shown in the supplied photo.

The supplied footprint's hole centres are retained. The nine-pad row's numbering
and labels are corrected against the supplied front/back module photo: in the
component-side view, FLT is nearest the six-pin header and LOUT is nearest the
jack. The footprint uses the current KiCad format, a pin-1 marker, pin labels,
fabrication outline, jack projection, and a closed courtyard. Nominal body: 31.6 x 17.0 mm; jack projects
to y=10.0 mm. Pads are 1.7 mm with 1.0 mm drills. These dimensions are inherited
from the supplied asset, not measured from the photo; verify header spacing,
drills, jack clearance, and module orientation on the physical board.

| Pad | Module label | Position (x, y) | Carrier connection |
| --- | --- | --- | --- |
| 1 | SCK | (-14.305, -6.35) | GND, three-wire I2S |
| 2 | BCK | (-14.305, -3.81) | I2S2_CK |
| 3 | DIN | (-14.305, -1.27) | I2S2_SD |
| 4 | LCK / LRCK | (-14.305, 1.27) | I2S2_WS |
| 5 | GND | (-14.305, 3.81) | GND |
| 6 | VIN | (-14.305, 6.35) | +5V, module regulator input |
| 7 | FLT | (-7.955, -6.985) | No carrier connection; onboard strap |
| 8 | DEMP | (-5.415, -6.985) | No carrier connection; onboard strap |
| 9 | XSMT | (-2.875, -6.985) | No carrier connection; onboard strap |
| 10 | FMT | (-0.335, -6.985) | No carrier connection; onboard strap |
| 11 | A3V3 | (2.205, -6.985) | No carrier connection; module 3.3 V rail |
| 12 | AGND | (4.745, -6.985) | GND |
| 13 | ROUT | (7.285, -6.985) | DAC_R → U2 IN_R |
| 14 | AGND | (9.825, -6.985) | GND |
| 15 | LOUT | (12.365, -6.985) | DAC_L → U2 IN_L |

With the six-pin row on the left, its top-to-bottom order is SCK/BCK/DIN/LCK/
GND/VIN. The top row runs left-to-right from pad 7 (FLT) to pad 15 (LOUT):
FLT, DEMP, XSMT, FMT, A3V3, AGND, ROUT, AGND, LOUT. The supplied underside
photo shows the mirrored order; do not copy that order into a component-side
footprint. The silk labels the analog outputs LOUT/ROUT and both AGND pads GND.
Symbol pin numbers retain their signal assignments; the corrected footprint and
PCB move those numbers to the matching physical holes. The board audio traces
connect the relocated pads 15/13 to U2 IN_L/IN_R, respectively.

Configure the module's onboard straps for FMT=low (I2S), DEMP=low (off),
FLT=low (normal latency), and XSMT=high (unmuted). The carrier grounds SCK to
use the internal BCK PLL. Control pads are intentionally marked no-connect
in the carrier schematic because their states must be set on the module.
Check the actual module's strap circuitry and regulator before applying power;
VIN and A3V3 are different rails. The TI document describes the IC, not the
module's mechanical layout or regulator wiring:
[PCM510xA datasheet](https://www.ti.com/lit/ds/symlink/pcm5102a.pdf).

## TPA6132 module

`TPA6132_Red_Module_18x13.kicad_mod` pairs with
`ELEC3300_TPA6132:TPA6132_Red_Module_18x13`. This is the assembled red
headphone-amplifier module, not the bare IC. Its supplied 18 x 13 mm outline
and hole centres are provisional and unchanged. Pads are 1.8 mm with 1.0 mm
drills. Verify the actual module's dimensions and pad labels before fabrication.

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

The symbol places power and audio inputs on the left and headphone outputs on
the right. Symbol and footprint pad numbers match this table. All three ground
connections are assigned to the common carrier ground. Reference:
[TPA6132A2 datasheet](https://www.ti.com/lit/ds/symlink/tpa6132a2.pdf).

## EC11 module

`ELEC3300_E11` combines the three-pin signal group and two-pin power group.
Its supplied outline is 27.0 x 24.0 mm. The power header's first pad is
21.12 mm to the right and 1.00 mm below the signal header's first pad,
following the requested 1.00 mm reduction from the supplied 22.12 mm gap.
The footprint uses the CONTROL first pad as its local origin; J6 on the
carrier PCB uses this combined footprint.

| Pad | Label | Position (x, y) | Intended connection |
| --- | --- | --- | --- |
| 1 | A | (0, 0) | ENC_A |
| 2 | C | (0, 2.54) | GND, encoder common |
| 3 | B | (0, 5.08) | ENC_B |
| 4 | VCC | (21.12, 1.00) | +3.3V |
| 5 | GND | (21.12, 3.54) | GND |

The header spacing follows the supplied coordinate correction. Labels, body
outline, and drill sizes remain inferred from the earlier module photo and
connections; confirm those against the physical module before use.

## STM32 carrier

`STM32F407ZGT6_Luxiaoban_Carrier` retains the supplied 116 header pads and
mechanical holes. Only the USB silkscreen label was moved to clear the outline.

## ESP32-S3-DevKitC

`ESP32-S3-DevKitC.kicad_mod` is the imported 44-pad Espressif development-board
footprint. U4 uses the matching `Espressif:ESP32-S3-DevKitC` symbol. Its supplied
geometry, pad numbering, and current PCB placement are retained.

| Pad | Module signal | Carrier connection |
| --- | --- | --- |
| 6 | GPIO6 | USART2_TX → ESP UART RX |
| 7 | GPIO7 | USART2_RX ← ESP UART TX |
| 21 | 5V | +5V |
| 22, 23, 24, 44 | GND | GND |
| 1, 2 | 3V3 | No carrier connection |
| Remaining pads | EN and other GPIOs | No carrier connection |

The ESP firmware must configure RX=GPIO6 and TX=GPIO7; the default UART0 pins
GPIO44/GPIO43 are unused by the carrier. The board is powered through its 5V
header input. Espressif specifies USB, 5V-header, and 3V3-header power as mutually
exclusive options; use one supply method. See the
[Espressif ESP32-S3-DevKitC-1 guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.0.html).
