# ESP32 UART commands

Send commands over UART at **115200 baud, 8-N-1**. ESP32 receives on GPIO44
and replies on GPIO43. End each command with a newline (`\n`); CRLF also works.
Commands are case sensitive. Blank lines are ignored.

| Command | Action | UART reply |
| --- | --- | --- |
| `PING` | Check that ESP32 is responding | `PONG` |
| `BLE_INIT <device_name>` | Initialize BLE with the supplied name; advertising stays off | `OK BLE_INIT` |
| `BLE_START` | Start advertising | `OK BLE_START` |
| `BLE_STOP` | Stop advertising; keep BLE initialized | `OK BLE_STOP` |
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

## First BLE step

Send these UART commands, each followed by a newline:

```text
BLE_INIT My ESP32
BLE_START
BLE_STOP
BLE_START
```

`BLE_INIT` accepts a name of 1-20 bytes, including spaces, once per boot. Reset
ESP32 before choosing another name. An empty/oversized name or repeated init
returns `ERROR BLE_INIT`. Start and stop require successful initialization;
failed requests return `ERROR BLE_START` or `ERROR BLE_STOP`.

The USB monitor prints initialization/start/stop messages and `BLE_CONNECTED` /
`BLE_DISCONNECTED` when a phone connects/disconnects. UART receives command
replies only. After disconnection, send `BLE_START` to advertise again.

`BLE_STOP` stops advertising; an existing phone connection remains connected.
Start/stop replies mean the BLE stack accepted the request; radio changes finish
asynchronously. Verify discoverability with a BLE scanner on a phone.

This step creates no custom services, characteristics, or UUIDs. Connection events
are the only BLE events printed so far. Actual GATT data notifications require
a characteristic inside a service and will be added in a later step.

## Code structure

- `src/main.cpp`: initializes UART, reads commands, and sends replies.
- `src/commands.cpp`: chooses the action and reply for each command.
- `src/ble.cpp`: initializes BLE, controls advertising, and prints connection events.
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
