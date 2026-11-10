# BLE GATT profile

This is the phone-to-player interface. The ESP32-S3 is the BLE
peripheral and GATT server; the phone is the client. The STM32 configures the
ESP32 over UART, validates commands, and owns playback and audio settings.
The STM32 implements player commands, live player state, and the debug LED; audio is not streamed over BLE.

Use the fixed UUIDs below on every boot. Custom UUIDs are 128-bit UUIDs generated
for this project; 16-bit UUIDs are Bluetooth-assigned identifiers. UUID strings
are shown in canonical form. Multi-byte integer values below are little-endian;
hex examples represent bytes in transmission order.

## Device Information service

Service UUID: `180A`. The following read-only UTF-8 strings are set by the
STM32. They are fixed identifiers, not automatically detected version
information. The [ESP32 demo](../ESP32-S3/demo/README.md#computer-a-uart-setup-and-control)
uses the same values except for its software revision (`v0.0.01`).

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
| Command | `c6ce06bb-6d21-4e13-9e1e-d91e1572b8a7` | Write | One command, as defined below |
| Status | `2475b3ef-ed40-40eb-8bb5-74779352d3ea` | Read, Notify | Current applied state, 6 bytes |
| Current Track | `aa25c6b1-07d8-4158-872e-7c27a0f29cea` | Read | Track availability and UTF-8 title |
| Track Changed | `969a195c-e8a0-4f29-9c39-217f466b8d08` | Read, Notify | Change signal, one byte |

The client subscribes to Status, then reads it for the initial state. The STM32
updates Status after advertising starts and after a change has been applied,
including changes from local controls. Notifications use the standard Client
Characteristic Configuration descriptor; clients enable notifications before
expecting updates. The ESP32 stores the last value, so reads can be stale if the
STM32 or UART link fails.

### Command value

The first byte is an opcode; the remaining bytes are its payload. Commands have
exactly the length shown. The STM32 ignores unknown opcodes, incorrect lengths,
and out-of-range values without changing state.

| Opcode | Payload | Meaning | Example hex |
| --- | --- | --- | --- |
| `01` | none | Play | `01` |
| `02` | none | Pause | `02` |
| `03` | none | Previous track | `03` |
| `04` | none | Next track | `04` |
| `10` | `uint8` volume, 0–100 percent | Set volume | `1032` (50%) |
| `11` | `uint8` filter: `00` bypass, `01` low-pass, `02` high-pass | Select filter | `1101` |
| `12` | Three `int8` values: bass, mid, treble, each −12 to +12 dB | Set all three EQ gains | `12FD0003` (−3, 0, +3 dB) |

Signed bytes use two's-complement encoding. Play and pause are explicit rather
than toggles. Select a track on the device first. Previous and next are available while the
player screen is open. Commands are queued for the UI task; if its eight-entry
queue is full the incoming command is dropped. The UI also holds up to eight
pending previous/next requests while a library scan completes; further skips
are rejected as busy.

Volume command examples:

| Volume | Command hex |
| --- | --- |
| 0% | `1000` |
| 25% | `1019` |
| 50% | `1032` |
| 100% | `1064` |

### Status value

| Byte | Field | Encoding |
| --- | --- | --- |
| 0 | Playback | `00` stopped, `01` playing, `02` paused |
| 1 | Volume | `uint8`, 0–100 percent |
| 2 | Filter | `00` bypass, `01` low-pass, `02` high-pass |
| 3 | Bass | `int8`, −12 to +12 dB |
| 4 | Mid | `int8`, −12 to +12 dB |
| 5 | Treble | `int8`, −12 to +12 dB |

For example, `013201FD0003` means playing, 50% volume, low-pass,
and −3/0/+3 dB EQ. Status reports applied state, not a command receipt: a
successful BLE write only confirms the GATT write, not UART delivery or
application. A command that does not change state may produce no notification;
this profile does not provide per-command acknowledgements or errors.

### Current track

Current Track starts with `00` when no track is selected or its title is
unknown. Otherwise it contains `01` followed by the title as 1–64 UTF-8 bytes,
without a terminator. The title may come from file metadata or, if unavailable,
the filename. Limit by bytes without splitting a UTF-8 character.

Track Changed is always `01`; its notification signals that the client should
read Current Track. A separate signal allows titles longer than the ESP32's
20-byte notification limit. The client subscribes before its initial read and
reads again on each signal. The STM32 sets Current Track before sending the
notification, including when a track becomes unknown. Notifications indicate
the latest value and need not represent every intermediate track. The ESP32
caches the value, which may become stale if the STM32 or UART link fails.

For example, the UTF-8 title `Hello` is set with `BLE_CHAR_SET` using the hex
value `0148656c6c6f`; `00` clears it. Set Track Changed to `01` at setup, and
request `BLE_CHAR_NOTIFY` on it after a successful title update when a phone is
connected. These values are available over GATT after connecting; the title is
not broadcast in BLE advertising packets. The title is the selected filename.

## ESP32 Debug LED service

This service tests the BLE-to-STM32-to-ESP32 round trip before music controls
are connected. Its definition follows [issue #20](https://github.com/ckt1031/ELEC3300-Project/issues/20).

| Item | Definition |
| --- | --- |
| Service UUID | `8f330010-6bc0-4c2d-9f38-135d81c01a00` |
| LED State characteristic UUID | `8f330011-6bc0-4c2d-9f38-135d81c01a00` |
| Properties | Read, Write, Notify |
| Access | Unencrypted by default; optional security is configured over UART |
| Value | Exactly one byte: `00` off, `01` on; initially `00` |

The STM32 creates the service and sets the initial value before `BLE_START`.
When a client writes, the ESP32 forwards a `BLE_WRITE` event to the STM32. The
STM32 validates both UUIDs and the payload, sends `LED_OFF` or `LED_ON`, and
waits for the matching `OK` reply. It then sets the confirmed value and requests
a notification when at least one device is connected. On invalid input, an error, or timeout, it restores the last
confirmed value without sending a success notification. Because the ESP32
caches a client write before validation, a read during processing may briefly
show the requested value.
Writes arriving while another UART command is in progress are coalesced to the
latest pending LED request.

The ESP32 BLE callback only forwards the write; the STM32 handles the UART
command and reply.

## ESP32 setup and constraints

The STM32 sends `BLE_INIT ELEC3300 Music 32`, adds the services and their
characteristics with the UUIDs and properties above, sets initial values with
`BLE_CHAR_SET`, then sends `BLE_START`. Strings and binary values are passed as
hex bytes. See the [ESP32 UART protocol](../ESP32-S3/README.md) for command
syntax, replies, connection events, and restart behavior. In particular, a
`BLE_WRITE` event contains the command bytes as hex; the STM32 must parse and
validate them before applying a change.

The six-byte Status fits the ESP32's 20-byte notification limit. The existing
firmware permits four services and eight characteristics per service. Service
UUIDs are advertised only as space permits, but omitted services can still be
discovered after connecting. Phone access is unencrypted by default, so nearby
clients can read status and send commands. Optional security and its notification
limits are documented in the UART protocol.
