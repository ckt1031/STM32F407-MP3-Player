# Digital signal processing

The music path uses a small, custom floating-point filter implementation in
`Application/Src/audio/audio_filter.c`. The LCD spectrum view separately uses
CMSIS-DSP for its FFT. This page documents both paths along with the filter
coefficient equations and expected responses.

![Music DSP signal path](images/dsp/pipeline.png)

Cubic Hermite interpolation uses quarter-frame input positions for speed
control. Saturation limits samples to the signed 16-bit output range.

## Processing order

1. Decode MP3 samples with minimp3.
2. Expand mono to stereo or preserve the decoded left/right channels.
3. Resample for the selected playback speed.
4. Apply linear volume.
5. Apply the bypass/low-pass/high-pass filter.
6. Apply bass, mid, and treble EQ. Keep the complete cascade in floating point,
   then round and saturate once to signed 16-bit PCM at the I2S boundary.
7. After output refill, take the newest 1024 stereo frames from the staged PCM
   for the LCD spectrum. This analysis does not change the output samples.

Samples remain at the decoded 44.1 or 48 kHz rate. Speed changes how many input
samples produce each output sample, not the output sample rate.

## Speed and volume

Let the input position in frames be

$$
p[n] = p[n-1] + r,\qquad
r \in \left\{\frac{1}{2}, \frac{3}{4}, 1, \frac{5}{4}, \frac{3}{2}, 2\right\}
$$

for 0.5x, 0.75x, 1.0x, 1.25x, 1.5x, or 2.0x respectively. For integer input
index $i=\lfloor p\rfloor$, fractional part $\delta=p-i$, and neighbouring
input channel samples $x[i-1]$ through $x[i+2]$, Catmull-Rom cubic Hermite
interpolation uses the tangents

$$
m_0 = \frac{x[i+1]-x[i-1]}{2},\qquad
m_1 = \frac{x[i+2]-x[i]}{2}.
$$

The interpolated sample is

$$
\begin{aligned}
x_{\mathrm{resampled}}[n] &=
h_{00}(\delta)\,x[i] + h_{10}(\delta)\,m_0\\
&\quad + h_{01}(\delta)\,x[i+1] + h_{11}(\delta)\,m_1,
\end{aligned}
$$

with the cubic Hermite basis

$$
\begin{aligned}
h_{00}(\delta) &= 2\delta^3 - 3\delta^2 + 1,\\
h_{10}(\delta) &= \delta^3 - 2\delta^2 + \delta,\\
h_{01}(\delta) &= -2\delta^3 + 3\delta^2,\\
h_{11}(\delta) &= \delta^3 - \delta^2.
\end{aligned}
$$

Mono input uses the same value for left and right. The interpolated sample is
then multiplied by $V/100$, where $V$ is the 0–100% volume setting.

The resampler retains the tail of each decoded block and waits for the next
block when a segment needs $x[i+2]$, so interpolation remains continuous across
MP3 frame boundaries. Missing neighbours at the start and end of the stream are
clamped; at end-of-stream the last sample is held.

Changing playback speed also changes pitch.

## Biquad structure

Each active filter or EQ band is a second-order IIR biquad:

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

All coefficients are normalized by $a_0$ before being stored. Filter history
continues across MP3 frames and DMA halves.

| Stage | RBJ design | Frequency | Other parameters |
| --- | --- | ---: | --- |
| Tone filter | Low-pass or high-pass | 4 kHz or 200 Hz | $Q=1/\sqrt{2}$ |
| Bass | Low shelf | 150 Hz | Shelf alpha below |
| Mid | Peaking EQ | 1 kHz | $Q=1$ |
| Treble | High shelf | 5 kHz | Shelf alpha below |

Each EQ gain is an integer from −12 to +12 dB. Bypass and zero-gain EQ stages
are skipped and their history is cleared. Active stages retain their history
when coefficients change. The DSP processes up to four stages per channel.

## Coefficient equations

The equations follow the RBJ Audio EQ Cookbook. Define

$$
\omega_0 = \frac{2\pi f_0}{f_s},\qquad
c=\cos\omega_0,\qquad s=\sin\omega_0.
$$

### Low-pass

$$
\begin{aligned}
Q &= \frac{1}{\sqrt{2}},\qquad \alpha=\frac{s}{2Q},\\
b_0 &= b_2=\frac{1-c}{2},\qquad b_1=1-c,\\
a_0 &= 1+\alpha,\qquad a_1=-2c,\qquad a_2=1-\alpha.
\end{aligned}
$$

### High-pass

$$
\begin{aligned}
b_0 &= b_2=\frac{1+c}{2},\qquad b_1=-(1+c),\\
a_0 &= 1+\alpha,\qquad a_1=-2c,\qquad a_2=1-\alpha,
\end{aligned}
$$

with the same $\alpha$ and $Q$ as the low-pass.

### Peaking EQ

For gain $G$ in dB,

$$
\begin{aligned}
A &= 10^{G/40},\qquad \alpha=\frac{s}{2Q},\\
b_0 &= 1+\alpha A,\qquad b_1=-2c,\qquad b_2=1-\alpha A,\\
a_0 &= 1+\frac{\alpha}{A},\qquad a_1=-2c,\qquad a_2=1-\frac{\alpha}{A}.
\end{aligned}
$$

### Low shelf

The shelf slope is $S=1$. The general RBJ shelf control is

$$
\alpha=\frac{s}{2}
\sqrt{\left(A+\frac{1}{A}\right)\left(\frac{1}{S}-1\right)+2},
$$

which simplifies here to

$$
\alpha=\frac{s}{\sqrt{2}}.
$$

$$
\begin{aligned}
b_0 &= A\left((A+1)-(A-1)c+2\sqrt{A}\alpha\right),\\
b_1 &= 2A\left((A-1)-(A+1)c\right),\\
b_2 &= A\left((A+1)-(A-1)c-2\sqrt{A}\alpha\right),\\
a_0 &= (A+1)+(A-1)c+2\sqrt{A}\alpha,\\
a_1 &= -2\left((A-1)+(A+1)c\right),\\
a_2 &= (A+1)+(A-1)c-2\sqrt{A}\alpha.
\end{aligned}
$$

### High shelf

$$
\begin{aligned}
b_0 &= A\left((A+1)+(A-1)c+2\sqrt{A}\alpha\right),\\
b_1 &= -2A\left((A-1)+(A+1)c\right),\\
b_2 &= A\left((A+1)+(A-1)c-2\sqrt{A}\alpha\right),\\
a_0 &= (A+1)-(A-1)c+2\sqrt{A}\alpha,\\
a_1 &= 2\left((A-1)-(A+1)c\right),\\
a_2 &= (A+1)-(A-1)c-2\sqrt{A}\alpha.
\end{aligned}
$$

Bypass uses the identity transfer function $H(z)=1$.

## Response examples

These plots are generated at 48 kHz at small signal levels, so they show the
linear filter response without 16-bit clipping.

![Filter magnitude responses](images/dsp/filter-responses.png)

Read the frequency response as the gain applied to each frequency: 0 dB means
no change, and negative values mean attenuation. The low-pass and high-pass
are −3 dB at their cutoff frequencies. Bass and treble are shelving filters;
mid is a 1 kHz peaking band. The black curve combines the three EQ stages.

![Biquad impulse and step responses](images/dsp/time-responses.png)

The impulse input is one sample of value 1 followed by zeros; the step input
is 1 from the first sample onward. The plots show the filter outputs, with a
shorter time scale for the faster low-pass transient. The low-pass eventually
passes the constant step value; the high-pass output returns to zero.

## Music example

The figure below uses a deterministic, music-like mix with notes, harmonics,
kick pulses, and hi-hat noise. It compares the original signal with a
+9 dB bass, −6 dB mid, and +9 dB treble setting.

![Music waveform and spectrum before and after EQ](images/dsp/music-eq-example.png)

The waveform shows how sample values change around a chord attack; the spectrum
shows how the signal's frequency content changes. Spectrum levels use the
original spectrum's peak as their shared 0 dB reference. The bars show each
band's energy relative to the original total energy. A band's change depends
on the signal and all three overlapping EQ curves: the 250 Hz–4 kHz total can
increase even with the 1 kHz band set to −6 dB. This is an illustrative
synthetic signal, not a decoded MP3 test fixture.

## Numeric behavior

- Filter coefficients and state use 32-bit `float`.
- Coefficient calculations use `sinf`, `cosf`, `powf`, and `sqrtf` only when a
  setting or sample rate changes.
- Intermediate biquad results remain floating point, so an EQ boost can exceed
  full scale without clipping before the following stage.
- The completed cascade is rounded and clamped to `INT16_MIN..INT16_MAX` once
  at the PCM output boundary. Large combined boosts can therefore clip.
- The processing loop is built with `-O3` in both firmware presets.
- The audio filter path does not call CMSIS-DSP or allocate memory dynamically.

## Spectrum display

`Application/Src/audio/audio_spectrum.c` copies the newest 1024 frames from the
post-EQ stereo staging buffer, averages each channel pair to mono, and applies a
periodic Hann window. `arm_rfft_fast_f32` produces the spectrum.

The 512 positive-frequency bins are grouped into 32 logarithmically spaced
bars from 40 Hz to 16 kHz. Each bar uses its strongest bin, converts amplitude
to dB over −60 to 0 dB, and decays by one third of the remaining gap per update.
At 48 kHz, a 1024-point transform has 46.9 Hz bin spacing and 21.3 ms of source
audio. The Audio task computes one frame after each completed I2S half and
sends bar heights through a two-entry CMSIS-RTOS2 queue. The UI task drains to
the newest frame and redraws only the changed bar segments.

The 224 × 144-pixel plot updates at the 2304-frame I2S half rate, about 20 Hz,
while the SPI1 LCD link limits practical full-area redraws. FFT input, output,
window, and bar-mapping buffers use about 12 KiB of CCM. LCD pixel buffers stay
in main SRAM because DMA cannot access CCM. The screen displays the measured
FFT cycle count converted to milliseconds at `SystemCoreClock`; this measures
the CMSIS-DSP transform, not the LCD transfer.

## References

- Robert Bristow-Johnson, [Audio EQ Cookbook](https://www.w3.org/TR/audio-eq-cookbook/)
- Julius O. Smith III, [Introduction to Digital Filters with Audio Applications](https://ccrma.stanford.edu/~jos/filters/)
- Implementation: [filter bank](../Application/Src/audio/audio_filter.c) and [PCM pipeline](../Application/Src/audio/audio_pcm_pipeline.c)
- Spectrum: [FFT analysis](../Application/Src/audio/audio_spectrum.c) and [LCD view](../Application/Src/ui/music.c)
- Tests: [filter responses](../tests/audio/test_filter.c) and [PCM pipeline](../tests/audio/test_pcm_pipeline.c)
