# ESP32 UART commands

Send commands over UART at **115200 baud, 8-N-1**. ESP32 receives on GPIO44
and replies on GPIO43. End each command with a newline (`\n`); CRLF also works.
Commands are case sensitive. Blank lines are ignored.

| Command | Action | UART reply |
| --- | --- | --- |
| `PING` | Check that ESP32 is responding | `PONG` |
| `BLE_INIT <device_name>` | Initialize BLE with the supplied name; advertising stays off | `OK BLE_INIT` |
| `BLE_SERVICE_ADD <service_uuid>` | Add a service before the first start | `OK BLE_SERVICE_ADD` |
| `BLE_CHAR_ADD <service_uuid> <characteristic_uuid> <properties>` | Add a characteristic to that service | `OK BLE_CHAR_ADD` |
| `BLE_CHAR_SET <service_uuid> <characteristic_uuid> <hex_bytes>` | Store a characteristic value without notifying | `OK BLE_CHAR_SET` |
| `BLE_CHAR_NOTIFY <service_uuid> <characteristic_uuid>` | Request a notification of the stored value | `OK BLE_CHAR_NOTIFY` |
| `BLE_START` | Start configured services, lock configuration, and advertise | `OK BLE_START` |
| `BLE_STOP` | Stop advertising; keep BLE initialized | `OK BLE_STOP` |
| `LED_ON` | White at approximately 50% brightness: RGB `(128, 128, 128)` | `OK LED_ON` |
| `LED_OFF` | Off: RGB `(0, 0, 0)` | `OK LED_OFF` |
| Anything else | No action | `ERROR UNKNOWN_COMMAND` |

Replies go to `Serial1` and end in CRLF (`\r\n`). The USB serial monitor shows
debug messages and BLE events. It does not accept commands.

Startup sends RGB `(0, 0, 0)` before UART initialization. This targets the
**original ESP32-S3-DevKitC-1 onboard addressable RGB LED on GPIO48**, as confirmed
for this board. The LED needs a color-data frame; LEDC PWM or holding the data
pin LOW does not command its brightness. `LED_OFF` sends the all-zero frame.

`OK` means the command was handled and the Arduino RGB function was called.
The RGB API returns no delivery status and cannot confirm the visible LED state.

## BLE setup

Send commands in this order, each followed by a newline. Replace the UUID
placeholders with values chosen by STM32:

```text
BLE_INIT My ESP32
BLE_SERVICE_ADD <service-a-uuid>
BLE_CHAR_ADD <service-a-uuid> <control-uuid> WRITE
BLE_CHAR_ADD <service-a-uuid> <status-uuid> READ,NOTIFY
BLE_SERVICE_ADD <service-b-uuid>
BLE_CHAR_ADD <service-b-uuid> <settings-uuid> READ,WRITE
BLE_START
BLE_STOP
BLE_START
```

`BLE_INIT` accepts a name of 1-20 bytes, including spaces, once per boot. Reset
ESP32 before choosing another name. An empty/oversized name or repeated init
returns `ERROR BLE_INIT`. Start and stop require successful initialization;
failed requests return `ERROR BLE_START` or `ERROR BLE_STOP`.

UUIDs accept 4 hex digits (16-bit), 8 hex digits (32-bit), or the standard
36-character form `xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx` (128-bit). UUID matching
is case insensitive. Service UUIDs must be unique. Characteristic UUIDs must be
unique within their service; the same characteristic UUID can occur in another
service. There are no application UUID defaults in the firmware.

Use single spaces between the three `BLE_CHAR_ADD` arguments. Properties are
uppercase and comma separated, without spaces:

| Property | Meaning | Value access permission |
| --- | --- | --- |
| `READ` | Phone can read the current value | Read allowed |
| `WRITE` | Phone can write a value, with a response | Write allowed |
| `NOTIFY` | Characteristic supports notifications to subscribed phones | No extra value read/write access |

Any combination is accepted, such as `READ,WRITE,NOTIFY`. Unknown, repeated,
or empty properties are rejected. `NOTIFY` automatically adds the standard
subscription descriptor. Access is unencrypted; pairing/authentication is not
configured. Values start empty, and received writes update them. `SET` can update
any characteristic locally; `READ` and `WRITE` control the phone's access.

Configuration is bounded to **4 services**, with **8 characteristics per service**.
All additions must happen before the first `BLE_START` attempt. Start freezes
the database and starts each service before advertising. Stop/start keeps the
database; reset ESP32 to change it. If service/database startup fails, reset
before retrying. Advertising-start failures can be retried with `BLE_START`.

| Setup error | Meaning |
| --- | --- |
| `ERROR BLE_NOT_INITIALIZED` | Run `BLE_INIT` first |
| `ERROR INVALID_UUID` | UUID format is invalid |
| `ERROR SERVICE_NOT_FOUND` | Add the parent service first |
| `ERROR DUPLICATE_UUID` | UUID already exists within its parent |
| `ERROR INVALID_PROPERTIES` | Invalid property list |
| `ERROR SERVICE_LIMIT` / `ERROR CHARACTERISTIC_LIMIT` | Configuration capacity reached |
| `ERROR BLE_CONFIG_LOCKED` | First start has been attempted; reset to configure again |
| `ERROR BLE_SERVICE_ADD` / `ERROR BLE_CHAR_ADD` | Creation failed, or characteristic command arguments are missing |

## Setting values and sending notifications

`BLE_CHAR_SET` takes **1-512 bytes**, written as hex pairs without spaces or a
`0x` prefix. Uppercase and lowercase hex are accepted. For example, `64` is one
byte with decimal value 100; `48656C6C6F` is the text `Hello`; `00` is a zero
byte. Invalid hex leaves the previous value unchanged.

Set values before or after `BLE_START`; the configuration lock only prevents
adding services and characteristics. Setting a value does not send a notification.

For example, STM32 can configure a standard Battery Service with a 100% value:

```text
BLE_INIT Battery Demo
BLE_SERVICE_ADD 180F
BLE_CHAR_ADD 180F 2A19 READ,NOTIFY
BLE_CHAR_SET 180F 2A19 64
BLE_START
```

Connect with a BLE phone app and read characteristic `2A19`: it contains the
single byte `64` (100%). Subscribe to its notifications, then send:

```text
BLE_CHAR_SET 180F 2A19 63
BLE_CHAR_NOTIFY 180F 2A19
```

The notification contains `63` (99%). UUIDs and values in this example are
supplied over UART; the firmware has no battery-specific logic.

For a **67% battery** demo using `picocom`, reset ESP32, then run from the
repository root:

```sh
./ESP32-S3/battery.sh
```

The script defaults to `/dev/cu.usbserial-130`. Pass another port as its first
argument if needed: `./ESP32-S3/battery.sh /dev/cu.usbserial-OTHER`.
It sends the setup commands, stores `43` (decimal 67), and starts advertising
as `Battery Demo`. Connect with a BLE phone app and read characteristic `2A19`.
UART replies appear in the terminal; the script does not check them automatically.

`NOTIFY` requires a started server, a connected phone, and the characteristic's
`NOTIFY` property. This simple version limits notifications to **20 bytes** so
they fit the default BLE packet size; it does not split longer values. The phone
must subscribe first. Arduino's `notify()` returns no result, so `OK BLE_CHAR_NOTIFY`
means the request was made, not that a subscribed phone received it. A connected
phone without a subscription receives nothing. `BLE_STOP` only stops advertising,
so notifications can still be requested for an existing connection.

Use single spaces between command arguments. Additional errors:

| Error | Meaning |
| --- | --- |
| `ERROR BLE_CHAR_SET` / `ERROR BLE_CHAR_NOTIFY` | Required command arguments are missing |
| `ERROR CHARACTERISTIC_NOT_FOUND` | Add the characteristic to this service first |
| `ERROR INVALID_HEX` | Payload is empty, has an odd number of digits, or contains non-hex characters |
| `ERROR VALUE_TOO_LONG` | SET exceeds 512 bytes, or the value to notify exceeds 20 bytes |
| `ERROR NOTIFY_NOT_SUPPORTED` | Characteristic was created without `NOTIFY` |
| `ERROR BLE_NOT_STARTED` | Run `BLE_START` before notifying |
| `ERROR BLE_NOT_CONNECTED` | Connect a phone before notifying |

## BLE events

The USB monitor prints initialization/start/stop messages and `BLE_CONNECTED` /
`BLE_DISCONNECTED` when a phone connects/disconnects. UART receives command
replies only. Received characteristic writes print:

```text
BLE_WRITE <service_uuid> <characteristic_uuid> <value>
```

These are USB debug messages; they do not execute player/LED commands or forward
data over UART. After disconnection, send `BLE_START` to advertise again.

`BLE_STOP` stops advertising; an existing phone connection remains connected.
Start/stop replies mean the BLE stack accepted the request; radio changes finish
asynchronously. Verify discoverability with a BLE scanner on a phone.

Advertising exposes the device name; a phone discovers the configured services
and characteristics after connecting. It does not need every service UUID in
the advertising packet.

## Code structure

- `src/main.cpp`: initializes UART, reads commands, and sends replies.
- `src/commands.cpp`: chooses the action and reply for each command.
- `src/ble.cpp`: configures services/characteristics, controls advertising, and
  prints connection/write events.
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
