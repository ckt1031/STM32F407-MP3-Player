# ESP32 UART and BLE

The ESP32-S3 exposes a BLE GATT profile to the phone and bridges phone writes
to the STM32 over UART. The STM32 owns playback, audio settings, and command
validation; audio is not streamed over BLE.

## UART link

The UART runs at 115200 baud, 8-N-1: ESP32 RX GPIO44, TX GPIO43. Commands end in
`\n`; replies and events end in `\r\n`. At boot, the STM32 sends
`BLE_INIT ELEC3300 Music 32`, creates the services below with their initial
values, and sends `BLE_START` to advertise. Phone writes and connection changes
arrive as `BLE_WRITE`, `BLE_CONNECTED`, and `BLE_DISCONNECTED`.

The [ESP32-S3 firmware guide](../ESP32-S3/README.md) documents UART syntax,
replies, reset handling, security, and limits. UUIDs are fixed per boot;
multi-byte values are little-endian, and hex examples are in transmission
order.

## Device Information service

Service UUID: `180A`. Values are fixed, read-only UTF-8 strings set by the STM32.

| Characteristic | UUID | Value |
| --- | --- | --- |
| Manufacturer Name | `2A29` | `ELEC3300` |
| Model Number | `2A24` | `Music 32` |
| Hardware Revision | `2A27` | `STM32F407ZGT6 + ESP32-S3` |
| Firmware Revision | `2A26` | `CubeMX + Arduino ESP32` |
| Software Revision | `2A28` | `v0.0.1` |

## Player Control service

Service UUID: `4bbaba4d-45cf-4cfc-bbd0-c41d84b0216f`.

| Characteristic | UUID | Properties | Value |
| --- | --- | --- | --- |
| Command | `c6ce06bb-6d21-4e13-9e1e-d91e1572b8a7` | Write | One command |
| Status | `2475b3ef-ed40-40eb-8bb5-74779352d3ea` | Read, Notify | Applied state, 6 bytes |
| Current Track | `aa25c6b1-07d8-4158-872e-7c27a0f29cea` | Read | Availability and UTF-8 title |
| Track Changed | `969a195c-e8a0-4f29-9c39-217f466b8d08` | Read, Notify | Change signal, one byte |

The client subscribes to Status and reads the initial state. The STM32 updates
Status after setup and after changes, including local controls. The ESP32
caches values, so reads and notifications can be stale if the UART link fails.

### Command value

An opcode is followed by an exact-length payload. Invalid opcodes, lengths, and
values are ignored. Play and pause are explicit. Select a track on the device
first; previous and next require the player screen.

| Opcode | Payload | Meaning | Example |
| --- | --- | --- | --- |
| `01` | none | Play | `01` |
| `02` | none | Pause | `02` |
| `03` | none | Previous track | `03` |
| `04` | none | Next track | `04` |
| `10` | `uint8` volume, 0–100% | Set volume | `1032` (50%) |
| `11` | `uint8` filter: `00` bypass, `01` low-pass, `02` high-pass | Select filter | `1101` |
| `12` | Three `int8` EQ gains: bass, mid, treble, each −12 to +12 dB | Set EQ | `12FD0003` (−3/0/+3 dB) |

Signed values use two's-complement encoding. Commands enter an eight-entry UI
queue; a full queue drops the command. Up to eight skips may wait for a library
scan, after which further skips are rejected as busy.

### Status value

| Byte | Field | Encoding |
| --- | --- | --- |
| 0 | Playback | `00` stopped, `01` playing, `02` paused |
| 1 | Volume | `uint8`, 0–100% |
| 2 | Filter | `00` bypass, `01` low-pass, `02` high-pass |
| 3 | Bass | `int8`, −12 to +12 dB |
| 4 | Mid | `int8`, −12 to +12 dB |
| 5 | Treble | `int8`, −12 to +12 dB |

For example, `013201FD0003` means playing, 50% volume, low-pass, and −3/0/+3 dB
EQ. Status is the applied state. A BLE write confirms only GATT delivery, not
UART delivery or application. There are no per-command acknowledgements or
errors, and unchanged state may not notify.

### Current track

Current Track is `00` for no selected track or an unknown title; otherwise it is
`01` plus the selected filename as 1–64 UTF-8 bytes, with no terminator.
Truncate on UTF-8 character boundaries. The title is not advertised.

Track Changed is always `01`; its notification tells the client to read Current
Track. Clients subscribe before the initial read and read again on each signal.
Only the latest value is guaranteed, and the separate read avoids the ESP32's
20-byte notification limit. The STM32 sets Current Track before notifying,
including clearing it.

For example, the title `Hello` has the value `0148656c6c6f`; `00` clears it.

## Debug LED service

This service tests the phone-to-ESP32-to-STM32 round trip.

| Item | Definition |
| --- | --- |
| Service UUID | `8f330010-6bc0-4c2d-9f38-135d81c01a00` |
| LED State UUID | `8f330011-6bc0-4c2d-9f38-135d81c01a00` |
| Properties | Read, Write, Notify |
| Access | Unencrypted unless security is enabled over UART |
| Value | Exactly one byte: `00` off, `01` on; initially `00` |

The STM32 sets `00` before `BLE_START`. A client write arrives as `BLE_WRITE`;
the STM32 sends `LED_ON` or `LED_OFF`, verifies the reply, then stores and
notifies the confirmed value. Invalid, failed, or timed-out requests restore the
previous value without notification. A pending value may be visible while the
request is processed, and requests arriving during another command coalesce to
the latest.

## BLE limits

Phone access is unencrypted by default. The ESP32 supports four services and
eight characteristics per service; service UUIDs are advertised as space
permits, but omitted services remain discoverable after connection. Optional
security is documented in the UART guide.
