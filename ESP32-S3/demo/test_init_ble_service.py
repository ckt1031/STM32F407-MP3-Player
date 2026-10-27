"""Configure ESP32 BLE over UART, then exchange messages with a BLE client."""

import argparse
import asyncio
from contextlib import suppress

import questionary
import serial_asyncio
from serial.tools import list_ports
from textual import work
from textual.app import App, ComposeResult
from textual.containers import Horizontal, Vertical
from textual.widgets import Button, Footer, Header, Input, RichLog, Static

DEVICE_NAME = "ELEC3300 Music 32"
DEMO_SERVICE = "8f330001-6bc0-4c2d-9f38-135d81c01a00"
DEMO_CHAR = "8f330002-6bc0-4c2d-9f38-135d81c01a00"
PLAYER_SERVICE = "4bbaba4d-45cf-4cfc-bbd0-c41d84b0216f"
TRACK_CHAR = "aa25c6b1-07d8-4158-872e-7c27a0f29cea"
TRACK_CHANGED_CHAR = "969a195c-e8a0-4f29-9c39-217f466b8d08"


def setup_commands():
    commands = ["PING", f"BLE_INIT {DEVICE_NAME}", "BLE_SERVICE_ADD 180A"]
    for uuid, value in [
        ("2A29", "ELEC3300"),
        ("2A24", "Music 32"),
        ("2A27", "STM32F407ZGT6 + ESP32-S3"),
        ("2A26", "CubeMX + Arduino ESP32"),
        ("2A28", "v0.0.01"),
    ]:
        commands += [
            f"BLE_CHAR_ADD 180A {uuid} READ",
            f"BLE_CHAR_SET 180A {uuid} {value.encode().hex()}",
        ]
    return commands + [
        f"BLE_SERVICE_ADD {DEMO_SERVICE}",
        f"BLE_CHAR_ADD {DEMO_SERVICE} {DEMO_CHAR} READ,WRITE,NOTIFY",
        f"BLE_CHAR_SET {DEMO_SERVICE} {DEMO_CHAR} {b'Ready'.hex()}",
        f"BLE_SERVICE_ADD {PLAYER_SERVICE}",
        f"BLE_CHAR_ADD {PLAYER_SERVICE} {TRACK_CHAR} READ",
        f"BLE_CHAR_ADD {PLAYER_SERVICE} {TRACK_CHANGED_CHAR} READ,NOTIFY",
        f"BLE_CHAR_SET {PLAYER_SERVICE} {TRACK_CHAR} 00",
        f"BLE_CHAR_SET {PLAYER_SERVICE} {TRACK_CHANGED_CHAR} 01",
        "BLE_START",
    ]


class UARTApp(App):
    TITLE = f"{DEVICE_NAME} — UART"
    BINDINGS = [("ctrl+q", "quit", "Quit")]
    CSS = """
    #status { height: auto; margin: 1 2; }
    #controls { height: auto; margin: 0 2 1 2; }
    Horizontal { height: auto; }
    Button { margin: 1 1 0 0; }
    RichLog { margin: 0 2; border: round $primary; }
    """

    def __init__(self, port):
        super().__init__()
        self.port = port
        self.commands = asyncio.Queue(maxsize=1)

    def compose(self) -> ComposeResult:
        yield Header()
        yield Static(f"Initializing BLE via {self.port}…", id="status", markup=False)
        with Vertical(id="controls", disabled=True):
            yield Input(value="Hello BLE", placeholder="Message: 1–20 UTF-8 bytes", id="value")
            with Horizontal():
                yield Button("Set value", id="set")
                yield Button("Set + notify", id="notify", variant="primary")
                yield Button("Advertise again", id="advertise")
            yield Input(placeholder="Track title: up to 64 UTF-8 bytes (empty clears)", id="track")
            yield Button("Set track + notify", id="set-track")
        yield RichLog(id="log", wrap=True, markup=False, max_lines=500)
        yield Footer()

    def on_mount(self):
        self.run_uart()

    def log_uart(self, direction, line):
        output = self.query_one(RichLog)
        output.write(f"{direction} {line}")
        parts = line.split(" ", 3)
        if len(parts) == 4 and parts[0] in ("BLE_CHAR_SET", "BLE_WRITE"):
            try:
                text = bytes.fromhex(parts[3]).decode("utf-8")
            except (ValueError, UnicodeDecodeError):
                return  # Keep the raw log for binary or malformed payloads.
            output.write(f"    Text: {text!r}")

    async def read_line(self, reader):
        raw = await reader.readline()
        if not raw:
            raise RuntimeError("UART disconnected")
        line = raw.decode("utf-8", errors="replace").rstrip("\r\n")
        self.log_uart("<", line)
        return line

    async def send_command(self, reader, writer, command):
        expected = "PONG" if command == "PING" else f"OK {command.split()[0]}"
        self.log_uart(">", command)
        async with asyncio.timeout(5):
            writer.write((command + "\n").encode("ascii"))
            await writer.drain()
            while True:
                reply = await self.read_line(reader)
                if reply == expected:
                    return True
                if reply.startswith("ERROR "):
                    return False
                if reply.startswith("OK ") or reply == "PONG":
                    raise RuntimeError(f"Expected {expected!r}, received {reply!r}")
                # Phone BLE_WRITE events may arrive before a command reply.

    @work
    async def run_uart(self):
        writer = None
        controls = self.query_one("#controls", Vertical)
        status = self.query_one("#status", Static)
        try:
            reader, writer = await serial_asyncio.open_serial_connection(
                url=self.port, baudrate=115200, limit=4096
            )
            writer.transport.serial.dtr = False
            writer.transport.serial.rts = False
            writer.transport.serial.reset_input_buffer()
            for command in setup_commands():
                if not await self.send_command(reader, writer, command):
                    raise RuntimeError("BLE initialization failed")
            status.update("BLE ready. Run test_ble_tui.py on the other computer to connect.")
            controls.disabled = False
            while True:
                if self.commands.empty():
                    try:
                        await asyncio.wait_for(self.read_line(reader), timeout=0.1)
                    except TimeoutError:
                        pass
                else:
                    for command in self.commands.get_nowait():
                        if not await self.send_command(reader, writer, command):
                            break
                    controls.disabled = False
        except Exception as error:
            status.update(f"UART error: {str(error) or type(error).__name__}. Reset ESP32 and restart.")
        finally:
            controls.disabled = True
            if writer is not None:
                writer.close()
                with suppress(Exception):
                    await writer.wait_closed()

    def on_button_pressed(self, event: Button.Pressed):
        if event.button.id == "advertise":
            commands = ["BLE_START"]
        elif event.button.id == "set-track":
            title = self.query_one("#track", Input).value.encode("utf-8")
            if len(title) > 64:
                self.query_one(RichLog).write("Track title must be at most 64 UTF-8 bytes.")
                return
            value = b"\x01" + title if title else b"\x00"
            commands = [
                f"BLE_CHAR_SET {PLAYER_SERVICE} {TRACK_CHAR} {value.hex()}",
                f"BLE_CHAR_NOTIFY {PLAYER_SERVICE} {TRACK_CHANGED_CHAR}",
            ]
        else:
            value = self.query_one("#value", Input).value.encode("utf-8")
            if not 1 <= len(value) <= 20:
                self.query_one(RichLog).write("Enter 1–20 UTF-8 bytes.")
                return
            commands = [f"BLE_CHAR_SET {DEMO_SERVICE} {DEMO_CHAR} {value.hex()}"]
            if event.button.id == "notify":
                commands.append(f"BLE_CHAR_NOTIFY {DEMO_SERVICE} {DEMO_CHAR}")
        self.query_one("#controls", Vertical).disabled = True
        self.commands.put_nowait(commands)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", nargs="?", help="UART port; omit to choose from a menu")
    port = parser.parse_args().port
    if port is None:
        ports = sorted(list_ports.comports())
        if not ports:
            raise SystemExit("No serial ports found. Connect the UART adapter and retry.")
        port = questionary.select(
            "Choose the ESP32 UART adapter:",
            choices=[
                questionary.Choice(f"{p.device} — {p.description}", value=p.device)
                for p in ports
            ],
        ).ask()
    if port is not None:
        UARTApp(port).run()


if __name__ == "__main__":
    main()
