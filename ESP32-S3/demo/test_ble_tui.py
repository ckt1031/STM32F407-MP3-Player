"""Wait for the demo ESP32 and read its Device Information service."""

import asyncio

from bleak import BleakClient, BleakScanner
from textual import work
from textual.app import App, ComposeResult
from textual.widgets import Button, Footer, Header, RichLog, Static

DEVICE_NAME = "ELEC3300 Music 32"
SERVICE_UUID = "0000180a-0000-1000-8000-00805f9b34fb"


class BLEApp(App):
    TITLE = DEVICE_NAME
    BINDINGS = [("q", "quit", "Quit")]
    CSS = """
    #status { height: auto; margin: 1 2; }
    Button { margin: 0 2 1 2; }
    RichLog { margin: 0 2; border: round $primary; }
    """

    client: BleakClient | None = None

    def compose(self) -> ComposeResult:
        yield Header()
        yield Static(f"Waiting for {DEVICE_NAME}…", id="status", markup=False)
        yield Button("Read device information", id="read", disabled=True)
        yield RichLog(id="info", wrap=True, markup=False)
        yield Footer()

    def on_mount(self):
        self.connect_device()

    @work
    async def connect_device(self):
        status = self.query_one("#status", Static)
        button = self.query_one("#read", Button)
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
                self.client = client
                status.update(f"Connected to {DEVICE_NAME}")
                button.disabled = False
                await disconnected.wait()
            status.update("Disconnected. Restart ESP32 advertising and rerun this script.")
        except Exception as error:
            status.update(f"Bluetooth error: {error}")
        finally:
            self.client = None
            button.disabled = True

    def on_button_pressed(self, event: Button.Pressed):
        self.read_information()

    @work(exclusive=True, group="read")
    async def read_information(self):
        client = self.client
        if client is None or not client.is_connected:
            return
        button = self.query_one("#read", Button)
        output = self.query_one("#info", RichLog)
        button.disabled = True
        output.clear()
        try:
            service = client.services.get_service(SERVICE_UUID)
            for characteristic in service.characteristics:
                if "read" in characteristic.properties:
                    value = await client.read_gatt_char(characteristic)
                    output.write(
                        f"{characteristic.description}: {value.decode('utf-8', errors='replace')}"
                    )
        except Exception as error:
            output.write(f"Read failed: {error}")
        finally:
            button.disabled = self.client is not client or not client.is_connected


if __name__ == "__main__":
    BLEApp().run()
