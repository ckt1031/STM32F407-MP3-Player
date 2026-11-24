#!/usr/bin/env python3

import argparse
import csv
from pathlib import Path

import matplotlib.pyplot as plt
from matplotlib.patches import Patch


PROFILES = {
    "hpf_flat": ("HPF, flat EQ", "#0072B2"),
    "bypass_flat": ("Bypass, flat EQ", "#E69F00"),
    "bypass_eq": ("Bypass, +6/-6/+12 dB", "#D55E00"),
    "hpf_eq": ("HPF + EQ", "#009E73"),
}
RATES = {48000: ("48 kHz", 1.0, None), 44100: ("44.1 kHz", 0.38, "////")}
DEADLINES_MS = {48000: 48.0, 44100: 52.2449}


def add_bars(axis, series, field, value_format):
    width = 0.098
    group_centers = list(range(4))
    for index, ((profile, rate), selected) in enumerate(series.items()):
        _, color = PROFILES[profile]
        _, alpha, hatch = RATES[rate]
        offset = (index - 3.5) * width
        values = [float(row[field]) for row in selected]
        axis.bar(
            [center + offset for center in group_centers],
            values,
            width=width,
            color=color,
            alpha=alpha,
            edgecolor=color,
            hatch=hatch,
            linewidth=0.6,
        )
        for center, value in zip(group_centers, values):
            axis.annotate(
                format(value, value_format),
                (center + offset, value),
                xytext=(0, 2),
                textcoords="offset points",
                ha="center",
                va="bottom",
                rotation=90,
                fontsize=5.4,
                color="#202020",
                zorder=6,
            )


def main() -> None:
    parser = argparse.ArgumentParser(description="Plot the playback benchmark CSV")
    parser.add_argument("csv", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    with args.csv.open(newline="") as source:
        rows = list(csv.DictReader(source))
    series = {
        (profile, rate): sorted(
            (
                row
                for row in rows
                if row["profile"] == profile and int(row["rate_hz"]) == rate
            ),
            key=lambda row: int(row["number"]),
        )
        for profile in PROFILES
        for rate in RATES
    }

    plt.rcParams.update(
        {
            "font.family": "DejaVu Sans",
            "axes.spines.top": False,
            "axes.spines.right": False,
            "axes.grid": True,
            "axes.grid.axis": "y",
            "grid.alpha": 0.2,
        }
    )
    figure, axes = plt.subplots(2, 2, figsize=(18, 11), sharex=True)
    panels = (
        (axes[0][0], "Audio task CPU", "audio_cpu_pct", "%", ".2f", (0, 55)),
        (
            axes[0][1],
            "Refill p99, histogram upper bound",
            "p99_ms",
            "ms",
            ".2f",
            (0, 56),
        ),
        (
            axes[1][0],
            "Minimum time left after PCM copy",
            "min_after_copy_ms",
            "ms",
            ".2f",
            (0, 50),
        ),
        (
            axes[1][1],
            "SD read maximum",
            "sd_read_max_ms",
            "ms",
            ".3f",
            (0, 0.64),
        ),
    )
    for axis, title, field, unit, value_format, y_limits in panels:
        add_bars(axis, series, field, value_format)
        axis.set_title(title, loc="left", fontsize=12, fontweight="bold")
        axis.set_ylabel(unit)
        axis.set_xticks(range(4))
        axis.set_xticklabels(["0.5×", "1.0×", "1.5×", "2.0×"])
        axis.set_ylim(*y_limits)
    deadline_axis = axes[0][1]
    for index, (rate, deadline) in enumerate(DEADLINES_MS.items()):
        deadline_axis.axhline(
            deadline,
            color="#333333",
            linestyle=(0, (4, 3)),
            linewidth=1.2 + index * 0.4,
            zorder=4,
        )
        deadline_axis.text(
            -0.45,
            deadline + (0.5 if rate == 44100 else -0.5),
            f"{RATES[rate][0]} deadline  {deadline:.2f} ms",
            ha="left",
            va="bottom" if rate == 44100 else "top",
            fontsize=8,
            color="#222222",
            bbox={"facecolor": "white", "edgecolor": "none", "alpha": 0.8, "pad": 1.0},
            zorder=5,
        )
    deadline_axis.set_yticks(range(0, 51, 10))
    for axis in axes[1]:
        axis.set_xlabel("Playback speed")

    handles = [
        Patch(facecolor=color, edgecolor=color, label=label)
        for label, color in PROFILES.values()
    ]
    handles.extend(
        Patch(
            facecolor="#666666",
            edgecolor="#666666",
            alpha=alpha,
            hatch=hatch,
            label=label,
        )
        for label, alpha, hatch in RATES.values()
    )
    figure.legend(
        handles,
        [handle.get_label() for handle in handles],
        loc="upper center",
        bbox_to_anchor=(0.5, 0.955),
        ncol=6,
        frameon=False,
        fontsize=10,
    )
    figure.suptitle(
        "Playback under 24 MHz SDIO (ClockDiv=0, bypass off), 45 s per case",
        x=0.06,
        y=0.992,
        ha="left",
        fontsize=16,
        fontweight="bold",
    )
    figure.tight_layout(rect=(0, 0, 1, 0.92))
    figure.savefig(args.output, dpi=180, facecolor="white")
    if args.output.suffix == ".svg":
        lines = args.output.read_text().splitlines()
        args.output.write_text("\n".join(line.rstrip() for line in lines) + "\n")


if __name__ == "__main__":
    main()
