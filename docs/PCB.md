# Carrier PCB

The carrier board was fabricated on 17 October 2026. It is 84 x 80 mm, uses two
layers, and is 1.6 mm thick.

| Item | Detail |
| --- | --- |
| Controller | STM32F407ZG carrier board |
| BLE | ESP32-S3-DevKitC-1 over USART2 |
| Display | ILI9341 LCD and XPT2046 touch on SPI1 |
| Storage | microSD card over SDIO |
| Audio | MAX98357A speaker and PCM5102A to TPA6132 headphones |

Some later KiCad changes are not on the fabricated board. See
[pin assignments](PINS.md) and the
[carrier PCB design](../KiCAD/STM32F407-MP3-Player-PCB/README.md).

## As-built limitations

- **PCM5102A straps:** U3 pads 7-11 (`FLT`, `DEMP`, `XSMT`, `FMT`, and `A3V3`)
  are unconnected on the fabricated board. Current KiCad sources add the
  intended straps. Verify the module's onboard configuration or rework the
  board before relying on its I2S and output settings.
- **BLE flow control:** CTS/RTS is not routed between STM32 PA0/PA1 and ESP32
  GPIO6/GPIO7. Fit jumper wires or disable hardware flow control in firmware.
- **LCD readback:** LCD SDO/MISO is not routed. The display is write-only, and
  SPI1 MISO serves only the touch controller.
- **Amplifier gain:** MAX98357A socket J1 has no connected `GAIN` pin. The
  module default applies and gain is not selectable.
- **Button debounce:** Buttons are active-low with no hardware debounce. Firmware
  applies a 30 ms timer-based debounce in `Application/Src/gpio/gpio_buttons.c`.
