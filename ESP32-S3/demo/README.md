# ESP32-S3 demos

Python 3.11+ scripts managed by [uv](https://docs.astral.sh/uv/).
`uv run` installs dependencies automatically on Windows, macOS, and Linux.

## Initialize a BLE service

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
**Device Information service (180A)**, then starts advertising and exits.
UART uses 115200 baud, 8-N-1, no flow control, and five-second timeouts.
Each command must receive its matching reply; a failure stops setup. Reset the
ESP32 before retrying.

| Read-only characteristic | UUID | Demo value |
| --- | --- | --- |
| Manufacturer name | 2A29 | ELEC3300 |
| Model number | 2A24 | Music 32 |
| Hardware revision | 2A27 | demo |
| Firmware revision | 2A26 | demo |
| Software revision | 2A28 | demo |

Revision strings are placeholders, not detected hardware or firmware versions.

## Read over Bluetooth

After UART setup, run:

```sh
uv run test_ble_tui.py
```

The [Textual](https://textual.textualize.io/) app uses
[Bleak](https://github.com/hbldh/bleak) on Windows, macOS, and Linux. It waits for
the exact advertised name **ELEC3300 Music 32**, connects, and enables **Read
device information**. Click the button (or focus it and press Enter) to read the
strings. Press **q** to quit and disconnect. Bluetooth must be enabled; allow
Bluetooth access if the OS asks. Linux requires BlueZ.

After a disconnect, the firmware needs `BLE_START` over UART to advertise again,
or reset the board and rerun initialization. This basic reader does not reconnect.

## Chrome sample

Alternatively, open the
[Device Information Characteristics sample](https://googlechrome.github.io/samples/web-bluetooth/device-information-characteristics.html)
in a browser/platform supporting Web Bluetooth. Click **Get Bluetooth Device
Information Characteristics**, select **ELEC3300 Music 32**, and read the same
five strings. Quit the Python reader before connecting from Chrome. The sample
does not require serial number, System ID, or PnP ID characteristics.
