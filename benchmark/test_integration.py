#!/usr/bin/env python3

import argparse
import asyncio
import time

from bleak import BleakClient, BleakScanner


DEVICE_NAME = "ELEC3300 Music 32"
COMMAND_UUID = "c6ce06bb-6d21-4e13-9e1e-d91e1572b8a7"
STATUS_UUID = "2475b3ef-ed40-40eb-8bb5-74779352d3ea"
TRACK_UUID = "aa25c6b1-07d8-4158-872e-7c27a0f29cea"
TRACK_CHANGED_UUID = "969a195c-e8a0-4f29-9c39-217f466b8d08"
GUI_TAP = 0x80
PLAY, PAUSE, PREVIOUS, NEXT = 1, 2, 3, 4
SET_VOLUME, SET_FILTER, SET_EQ, SET_SPEED = 0x10, 0x11, 0x12, 0x13
STOPPED, PLAYING, PAUSED = 0, 1, 2
PLAYBACK, VOLUME, FILTER, BASS, MID, TREBLE, SPEED = range(7)
PLAY_BUTTON = (120, 179)
FILTER_BUTTON = (120, 289)
EQ_BUTTON = (196, 289)
BASS_PLUS_BUTTON = (192, 116)
BASS_MINUS_BUTTON = (16, 116)
BACK_BUTTON = (34, 30)


def tap(x, y):
    return bytes((GUI_TAP, x)) + y.to_bytes(2, "little")


def matches_status(data, expected):
    return len(data) == 7 and all(data[i] == value for i, value in expected.items())


async def wait_notification(queue, label, predicate):
    try:
        async with asyncio.timeout(8):
            while True:
                value = await queue.get()
                if predicate(value):
                    return value
    except TimeoutError as error:
        raise RuntimeError(f"No matching notification for {label}") from error


def clear_queue(queue):
    while not queue.empty():
        queue.get_nowait()


class PlayerTest:
    def __init__(self, client):
        self.client = client
        self.status = asyncio.Queue()
        self.track_changed = asyncio.Queue()

    async def subscribe(self):
        await self.client.start_notify(
            STATUS_UUID, lambda _, data: self.status.put_nowait(bytes(data))
        )
        await self.client.start_notify(
            TRACK_CHANGED_UUID,
            lambda _, data: self.track_changed.put_nowait(bytes(data)),
        )

    async def send(self, payload):
        await self.client.write_gatt_char(COMMAND_UUID, payload, response=True)

    async def change(self, label, payload, expected):
        clear_queue(self.status)
        await self.send(payload)
        value = await wait_notification(
            self.status, label, lambda data: matches_status(data, expected)
        )
        print(f"PASS {label} status={value.hex()}", flush=True)

    async def select(self, label, payload, previous, expected=None):
        clear_queue(self.track_changed)
        clear_queue(self.status)
        await self.send(payload)
        await wait_notification(
            self.track_changed, label, lambda data: data == b"\x01"
        )
        raw = await self.client.read_gatt_char(TRACK_UUID)
        title = raw[1:].decode("utf-8") if raw[:1] == b"\x01" else ""
        if not title or title == previous or (
            expected is not None and title != expected
        ):
            raise RuntimeError(f"{label} returned unexpected track {title!r}")
        await wait_notification(
            self.status, label, lambda data: matches_status(data, {PLAYBACK: PLAYING})
        )
        print(f"PASS {label} playing={title!r}", flush=True)
        return title

    async def select_adjacent(self, direction, previous, expected=None):
        await self.change(
            "BLE pause before track change", bytes((PAUSE,)), {PLAYBACK: PAUSED}
        )
        label = "BLE next track" if direction == NEXT else "BLE previous track"
        return await self.select(label, bytes((direction,)), previous, expected)

    async def set_playback_profile(self, speed=4):
        speed_label = {4: "1.5x", 5: "2.0x"}[speed]
        await self.change(
            f"BLE speed {speed_label}", bytes((SET_SPEED, speed)), {SPEED: speed}
        )
        await self.change("BLE high-pass filter", bytes((SET_FILTER, 2)), {FILTER: 2})
        await self.change(
            "BLE EQ +6,-6,+12 dB",
            bytes((SET_EQ, 6, 250, 12)),
            {BASS: 6, MID: 250, TREBLE: 12},
        )

    async def exercise(self, title, seconds):
        print(f"Mixed BLE and GUI workload for {seconds:g} s on {title!r}", flush=True)
        start = time.monotonic()
        count = 0
        clicks = 0
        current = await self.client.read_gatt_char(STATUS_UUID)
        filter_value = current[FILTER]
        volume = 50 if current[VOLUME] == 25 else 25
        while time.monotonic() - start < seconds:
            await self.change(
                f"BLE volume {volume}%",
                bytes((SET_VOLUME, volume)),
                {PLAYBACK: PLAYING, VOLUME: volume},
            )
            volume = 50 if volume == 25 else 25
            count += 1
            if count % 4 == 0:
                filter_value = (filter_value + 1) % 3
                await self.change(
                    "GUI filter tap during playback",
                    tap(*FILTER_BUTTON),
                    {PLAYBACK: PLAYING, FILTER: filter_value},
                )
                clicks += 1
            await asyncio.sleep(0.25)
        print(f"PASS workload volume_writes={count} filter_taps={clicks}", flush=True)

    async def soak(self, title, seconds):
        print(
            f"Concurrent BLE/GUI soak for {seconds:g} s on {title!r} at 2.0x",
            flush=True,
        )
        start = time.monotonic()
        volume_writes = 0
        gui_taps = 0
        volume = 25
        while time.monotonic() - start < seconds:
            await self.change(
                f"BLE volume {volume}% during soak",
                bytes((SET_VOLUME, volume)),
                {
                    PLAYBACK: PLAYING,
                    VOLUME: volume,
                    FILTER: 2,
                    BASS: 6,
                    MID: 250,
                    TREBLE: 12,
                    SPEED: 5,
                },
            )
            volume = 50 if volume == 25 else 25
            volume_writes += 1
            if volume_writes % 4 == 0:
                await self.send(tap(*EQ_BUTTON))
                await asyncio.sleep(0.05)
                await self.send(tap(*BASS_PLUS_BUTTON))
                await asyncio.sleep(0.05)
                await self.send(tap(*BASS_MINUS_BUTTON))
                await asyncio.sleep(0.05)
                await self.send(tap(*BACK_BUTTON))
                gui_taps += 4
            await asyncio.sleep(0.25)
        await self.change(
            "BLE volume 50% after soak",
            bytes((SET_VOLUME, 50)),
            {
                PLAYBACK: PLAYING,
                VOLUME: 50,
                FILTER: 2,
                BASS: 6,
                MID: 250,
                TREBLE: 12,
                SPEED: 5,
            },
        )
        print(
            f"PASS soak volume_writes={volume_writes} gui_taps={gui_taps}",
            flush=True,
        )


async def measure_load(test, title, seconds, loaded):
    phase = "loaded" if loaded else "idle"
    fixed_status = bytes((PLAYING, 50, 2, 6, 250, 12, 4))
    gatt_rounds = 0
    gui_taps = 0
    print(f"BEGIN {phase} track={title!r} target_s={seconds:g}", flush=True)
    start = time.monotonic()
    if loaded:
        while time.monotonic() - start < seconds:
            # Reapply the current volume to exercise the BLE command path.
            await test.send(bytes((SET_VOLUME, 50)))
            status = await test.client.read_gatt_char(STATUS_UUID)
            if status != fixed_status:
                raise RuntimeError(f"Playback state or controls changed: {status.hex()}")
            gatt_rounds += 1
            if gatt_rounds % 4 == 0:
                await test.send(tap(*EQ_BUTTON))
                await test.send(tap(*BACK_BUTTON))
                gui_taps += 2
            await asyncio.sleep(0.25)
    else:
        await asyncio.sleep(seconds)
    status = await test.client.read_gatt_char(STATUS_UUID)
    if status != fixed_status:
        raise RuntimeError(f"Playback state or controls changed: {status.hex()}")
    print(
        f"PASS {phase} track={title!r} elapsed_s={time.monotonic() - start:.3f} "
        f"volume_writes={gatt_rounds} gui_taps={gui_taps}",
        flush=True,
    )


async def compare_loads(test, row, seconds):
    await test.set_playback_profile()
    print("BEGIN warmup for player screen; exclude first UART report", flush=True)
    first = await test.select("GUI library row", tap(120, 86 + (row - 1) * 48), "")
    second = await test.select_adjacent(NEXT, first)
    await measure_load(test, second, seconds, loaded=False)
    await test.select_adjacent(PREVIOUS, second, first)
    await measure_load(test, first, seconds, loaded=True)
    await test.select_adjacent(NEXT, first, second)
    await measure_load(test, second, seconds, loaded=True)
    await test.select_adjacent(PREVIOUS, second, first)
    await measure_load(test, first, seconds, loaded=False)
    await test.select_adjacent(NEXT, first, second)
    await test.change("BLE pause after comparison", bytes((PAUSE,)), {PLAYBACK: PAUSED})
    print("PASS paired load comparison", flush=True)


async def soak_load(test, row, seconds, track):
    await test.set_playback_profile(speed=5)
    title = await test.select("GUI library row", tap(120, 86 + (row - 1) * 48), "")
    if track is not None:
        for _ in range(12):
            if title == track:
                break
            title = await test.select_adjacent(NEXT, title)
        else:
            raise RuntimeError(f"Track {track!r} was not found from the selected row")
    await test.soak(title, seconds)
    second = await test.select_adjacent(NEXT, title)
    await test.change("BLE pause after soak", bytes((PAUSE,)), {PLAYBACK: PAUSED})
    print(f"PASS concurrent soak; next track left paused: {second!r}", flush=True)


async def run(row, seconds, compare_load, soak, requested_track):
    device = await BleakScanner.find_device_by_name(DEVICE_NAME, timeout=15.0)
    if device is None:
        raise RuntimeError(f"BLE device {DEVICE_NAME!r} did not advertise")
    async with BleakClient(device, timeout=12.0) as client:
        test = PlayerTest(client)
        await test.subscribe()
        state = await client.read_gatt_char(STATUS_UUID)
        initial_track = await client.read_gatt_char(TRACK_UUID)
        if initial_track != b"\x00" or not matches_status(
            state, {PLAYBACK: STOPPED, FILTER: 0, BASS: 0}
        ):
            raise RuntimeError("Reset the integration firmware to the library before testing")
        print("PASS BLE connect, subscribe, and initial state", flush=True)
        if compare_load:
            await compare_loads(test, row, seconds)
            return
        if soak:
            await soak_load(test, row, seconds, requested_track)
            return
        first = await test.select("GUI library row", tap(120, 86 + (row - 1) * 48), "")
        await test.change("GUI pause", tap(*PLAY_BUTTON), {PLAYBACK: PAUSED})
        await test.change("GUI resume", tap(*PLAY_BUTTON), {PLAYBACK: PLAYING})
        await test.change(
            "GUI low-pass filter", tap(*FILTER_BUTTON), {PLAYBACK: PLAYING, FILTER: 1}
        )
        await test.send(tap(*EQ_BUTTON))
        await test.change("GUI bass +1 dB", tap(*BASS_PLUS_BUTTON), {BASS: 1})
        await test.send(tap(*BACK_BUTTON))

        await test.change("BLE pause", bytes((PAUSE,)), {PLAYBACK: PAUSED})
        await test.change("BLE play", bytes((PLAY,)), {PLAYBACK: PLAYING})
        await test.set_playback_profile()
        await test.exercise(first, seconds)

        second = await test.select_adjacent(NEXT, first)
        await test.exercise(second, seconds)
        await test.select_adjacent(PREVIOUS, second, first)
        await test.change("GUI pause after sweep", tap(*PLAY_BUTTON), {PLAYBACK: PAUSED})
    print("PASS integration test", flush=True)


def main():
    parser = argparse.ArgumentParser(
        description="Exercise BLE and LCD controls on the STM32"
    )
    parser.add_argument("--row", type=int, choices=range(1, 5), default=1)
    parser.add_argument(
        "--seconds", type=float, default=15, help="measurement time per track and condition"
    )
    parser.add_argument(
        "--compare-load", action="store_true", help="compare idle and loaded playback"
    )
    parser.add_argument(
        "--soak",
        action="store_true",
        help="run 48 kHz at 2.0x with concurrent BLE volume and GUI EQ activity",
    )
    parser.add_argument(
        "--track",
        help="for --soak, advance from the selected row to this exact MP3 filename",
    )
    args = parser.parse_args()
    if not 0 < args.seconds < float("inf"):
        parser.error("--seconds must be positive and finite")
    if args.compare_load and args.soak:
        parser.error("--compare-load and --soak are mutually exclusive")
    if args.track is not None and not args.soak:
        parser.error("--track requires --soak")
    asyncio.run(run(args.row, args.seconds, args.compare_load, args.soak, args.track))


if __name__ == "__main__":
    main()
