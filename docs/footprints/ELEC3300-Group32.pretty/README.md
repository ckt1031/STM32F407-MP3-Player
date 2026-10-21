# ELEC3300 custom EC11 footprint

`ELEC3300_E11` combines the E11 module's three-pin signal group and two-pin
power group into one footprint. The module outline is 27.0 x 24.0 mm, and the
two pin groups are 24.0 mm apart. The signal pins retain 2.54 mm pitch.

| Pad | Label | Position (mm) | Existing connection |
| --- | --- | --- | --- |
| 1 | A | (0, 0) | EC11_RE_A |
| 2 | C | (0, 2.54) | GND (encoder common) |
| 3 | B | (0, 5.08) | EC11_RE_B |
| 4 | VCC | (24.00, 1.00) | +3.3V |
| 5 | GND | (24.00, 3.54) | GND |

The pin labels are inferred from the supplied module photo and the current PCB
net assignments. Confirm the physical module's pinout before fabrication.
