"""Connect to the demo ESP32 over BLE and exchange messages with the UART app."""

import asyncio

from bleak import BleakClient, BleakScanner
from textual import work
from textual.app import App, ComposeResult
from textual.containers import Horizontal, Vertical
from textual.widgets import Button, Footer, Header, Input, RichLog, Static

DEVICE_NAME = "ELEC3300 Music 32"
SERVICE_UUID = "0000180a-0000-1000-8000-00805f9b34fb"
DEMO_CHAR = "8f330002-6bc0-4c2d-9f38-135d81c01a00"


class BLEApp(App):
    TITLE = DEVICE_NAME
    BINDINGS = [("ctrl+q", "quit", "Quit")]
    CSS = """
    #status { height: auto; margin: 1 2; }
    #controls { height: auto; margin: 0 2 1 2; }
    Horizontal { height: auto; }
    Button { margin: 1 1 0 0; }
    RichLog { margin: 0 2; border: round $primary; }
    """

    client: BleakClient | None = None

    def compose(self) -> ComposeResult:
        yield Header()
        yield Static(f"Waiting for {DEVICE_NAME}…", id="status", markup=False)
        with Vertical(id="controls", disabled=True):
            yield Input(value="Hello UART", placeholder="Message: 1–20 UTF-8 bytes", id="value")
            with Horizontal():
                yield Button("Send to UART", id="send", variant="primary")
                yield Button("Read value", id="read-value")
                yield Button("Device information", id="read-info")
        yield RichLog(id="info", wrap=True, markup=False, max_lines=500)
        yield Footer()

    def on_mount(self):
        self.connect_device()

    @work
    async def connect_device(self):
        status = self.query_one("#status", Static)
        controls = self.query_one("#controls", Vertical)
        try:
            async with BleakScanner(service_uuids=[SERVICE_UUID]) as scanner:
                async for device, advertisement in scanner.advertisement_data():
                    if advertisement.local_name == DEVICE_NAME:
                        break

            status.update(f"Connecting to {DEVICE_NAME}…")
            disconnected = asyncio.Event()
            async with BleakClient(
                device, disconnected_callback=lambda _: disconnected.set()
            ) as client:
                if client.services.get_service(SERVICE_UUID) is None:
                    raise RuntimeError("Device Information service is missing. Run UART setup.")
                if client.services.get_characteristic(DEMO_CHAR) is None:
                    raise RuntimeError("Demo characteristic is missing. Rerun UART setup after reset.")
                await client.start_notify(DEMO_CHAR, self.on_notification)
                self.client = client
                status.update(f"Connected to {DEVICE_NAME}; notifications enabled.")
                controls.disabled = False
                await disconnected.wait()
            status.update("Disconnected. Restart ESP32 advertising and rerun this script.")
        except Exception as error:
            status.update(f"Bluetooth error: {error}")
        finally:
            self.client = None
            controls.disabled = True

    def on_notification(self, characteristic, value):
        self.query_one(RichLog).write(
            f"Notification: {value.decode('utf-8', errors='replace')}"
        )

    def on_button_pressed(self, event: Button.Pressed):
        controls = self.query_one("#controls", Vertical)
        if controls.disabled:
            return
        value = self.query_one("#value", Input).value.encode("utf-8")
        if event.button.id == "send" and not 1 <= len(value) <= 20:
            self.query_one(RichLog).write("Enter 1–20 UTF-8 bytes.")
            return
        controls.disabled = True
        self.perform_action(event.button.id, value)

    @work(group="gatt")
    async def perform_action(self, action, value):
        client = self.client
        controls = self.query_one("#controls", Vertical)
        output = self.query_one("#info", RichLog)
        try:
            if client is None or not client.is_connected:
                return
            if action == "send":
                await client.write_gatt_char(DEMO_CHAR, value, response=True)
                output.write(f"Sent to UART: {value.decode('utf-8')}")
            elif action == "read-value":
                value = await client.read_gatt_char(DEMO_CHAR)
                output.write(f"Current value: {value.decode('utf-8', errors='replace')}")
            else:
                service = client.services.get_service(SERVICE_UUID)
                for characteristic in service.characteristics:
                    if "read" in characteristic.properties:
                        value = await client.read_gatt_char(characteristic)
                        output.write(
                            f"{characteristic.description}: {value.decode('utf-8', errors='replace')}"
                        )
        except Exception as error:
            output.write(f"BLE request failed: {error}")
        finally:
            controls.disabled = (
                client is None or self.client is not client or not client.is_connected
            )


if __name__ == "__main__":
    BLEApp().run()
