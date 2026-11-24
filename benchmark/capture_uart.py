#!/usr/bin/env python3

import argparse
import os
import select
import sys
import termios
import time
from pathlib import Path


def configure(port: str, baud: int) -> int:
    descriptor = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    attributes = termios.tcgetattr(descriptor)
    attributes[0] &= ~(
        termios.BRKINT
        | termios.ICRNL
        | termios.IGNBRK
        | termios.IGNCR
        | termios.INLCR
        | termios.INPCK
        | termios.ISTRIP
        | termios.IXOFF
        | termios.IXON
        | termios.PARMRK
    )
    attributes[1] &= ~termios.OPOST
    attributes[2] &= ~(termios.CSIZE | termios.PARENB | termios.CSTOPB)
    attributes[2] |= termios.CLOCAL | termios.CREAD | termios.CS8
    attributes[3] &= ~(termios.ECHO | termios.ECHONL | termios.ICANON | termios.ISIG)
    attributes[4] = getattr(termios, f"B{baud}")
    attributes[5] = getattr(termios, f"B{baud}")
    attributes[6][termios.VMIN] = 0
    attributes[6][termios.VTIME] = 0
    termios.tcsetattr(descriptor, termios.TCSANOW, attributes)
    return descriptor


def main() -> None:
    parser = argparse.ArgumentParser(description="Capture STM32 UART output")
    parser.add_argument("port")
    parser.add_argument("output", type=Path)
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--start", default="AB SUITE BEGIN")
    parser.add_argument("--until", default="AB SUITE END ")
    parser.add_argument("--timeout", type=float, default=360.0)
    args = parser.parse_args()

    descriptor = configure(args.port, args.baud)
    deadline = time.monotonic() + args.timeout
    captured = bytearray()
    pending = bytearray()
    start = args.start.encode()
    terminator = args.until.encode()
    started = False
    try:
        with args.output.open("wb") as output:
            while time.monotonic() < deadline:
                readable, _, _ = select.select([descriptor], [], [], 0.5)
                if not readable:
                    continue
                chunk = os.read(descriptor, 4096)
                if not chunk:
                    continue
                if not started:
                    pending.extend(chunk)
                    marker = pending.find(start)
                    if marker < 0:
                        if len(pending) > len(start):
                            del pending[: -len(start)]
                        continue
                    chunk = bytes(pending[marker:])
                    pending.clear()
                    started = True
                captured.extend(chunk)
                output.write(chunk)
                output.flush()
                sys.stdout.buffer.write(
                    chunk.decode("utf-8", errors="replace")
                    .replace("\r", "\n")
                    .encode()
                )
                sys.stdout.buffer.flush()
                marker = captured.find(terminator)
                if marker >= 0 and b"\n" in captured[marker:]:
                    return
    finally:
        os.close(descriptor)
    raise SystemExit("UART capture timed out")


if __name__ == "__main__":
    main()
