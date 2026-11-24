#!/usr/bin/env python3

import argparse
import csv
import re
import sys
from dataclasses import dataclass
from pathlib import Path


TRACKS = (
    ("Stardew Valley OST - Stardew Valley Overture.mp3", 48000),
    ("Wiz Khalifa - See You Again.mp3", 44100),
)
PROFILES = (
    ("hpf_flat", "high_pass", "0,0,0"),
    ("bypass_flat", "bypass", "0,0,0"),
    ("bypass_eq", "bypass", "6,-6,12"),
    ("hpf_eq", "high_pass", "6,-6,12"),
)
SPEEDS = (50, 100, 150, 200)
TARGET_MS = 45000


@dataclass
class Case:
    number: int
    profile: str
    rate_hz: int
    track: str
    target_ms: int
    elapsed_ms: int
    rewinds: int
    result: str
    refills: int
    p50_ms: float
    p95_ms: float
    p99_ms: float
    max_ms: float
    decode_mean_ms: float
    sd_read_mean_ms: float
    sd_read_max_ms: float
    min_after_copy_ms: float
    pcm_cycles_per_frame: int
    audio_cpu_pct: float


def field(text: str, name: str) -> str:
    match = re.search(rf"\b{re.escape(name)}=([^\s]+)", text)
    if not match:
        raise ValueError(f"missing {name} in {text!r}")
    return match.group(1)


def metric(report: str, name: str) -> dict[str, str]:
    match = re.search(rf"^AB metric={re.escape(name)} (.+)$", report, re.M)
    if not match:
        raise ValueError(f"missing {name} metric")
    return dict(item.split("=", 1) for item in match.group(1).split())


def parse(path: Path) -> tuple[list[Case], dict[str, str]]:
    text = path.read_text()
    suite = re.search(
        rf"^AB SUITE BEGIN cases=32 duration_ms={TARGET_MS} "
        r"speaker=off sdio_clock_div=(\d+) sdio_clock_hz=(\d+)$",
        text,
        re.M,
    )
    if not suite:
        raise ValueError("suite header does not describe the 32-case matrix")
    if suite.groups() != ("0", "24000000"):
        raise ValueError(f"unexpected SDIO clock: {suite.groups()}")
    errors = re.findall(r"^(?:Audio|Storage): .+$", text, re.M)
    if errors:
        raise ValueError("firmware reported: " + "; ".join(errors))

    cases = []
    for match in re.finditer(
        rf"^AB CASE BEGIN case=(\d+) profile=(\S+) expected_hz=(\d+) "
        rf"target_ms={TARGET_MS} track=(.+)\n"
        r"AB controls=expected speed_pct=(\d+) volume_pct=50 "
        r"filter=(\S+) eq_db=(\S+)\n"
        r"(.*?)"
        rf"^AB CASE END case=\1 profile=\2 expected_hz=\3 result=(\S+) "
        r"elapsed_ms=(\d+) rewinds=(\d+)$",
        text,
        re.M | re.S,
    ):
        (
            number,
            profile,
            rate_hz,
            track,
            speed_pct,
            filter_mode,
            eq_db,
            report,
            result,
            elapsed_ms,
            rewinds,
        ) = match.groups()
        expected = (
            PROFILES[(int(number) - 1) // (len(SPEEDS) * len(TRACKS))],
            SPEEDS[((int(number) - 1) // len(TRACKS)) % len(SPEEDS)],
            TRACKS[(int(number) - 1) % len(TRACKS)],
        )
        if (
            profile,
            int(speed_pct),
            (track, int(rate_hz)),
        ) != (expected[0][0], expected[1], expected[2]):
            raise ValueError(f"case {number} does not match the expected matrix")
        if filter_mode != expected[0][1] or eq_db != expected[0][2]:
            raise ValueError(f"case {number} expected settings do not match")

        begin = re.search(
            rf"^AB BEGIN v=1 result=(\S+) track_hz={rate_hz} ", report, re.M
        )
        if not begin or begin.group(1) != "stopped":
            raise ValueError(f"case {number} did not stop cleanly")
        if not re.search(rf"(?:AB t)?rack={re.escape(track)}", report):
            raise ValueError(f"case {number} reported the wrong track")
        for label in ("first", "last"):
            expected_line = (
                f"AB controls={label} speed_pct={speed_pct} volume_pct=50 "
                f"filter={filter_mode} eq_db={eq_db}"
            )
            if expected_line not in report:
                raise ValueError(f"case {number} did not keep fixed controls")
        faults = re.search(
            r"^AB control_changes=0 refill_rejected=0 dma_queue_full=0 "
            r"dma_errors=0 dma_timeouts=0 copy_crossed=0$",
            report,
            re.M,
        )
        if not faults:
            raise ValueError(f"case {number} recorded a playback fault")

        refill = metric(report, "dma_to_copy_done")
        decode = metric(report, "mp3_decode")
        sd_read = metric(report, "fatfs_read")
        pcm = metric(report, "pcm_pipeline")
        margin = re.search(
            r"^AB min_before_copy_halfwords=\d+ "
            r"min_after_copy_halfwords=(\d+)$",
            report,
            re.M,
        )
        audio_task = re.search(
            r'^AB task="Audio" cpu_pct=([\d.]+) ', report, re.M
        )
        if not margin or not audio_task:
            raise ValueError(f"case {number} is missing margin or task data")
        cases.append(
            Case(
                number=int(number),
                profile=profile,
                rate_hz=int(rate_hz),
                track=track,
                target_ms=TARGET_MS,
                elapsed_ms=int(elapsed_ms),
                rewinds=int(rewinds),
                result=result,
                refills=int(refill["n"]),
                p50_ms=int(refill["p50_le_us"]) / 1000,
                p95_ms=int(refill["p95_le_us"]) / 1000,
                p99_ms=int(refill["p99_le_us"]) / 1000,
                max_ms=int(refill["max_us"]) / 1000,
                decode_mean_ms=int(decode["mean_us"]) / 1000,
                sd_read_mean_ms=int(sd_read["mean_us"]) / 1000,
                sd_read_max_ms=int(sd_read["max_us"]) / 1000,
                min_after_copy_ms=int(margin.group(1)) * 1000 / (2 * int(rate_hz)),
                pcm_cycles_per_frame=int(pcm["cycles_per_output_frame"]),
                audio_cpu_pct=float(audio_task.group(1)),
            )
        )

    if len(cases) != 32:
        raise ValueError(f"found {len(cases)} cases, expected 32")
    if [case.number for case in cases] != list(range(1, 33)):
        raise ValueError("case numbers are not contiguous")
    for case in cases:
        if case.result != "pass":
            raise ValueError(f"case {case.number} failed")
        if not TARGET_MS <= case.elapsed_ms < TARGET_MS + 1000:
            raise ValueError(f"case {case.number} ran for {case.elapsed_ms} ms")
        if case.refills == 0:
            raise ValueError(f"case {case.number} recorded no refills")
    summary = re.search(r"^AB SUITE END passed=(\d+) failed=(\d+)$", text, re.M)
    if not summary or summary.groups() != ("32", "0"):
        raise ValueError("suite summary is not 32 passed, 0 failed")
    return cases, {
        "sdio_clock_div": suite.group(1),
        "sdio_clock_hz": suite.group(2),
    }


def write_csv(cases: list[Case], path: Path) -> None:
    columns = tuple(Case.__dataclass_fields__)
    with path.open("w", newline="") as output:
        writer = csv.writer(output, lineterminator="\n")
        writer.writerow(columns)
        for case in cases:
            writer.writerow(getattr(case, name) for name in columns)


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Verify a complete 24 MHz SDIO, ClockDiv=0 playback benchmark log"
    )
    parser.add_argument("log", type=Path)
    parser.add_argument("--csv", type=Path)
    args = parser.parse_args()
    cases, suite = parse(args.log)
    if args.csv:
        write_csv(cases, args.csv)
    print(
        f"Verified 32/32 cases at {int(suite['sdio_clock_hz']) / 1_000_000:g} "
        f"MHz SDIO; {sum(case.elapsed_ms for case in cases) / 1000:g} s measured"
    )


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        raise SystemExit(1)
