# ESP32 UART module

STM32 supplies BLE names, UUIDs, and values. ESP32 handles UART, BLE, and the LED.
The proposed player profile is documented in [GATT.md](../docs/GATT.md). It is
not yet configured by the STM32 firmware.

## UART commands

**115200 baud, 8-N-1** · RX GPIO44 · TX GPIO43 (`Serial1`).
Commands are case sensitive. Use single spaces between arguments and end with `\n`.
Replies are `OK <command>` or `ERROR <reason>`, ending with `\r\n`.
Commands containing a NUL byte are rejected with `ERROR INVALID_COMMAND`.

| Command | Action |
| --- | --- |
| `PING` | Reply `PONG` |
| `SYSTEM_STATUS` | Reply with boot ID, uptime, and BLE state |
| `REBOOT` | Reply `OK REBOOT`, then restart the ESP32 |
| `LED_ON` | White at approximately 50% brightness |
| `LED_OFF` | Turn LED off |
| `BLE_INIT <name>` | Initialize BLE without advertising |
| `BLE_SECURITY JUST_WORKS` or `BLE_SECURITY PASSKEY <six_digits>` | Enable encrypted bonding before adding services |
| `BLE_SERVICE_ADD <service_uuid> [label]` | Create a service. Optionally log a label over USB |
| `BLE_CHAR_ADD <service_uuid> <char_uuid> <properties> [description]` | Create a characteristic with an optional description |
| `BLE_CHAR_SET <service_uuid> <char_uuid> <hex_bytes>` | Store a value without notifying |
| `BLE_CHAR_NOTIFY <service_uuid> <char_uuid>` | Request a notification of the stored value |
| `BLE_START` | Start services and advertising |
| `BLE_STOP` | Stop advertising. Existing connections remain |

After each boot, the ESP32 sends `ESP_READY` over UART once it can accept
commands. A controller can wait for this event after `REBOOT` before configuring
BLE. A UART command cannot recover an ESP32 that cannot receive it.

### System status

`SYSTEM_STATUS` is read-only and returns one line:

```text
OK SYSTEM_STATUS <boot_id> <uptime_ms> <ble_state>
```

`boot_id` is eight uppercase hex digits generated once per boot. It changes on
any ESP32 reset and stays constant otherwise, including across `BLE_START` and
`BLE_STOP`. A controller can poll this command and reapply the BLE
initialization, services, characteristics, and `BLE_START` when the ID changes.
`ESP_READY` is a one-shot event that can be missed; polling is authoritative.

`uptime_ms` is the ESP32 `millis()` value in decimal. It wraps after about 49.7
days and is informational only. Use `boot_id`, not uptime, to detect resets.

`ble_state` is one of:

| Value | Meaning |
| --- | --- |
| `UNINIT` | BLE is not initialized |
| `READY` | Initialized, not started; configuration is still open |
| `ADVERTISING` | Started and advertising, with no phone connected |
| `CONNECTED` | At least one phone is connected |
| `STOPPED` | Started, but advertising is off (after `BLE_STOP`, a disconnect, or a failed advertising start) |
| `FAILED` | BLE initialization or service startup failed; `REBOOT` required |

For a controller that only needs reset detection, compare `boot_id` with the
last value and ignore the other fields. A controller recovering from its own
reset can use `ble_state` to decide whether to configure BLE, send `BLE_START`,
or `REBOOT` on `FAILED`. Status polls are not printed to the USB console so a
periodic poll cannot fill the CDC buffer and delay the UART reply.

The onboard RGB LED uses GPIO48 on the original ESP32-S3-DevKitC-1 and starts off.

## BLE rules

- Initialize once per boot. Names are 1–20 bytes.
- UUIDs accept 4 or 8 hex digits, or the standard 36-character form.
- Optional service labels and characteristic descriptions may contain spaces and are
  limited to 64 bytes. A label is printed to USB diagnostics when the service is
  added. It is not a BLE service name. A description is exposed as a read-only
  GATT User Description (0x2901). Scanner display depends on the client. Supply
  UTF-8 text. Names are configured before `BLE_START`.
- Properties: `READ`, `WRITE`, `NOTIFY`, or combinations such as `READ,NOTIFY`.
  By default, phone access is unencrypted. After `BLE_INIT`, optionally send
  `BLE_SECURITY JUST_WORKS` or `BLE_SECURITY PASSKEY 001234` before adding
  services. The passkey is six decimal digits supplied to the phone separately.
  No LCD confirmation is needed. Security is fixed until reboot. Just Works
  encrypts the connection but does not authenticate the peer against a
  man-in-the-middle. Passkey mode requires authenticated reads and writes.
  Bonded clients can reconnect without entering the passkey again. Changing a
  passkey does not revoke existing bonds. The passkey travels over UART.
- The pinned NimBLE library checks encryption, but not authentication, when
  sending notifications. Therefore passkey mode rejects `NOTIFY` with
  `ERROR SECURE_NOTIFY_UNSUPPORTED`. Bluedroid rejects `NOTIFY` in either
  secure mode because it lacks the equivalent per-peer encryption check.
  On the production NimBLE build, Just Works supports encrypted notifications.
  Characteristic descriptions remain public.
- Maximum **4 services**, **8 characteristics per service**. UUIDs must be unique
  within their parent. Add everything before the first `BLE_START` attempt.
  reset to change configuration or recover from service startup failure.
- SET accepts **1–512 bytes** as hex pairs, without spaces or `0x`.
  `00` is a zero byte. Invalid input keeps the old value.
  Values can change before or after starting BLE.
- NOTIFY supports **up to 20 bytes**. Start BLE and connect a subscribed phone
  first. `OK` confirms the request, not delivery.
- After `BLE_DISCONNECTED`, the controller can send `BLE_START` to advertise again.

Service UUIDs are advertised as space permits. Multiple long UUIDs may exceed
advertising's 31-byte limit. Omitted services remain accessible after connecting.

## Phone writes

Give a characteristic the `WRITE` property. Phone writes are forwarded to STM32
over UART as CRLF-terminated events:

```text
BLE_WRITE <service_uuid> <char_uuid> <hex_bytes>
```

For example, `PLAY` becomes `504C4159`. An empty write has an empty payload.
Events can arrive between command replies. STM32 decides what they mean.
`BLE_CHAR_SET` does not generate a write event.

`BLE_CONNECTED` and `BLE_DISCONNECTED` are also sent as CRLF-terminated UART
events. USB `Serial` logs the same connection events and mirrors write events.
If the ESP32 cannot reserve the buffer for a write event, it sends
`BLE_WRITE_FAILED` over UART instead. This event has no payload or UUID. It
does not confirm delivery over UART or identify the lost write to the phone.

For controller-owned state, use a write-only characteristic for commands and
separate read/notify characteristics for status. A phone write changes the BLE
library's stored value before the controller validates it, and a successful BLE
write does not confirm that a command was forwarded or applied. The controller
must publish current status or command results with `BLE_CHAR_SET` and, if
needed, `BLE_CHAR_NOTIFY`. Reads return the ESP32's cached value.

## Build

Install PlatformIO Core 6.2.0 or newer, then run from the repository root:

```sh
pio run --project-dir ESP32-S3
```

Uses pioarduino platform 55.03.312, which supplies Arduino-ESP32 3.3.12,
and its built-in BLE and `rgbLedWrite()` APIs.
Firmware and host tests use GNU C++17, selected explicitly in `platformio.ini`.

## Flash and monitor

Connect the native USB port (labelled **USB**) with a data cable, then run:

```sh
pio run --project-dir ESP32-S3 --target upload
pio device monitor --project-dir ESP32-S3 --baud 115200
```

Use `pio device list` to find ports. Add `--upload-port <port>` to upload or
`--port <port>` to monitor if detection fails. If needed, hold BOOT, press and
release RESET, then release BOOT before uploading. Reset after upload to run.
Exit the monitor with Ctrl-C.

The current ESP32-S3 firmware prints over USB CDC. STM32 UART communication
still requires firmware support on both MCUs. See
[wiring notes](../docs/PINS.md#esp32-s3-devkitc-1-v11).

## Demo

See [demo/README.md](demo/README.md) for the Python/uv UART setup script and
interactive BLE Device Information reader.

## Tests

Run the host regression suite without a board:

```sh
pio test --project-dir ESP32-S3 -e native -e native-bluedroid
```

See [test/README.md](test/README.md) for prerequisites, scope, and hardware checks.
