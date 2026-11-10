#!/usr/bin/env python3
"""Generate the DSP reference figures used by docs/DSP.md."""

from dataclasses import dataclass
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyArrowPatch, FancyBboxPatch
import numpy as np


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "docs" / "images" / "dsp"
FS = 48_000.0
LOW_PASS_HZ = 4_000.0
HIGH_PASS_HZ = 200.0
BASS_HZ = 150.0
MID_HZ = 1_000.0
TREBLE_HZ = 5_000.0
FILTER_Q = 1.0 / np.sqrt(2.0)
MID_Q = 1.0

INK = "#17212b"
MUTED = "#64748b"
GRID = "#d9e2ea"
BLUE = "#2563eb"
ORANGE = "#ea580c"
GREEN = "#0f766e"
PURPLE = "#7e22ce"
RED = "#b42318"


@dataclass(frozen=True)
class Biquad:
    b0: float
    b1: float
    b2: float
    a1: float
    a2: float


def normalized(b0, b1, b2, a0, a1, a2):
    scale = 1.0 / a0
    return Biquad(b0 * scale, b1 * scale, b2 * scale, a1 * scale, a2 * scale)


def low_pass(fs):
    omega = 2.0 * np.pi * LOW_PASS_HZ / fs
    cosine = np.cos(omega)
    alpha = np.sin(omega) / (2.0 * FILTER_Q)
    return normalized(
        (1.0 - cosine) / 2.0,
        1.0 - cosine,
        (1.0 - cosine) / 2.0,
        1.0 + alpha,
        -2.0 * cosine,
        1.0 - alpha,
    )


def high_pass(fs):
    omega = 2.0 * np.pi * HIGH_PASS_HZ / fs
    cosine = np.cos(omega)
    alpha = np.sin(omega) / (2.0 * FILTER_Q)
    return normalized(
        (1.0 + cosine) / 2.0,
        -(1.0 + cosine),
        (1.0 + cosine) / 2.0,
        1.0 + alpha,
        -2.0 * cosine,
        1.0 - alpha,
    )


def low_shelf(fs, gain_db):
    gain = 10.0 ** (gain_db / 40.0)
    omega = 2.0 * np.pi * BASS_HZ / fs
    cosine = np.cos(omega)
    alpha = np.sin(omega) * 0.5 * np.sqrt(2.0 * (gain + 1.0 / gain))
    root_gain = np.sqrt(gain)
    return normalized(
        gain
        * (
            gain
            + 1.0
            - (gain - 1.0) * cosine
            + 2.0 * root_gain * alpha
        ),
        2.0 * gain * ((gain - 1.0) - (gain + 1.0) * cosine),
        gain
        * (
            gain
            + 1.0
            - (gain - 1.0) * cosine
            - 2.0 * root_gain * alpha
        ),
        gain
        + 1.0
        + (gain - 1.0) * cosine
        + 2.0 * root_gain * alpha,
        -2.0 * ((gain - 1.0) + (gain + 1.0) * cosine),
        gain
        + 1.0
        + (gain - 1.0) * cosine
        - 2.0 * root_gain * alpha,
    )


def peaking(fs, frequency, quality, gain_db):
    gain = 10.0 ** (gain_db / 40.0)
    omega = 2.0 * np.pi * frequency / fs
    cosine = np.cos(omega)
    alpha = np.sin(omega) / (2.0 * quality)
    return normalized(
        1.0 + alpha * gain,
        -2.0 * cosine,
        1.0 - alpha * gain,
        1.0 + alpha / gain,
        -2.0 * cosine,
        1.0 - alpha / gain,
    )


def high_shelf(fs, gain_db):
    gain = 10.0 ** (gain_db / 40.0)
    omega = 2.0 * np.pi * TREBLE_HZ / fs
    cosine = np.cos(omega)
    alpha = np.sin(omega) * 0.5 * np.sqrt(2.0 * (gain + 1.0 / gain))
    root_gain = np.sqrt(gain)
    return normalized(
        gain
        * (
            gain
            + 1.0
            + (gain - 1.0) * cosine
            + 2.0 * root_gain * alpha
        ),
        -2.0 * gain * ((gain - 1.0) + (gain + 1.0) * cosine),
        gain
        * (
            gain
            + 1.0
            + (gain - 1.0) * cosine
            - 2.0 * root_gain * alpha
        ),
        gain
        + 1.0
        - (gain - 1.0) * cosine
        + 2.0 * root_gain * alpha,
        2.0 * ((gain - 1.0) - (gain + 1.0) * cosine),
        gain
        + 1.0
        - (gain - 1.0) * cosine
        - 2.0 * root_gain * alpha,
    )


def eq_stages(fs, bass, mid, treble):
    stages = []
    if bass:
        stages.append(low_shelf(fs, bass))
    if mid:
        stages.append(peaking(fs, MID_HZ, MID_Q, mid))
    if treble:
        stages.append(high_shelf(fs, treble))
    return stages


def response_db(stages, frequencies, fs):
    z_inv = np.exp(-2j * np.pi * frequencies / fs)
    response = np.ones_like(z_inv)
    for stage in stages:
        numerator = stage.b0 + stage.b1 * z_inv + stage.b2 * z_inv**2
        denominator = 1.0 + stage.a1 * z_inv + stage.a2 * z_inv**2
        response *= numerator / denominator
    return 20.0 * np.log10(np.maximum(np.abs(response), 1e-12))


def apply_stages(samples, stages):
    output = np.asarray(samples, dtype=np.float64).copy()
    for stage in stages:
        z1 = 0.0
        z2 = 0.0
        for index, sample in enumerate(output):
            value = stage.b0 * sample + z1
            z1 = stage.b1 * sample - stage.a1 * value + z2
            z2 = stage.b2 * sample - stage.a2 * value
            output[index] = value
    return output


def style_axis(axis):
    axis.grid(True, color=GRID, linewidth=0.8)
    axis.tick_params(colors=MUTED)
    for spine in axis.spines.values():
        spine.set_color(GRID)
    axis.title.set_color(INK)
    axis.xaxis.label.set_color(INK)
    axis.yaxis.label.set_color(INK)


def plot_pipeline():
    fig, axis = plt.subplots(figsize=(15, 2.7))
    axis.set_xlim(0, 1)
    axis.set_ylim(0, 1)
    axis.axis("off")
    labels = [
        "MP3\ndecode",
        "Mono →\nstereo",
        "Speed\nQ4 interpolation",
        "Volume\nlinear gain",
        "Tone filter\nbypass / LP / HP",
        "EQ\nbass · mid · treble",
        "Saturate\n→ I2S DMA",
    ]
    colors = ["#e0f2fe", "#dcfce7", "#fef3c7", "#fce7f3", "#ede9fe", "#ffedd5", "#fee2e2"]
    width = 0.110
    gap = 0.032
    start = 0.012
    for index, (label, color) in enumerate(zip(labels, colors)):
        x = start + index * (width + gap)
        box = FancyBboxPatch(
            (x, 0.34),
            width,
            0.38,
            boxstyle="round,pad=0.012,rounding_size=0.018",
            facecolor=color,
            edgecolor=INK,
            linewidth=1.0,
        )
        axis.add_patch(box)
        axis.text(
            x + width / 2.0,
            0.53,
            label,
            ha="center",
            va="center",
            color=INK,
            fontsize=10.5,
            fontweight="normal",
        )
    for index in range(len(labels) - 1):
        x = start + index * (width + gap)
        arrow = FancyArrowPatch(
            (x + width + 0.002, 0.53),
            (x + width + gap - 0.002, 0.53),
            arrowstyle="-|>",
            mutation_scale=16,
            color=MUTED,
            linewidth=1.4,
        )
        axis.add_patch(arrow)
    axis.text(
        0.5,
        0.16,
        "Stereo samples remain at the decoded 44.1 or 48 kHz rate; "
        "speed changes how many input samples produce each output frame.",
        ha="center",
        va="center",
        color=MUTED,
        fontsize=10,
    )
    fig.savefig(OUTPUT / "pipeline.png", dpi=180, bbox_inches="tight")
    plt.close(fig)


def plot_filter_responses():
    frequencies = np.logspace(np.log10(20.0), np.log10(20_000.0), 900)
    fig, axes = plt.subplots(1, 2, figsize=(14, 5.2), constrained_layout=True)

    left = axes[0]
    left.semilogx(frequencies, response_db([], frequencies, FS), color=MUTED,
                  linestyle="--", linewidth=1.3, label="Bypass")
    left.semilogx(frequencies, response_db([low_pass(FS)], frequencies, FS),
                  color=BLUE, linewidth=2.2, label=f"Low-pass {LOW_PASS_HZ:.0f} Hz")
    left.semilogx(frequencies, response_db([high_pass(FS)], frequencies, FS),
                  color=ORANGE, linewidth=2.2, label=f"High-pass {HIGH_PASS_HZ:.0f} Hz")
    left.axvline(LOW_PASS_HZ, color=BLUE, linestyle=":", linewidth=1.1)
    left.axvline(HIGH_PASS_HZ, color=ORANGE, linestyle=":", linewidth=1.1)
    left.axhline(-3.0, color=GRID, linewidth=1.0)
    left.annotate("200 Hz, −3 dB", (HIGH_PASS_HZ, -3), xytext=(260, -12),
                  arrowprops={"arrowstyle": "->", "color": ORANGE}, color=INK)
    left.annotate("4 kHz, −3 dB", (LOW_PASS_HZ, -3), xytext=(1300, -20),
                  arrowprops={"arrowstyle": "->", "color": BLUE}, color=INK)
    left.set_xlim(20, 20_000)
    left.set_ylim(-48, 6)
    left.set_xlabel("Frequency (Hz)")
    left.set_ylabel("Magnitude (dB)")
    left.set_title("Tone filter modes")
    left.legend(frameon=False, loc="lower left")

    right = axes[1]
    right.semilogx(frequencies, response_db([], frequencies, FS), color=MUTED,
                   linestyle="--", linewidth=1.3, label="Flat")
    right.semilogx(frequencies, response_db(eq_stages(FS, 9, 0, 0), frequencies, FS),
                   color=BLUE, linewidth=1.9, label="Bass +9 dB")
    right.semilogx(frequencies, response_db(eq_stages(FS, 0, -6, 0), frequencies, FS),
                   color=PURPLE, linewidth=1.9, label="Mid -6 dB")
    right.semilogx(frequencies, response_db(eq_stages(FS, 0, 0, 9), frequencies, FS),
                   color=ORANGE, linewidth=1.9, label="Treble +9 dB")
    right.semilogx(frequencies, response_db(eq_stages(FS, 9, -6, 9), frequencies, FS),
                   color=INK, linewidth=2.5, label="Combined")
    right.set_xlim(20, 20_000)
    right.set_ylim(-18, 15)
    right.set_xlabel("Frequency (Hz)")
    right.set_title("Three-band EQ")
    right.legend(frameon=False, loc="lower center", ncol=2)

    for axis in axes:
        style_axis(axis)
        axis.set_xticks([20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000])
        axis.set_xticklabels(["20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k"])
    fig.suptitle("Digital-filter magnitude responses at 48 kHz", color=INK, fontsize=16)
    fig.savefig(OUTPUT / "filter-responses.png", dpi=180, bbox_inches="tight")
    plt.close(fig)


def plot_time_responses():
    count = 2_048
    impulse = np.zeros(count)
    impulse[0] = 1.0
    step = np.ones(count)
    time_ms = np.arange(count) / FS * 1_000.0

    fig, axes = plt.subplots(2, 2, figsize=(13, 7.2), constrained_layout=True)
    cases = [
        ("Low-pass impulse", low_pass(FS), impulse, BLUE),
        ("High-pass impulse", high_pass(FS), impulse, ORANGE),
        ("Low-pass step", low_pass(FS), step, BLUE),
        ("High-pass step", high_pass(FS), step, ORANGE),
    ]
    for axis, (title, stage, signal, color) in zip(axes.flat, cases):
        result = apply_stages(signal, [stage])
        axis.plot(time_ms, result, color=color, linewidth=1.8)
        axis.set_title(title)
        axis.set_xlabel("Time (ms)")
        axis.set_ylabel("Amplitude")
        axis.set_xlim(0, 0.8 if "Low-pass" in title else 8)
        if "step" in title:
            axis.set_ylim(-0.25, 1.12)
        style_axis(axis)

    fig.suptitle("Biquad time-domain behavior", color=INK, fontsize=16)
    fig.savefig(OUTPUT / "time-responses.png", dpi=180, bbox_inches="tight")
    plt.close(fig)


def synthetic_music(duration=1.6):
    time = np.arange(int(duration * FS)) / FS
    signal = np.zeros_like(time)
    chord_frequencies = [130.81, 164.81, 196.00, 261.63]
    amplitudes = [0.52, 0.34, 0.28, 0.18]
    for start in np.arange(0.0, duration, 0.4):
        active = np.clip((time - start) / 0.012, 0.0, 1.0)
        envelope = active * np.exp(-5.5 * np.maximum(time - start, 0.0))
        tone = np.zeros_like(time)
        for frequency, amplitude in zip(chord_frequencies, amplitudes):
            for harmonic in range(1, 11):
                tone += (
                    amplitude
                    / harmonic**1.35
                    * np.sin(
                        2.0
                        * np.pi
                        * harmonic
                        * frequency
                        * (time - start)
                        + harmonic * 0.7
                    )
                )
        signal += envelope * tone

    rng = np.random.default_rng(7)
    for start in np.arange(0.1, duration, 0.4):
        elapsed = time - start
        active = elapsed >= 0.0
        kick = np.zeros_like(time)
        kick[active] = (
            0.75
            * np.exp(-25.0 * elapsed[active])
            * np.sin(2.0 * np.pi * 58.0 * elapsed[active])
        )
        signal += kick
    for start in np.arange(0.3, duration, 0.4):
        elapsed = time - start
        active = elapsed >= 0.0
        noise = rng.standard_normal(time.size)
        noise = np.diff(noise, prepend=noise[0])
        signal[active] += 0.035 * np.exp(-55.0 * elapsed[active]) * noise[active]
    air = rng.standard_normal(time.size)
    air = np.diff(air, prepend=air[0])
    signal += 0.004 * air

    return time, signal / np.max(np.abs(signal)) * 0.12


def averaged_spectrum(signal, fft_size=4096, hop=2048):
    window = np.hanning(fft_size)
    power = np.zeros(fft_size // 2 + 1)
    pieces = 0
    for start in range(0, len(signal) - fft_size, hop):
        frame = signal[start:start + fft_size] * window
        power += np.abs(np.fft.rfft(frame)) ** 2
        pieces += 1
    power /= pieces
    frequencies = np.fft.rfftfreq(fft_size, 1.0 / FS)
    return frequencies, power


def band_levels(frequencies, power):
    bands = [
        (frequencies >= 20.0) & (frequencies < 250.0),
        (frequencies >= 250.0) & (frequencies < 4000.0),
        (frequencies >= 4000.0),
    ]
    return np.array([power[mask].sum() for mask in bands])


def smooth_spectrum(frequencies, power):
    log_frequency = np.linspace(np.log10(20.0), np.log10(20_000.0), 700)
    level = 10.0 * np.log10(power + 1e-18)
    valid = frequencies > 0.0
    smoothed = np.interp(
        log_frequency, np.log10(frequencies[valid]), level[valid]
    )
    bin_width = log_frequency[1] - log_frequency[0]
    sigma = (np.log10(2.0) / 12.0) / bin_width
    positions = np.arange(-3 * sigma, 3 * sigma + 1)
    kernel = np.exp(-0.5 * (positions / sigma) ** 2)
    kernel /= kernel.sum()
    smoothed = np.convolve(smoothed, kernel, mode="same")
    normalization = np.convolve(np.ones_like(smoothed), kernel, mode="same")
    return 10.0**log_frequency, smoothed / normalization


def plot_music_example():
    time, music = synthetic_music()
    stages = eq_stages(FS, 9.0, -6.0, 9.0)
    equalized = apply_stages(music, stages)
    frequencies, original_power = averaged_spectrum(music)
    _, equalized_power = averaged_spectrum(equalized)

    fig = plt.figure(figsize=(14, 8), constrained_layout=True)
    grid = fig.add_gridspec(2, 2, height_ratios=[1.0, 1.35])

    time_axis = fig.add_subplot(grid[0, :])
    zoom = (time >= 0.405) & (time <= 0.455)
    time_axis.plot(
        (time[zoom] - 0.405) * 1_000.0,
        music[zoom],
        color=MUTED,
        linewidth=1.1,
        alpha=0.65,
        label="Original",
    )
    time_axis.plot(
        (time[zoom] - 0.405) * 1_000.0,
        equalized[zoom],
        color=GREEN,
        linewidth=1.8,
        label="EQ processed",
    )
    time_axis.set_title("Music-like signal, 50 ms around a chord attack")
    time_axis.set_xlabel("Time after 405 ms (ms)")
    time_axis.set_ylabel("Sample value")
    time_axis.legend(frameon=False, loc="upper right")
    style_axis(time_axis)

    spectrum_axis = fig.add_subplot(grid[1, 0])
    smooth_frequencies, original_db = smooth_spectrum(frequencies, original_power)
    _, equalized_db = smooth_spectrum(frequencies, equalized_power)
    reference = original_db.max()
    spectrum_axis.semilogx(
        smooth_frequencies,
        original_db - reference,
        color=MUTED,
        linewidth=1.2,
        alpha=0.75,
        label="Original",
    )
    spectrum_axis.semilogx(
        smooth_frequencies,
        equalized_db - reference,
        color=GREEN,
        linewidth=1.8,
        label="EQ processed",
    )
    spectrum_axis.set_xlim(20, 20_000)
    spectrum_axis.set_ylim(-80, 12)
    spectrum_axis.set_xticks([20, 50, 100, 250, 1000, 4000, 10000, 20000])
    spectrum_axis.set_xticklabels(["20", "50", "100", "250", "1k", "4k", "10k", "20k"])
    spectrum_axis.set_title("Average spectrum")
    spectrum_axis.set_xlabel("Frequency (Hz)")
    spectrum_axis.set_ylabel("Relative level (dB)")
    spectrum_axis.legend(frameon=False, loc="upper right")
    style_axis(spectrum_axis)

    bars_axis = fig.add_subplot(grid[1, 1])
    labels = ["Low\n<250 Hz", "Mid\n250 Hz–4 kHz", "High\n>4 kHz"]
    original_bands = band_levels(frequencies, original_power)
    equalized_bands = band_levels(frequencies, equalized_power)
    reference_energy = original_bands.sum()
    positions = np.arange(len(labels))
    bars_axis.bar(
        positions - 0.19,
        10.0 * np.log10(original_bands / reference_energy),
        width=0.36,
        color=MUTED,
        alpha=0.65,
        label="Original",
    )
    bars_axis.bar(
        positions + 0.19,
        10.0 * np.log10(equalized_bands / reference_energy),
        width=0.36,
        color=GREEN,
        label="EQ processed",
    )
    bars_axis.set_xticks(positions)
    bars_axis.set_xticklabels(labels)
    bars_axis.set_ylim(-32, 10)
    bars_axis.set_title("Relative energy by band")
    bars_axis.set_ylabel("Level vs original total (dB)")
    bars_axis.legend(frameon=False)
    style_axis(bars_axis)

    fig.suptitle(
        "Illustrative EQ result: bass +9 dB, mid -6 dB, treble +9 dB",
        color=INK,
        fontsize=16,
    )
    fig.savefig(OUTPUT / "music-eq-example.png", dpi=180, bbox_inches="tight")
    plt.close(fig)


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    plt.rcParams.update(
        {
            "font.family": "DejaVu Sans",
            "font.size": 10,
            "axes.facecolor": "white",
            "figure.facecolor": "white",
            "savefig.facecolor": "white",
        }
    )
    plot_pipeline()
    plot_filter_responses()
    plot_time_responses()
    plot_music_example()


if __name__ == "__main__":
    main()
