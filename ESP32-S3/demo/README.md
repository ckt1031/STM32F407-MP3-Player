# ESP32-S3 demos

Python 3.11+ scripts managed by [uv](https://docs.astral.sh/uv/).
`uv run` installs dependencies automatically on Windows, macOS, and Linux.

Run the demos on **two computers**, each from `ESP32-S3/demo`:

| Computer | Connection | Command |
| --- | --- | --- |
| A | UART adapter wired to ESP32 | `uv run test_init_ble_service.py` |
| B | Bluetooth to ESP32 | `uv run test_ble_tui.py` |

Computer B needs Bluetooth, but no UART adapter. The ESP32 relays BLE writes to
computer A over UART; computer A can update the BLE value and notify computer B.

## Computer A: UART setup and control

Upload the firmware and reset the ESP32 before each run. Connect a **3.3 V UART
adapter**: TX to GPIO44 (RX), RX to GPIO43 (TX), and common GND. Disconnect any
other UART transmitter from GPIO44 and close serial monitors using the adapter.
The ESP32's native USB serial port prints logs; it does not accept UART commands.

From this directory, run:

```sh
uv run test_init_ble_service.py
```

Use the arrow keys and Enter to select the UART adapter from the menu. Press
Ctrl+C to cancel. The menu uses [Questionary](https://questionary.readthedocs.io/)
and pySerial's port discovery on Windows, macOS, and Linux.

You can also skip the menu by supplying the port:

```sh
# Windows
uv run test_init_ble_service.py COM3

# macOS
uv run test_init_ble_service.py /dev/cu.usbserial-130

# Linux
uv run test_init_ble_service.py /dev/ttyUSB0
```

The script checks `PING`, initializes **ELEC3300 Music 32**, creates the standard
**Device Information service (180A)** and a demo `READ,WRITE,NOTIFY` characteristic,
then starts advertising and keeps UART open in a Textual TUI.

The UART TUI also provides a track title field. **Set track + notify** stores a
UTF-8 title (up to 64 bytes) and signals a connected BLE client to read it;
an empty field clears the title. The BLE TUI displays the current title and
updates it on notifications. The set still succeeds without a connected client,
although the notification request then returns an error. This exercises the
[current-track profile](<../../docs/ESP32 UART and BLE.md#current-track>); it
does not read titles from the STM32 player.
UART uses 115200 baud, 8-N-1, no flow control, and five-second command timeouts.
Each command must receive its matching reply; a failure stops setup. Reset the
ESP32 before retrying.

| Read-only characteristic | UUID | Demo value |
| --- | --- | --- |
| Manufacturer name | 2A29 | ELEC3300 |
| Model number | 2A24 | Music 32 |
| Hardware revision | 2A27 | STM32F407ZGT6 + ESP32-S3 |
| Firmware revision | 2A26 | CubeMX + Arduino ESP32 |
| Software revision | 2A28 | v0.0.01 |

These are hard-coded demo strings, not detected hardware or firmware versions.

### Exchange messages

The demo uses these custom UUIDs on both computers:

- Service: `8f330001-6bc0-4c2d-9f38-135d81c01a00`
- Characteristic: `8f330002-6bc0-4c2d-9f38-135d81c01a00`

Enter a message of **1–20 UTF-8 bytes** in the UART TUI:

- **Set value** updates the characteristic; computer B can read it.
- **Set + notify** updates it and requests a notification, shown in computer B's
  log. Wait for computer B to show **notifications enabled** first.
  `OK BLE_CHAR_NOTIFY` confirms the request, not delivery.
- **Advertise again** sends `BLE_START`, useful after computer B disconnects.

Computer B can also write to the characteristic. The UART TUI's live log shows the
resulting `BLE_WRITE` UART events, command replies, and errors. Use **Ctrl+Q** to
close UART and quit; BLE stays running. Set/notify errors leave the TUI usable;
a UART failure or command timeout requires restarting the demo.

## Computer B: BLE client

After computer A finishes BLE initialization, run on computer B:

```sh
uv run test_ble_tui.py
```

The [Textual](https://textual.textualize.io/) app uses
[Bleak](https://github.com/hbldh/bleak) on Windows, macOS, and Linux. It waits for
the exact advertised name **ELEC3300 Music 32**, connects, and automatically
subscribes to the demo characteristic. Controls stay disabled until subscription
succeeds:

- **Send to UART** writes the message (1–20 UTF-8 bytes) to the ESP32; computer A
  sees a `BLE_WRITE` event containing its hex bytes.
- **Read value** reads the current demo characteristic value.
- **Device information** reads the five standard strings.

Notifications from computer A appear automatically as `Notification: <message>`
in the BLE TUI's log. Press **Ctrl+Q** to quit and disconnect. Bluetooth must be
enabled; allow Bluetooth access if the OS asks. Linux requires BlueZ.

After a disconnect, the firmware needs `BLE_START` over UART to advertise again,
or reset the board and rerun initialization. This basic client does not reconnect.

A phone BLE scanner can be used instead of computer B. Connect to the device and
subscribe to the custom characteristic above to receive notifications.

## Chrome sample

Alternatively, open the
[Device Information Characteristics sample](https://googlechrome.github.io/samples/web-bluetooth/device-information-characteristics.html)
in a browser/platform supporting Web Bluetooth. Click **Get Bluetooth Device
Information Characteristics**, select **ELEC3300 Music 32**, and read the same
five strings. Quit the Python reader before connecting from Chrome. The sample
does not require serial number, System ID, or PnP ID characteristics.
