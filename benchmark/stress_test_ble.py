#!/usr/bin/env python3

import asyncio
import random

from bleak import BleakClient, BleakScanner


DEVICE_NAME = "ELEC3300 Music 32"
COMMAND_CHARACTERISTIC_UUID = "c6ce06bb-6d21-4e13-9e1e-d91e1572b8a7"
SET_VOLUME_OPCODE = 0x10


async def wait_for_device():
    print(f'Waiting for BLE device "{DEVICE_NAME}"...')
    while True:
        device = await BleakScanner.find_device_by_name(DEVICE_NAME, timeout=1.0)
        if device is not None:
            return device


async def run():
    device = await wait_for_device()

    async with BleakClient(device) as client:
        print(f"Connected to {DEVICE_NAME}")
        while client.is_connected:
            volume = random.randint(1, 50)
            await client.write_gatt_char(
                COMMAND_CHARACTERISTIC_UUID,
                bytes((SET_VOLUME_OPCODE, volume)),
                response=True,
            )
            print(f"Volume: {volume}%")
            await asyncio.sleep(1.0)


if __name__ == "__main__":
    asyncio.run(run())
