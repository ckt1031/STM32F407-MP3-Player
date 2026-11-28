# Third-party notices

The MIT license in `LICENSE` covers the original project code. It does not
replace the licenses of the components listed below. Keep their notices with
the source and binaries when redistributing them.

## Bundled components

STM32CubeMX-generated files in `Core`, `FATFS`, `Middlewares`, and the root
startup and linker scripts retain their STMicroelectronics notices. Review the
license file in each component directory before redistribution.

| Component | License |
| --- | --- |
| `Drivers/CMSIS` | Apache-2.0; see `Drivers/CMSIS/LICENSE.txt`. |
| `Drivers/CMSIS/Device/ST/STM32F4xx` | Apache-2.0 when supplied without other package terms; see its `LICENSE.txt`. |
| `Drivers/STM32F4xx_HAL_Driver` | BSD-3-Clause when supplied without other package terms; see its `LICENSE.txt`. |
| `Middlewares/ST/STM32_USB_Device_Library` | SLA0044; see its `LICENSE.txt`. |
| `Middlewares/Third_Party/FreeRTOS/Source` | MIT; see its `LICENSE` file. |
| `Middlewares/Third_Party/FatFs/src` | FatFs license and ST BSD-3-Clause; the terms are in the source headers. |
| `.agents/skills` | See `.agents/skills/NOTICE.md` and the license texts in `.agents/skills/licenses`. |

The adapted Espressif `ESP32-S3-DevKitC` symbol and footprint used by the
carrier PCB are available under CC BY-SA 4.0 with the design-use exception in
the [Espressif library license](https://github.com/espressif/kicad-libraries/blob/d5b68fd9269c639b3a60681e00b91df33b4db4a3/LICENSE.md).
See the [PCB library attribution](KiCAD/STM32F407-MP3-Player-PCB/README.md#library-attribution).

## Downloaded dependencies

CMake downloads these pinned sources during configuration. They are not
licensed by the root MIT license.

| Dependency | Version | License |
| --- | --- | --- |
| [minimp3](https://github.com/lieff/minimp3) | `6238eb88e03afc2e7064f3002ed3b8d5d3716706` | CC0 1.0 Universal |
| [BTstack](https://github.com/bluekitchen/btstack) | v1.8.3 | BSD-style license with a non-commercial use restriction |
| [Unity](https://github.com/ThrowTheSwitch/Unity) | v2.7.0 | MIT |

BTstack permits redistribution, use, and modification only for personal benefit
and not for commercial purposes or monetary gain. Contact BlueKitchen GmbH
about commercial licensing. See the [BTstack license](https://github.com/bluekitchen/btstack/blob/v1.8.3/LICENSE).
