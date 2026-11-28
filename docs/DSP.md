# Digital signal processing

`Application/Src/audio/audio_filter.c` implements the floating-point music
path. `Application/Src/audio/audio_spectrum.c` uses CMSIS-DSP for the LCD FFT.
Samples remain at the decoded 44.1 or 48 kHz rate; playback speed changes how
many input samples are consumed per output frame.

## Processing order

1. Decode MP3 samples and expand mono to stereo.
2. Resample for the selected speed and apply linear volume.
3. Apply the tone filter: bypass, low-pass, or high-pass.
4. Apply bass, mid, and treble EQ.
5. Round and saturate once to signed 16-bit PCM at the I2S boundary.
6. Take the newest 1024 stereo frames for the LCD spectrum.

## Parameters

| Stage | Design | Frequency | Other parameters |
| --- | --- | ---: | --- |
| Tone filter | Low-pass / high-pass | 4 kHz / 200 Hz | $Q=1/\sqrt{2}$ |
| Bass | Low shelf | 150 Hz | $S=1$ |
| Mid | Peaking EQ | 1 kHz | $Q=1$ |
| Treble | High shelf | 5 kHz | $S=1$ |

- EQ gains are integers from −12 to +12 dB; zero-gain stages are skipped.
- The DSP processes up to four stages per channel.
- Speed is one of 0.5x, 0.75x, 1.0x, 1.25x, 1.5x, or 2.0x.
- Volume is an integer from 0 to 100%.
- Coefficients and state use 32-bit `float`.

## Speed and volume

With input position $p$, speed ratio $r$, integer index $i=\lfloor p\rfloor$,
fractional part $\delta=p-i$, and input sample $x[i]$:

$$
p[n] = p[n-1] + r,\qquad
x_{\mathrm{out}}[n] = x[i] + \delta\,(x[i+1]-x[i]).
$$

The resampled sample is multiplied by $V/100$, where $V$ is the volume
percentage. Speed changes playback pitch.

## Biquad

Each filter or EQ stage is a second-order IIR section:

$$
H(z) = \frac{b_0 + b_1 z^{-1} + b_2 z^{-2}}
            {1 + a_1 z^{-1} + a_2 z^{-2}}.
$$

The implementation uses direct-form II transposed state, independently for
left and right:

$$
\begin{aligned}
y[n]  &= b_0 x[n] + z_1[n-1],\\
z_1[n] &= b_1 x[n] - a_1 y[n] + z_2[n-1],\\
z_2[n] &= b_2 x[n] - a_2 y[n].
\end{aligned}
$$

All coefficients are normalized by $a_0$ before being stored.

## Coefficient formulas

The equations follow the RBJ Audio EQ Cookbook. Define

$$
\omega_0 = \frac{2\pi f_0}{f_s},\qquad
c = \cos\omega_0,\qquad s = \sin\omega_0,\qquad
A = 10^{G/40},
$$

where $G$ is the EQ gain in dB. Tone filters use $Q=1/\sqrt{2}$ and
$\alpha=s/(2Q)$; the mid peaking filter uses $Q=1$ and $\alpha=s/(2Q)$; both
shelves use $S=1$, which gives $\alpha=s/\sqrt{2}$.

Low-pass:

$$
\begin{gathered}
b_0 = b_2 = \frac{1-c}{2},\qquad b_1 = 1-c,\\
a_0 = 1+\alpha,\qquad a_1 = -2c,\qquad a_2 = 1-\alpha.
\end{gathered}
$$

High-pass:

$$
\begin{gathered}
b_0 = b_2 = \frac{1+c}{2},\qquad b_1 = -(1+c),\\
a_0 = 1+\alpha,\qquad a_1 = -2c,\qquad a_2 = 1-\alpha.
\end{gathered}
$$

Peaking EQ:

$$
\begin{gathered}
b_0 = 1+\alpha A,\qquad b_1 = -2c,\qquad b_2 = 1-\alpha A,\\
a_0 = 1+\frac{\alpha}{A},\qquad a_1 = -2c,\qquad a_2 = 1-\frac{\alpha}{A}.
\end{gathered}
$$

Low shelf:

$$
\begin{gathered}
b_0 = A\left((A+1)-(A-1)c+2\sqrt{A}\alpha\right),\\
b_1 = 2A\left((A-1)-(A+1)c\right),\\
b_2 = A\left((A+1)-(A-1)c-2\sqrt{A}\alpha\right),\\
a_0 = (A+1)+(A-1)c+2\sqrt{A}\alpha,\\
a_1 = -2\left((A-1)+(A+1)c\right),\\
a_2 = (A+1)+(A-1)c-2\sqrt{A}\alpha.
\end{gathered}
$$

High shelf:

$$
\begin{gathered}
b_0 = A\left((A+1)+(A-1)c+2\sqrt{A}\alpha\right),\\
b_1 = -2A\left((A-1)+(A+1)c\right),\\
b_2 = A\left((A+1)+(A-1)c-2\sqrt{A}\alpha\right),\\
a_0 = (A+1)-(A-1)c+2\sqrt{A}\alpha,\\
a_1 = 2\left((A-1)-(A+1)c\right),\\
a_2 = (A+1)-(A-1)c-2\sqrt{A}\alpha.
\end{gathered}
$$

Bypass uses $H(z)=1$.

## Spectrum

The spectrum uses 1024 stereo frames, averaged to mono and windowed with a
periodic Hann window. The 512 positive-frequency bins are grouped into 32
logarithmic bars from 40 Hz to 16 kHz. Each bar shows its strongest bin over a
−60 to 0 dB range and decays by one third of the remaining gap per update.

At 48 kHz, the transform has 46.9 Hz bin spacing and 21.3 ms of source audio.
The 224 × 144-pixel plot updates after each completed I2S half, about 20 Hz.
FFT input, output, window, and bar-mapping buffers use about 12 KiB of CCM.

## References

- Robert Bristow-Johnson, [Audio EQ Cookbook](https://www.w3.org/TR/audio-eq-cookbook/)
- Julius O. Smith III, [Introduction to Digital Filters with Audio Applications](https://ccrma.stanford.edu/~jos/filters/)
- Implementation: [filter bank](../Application/Src/audio/audio_filter.c) and [PCM pipeline](../Application/Src/audio/audio_pcm_pipeline.c)
- Spectrum: [FFT analysis](../Application/Src/audio/audio_spectrum.c) and [LCD view](../Application/Src/ui/music_spectrum.c)
- Tests: [filter responses](../tests/audio/test_filter.c) and [PCM pipeline](../tests/audio/test_pcm_pipeline.c)
