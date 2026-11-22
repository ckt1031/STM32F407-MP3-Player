#!/usr/bin/env python3

import argparse
import re
from pathlib import Path

import matplotlib.pyplot as plt
from matplotlib.patches import Patch
from matplotlib.ticker import MultipleLocator


TRACK = "Stardew Valley OST - Stardew Valley Overture.mp3"
RATE = 48000
HALF_FRAMES = 2304
DEADLINE_MS = 48.0
INK = "#14263C"
MUTED = "#53677A"
GRID = "#DCE5EC"
BASELINE = "#6C8DA8"
SOAK = "#C95F31"
DEADLINE = "#B82B36"


def fields(line):
    return dict(re.findall(r"(\w+)=([^\s]+)", line))


def parse_reports(path):
    reports = []
    content = path.read_text().replace("\r", "")
    for block in re.findall(r"^AB BEGIN .*?^AB END$", content, re.M | re.S):
        lines = block.splitlines()
        begin = fields(lines[0])
        track_match = re.search(r"AB track=([^\n]+)", block)
        if track_match is None:
            raise ValueError("report did not contain a track name")
        track = track_match.group(1)
        controls = fields(
            next(line for line in lines if line.startswith("AB controls=first "))
        )
        faults = fields(
            next(line for line in lines if line.startswith("AB control_changes="))
        )
        margin = fields(
            next(
                line
                for line in lines
                if line.startswith("AB min_before_copy_halfwords=")
            )
        )
        tasks = {}
        for line in lines:
            task = re.fullmatch(r'AB task="([^"]+)" (.*)', line)
            if task is not None:
                tasks[task.group(1)] = fields(task.group(2))
        metrics = {}
        for line in lines:
            if line.startswith("AB metric="):
                values = fields(line)
                metrics[values.pop("metric")] = values
        reports.append(
            {
                "begin": begin,
                "track": track,
                "controls": controls,
                "faults": faults,
                "minimum_after": int(margin["min_after_copy_halfwords"]),
                "tasks": tasks,
                "metrics": metrics,
            }
        )
    return reports


def select_case(reports, refills):
    matches = [
        report
        for report in reports
        if report["track"] == TRACK
        and int(report["begin"]["track_hz"]) == RATE
        and report["controls"].get("speed_pct") == "200"
        and report["controls"].get("filter") == "high_pass"
        and report["controls"].get("eq_db") == "6,-6,12"
        and int(report["metrics"]["dma_to_copy_done"]["n"]) == refills
    ]
    if len(matches) != 1:
        raise ValueError(f"expected one {refills}-refill report, found {len(matches)}")
    report = matches[0]
    for fault in (
        "refill_rejected",
        "dma_queue_full",
        "dma_errors",
        "dma_timeouts",
        "copy_crossed",
    ):
        if int(report["faults"][fault]) != 0:
            raise ValueError(f"unexpected {fault}={report['faults'][fault]}")
    return report


def measurements(report):
    refill = report["metrics"]["dma_to_copy_done"]
    return {
        "refill_p99": int(refill["p99_le_us"]) / 1000.0,
        "margin": report["minimum_after"] * 1000.0 / (2 * RATE),
        "audio_cpu": float(report["tasks"]["Audio"]["cpu_pct"]),
        "control_cpu": sum(
            float(report["tasks"][task]["cpu_pct"])
            for task in ("UserInterface", "BLE")
        ),
    }


def style_panel(axis, values, title, delta, ylabel, upper, formatter):
    bars = axis.bar(
        (0, 1),
        values,
        width=0.58,
        color=(BASELINE, SOAK),
        edgecolor=(BASELINE, SOAK),
        linewidth=0.8,
        zorder=3,
    )
    for bar, value in zip(bars, values):
        axis.annotate(
            formatter(value),
            (bar.get_x() + bar.get_width() / 2, value),
            xytext=(0, 6),
            textcoords="offset points",
            ha="center",
            va="bottom",
            fontsize=10.5,
            color=INK,
            fontweight="bold",
            zorder=5,
        )
    axis.set_title(title, loc="left", pad=12, fontsize=12, fontweight="bold")
    axis.text(
        0.98,
        0.96,
        delta,
        transform=axis.transAxes,
        ha="right",
        va="top",
        fontsize=9.5,
        color=SOAK,
        fontweight="bold",
        bbox={"facecolor": "white", "edgecolor": "none", "alpha": 0.9, "pad": 1.5},
        zorder=6,
    )
    axis.set_ylabel(ylabel)
    axis.set_xticks((0, 1), ("No live controls\n45 s matrix", "BLE + GUI soak\n180 s"))
    axis.set_xlim(-0.55, 1.55)
    axis.set_ylim(0, upper)
    axis.yaxis.set_major_locator(MultipleLocator(10 if upper > 5 else 0.2))
    axis.tick_params(axis="x", length=0, pad=8)
    axis.set_axisbelow(True)
    axis.grid(axis="y", color=GRID, linewidth=0.9)


def main():
    parser = argparse.ArgumentParser(
        description="Plot the 48 kHz, 2x BLE and GUI soak against the no-control baseline"
    )
    parser.add_argument("baseline_log", type=Path)
    parser.add_argument("soak_log", type=Path)
    parser.add_argument("client_log", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    baseline = select_case(parse_reports(args.baseline_log), 940)
    soak = select_case(parse_reports(args.soak_log), 3800)

    client = args.client_log.read_text()
    client_result = re.search(
        r"PASS soak volume_writes=(\d+) gui_taps=(\d+)", client
    )
    if client_result is None:
        raise ValueError("soak volume and GUI tap counts were not found")
    volume_writes, gui_taps = map(int, client_result.groups())

    before = measurements(baseline)
    after = measurements(soak)
    if after["refill_p99"] >= DEADLINE_MS or after["margin"] <= 0:
        raise ValueError("soak exceeded the refill deadline")

    plt.rcParams.update(
        {
            "font.family": "DejaVu Sans",
            "font.size": 10,
            "text.color": INK,
            "axes.labelcolor": INK,
            "axes.titlecolor": INK,
            "axes.edgecolor": GRID,
            "axes.spines.top": False,
            "axes.spines.right": False,
            "xtick.color": MUTED,
            "ytick.color": MUTED,
            "figure.facecolor": "white",
            "savefig.facecolor": "white",
        }
    )
    figure, axes = plt.subplots(2, 2, figsize=(13.2, 7.6))
    figure.subplots_adjust(
        top=0.76, bottom=0.13, left=0.075, right=0.975, hspace=0.46, wspace=0.16
    )
    figure.text(
        0.06,
        0.955,
        "Live BLE and GUI traffic reduces 2x playback headroom",
        fontsize=20,
        fontweight="bold",
        va="top",
    )
    figure.text(
        0.06,
        0.892,
        "48 kHz Stardew Valley Overture  |  2.0x  |  HPF + +6/-6/+12 dB EQ",
        fontsize=10.8,
        color=MUTED,
        va="top",
    )
    figure.legend(
        handles=(
            Patch(facecolor=BASELINE, label="No live controls, 45 s"),
            Patch(facecolor=SOAK, label="BLE + GUI soak, 180 s"),
        ),
        loc="upper left",
        bbox_to_anchor=(0.058, 0.835),
        ncol=2,
        frameon=False,
        fontsize=9.5,
    )
    figure.text(
        0.975,
        0.82,
        f"{volume_writes} BLE writes  |  {gui_taps} GUI taps  |  0 faults",
        ha="right",
        fontsize=9.2,
        color=MUTED,
    )

    style_panel(
        axes[0][0],
        (before["refill_p99"], after["refill_p99"]),
        "Refill p99 / maximum",
        f"+{after['refill_p99'] - before['refill_p99']:.2f} ms",
        "ms",
        56,
        lambda value: f"{value:.2f}",
    )
    axes[0][0].axhline(
        DEADLINE_MS,
        color=DEADLINE,
        linestyle=(0, (5, 3)),
        linewidth=1.4,
        zorder=4,
    )
    axes[0][0].text(
        1.48,
        DEADLINE_MS - 1.4,
        "48.00 ms deadline",
        ha="right",
        va="top",
        fontsize=9,
        color=DEADLINE,
        fontweight="bold",
    )

    style_panel(
        axes[0][1],
        (before["margin"], after["margin"]),
        "Minimum time left after PCM copy",
        f"-{before['margin'] - after['margin']:.2f} ms",
        "ms",
        34,
        lambda value: f"{value:.2f}",
    )
    style_panel(
        axes[1][0],
        (before["audio_cpu"], after["audio_cpu"]),
        "Audio task CPU",
        f"+{after['audio_cpu'] - before['audio_cpu']:.2f} pp",
        "%",
        55,
        lambda value: f"{value:.2f}",
    )
    style_panel(
        axes[1][1],
        (before["control_cpu"], after["control_cpu"]),
        "UI + BLE task CPU",
        f"+{after['control_cpu'] - before['control_cpu']:.2f} pp",
        "%",
        1.0,
        lambda value: f"{value:.2f}",
    )
    axes[1][1].yaxis.set_major_formatter(lambda value, _: f"{value:.1f}")

    figure.text(
        0.06,
        0.035,
        "The soak kept 3,800 refills, or 182.4 s of output, below the 48 ms deadline. "
        "Both runs recorded zero rejected refills, DMA faults, timeouts, or boundary crossings.",
        fontsize=8.8,
        color=MUTED,
    )
    figure.savefig(args.output, dpi=200)


if __name__ == "__main__":
    main()
