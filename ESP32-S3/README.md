# ESP32 UART commands

Send commands over UART at **115200 baud, 8-N-1**. ESP32 receives on GPIO44
and replies on GPIO43. End each command with a newline (`\n`); CRLF also works.
Commands are case sensitive. Blank lines are ignored.

| Command | Action | UART reply |
| --- | --- | --- |
| `PING` | Check that ESP32 is responding | `PONG` |
| `LED_ON` | White at approximately 50% brightness: RGB `(128, 128, 128)` | `OK LED_ON` |
| `LED_OFF` | Off: RGB `(0, 0, 0)` | `OK LED_OFF` |
| Anything else | No action | `ERROR UNKNOWN_COMMAND` |

Replies end in CRLF (`\r\n`). The USB serial monitor shows the same replies
for debugging. It does not accept commands.

Startup sends RGB `(0, 0, 0)` before UART initialization. This targets the
**original ESP32-S3-DevKitC-1 onboard addressable RGB LED on GPIO48**, as confirmed
for this board. The LED needs a color-data frame; LEDC PWM or holding the data
pin LOW does not command its brightness. `LED_OFF` sends the all-zero frame.

`OK` means the command was handled and the Arduino RGB function was called.
The RGB API returns no delivery status and cannot confirm the visible LED state.

## Code structure

- `src/main.cpp`: initializes UART, reads commands, and sends replies.
- `src/commands.cpp`: chooses the action and reply for each command.
- `src/led.cpp`: sends RGB color data through Arduino's `rgbLedWrite()`.

To add a command, add another `if` in `commands_handle()`.

This first version uses Arduino's `readStringUntil()`. It waits for a newline
or the default one-second timeout, so always send the newline. After a timeout,
the text received so far is treated as a command.

## Build

From the repository root:

```sh
pio run --project-dir ESP32-S3
```

The LED driver uses Arduino-ESP32 3.x's built-in `rgbLedWrite()`; no additional
library is needed. GPIO48 and the brightness values remain in `led.h`.
The v1.1 board uses GPIO38 instead, so check the board revision before changing
`LED_PIN`.

References: [original board schematic](https://dl.espressif.com/dl/SCH_ESP32-S3-DEVKITC-1_V1_20210312C.pdf),
[Espressif's RGB example](https://github.com/espressif/arduino-esp32/blob/master/libraries/ESP32/examples/GPIO/BlinkRGB/BlinkRGB.ino).
