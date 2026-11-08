"""Simple BLE console for the ELEC3300 player and debug features."""

from __future__ import annotations

import asyncio
from contextlib import suppress

from bleak import BleakClient, BleakScanner
from bleak.backends.device import BLEDevice
from bleak.backends.scanner import AdvertisementData
from textual import work
from textual.app import App, ComposeResult
from textual.containers import Horizontal
from textual.css.query import NoMatches
from textual.message import Message
from textual.widgets import (
    Button,
    DataTable,
    Footer,
    Header,
    Input,
    Static,
    TabbedContent,
    TabPane,
)

DEVICE_NAME = "ELEC3300 Music 32"

DIS_SERVICE = "0000180a-0000-1000-8000-00805f9b34fb"
PLAYER_SERVICE = "4bbaba4d-45cf-4cfc-bbd0-c41d84b0216f"
PLAYER_COMMAND = "c6ce06bb-6d21-4e13-9e1e-d91e1572b8a7"
PLAYER_STATUS = "2475b3ef-ed40-40eb-8bb5-74779352d3ea"
CURRENT_TRACK = "aa25c6b1-07d8-4158-872e-7c27a0f29cea"
TRACK_CHANGED = "969a195c-e8a0-4f29-9c39-217f466b8d08"
LED_SERVICE = "8f330010-6bc0-4c2d-9f38-135d81c01a00"
LED_STATE = "8f330011-6bc0-4c2d-9f38-135d81c01a00"

DEVICE_INFORMATION = (
    ("Manufacturer Name", "00002a29-0000-1000-8000-00805f9b34fb"),
    ("Model Number", "00002a24-0000-1000-8000-00805f9b34fb"),
    ("Hardware Revision", "00002a27-0000-1000-8000-00805f9b34fb"),
    ("Firmware Revision", "00002a26-0000-1000-8000-00805f9b34fb"),
    ("Software Revision", "00002a28-0000-1000-8000-00805f9b34fb"),
)

COMMANDS = {
    "previous": (b"\x03", "Previous"),
    "play": (b"\x01", "Play"),
    "pause": (b"\x02", "Pause"),
    "next": (b"\x04", "Next"),
}


class LedNotification(Message):
    def __init__(self, value: bytes) -> None:
        super().__init__()
        self.value = value


class PlayerStatusNotification(Message):
    def __init__(self, value: bytes) -> None:
        super().__init__()
        self.value = value


class TrackChanged(Message):
    pass


class BLEDemoApp(App[None]):
    TITLE = "ELEC3300 BLE Console"
    SUB_TITLE = DEVICE_NAME
    BINDINGS = [("ctrl+q", "quit", "Quit")]
    CSS = """
    Screen {
        background: $surface;
    }

    #toolbar {
        height: 3;
        padding: 0 1;
        border: round $primary;
        background: $panel;
    }

    #status {
        width: 1fr;
        content-align: left middle;
        text-style: bold;
    }

    #status.connected {
        color: $success;
    }

    #status.connecting {
        color: $warning;
    }

    #status.error {
        color: $error;
    }

    #connect {
        width: 12;
        min-width: 12;
        margin: 0;
    }

    TabbedContent {
        height: 1fr;
        margin: 1 2 0 2;
    }

    TabPane {
        padding: 1 2;
    }

    #track {
        height: 3;
        text-style: bold;
        content-align: left middle;
        border: round $primary;
        padding: 0 1;
    }

    #player-status {
        height: 3;
        content-align: left middle;
        color: $text-muted;
    }

    .row {
        height: auto;
        margin-top: 1;
    }

    .row Button {
        width: 1fr;
        min-width: 10;
        margin: 0 1 0 0;
    }

    #volume {
        width: 16;
        margin-right: 1;
    }

    #set-volume {
        width: 18;
        min-width: 18;
        margin: 0;
    }

    #led-row {
        height: 3;
    }

    #led {
        width: 1fr;
        content-align: left middle;
        text-style: bold;
    }

    #led.on {
        color: $success;
    }

    #led.off {
        color: $text-muted;
    }

    #debug Button {
        width: 12;
        min-width: 12;
        margin: 0 0 0 1;
    }

    #info {
        height: 1fr;
        margin-top: 1;
        border: round $primary;
    }
    """

    def __init__(self) -> None:
        super().__init__()
        self.client: BleakClient | None = None
        self._connected = False
        self._connecting = False
        self._busy = False
        self._led_wait: asyncio.Event | None = None

    def compose(self) -> ComposeResult:
        yield Header()
        with Horizontal(id="toolbar"):
            yield Static("●  Starting…", id="status", markup=False)
            yield Button("Connect", id="connect")
        with TabbedContent():
            with TabPane("Player Control", id="player-tab"):
                yield Static("Current track: —", id="track", markup=False)
                yield Static(
                    "Stopped · Volume — · Bypass · EQ 0/0/0 dB",
                    id="player-status",
                    markup=False,
                )
                with Horizontal(classes="row"):
                    yield Button("Previous", id="previous")
                    yield Button("Play", id="play", variant="success")
                    yield Button("Pause", id="pause")
                    yield Button("Next", id="next")
                with Horizontal(classes="row"):
                    yield Input(
                        value="50",
                        placeholder="Volume 0–100",
                        type="integer",
                        id="volume",
                    )
                    yield Button("Set volume", id="set-volume", variant="primary")
            with TabPane("Debug", id="debug-tab"):
                with Horizontal(id="led-row"):
                    yield Static("●  LED: UNKNOWN", id="led", markup=False)
                    yield Button("On", id="led-on")
                    yield Button("Off", id="led-off")
                    yield Button("Refresh", id="refresh")
                yield DataTable(id="info")
        yield Footer()

    def on_mount(self) -> None:
        table = self.query_one("#info", DataTable)
        table.cursor_type = "none"
        table.zebra_stripes = True
        table.add_columns("Characteristic", "Value")
        table.add_row("Device Information", "Waiting for connection…")
        self._update_controls()
        self.connect_device()

    def on_button_pressed(self, event: Button.Pressed) -> None:
        button_id = event.button.id
        if button_id == "connect":
            self.connect_device()
        elif button_id in COMMANDS:
            command, _ = COMMANDS[button_id]
            self.send_command(command)
        elif button_id == "set-volume":
            try:
                volume = int(self.query_one("#volume", Input).value)
            except ValueError:
                self.notify("Enter a volume from 0 to 100.", severity="error")
                return
            if not 0 <= volume <= 100:
                self.notify("Volume must be from 0 to 100.", severity="error")
                return
            self.send_command(bytes((0x10, volume)), f"Volume {volume}%")
        elif button_id in ("led-on", "led-off"):
            self.set_led(button_id == "led-on")
        elif button_id == "refresh":
            self.refresh_debug()

    def on_led_notification(self, message: LedNotification) -> None:
        value = message.value
        if len(value) != 1 or value[0] not in (0, 1):
            return
        self._show_led(bool(value[0]))
        if self._led_wait is not None:
            self._led_wait.set()

    def on_player_status_notification(
        self, message: PlayerStatusNotification
    ) -> None:
        self._show_player_status(message.value)

    def on_track_changed(self, _message: TrackChanged) -> None:
        self.read_track()

    def _set_status(self, text: str, state: str = "") -> None:
        status = self.query_one("#status", Static)
        status.update(f"●  {text}")
        for class_name in ("connected", "connecting", "error"):
            status.set_class(state == class_name, class_name)

    def _update_controls(self) -> None:
        enabled = self._connected and not self._busy
        try:
            for button_id in (
                "previous",
                "play",
                "pause",
                "next",
                "set-volume",
                "led-on",
                "led-off",
                "refresh",
            ):
                self.query_one(f"#{button_id}", Button).disabled = not enabled
            self.query_one("#volume", Input).disabled = not enabled
            self.query_one("#connect", Button).disabled = (
                self._connecting or self._connected
            )
        except NoMatches:
            pass

    def _show_led(self, on: bool) -> None:
        led = self.query_one("#led", Static)
        led.update(f"●  LED: {'ON' if on else 'OFF'}")
        led.set_class(on, "on")
        led.set_class(not on, "off")

    def _show_player_status(self, value: bytes) -> None:
        if len(value) != 6:
            return
        playback = {0: "Stopped", 1: "Playing", 2: "Paused"}.get(
            value[0], "Unknown"
        )
        filter_name = {0: "Bypass", 1: "Low-pass", 2: "High-pass"}.get(
            value[2], "Unknown"
        )
        bass, mid, treble = (
            byte - 256 if byte > 127 else byte for byte in value[3:6]
        )
        self.query_one("#player-status", Static).update(
            f"{playback} · Volume {value[1]}% · {filter_name} · "
            f"EQ {bass:+d}/{mid:+d}/{treble:+d} dB"
        )

    async def _scan_for_device(self) -> tuple[BLEDevice, AdvertisementData]:
        results = await BleakScanner.discover(timeout=8, return_adv=True)
        matches = [
            (device, advertisement)
            for device, advertisement in results.values()
            if (advertisement.local_name or device.name) == DEVICE_NAME
        ]
        if not matches:
            raise RuntimeError(f"{DEVICE_NAME!r} was not found.")
        return max(matches, key=lambda item: item[1].rssi)

    async def _read_led(self, client: BleakClient) -> None:
        value = await client.read_gatt_char(LED_STATE)
        if len(value) == 1 and value[0] in (0, 1):
            self._show_led(bool(value[0]))

    async def _read_status(self, client: BleakClient) -> None:
        self._show_player_status(await client.read_gatt_char(PLAYER_STATUS))

    async def _read_track(self, client: BleakClient) -> None:
        value = await client.read_gatt_char(CURRENT_TRACK)
        if value == b"\x00":
            title = "Unknown"
        elif value and value[0] == 1:
            title = value[1:].decode("utf-8", errors="replace")
        else:
            title = "Invalid data"
        self.query_one("#track", Static).update(f"Current track: {title}")

    async def _read_info(self, client: BleakClient) -> None:
        table = self.query_one("#info", DataTable)
        rows = []
        for name, uuid in DEVICE_INFORMATION:
            try:
                value = await client.read_gatt_char(uuid)
                text = value.decode("utf-8", errors="replace").rstrip("\x00")
                rows.append((name, text or "(empty)"))
            except Exception as error:
                rows.append((name, f"Read failed: {error}"))
        table.clear(columns=False)
        table.add_rows(rows)

    def _validate_profile(self, client: BleakClient) -> None:
        required = (
            DIS_SERVICE,
            PLAYER_SERVICE,
            LED_SERVICE,
            PLAYER_COMMAND,
            PLAYER_STATUS,
            CURRENT_TRACK,
            TRACK_CHANGED,
            LED_STATE,
        )
        for uuid in required:
            if (
                client.services.get_service(uuid) is None
                and client.services.get_characteristic(uuid) is None
            ):
                raise RuntimeError(f"Required BLE item is missing: {uuid}")

    def _handle_led_notification(
        self, _characteristic: object, value: bytearray
    ) -> None:
        self.post_message(LedNotification(bytes(value)))

    def _handle_status_notification(
        self, _characteristic: object, value: bytearray
    ) -> None:
        self.post_message(PlayerStatusNotification(bytes(value)))

    def _handle_track_changed(
        self, _characteristic: object, _value: bytearray
    ) -> None:
        self.post_message(TrackChanged())

    @work(exclusive=True, group="connection")
    async def connect_device(self) -> None:
        if self._connecting:
            return

        self._connecting = True
        self._set_status("Scanning…", "connecting")
        self._update_controls()
        client: BleakClient | None = None
        disconnected = asyncio.Event()
        try:
            device, advertisement = await self._scan_for_device()
            self._set_status("Connecting…", "connecting")
            client = BleakClient(
                device, disconnected_callback=lambda _: disconnected.set()
            )
            await asyncio.wait_for(client.connect(), timeout=20)
            self._validate_profile(client)
            await client.start_notify(LED_STATE, self._handle_led_notification)
            await client.start_notify(
                PLAYER_STATUS, self._handle_status_notification
            )
            await client.start_notify(TRACK_CHANGED, self._handle_track_changed)

            self.client = client
            self._connected = True
            self._connecting = False
            self._set_status(
                f"Connected · {advertisement.local_name or DEVICE_NAME}",
                "connected",
            )
            self._update_controls()
            await self._read_status(client)
            await self._read_track(client)
            await self._read_led(client)
            await self._read_info(client)

            await disconnected.wait()
            self._set_status("Disconnected", "error")
        except asyncio.CancelledError:
            raise
        except Exception as error:
            self._set_status("Connection failed", "error")
            self.notify(str(error), severity="error", timeout=6)
        finally:
            self._connected = False
            self._connecting = False
            self.client = None
            self._led_wait = None
            self._update_controls()
            if client is not None and client.is_connected:
                with suppress(Exception):
                    await client.disconnect()

    @work(exclusive=True, group="gatt")
    async def send_command(
        self, command: bytes, label: str | None = None
    ) -> None:
        client = self.client
        if client is None or not self._connected or self._busy:
            return

        self._busy = True
        self._update_controls()
        try:
            await client.write_gatt_char(
                PLAYER_COMMAND, command, response=True
            )
            self.notify(label or "Command sent", timeout=1)
            await asyncio.sleep(0.2)
            await self._read_status(client)
            if command[0] in (3, 4):
                await self._read_track(client)
        except Exception as error:
            self.notify(f"BLE command failed: {error}", severity="error")
        finally:
            self._busy = False
            self._update_controls()

    @work(exclusive=True, group="gatt")
    async def set_led(self, on: bool) -> None:
        client = self.client
        if client is None or not self._connected or self._busy:
            return

        self._busy = True
        self._led_wait = asyncio.Event()
        self._update_controls()
        try:
            await client.write_gatt_char(
                LED_STATE, b"\x01" if on else b"\x00", response=True
            )
            try:
                async with asyncio.timeout(2):
                    await self._led_wait.wait()
            except TimeoutError:
                await self._read_led(client)
        except Exception as error:
            self.notify(f"LED request failed: {error}", severity="error")
        finally:
            self._busy = False
            self._led_wait = None
            self._update_controls()

    @work(exclusive=True, group="track")
    async def read_track(self) -> None:
        client = self.client
        if client is None or not self._connected:
            return
        try:
            await self._read_track(client)
        except Exception as error:
            self.notify(f"Track read failed: {error}", severity="error")

    @work(exclusive=True, group="gatt")
    async def refresh_debug(self) -> None:
        client = self.client
        if client is None or not self._connected or self._busy:
            return

        self._busy = True
        self._update_controls()
        try:
            await self._read_led(client)
            await self._read_info(client)
        except Exception as error:
            self.notify(f"Refresh failed: {error}", severity="error")
        finally:
            self._busy = False
            self._update_controls()


if __name__ == "__main__":
    BLEDemoApp().run()
