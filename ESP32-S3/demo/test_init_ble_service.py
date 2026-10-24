"""Initialize a demo BLE service over UART and exit."""

import argparse

import questionary
import serial
from serial.tools import list_ports


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", nargs="?", help="UART port; omit to choose from a menu")
    args = parser.parse_args()

    port = args.port
    if port is None:
        ports = sorted(list_ports.comports())
        if not ports:
            raise SystemExit(
                "No serial ports found. Connect the UART adapter and retry."
            )
        port = questionary.select(
            "Choose the ESP32 UART adapter:",
            choices=[
                questionary.Choice(f"{p.device} — {p.description}", value=p.device)
                for p in ports
            ],
        ).ask()
        if port is None:
            return

    commands = [
        ("PING", "PONG"),
        ("BLE_INIT ELEC3300 Music 32", "OK BLE_INIT"),
        ("BLE_SERVICE_ADD 180A", "OK BLE_SERVICE_ADD"),
    ]
    # Standard Device Information strings; revision values are demo placeholders.
    for uuid, value in [
        ("2A29", "ELEC3300"),  # Manufacturer name
        ("2A24", "Music 32"),  # Model number
        ("2A27", "STM32F407ZGT6 + ESP32-S3"),  # Hardware revision
        ("2A26", "CubeMX + Arduino ESP32"),  # Firmware revision
        ("2A28", "v0.0.01"),  # Software revision
    ]:
        commands.append((f"BLE_CHAR_ADD 180A {uuid} READ", "OK BLE_CHAR_ADD"))
        commands.append(
            (f"BLE_CHAR_SET 180A {uuid} {value.encode().hex()}", "OK BLE_CHAR_SET")
        )
    commands.append(("BLE_START", "OK BLE_START"))

    uart = serial.Serial(baudrate=115200, timeout=5, write_timeout=5)
    uart.dtr = False
    uart.rts = False
    uart.port = port
    with uart:
        uart.reset_input_buffer()
        for command, expected in commands:
            print(f"> {command}", flush=True)
            uart.write((command + "\n").encode("ascii"))
            reply = uart.readline().decode("utf-8", errors="replace").strip()
            print(f"< {reply}", flush=True)
            if reply != expected:
                raise RuntimeError(
                    f"Expected {expected!r}, received {reply or 'no reply (timeout)'!r}. "
                    "Reset the ESP32 before retrying."
                )

    print("BLE service initialized; advertising requested. UART closed.")


if __name__ == "__main__":
    try:
        main()
    except (serial.SerialException, OSError, RuntimeError) as error:
        raise SystemExit(str(error))
