# ESP32-S3 HCI controller and BLE profile

The STM32 runs BlueKitchen BTstack as the BLE host. The ESP32-S3 runs
Espressif's HCI UART controller firmware and owns the radio, so the STM32 talks
to it with binary HCI H4 packets instead of text commands. Player commands,
audio settings, and the GATT values live on the STM32; audio is not streamed
over BLE.

## HCI link

| Item | STM32F407 | ESP32-S3 |
| --- | --- | --- |
| Baud rate | 921600, `huart2.Init.BaudRate` from `STM32F407-MP3-Player.ioc` | `CONFIG_EXAMPLE_HCI_UART_BAUDRATE` |
| Format | 8 data bits, no parity, one stop bit | 8-N-1 |
| Flow control | `UART_HWCONTROL_RTS_CTS` | `CONFIG_EXAMPLE_HCI_UART_FLOW_CTRL_ENABLE=y` |

| Signal | STM32 | ESP32-S3 | Direction |
| --- | --- | --- | --- |
| HCI TX | PA2 / `USART2_TX` | GPIO44 / U1RXD | STM32 to ESP32 |
| HCI RX | PA3 / `USART2_RX` | GPIO43 / U0TXD | ESP32 to STM32 |
| HCI RTS | PA1 / `USART2_RTS` | GPIO7 / CTS | STM32 to ESP32 |
| HCI CTS | PA0 / `USART2_CTS` | GPIO6 / RTS | ESP32 to STM32 |

Both ends must use the same baud rate and flow-control setting, or the link
stays silent. RTS and CTS cross over: the STM32's RTS output drives the
ESP32's CTS input, and the ESP32's RTS output drives `USART2_CTS`. GPIO6 and
GPIO7 are free on the DevKitC-1: they are not strapping, flash, PSRAM, or USB
pins.

The carrier PCB does not route PA0/PA1 or ESP32 GPIO6/GPIO7, and the
schematic-only J7 debug connector is not fitted. Run two jumper wires between
the modules: U1 pad 25 (PA0) to J1 pin 6 (GPIO6), and U1 pad 34 (PA1) to J1
pin 7 (GPIO7). Keep the common ground. USART2 stops transmitting while CTS is
deasserted, so do not leave PA0 floating; either fit the wire or disable flow
control on both ends.

## STM32 host configuration

- In `STM32F407-MP3-Player.ioc`, USART2 is asynchronous, 8-N-1, 921600 baud, with
  hardware flow control **RTS and CTS**. CubeMX assigns PA0 to `USART2_CTS`
  and PA1 to `USART2_RTS`.
- In `Application/Src/ble/ble_host.c`, BTstack must use the same rate:
  `.baudrate_init = 921600`, `.baudrate_main = 921600`, `.flowcontrol = 1`.
  BTstack's `flowcontrol` field documents the link; the RTSE/CTSE bits come
  from the CubeMX `HwFlowCtl` value applied by `HAL_UART_Init()`. This port's
  `hal_uart_dma_set_baud()` only accepts the baud already in
  `huart2.Init.BaudRate`, so a mismatch is ignored and the link does not come
  up.

## ESP32-S3 controller build

Connect the ESP32-S3 over USB and run with ESP-IDF:

```sh
# Make sure you have eim CLI tools installed and ESP-IDF set up.
eim install -t esp32s3 # Install ESP32-S3 toolchain
eim shell              # Enter ESP-IDF shell

# Copy the ESP32-S3 HCI UART example to a clean local directory.
cp -R "$IDF_PATH/examples/bluetooth/hci/controller_hci_uart_esp32c3_and_esp32s3" ./esp-hci-s3
python scripts/configure-esp-hci-s3.py
cd esp-hci-s3
idf.py build
idf.py flash
```

The script applies these settings.

- `main/main.c`
  - TX on GPIO43 and RX on GPIO44
  - RTS on GPIO6 and CTS on GPIO7
- `sdkconfig`
  - ESP32-S3 target
  - 921600 baud with RTS/CTS flow control
  - Performance optimization (`-O2`)
  - 240 MHz CPU frequency
  - Console output disabled

The build fills in the remaining settings from ESP-IDF and the example's
`sdkconfig.defaults`.

If the ignored `esp-hci-s3/` directory already contains the example, skip the
copy and run the script on the existing directory. To configure a copy
elsewhere, pass its path to the script.

The ESP32-S3 ROM prints boot text on GPIO43 at reset. The H4 transport
discards bytes that are not a valid packet type and resynchronises.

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
| `10` | `uint8` volume, 0–100% | Set volume | `1032` (50%) |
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
| 1 | Volume | `uint8`, 0–100% |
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

## Advertising

The player starts advertising as `STM32F4 Music Player` when the BLE
controller is ready. Advertising pauses while a client is connected and
resumes when it disconnects. The BLE settings page shows the current local LE
address and connection state, and can disconnect the active client. UART
errors and overruns are logged to the console.

## BLE limits

- One LE client at a time, legacy advertising, using a BTstack-generated
  non-resolvable random address that rotates every two hours.
- BTstack pools are sized for one connection.
- The link is unencrypted by default. Pairing with Just Works is accepted if a
  client initiates it, but there is no bonding database and no persisted keys.
- The default ATT MTU of 23 bytes is used; Current Track is read with the ATT
  long-read procedure.
