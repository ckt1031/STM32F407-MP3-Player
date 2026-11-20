# ESP32-S3 HCI and BLE profile

The STM32 runs BlueKitchen BTstack as the BLE host. The ESP32-S3 runs
Espressif's HCI UART controller firmware and owns the radio, so the STM32 talks
to it with binary HCI H4 packets instead of text commands. Player commands,
audio settings, and the GATT values live on the STM32; audio is not streamed
over BLE.

## HCI link

| Item | Setting |
| --- | --- |
| Baud rate | 921600 |
| Format | 8 data bits, no parity, one stop bit |
| Flow control | RTS/CTS |
| ESP32-S3 TX GPIO43 | STM32 PA3 (USART2 RX) |
| ESP32-S3 RX GPIO44 | STM32 PA2 (USART2 TX) |
| ESP32-S3 RTS GPIO6 | STM32 PA0 (USART2 CTS) |
| ESP32-S3 CTS GPIO7 | STM32 PA1 (USART2 RTS) |

The carrier PCB routes only TX/RX, so the two handshake lines are jumpered
between the module headers. The ESP32-S3 ROM emits boot text on GPIO43 during
reset; the H4 transport discards bytes that are not a valid HCI packet type and
resynchronizes.

Flash the controller with the procedure in the [top-level
README](../README.md#esp32-s3-hci-uart-controller).

## Player Control service

Service UUID: `4bbaba4d-45cf-4cfc-bbd0-c41d84b0216f`.

| Characteristic | UUID | Properties | Value |
| --- | --- | --- | --- |
| Command | `c6ce06bb-6d21-4e13-9e1e-d91e1572b8a7` | Write | One command |
| Status | `2475b3ef-ed40-40eb-8bb5-74779352d3ea` | Read, Notify | Applied state, 7 bytes |
| Current Track | `aa25c6b1-07d8-4158-872e-7c27a0f29cea` | Read | Availability and UTF-8 title |
| Track Changed | `969a195c-e8a0-4f29-9c39-217f466b8d08` | Read, Notify | Change signal, one byte |

The client subscribes to Status and reads the initial state. The STM32 updates
Status after setup and after changes, including local controls, and refreshes
it every 100 ms. Reads return the current STM32 state rather than a cache.

### Command value

An opcode is followed by an exact-length payload. Invalid opcodes, lengths, and
values are ignored. Play and pause are explicit. Select a track on the device
before using previous or next.

| Opcode | Payload | Meaning | Example |
| --- | --- | --- | --- |
| `01` | none | Play | `01` |
| `02` | none | Pause | `02` |
| `03` | none | Previous track | `03` |
| `04` | none | Next track | `04` |
| `10` | `uint8` volume, 0–200% | Set volume | `1032` (50%) |
| `11` | `uint8` filter: `00` bypass, `01` low-pass, `02` high-pass | Select filter | `1101` |
| `12` | Three `int8` EQ gains: bass, mid, treble, each −12 to +12 dB | Set EQ | `12FD0003` (−3/0/+3 dB) |
| `13` | `uint8` speed: `00` 0.75x, `01` 1.0x, `02` 1.25x, `03` 0.5x, `04` 1.5x, `05` 2.0x | Set playback speed | `1302` (1.25x) |

Signed values use two's-complement encoding. Commands enter an eight-entry UI
queue that drops incoming commands when full. Remote commands wait for an
in-flight track skip to finish so play and pause apply in order. Extra local
skip presses are ignored while a library scan is pending. Previous wraps from
the first track to the last, and next wraps from the last track to the first.

### Status value

| Byte | Field | Encoding |
| --- | --- | --- |
| 0 | Playback | `00` stopped, `01` playing, `02` paused |
| 1 | Volume | `uint8`, 0–200% |
| 2 | Filter | `00` bypass, `01` low-pass, `02` high-pass |
| 3 | Bass | `int8`, −12 to +12 dB |
| 4 | Mid | `int8`, −12 to +12 dB |
| 5 | Treble | `int8`, −12 to +12 dB |
| 6 | Speed | `00` 0.75x, `01` 1.0x, `02` 1.25x, `03` 0.5x, `04` 1.5x, `05` 2.0x |

For example, `013201FD000302` means playing at 1.25x, 50% volume, low-pass,
and −3/0/+3 dB EQ. Status is the applied state. A BLE write confirms only GATT
delivery, not application; there are no per-command acknowledgements or
errors, and unchanged state does not notify.

### Current track

Current Track is `00` for no selected track or an unknown title; otherwise it is
`01` plus the selected filename as 1–64 UTF-8 bytes, with no terminator.
Truncate on UTF-8 character boundaries. The title is not advertised.

Track Changed is always `01`; its notification tells the client to read Current
Track. Clients subscribe before the initial read and read again on each signal.
Only the latest value is guaranteed. The separate read avoids the default
20-byte notification payload.

For example, the title `Hello` has the value `0148656c6c6f`; `00` clears it.

## Bluetooth page

The **Bluetooth** page shows the device name and connection status. Advertising
is off at startup; tap **ADVERTISE** to enable it. Advertising stops when a
device connects and resumes when it disconnects. Tap **DISCONNECT** to end the
connection. UART errors and overruns are logged to the console.

## BLE limits

- One LE client at a time, legacy advertising, using a BTstack-generated
  non-resolvable random address that rotates every 15 minutes.
- BTstack pools are sized for one connection.
- The link is unencrypted by default. Pairing with Just Works is accepted if a
  client initiates it, but there is no bonding database and no persisted keys.
- The default ATT MTU of 23 bytes is used; Current Track is read with the ATT
  long-read procedure.
