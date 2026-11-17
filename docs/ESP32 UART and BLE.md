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

## Device Information service

Service UUID: `180A`. Values are fixed, read-only UTF-8 strings served by
BTstack.

| Characteristic | UUID | Value |
| --- | --- | --- |
| Manufacturer Name | `2A29` | `ELEC3300` |
| Model Number | `2A24` | `Music 32` |
| Hardware Revision | `2A27` | `STM32F407ZGT6 + ESP32-S3` |
| Firmware Revision | `2A26` | `CubeMX + BTstack` |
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
Status after setup and after changes, including local controls, and refreshes
it every 100 ms. Reads return the current STM32 state rather than a cache.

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
application; there are no per-command acknowledgements or errors, and
unchanged state does not notify.

### Current track

Current Track is `00` for no selected track or an unknown title; otherwise it is
`01` plus the selected filename as 1–64 UTF-8 bytes, with no terminator.
Truncate on UTF-8 character boundaries. The title is not advertised.

Track Changed is always `01`; its notification tells the client to read Current
Track. Clients subscribe before the initial read and read again on each signal.
Only the latest value is guaranteed. The separate read avoids the default
20-byte notification payload.

For example, the title `Hello` has the value `0148656c6c6f`; `00` clears it.

## Pairing and security

The player starts in the default Just Works mode after every reset. Player
controls are accessible without pairing in this mode; if a client initiates
pairing, the player accepts Just Works. To require authenticated encryption,
open **Bluetooth Test**, disconnect all clients, and tap **SECURITY** to turn
it on. Reconnect the client and keep this page open. When pairing starts,
compare the six-digit code on the player and client, then choose **YES** on
both only if they match. Choose **NO** if they differ. Clients that cannot
perform LE Secure Connections numeric comparison cannot access player controls
in secure mode. Device Information remains public.

The setting and pairing keys are not persisted across resets. A client may need
to forget the player in its Bluetooth settings if it retains an old pairing.
The browser and operating system handle the client-side pairing prompt; Web
Bluetooth support for pairing varies by platform.

## On-device diagnostics

The **Bluetooth Test** page mirrors the BTstack HCI state, static local
address, cumulative USART2 error and overrun counts, and the active device
list. Each device card shows the peer address, connection handle, and that
client's Status and Track Changed CCCD subscriptions. Tapping a card sends a
test notification to that device; **DISC** calls `gap_disconnect` for only that
handle. Advertising is off at startup; **ADV** enables legacy advertising
while a connection slot is free.
The page shows `DEVICES n/4`; at four links advertising stops and the button
reads **FULL**.

Test notifications are queued even when the player state has not changed, but
a client receives one only after enabling the relevant CCCD. Player commands
from any connected client affect the same shared STM32 player state.

## BLE limits

- Up to four simultaneous LE clients, legacy advertising, static random
  address `C0:33:20:00:00:01`.
- Once enabled, advertising remains active while fewer than four clients are
  connected.
  Each client has independent Status and Track Changed subscription state.
- Notifications are sent only to connections that enabled the relevant CCCD.
- BTstack is sized for four links: `MAX_NR_HCI_CONNECTIONS` and
  `MAX_NR_SM_LOOKUP_ENTRIES` are 4, and `MAX_NR_L2CAP_CHANNELS` is 8.
- The ESP32-S3 controller uses ESP-IDF's `CONFIG_BT_CTRL_BLE_MAX_ACT`, whose
  default is 6 activity slots. Four links plus legacy advertising fit within
  that limit. Do not lower it below 5.
- The link is unencrypted by default. Secure mode requires authenticated LE
  Secure Connections for the Player Control service. Pairing is not persisted.
- The default ATT MTU of 23 bytes is used; Current Track is read with the ATT
  long-read procedure.
