#!/usr/bin/env python3

import argparse
import csv
import html
import re
from dataclasses import dataclass
from pathlib import Path


PROFILES = ("hpf_flat", "bypass_flat", "bypass_eq", "hpf_eq")
SPEEDS = (50, 100, 150, 200)
RATES = (48000, 44100)
DEADLINE_MS = {48000: 48.0, 44100: 52.2449}
COLORS = {
    "ink": "#202124",
    "muted": "#5f6368",
    "grid": "#dfe3e8",
    "irq": "#0072B2",
    "dma": "#E69F00",
    "rate48": "#0072B2",
    "rate44": "#D55E00",
}


@dataclass
class Case:
    number: int
    profile: str
    rate_hz: int
    speed_pct: int
    result: str
    refills: int
    refill_p99_ms: float
    decode_p99_ms: float
    dsp_p99_ms: float
    sd_read_max_ms: float
    audio_cpu_pct: float
    stack_min_free: int
    faults: dict[str, int]


def value(text: str, name: str) -> str:
    match = re.search(rf"\b{re.escape(name)}=([^\s]+)", text)
    if not match:
        raise ValueError(f"missing {name} in {text!r}")
    return match.group(1)


def metric(block: list[str], name: str) -> dict[str, str]:
    match = re.search(rf"^AB metric={re.escape(name)} (.+)$", "\n".join(block), re.M)
    if not match:
        raise ValueError(f"missing {name} metric")
    return dict(item.split("=", 1) for item in match.group(1).split())


def parse(path: Path, expected_duration_ms: int, require_irq: bool) -> list[Case]:
    lines = path.read_text().splitlines()
    suite = next((line for line in lines if line.startswith("AB SUITE BEGIN ")), "")
    if not suite:
        raise ValueError(f"{path}: missing suite header")
    if int(value(suite, "cases")) != 32:
        raise ValueError(f"{path}: expected 32 cases")
    if int(value(suite, "duration_ms")) != expected_duration_ms:
        raise ValueError(f"{path}: unexpected case duration")
    if require_irq and not ("output=irq" in suite and "dma=off" in suite):
        raise ValueError(f"{path}: suite is not the interrupt output build")
    if re.search(r"^(?:Audio|Storage): .+$", "\n".join(lines), re.M):
        raise ValueError(f"{path}: firmware reported an error")

    cases = []
    number = None
    block: list[str] = []
    for line in lines:
        if line.startswith("AB CASE BEGIN "):
            number = int(value(line, "case"))
            block = [line]
        elif number is not None:
            block.append(line)
            if line.startswith("AB CASE END "):
                expected = value(block[0], "profile")
                rate_hz = int(value(block[0], "expected_hz"))
                controls = next(
                    line for line in block if line.startswith("AB controls=expected ")
                )
                speed_pct = int(value(controls, "speed_pct"))
                profile = PROFILES[(number - 1) // (len(SPEEDS) * len(RATES))]
                speed = SPEEDS[((number - 1) // len(RATES)) % len(SPEEDS)]
                if (expected, speed_pct, rate_hz) != (profile, speed, RATES[(number - 1) % 2]):
                    raise ValueError(f"case {number} does not match the matrix")
                if value(line, "result") != "pass":
                    raise ValueError(f"case {number} failed")
                fault_line = next(
                    line for line in block if line.startswith("AB control_changes=")
                )
                faults = {
                    name: int(value(fault_line, name))
                    for name in (
                        "refill_rejected",
                        "dma_queue_full",
                        "dma_errors",
                        "dma_timeouts",
                        "copy_crossed",
                        "output_queue_full",
                        "output_errors",
                        "output_timeouts",
                        "output_underruns",
                    )
                    if f"{name}=" in fault_line
                }
                if any(faults.values()):
                    raise ValueError(f"case {number} recorded an output fault")
                copy_metric = next(
                    name
                    for name in ("output_to_copy_done", "dma_to_copy_done")
                    if any(line.startswith(f"AB metric={name} ") for line in block)
                )
                refill = metric(block, copy_metric)
                decode = metric(block, "mp3_decode")
                dsp = metric(block, "pcm_pipeline")
                sd_read = metric(block, "fatfs_read")
                task = next(
                    line for line in block if line.startswith('AB task="Audio" ')
                )
                cases.append(
                    Case(
                        number=number,
                        profile=expected,
                        rate_hz=rate_hz,
                        speed_pct=speed_pct,
                        result=value(line, "result"),
                        refills=int(refill["n"]),
                        refill_p99_ms=int(refill["p99_le_us"]) / 1000,
                        decode_p99_ms=int(decode["p99_le_us"]) / 1000,
                        dsp_p99_ms=int(dsp["p99_le_us"]) / 1000,
                        sd_read_max_ms=int(sd_read["max_us"]) / 1000,
                        audio_cpu_pct=float(value(task, "cpu_pct")),
                        stack_min_free=int(value(task, "stack_min_free_bytes")),
                        faults=faults,
                    )
                )
                number = None

    if len(cases) != 32 or [case.number for case in cases] != list(range(1, 33)):
        raise ValueError(f"{path}: incomplete case set")
    summary = next(
        (line for line in lines if line.startswith("AB SUITE END ")),
        "",
    )
    if summary != "AB SUITE END passed=32 failed=0":
        raise ValueError(f"{path}: bad suite result {summary!r}")
    return cases


def average(cases: list[Case]) -> float:
    return sum(case.audio_cpu_pct for case in cases) / len(cases)


def esc(text: str) -> str:
    return html.escape(text, quote=True)


class Svg:
    def __init__(self, width: int, height: int):
        self.width = width
        self.height = height
        self.parts = [
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" '
            f'height="{height}" viewBox="0 0 {width} {height}">',
            '<rect width="100%" height="100%" fill="#ffffff"/>',
        ]

    def text(
        self,
        x: float,
        y: float,
        content: str,
        size: int = 14,
        weight: int = 400,
        fill: str | None = None,
        anchor: str = "start",
    ) -> None:
        self.parts.append(
            f'<text x="{x:.1f}" y="{y:.1f}" font-family="Helvetica, Arial, sans-serif" '
            f'font-size="{size}" font-weight="{weight}" '
            f'fill="{fill or COLORS["ink"]}" text-anchor="{anchor}">{esc(content)}</text>'
        )

    def line(
        self,
        x1: float,
        y1: float,
        x2: float,
        y2: float,
        color: str = COLORS["grid"],
        width: float = 1,
        dash: str | None = None,
    ) -> None:
        dashed = f' stroke-dasharray="{dash}"' if dash else ""
        self.parts.append(
            f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" '
            f'stroke="{color}" stroke-width="{width}"{dashed}/>'
        )

    def rect(
        self,
        x: float,
        y: float,
        width: float,
        height: float,
        fill: str,
        stroke: str = "none",
        radius: float = 0,
    ) -> None:
        self.parts.append(
            f'<rect x="{x:.1f}" y="{y:.1f}" width="{width:.1f}" height="{height:.1f}" '
            f'rx="{radius}" fill="{fill}" stroke="{stroke}"/>'
        )

    def polyline(
        self,
        points: list[tuple[float, float]],
        color: str,
        width: float = 1,
        dash: str | None = None,
    ) -> None:
        coordinates = " ".join(f"{x:.1f},{y:.1f}" for x, y in points)
        dashed = f' stroke-dasharray="{dash}"' if dash else ""
        self.parts.append(
            f'<polyline points="{coordinates}" fill="none" stroke="{color}" '
            f'stroke-width="{width}" stroke-linejoin="round" '
            f'stroke-linecap="round"{dashed}/>'
        )

    def circle(self, x: float, y: float, radius: float, fill: str) -> None:
        self.parts.append(
            f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{radius}" fill="{fill}"/>'
        )

    def write(self, path: Path) -> None:
        self.parts.append("</svg>")
        path.write_text("\n".join(self.parts) + "\n")


def panel(
    svg: Svg,
    x: float,
    y: float,
    width: float,
    height: float,
    title: str,
    y_max: float,
    y_suffix: str,
) -> tuple[float, float, float, float]:
    left, top, right, bottom = x + 58, y + 54, x + width - 15, y + height - 42
    svg.text(x, y + 20, title, size=17, weight=700)
    for tick in range(0, 6):
        level = y_max * tick / 5
        py = bottom - (bottom - top) * tick / 5
        svg.line(left, py, right, py)
        svg.text(left - 10, py + 4, f"{level:g}{y_suffix}", size=11, fill=COLORS["muted"], anchor="end")
    for index, speed in enumerate(SPEEDS):
        px = left + (right - left) * (index + 0.5) / 4
        svg.text(px, bottom + 24, f"{speed / 100:g}x", size=13, anchor="middle")
    return left, top, right, bottom


def grouped_bars(
    svg: Svg,
    area: tuple[float, float, float, float],
    values: dict[str, list[float]],
    y_max: float,
    labels: bool = True,
) -> None:
    left, top, right, bottom = area
    group_width = (right - left) / 4
    bar_width = 42
    for series_index, (name, series) in enumerate(values.items()):
        color = COLORS["irq"] if name.startswith("IRQ") else COLORS["dma"]
        for index, number in enumerate(series):
            center = left + group_width * (index + 0.5)
            x = center + (series_index - (len(values) - 1) / 2) * (bar_width + 4)
            height = (bottom - top) * number / y_max
            svg.rect(x - bar_width / 2, bottom - height, bar_width, height, color, radius=3)
            if labels:
                svg.text(
                    x,
                    bottom - height - 7,
                    f"{number:.1f}",
                    size=10,
                    weight=600,
                    anchor="middle",
                )


def main() -> None:
    parser = argparse.ArgumentParser(description="Plot no-audio-DMA benchmark results")
    parser.add_argument("irq_log", type=Path)
    parser.add_argument("dma_log", type=Path)
    parser.add_argument("svg", type=Path)
    parser.add_argument("--csv", type=Path)
    args = parser.parse_args()

    irq = parse(args.irq_log, 5000, True)
    dma = parse(args.dma_log, 45000, False)
    if [case.number for case in irq] != [case.number for case in dma]:
        raise ValueError("case sets do not match")

    if args.csv:
        columns = tuple(Case.__dataclass_fields__)
        with args.csv.open("w", newline="") as output:
            writer = csv.writer(output, lineterminator="\n")
            writer.writerow(columns)
            for case in irq:
                writer.writerow(
                    [getattr(case, name) if name != "faults" else "" for name in columns]
                )

    svg = Svg(1500, 980)
    svg.text(64, 52, "No-audio-DMA playback benchmark", size=30, weight=700)
    svg.text(
        64,
        82,
        "STM32F407 @ 168 MHz | SDIO 24 MHz | 2,304 stereo frames per half | "
        "32 cases x 5 s | I2S2 TXE interrupt, no I2S DMA",
        size=14,
        fill=COLORS["muted"],
    )
    svg.text(
        64,
        105,
        "All 32 cases passed; every measured case recorded zero output queue, "
        "timeout, error, and underrun faults.",
        size=14,
        weight=600,
        fill="#137333",
    )

    by_speed_irq = [average([case for case in irq if case.speed_pct == speed]) for speed in SPEEDS]
    by_speed_dma = [average([case for case in dma if case.speed_pct == speed]) for speed in SPEEDS]
    max_speed_irq = [max(case.audio_cpu_pct for case in irq if case.speed_pct == speed) for speed in SPEEDS]
    max_speed_dma = [max(case.audio_cpu_pct for case in dma if case.speed_pct == speed) for speed in SPEEDS]

    area_a = panel(svg, 64, 140, 650, 330, "Average audio-task CPU", 40, "%")
    grouped_bars(
        svg,
        area_a,
        {"IRQ output": by_speed_irq, "Circular DMA": by_speed_dma},
        40,
    )
    svg.rect(516, 147, 12, 12, COLORS["irq"], radius=2)
    svg.text(534, 158, "TXE IRQ", size=12, weight=600, fill=COLORS["irq"])
    svg.rect(608, 147, 12, 12, COLORS["dma"], radius=2)
    svg.text(626, 158, "circular DMA", size=12, weight=600, fill=COLORS["dma"])

    area_b = panel(svg, 800, 140, 630, 330, "Worst-case audio-task CPU", 50, "%")
    grouped_bars(
        svg,
        area_b,
        {"IRQ output": max_speed_irq, "Circular DMA": max_speed_dma},
        50,
    )

    area_c = panel(svg, 64, 520, 650, 330, "Worst refill p99 vs half-buffer deadline", 60, " ms")
    left, top, right, bottom = area_c
    for rate, color in ((48000, COLORS["rate48"]), (44100, COLORS["rate44"])):
        values = [
            max(
                case.refill_p99_ms
                for case in irq
                if case.speed_pct == speed and case.rate_hz == rate
            )
            for speed in SPEEDS
        ]
        points = [
            (
                left + (right - left) * (index + 0.5) / 4,
                bottom - (bottom - top) * value_ms / 60,
            )
            for index, value_ms in enumerate(values)
        ]
        svg.polyline(points, color, width=3)
        for index, (point, value_ms) in enumerate(zip(points, values)):
            svg.circle(*point, 5, color)
            svg.text(
                point[0],
                point[1] + (-11 if rate == 48000 else 19),
                f"{value_ms:.1f}",
                size=10,
                weight=600,
                fill=color,
                anchor="middle",
            )
        deadline_y = bottom - (bottom - top) * DEADLINE_MS[rate] / 60
        svg.line(left, deadline_y, right, deadline_y, color, 1.3, "7 5")
        svg.text(
            right - 5,
            deadline_y - 7,
            f"{rate / 1000:g} kHz deadline {DEADLINE_MS[rate]:.1f} ms",
            size=11,
            fill=color,
            anchor="end",
        )
    svg.line(560, 535, 592, 535, COLORS["rate48"], 3)
    svg.text(599, 540, "48 kHz", size=12, weight=600, fill=COLORS["rate48"])
    svg.line(660, 535, 692, 535, COLORS["rate44"], 3)
    svg.text(699, 540, "44.1 kHz", size=12, weight=600, fill=COLORS["rate44"])

    closest = max(
        irq,
        key=lambda case: case.refill_p99_ms / DEADLINE_MS[case.rate_hz],
    )
    budget = 100 * closest.refill_p99_ms / DEADLINE_MS[closest.rate_hz]
    mean_delta = average(irq) - average(dma)
    worst_irq = max(irq, key=lambda case: case.audio_cpu_pct)
    worst_dma = max(dma, key=lambda case: case.audio_cpu_pct)

    table_x, table_y = 800, 520
    svg.text(table_x, table_y + 20, "Result summary", size=17, weight=700)
    rows = (
        ("Cases passed", "32 / 32"),
        ("Output underruns / errors", "0 / 0"),
        ("Audio CPU delta", f"+{mean_delta:.2f} points on average"),
        ("Worst audio CPU", f"{worst_irq.audio_cpu_pct:.2f}% IRQ vs {worst_dma.audio_cpu_pct:.2f}% DMA"),
        ("Closest refill", f"{closest.refill_p99_ms:.1f} ms / {DEADLINE_MS[closest.rate_hz]:.1f} ms ({budget:.0f}% budget)"),
        ("Audio stack free", f"{min(case.stack_min_free for case in irq):,} B minimum"),
        ("SD read maximum", f"{max(case.sd_read_max_ms for case in irq):.3f} ms"),
    )
    for index, (label, result) in enumerate(rows):
        row_y = table_y + 70 + index * 52
        svg.line(table_x, row_y - 20, 1410, row_y - 20)
        svg.text(table_x, row_y, label, size=13, fill=COLORS["muted"])
        svg.text(table_x + 250, row_y, result, size=15, weight=600)
    svg.line(table_x, table_y + 70 + len(rows) * 52 - 20, 1410, table_y + 70 + len(rows) * 52 - 20)

    svg.text(
        64,
        936,
        "Source: benchmark_result-no-dma.log compared with benchmark_result-sdio24.log. "
        "CPU values include interrupt time attributed by FreeRTOS.",
        size=11,
        fill=COLORS["muted"],
    )
    svg.write(args.svg)
    print(
        f"Verified 32/32 IRQ and DMA cases; mean CPU +{mean_delta:.2f} points; "
        f"closest refill {closest.refill_p99_ms:.1f}/{DEADLINE_MS[closest.rate_hz]:.1f} ms"
    )


if __name__ == "__main__":
    main()
