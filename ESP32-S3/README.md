# ESP32-S3 UART and BLE module

> This Arduino bridge is superseded by Espressif's controller-only HCI UART
> firmware. The STM32 now runs BTstack as the BLE host; see
> [ESP32-S3 HCI and BLE profile](<../docs/ESP32 UART and BLE.md>).

STM32 supplies BLE names, UUIDs, and values; ESP32-S3 owns UART, BLE, and the
LED. The STM32 configures the profile in
[ESP32 UART and BLE](<../docs/ESP32 UART and BLE.md>); player control and live
player state are handled by the STM32.

## Install and build

System-wide requirements: Python 3.11+ and `uv`. PlatformIO Core 6.2.0+ is
required globally for the `pio` command, or supplied by the project through
`uv run pio`. Run commands from this directory. Build with global PlatformIO:

```sh
pio run
```

Or use the project-pinned PlatformIO without a global installation:

```sh
uv run pio run
```

With the project-local install, prefix later `pio` commands with `uv run`.
PlatformIO Core 6.2.0+ builds with pioarduino 55.03.312 (Arduino-ESP32 3.3.12,
including BLE and `rgbLedWrite()`). Firmware and tests use GNU C++17 from
`platformio.ini`.

## Flash and monitor

Connect the native **USB** port with a data cable:

```sh
pio run --target upload
pio device monitor --baud 115200
```

Use `pio device list` to find ports. Add `--upload-port <port>` to upload or
`--port <port>` to monitor if detection fails. If detection still fails, hold
BOOT, press and release RESET, then release BOOT before uploading. Reset after
upload to run; Ctrl-C exits the monitor.

Firmware logs use USB CDC and may be dropped if the host does not read them;
they do not wait for USB buffer space. STM32 UART communication requires firmware on
both MCUs; see [wiring notes](../docs/PINS.md#esp32-s3-devkitc-1-v11).

## UART commands

**115200 baud, 8-N-1** · RX GPIO44 · TX GPIO43 (`Serial1`).
Commands are case sensitive, use single spaces between arguments, and end in
`\n`. Replies end in `\r\n` and are `OK <command>`, `ERROR <reason>`, or `PONG`;
a NUL byte returns `ERROR INVALID_COMMAND`.

| Command | Action |
| --- | --- |
| `PING` | Reply `PONG` |
| `SYSTEM_STATUS` | Reply with boot ID, uptime, and BLE state |
| `REBOOT` | Reply `OK REBOOT`, then restart the ESP32 |
| `LED_ON` | White at approximately 50% brightness |
| `LED_OFF` | Turn LED off |
| `BLE_INIT <name>` | Initialize BLE without advertising |
| `BLE_SECURITY JUST_WORKS` or `BLE_SECURITY PASSKEY <six_digits>` | Enable encrypted bonding before adding services |
| `BLE_SERVICE_ADD <service_uuid> [label]` | Create a service; optionally log a label over USB |
| `BLE_CHAR_ADD <service_uuid> <char_uuid> <properties> [description]` | Create a characteristic with an optional description |
| `BLE_CHAR_SET <service_uuid> <char_uuid> <hex_bytes>` | Store a value without notifying |
| `BLE_CHAR_NOTIFY <service_uuid> <char_uuid>` | Request a notification of the stored value |
| `BLE_START` | Start services and advertising |
| `BLE_STOP` | Stop advertising; existing connections remain |

The onboard RGB LED uses GPIO48 on the original ESP32-S3-DevKitC-1 and starts off.

### Startup and system status

ESP32 sends `ESP_READY` after each boot once it can accept commands. After
`REBOOT`, wait for it before configuring BLE; UART cannot recover an ESP32 that
cannot receive it.

Read-only `SYSTEM_STATUS` returns one line:

```text
OK SYSTEM_STATUS <boot_id> <uptime_ms> <ble_state>
```

`boot_id` is eight uppercase hex digits per boot. It changes on reset but not
across `BLE_START` or `BLE_STOP`; poll it and reapply initialization, services,
characteristics, and `BLE_START` when it changes. `ESP_READY` is one-shot, so
polling is authoritative. `uptime_ms` is decimal `millis()`, informational, and
wraps after about 49.7 days. Detect resets with `boot_id`, not uptime.

`ble_state` is one of:

| Value | Meaning |
| --- | --- |
| `UNINIT` | BLE is not initialized |
| `READY` | Initialized, not started; configuration is still open |
| `ADVERTISING` | Started and advertising, with no phone connected |
| `CONNECTED` | At least one phone is connected |
| `STOPPED` | Started, but advertising is off after `BLE_STOP`, a disconnect, or a failed advertising start |
| `FAILED` | BLE initialization or service startup failed; `REBOOT` required |

To detect resets, compare `boot_id` with its last value. After a controller
reset, use `ble_state` to decide whether to configure BLE, send `BLE_START`, or
`REBOOT` if `FAILED`. Status polls are not printed to USB, so periodic polling
cannot fill the CDC buffer and delay the UART reply.

## BLE rules

- Initialize once per boot. Configure names (1–20 bytes) before `BLE_START`.
- UUIDs accept 4 or 8 hex digits, or the standard 36-character form.
- Optional service labels and descriptions accept spaces, max 64 bytes, and
  UTF-8. Labels log to USB diagnostics but are not BLE service names.
  Descriptions are read-only GATT User Description (0x2901); scanner display is
  client-dependent.
- Properties are `READ`, `WRITE`, `NOTIFY`, or a combination such as
  `READ,NOTIFY`. Phone access is unencrypted unless security is enabled.
- Maximum **4 services** and **8 characteristics per service**. UUIDs are unique
  within their parent. Add all before the first `BLE_START` attempt. Reboot to
  change configuration or recover from service startup failure.
- `SET` accepts **1–512 bytes** as hex pairs, without spaces or `0x`; `00` is a
  zero byte. Invalid input keeps the old value. Values change before or after
  starting BLE.
- `NOTIFY` supports **up to 20 bytes**. Start BLE and connect a subscribed phone
  first; `OK` confirms the request, not delivery.
- After `BLE_DISCONNECTED`, send `BLE_START` to advertise again.
- Service UUIDs are advertised as space permits; long UUIDs may exceed the
  31-byte limit, but omitted services remain accessible after connecting.

### Security

After `BLE_INIT`, optionally send `BLE_SECURITY JUST_WORKS` or
`BLE_SECURITY PASSKEY 001234` before services. The passkey is six decimal digits
given to the phone separately; no LCD confirmation is needed. Security is fixed
until reboot.

Just Works encrypts without man-in-the-middle authentication. Passkey mode
requires authenticated reads and writes. Bonds reconnect without the passkey;
changing it does not revoke them. The passkey travels over UART.

NimBLE checks encryption, not authentication, for notifications; passkey mode
returns `ERROR SECURE_NOTIFY_UNSUPPORTED`. Bluedroid rejects `NOTIFY` in either
secure mode because it lacks a per-peer encryption check. Production NimBLE
Just Works permits encrypted notifications. Descriptions stay public.

## Phone writes

Give a characteristic the `WRITE` property. Phone writes become CRLF-terminated
UART events:

```text
BLE_WRITE <service_uuid> <char_uuid> <hex_bytes>
```

For example, `PLAY` becomes `504C4159`; an empty write has an empty payload.
Events can arrive between replies; STM32 interprets them. `BLE_CHAR_SET`
generates no write event.

`BLE_CONNECTED` and `BLE_DISCONNECTED` are also CRLF UART events; USB `Serial`
logs them and mirrors write events. If ESP32 cannot reserve a write-event buffer,
it sends `BLE_WRITE_FAILED` (no payload or UUID), which neither confirms UART
delivery nor identifies the lost phone write.

For controller state, use a write-only command characteristic and separate
read/notify status characteristics. A phone write updates the BLE library cache
before controller validation; success confirms only the GATT write, not UART
delivery or application. Publish state and results with `BLE_CHAR_SET` and,
optionally, `BLE_CHAR_NOTIFY`. Reads return the ESP32 cache.

## Demo

See [demo/README.md](demo/README.md) for the Python/uv UART setup script and
interactive BLE Device Information reader.

## Tests

Run the host regression suite without a board:

```sh
pio test -e native -e native-bluedroid
```

See [test/README.md](test/README.md) for prerequisites, scope, and hardware checks.
