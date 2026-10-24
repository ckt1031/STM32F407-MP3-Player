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

The script checks `PING`, creates **Write Demo** with service **1803** and
characteristic **2A06** (`READ,WRITE`, initial value `00`), then starts advertising
and exits. UART uses 115200 baud, 8-N-1, no flow control, and five-second timeouts.
Each command must receive its matching reply; a failure stops setup. Reset the
ESP32 before retrying.

Connect with a BLE scanner to check advertising and read/write the characteristic.
Phone writes are forwarded over UART and mirrored to USB serial. The script
closes UART after setup and leaves BLE running.
