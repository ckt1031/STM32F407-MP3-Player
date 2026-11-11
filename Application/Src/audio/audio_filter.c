#include "audio/audio_filter.h"

#include <math.h>
#include <string.h>

/* See audio_filter.h for the coefficient source and state-equation references.
 * These are the fixed design points used by the local music controls. */
#define AUDIO_FILTER_BANK_PI 3.14159265358979323846f
#define AUDIO_FILTER_BANK_LOW_PASS_HZ 4000.0f
#define AUDIO_FILTER_BANK_HIGH_PASS_HZ 200.0f
#define AUDIO_FILTER_BANK_BASS_HZ 150.0f
#define AUDIO_FILTER_BANK_MID_HZ 1000.0f
#define AUDIO_FILTER_BANK_TREBLE_HZ 5000.0f
#define AUDIO_FILTER_BANK_FILTER_Q 0.70710678118654752440f
#define AUDIO_FILTER_BANK_MID_Q 1.0f

/* Store the RBJ coefficients normalized by a0. */
static void audio_filter_bank_load(audio_filter_bank_biquad_t *stage, float b0, float b1,
                           float b2, float a0, float a1, float a2) {
  float inverse_a0 = 1.0f / a0;
  stage->b0 = b0 * inverse_a0;
  stage->b1 = b1 * inverse_a0;
  stage->b2 = b2 * inverse_a0;
  stage->a1 = a1 * inverse_a0;
  stage->a2 = a2 * inverse_a0;
}

static void audio_filter_bank_bypass(audio_filter_bank_biquad_t *stage) {
  audio_filter_bank_load(stage, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
  stage->z1[0] = stage->z1[1] = 0.0f;
  stage->z2[0] = stage->z2[1] = 0.0f;
}

static void audio_filter_bank_low_pass(audio_filter_bank_biquad_t *stage, float sample_rate) {
  /* RBJ low-pass, Q = 1/sqrt(2):
   * b0 = b2 = (1 - cos(w0)) / 2, b1 = 1 - cos(w0)
   * a0 = 1 + alpha, a1 = -2*cos(w0), a2 = 1 - alpha
   * alpha = sin(w0) / (2Q)
   */
  float omega = 2.0f * AUDIO_FILTER_BANK_PI * AUDIO_FILTER_BANK_LOW_PASS_HZ / sample_rate;
  float cosine = cosf(omega);
  float alpha = sinf(omega) / (2.0f * AUDIO_FILTER_BANK_FILTER_Q);
  audio_filter_bank_load(stage, (1.0f - cosine) * 0.5f, 1.0f - cosine,
                 (1.0f - cosine) * 0.5f, 1.0f + alpha, -2.0f * cosine,
                 1.0f - alpha);
}

static void audio_filter_bank_high_pass(audio_filter_bank_biquad_t *stage, float sample_rate) {
  /* RBJ high-pass, Q = 1/sqrt(2):
   * b0 = b2 = (1 + cos(w0)) / 2, b1 = -(1 + cos(w0))
   * a0 = 1 + alpha, a1 = -2*cos(w0), a2 = 1 - alpha
   * alpha = sin(w0) / (2Q)
   */
  float omega = 2.0f * AUDIO_FILTER_BANK_PI * AUDIO_FILTER_BANK_HIGH_PASS_HZ / sample_rate;
  float cosine = cosf(omega);
  float alpha = sinf(omega) / (2.0f * AUDIO_FILTER_BANK_FILTER_Q);
  audio_filter_bank_load(stage, (1.0f + cosine) * 0.5f, -(1.0f + cosine),
                 (1.0f + cosine) * 0.5f, 1.0f + alpha, -2.0f * cosine,
                 1.0f - alpha);
}

static void audio_filter_bank_low_shelf(audio_filter_bank_biquad_t *stage, float sample_rate,
                                float gain_db) {
  /* RBJ low shelf with slope S = 1:
   * A = 10^(gain_dB/40), w0 = 2*pi*f0/fs
   * alpha = sin(w0)/2 * sqrt(2*(A + 1/A))
   * b0 = A*((A+1) - (A-1)*cos(w0) + 2*sqrt(A)*alpha)
   * b1 = 2*A*((A-1) - (A+1)*cos(w0))
   * b2 = A*((A+1) - (A-1)*cos(w0) - 2*sqrt(A)*alpha)
   * a0 = (A+1) + (A-1)*cos(w0) + 2*sqrt(A)*alpha
   * a1 = -2*((A-1) + (A+1)*cos(w0))
   * a2 = (A+1) + (A-1)*cos(w0) - 2*sqrt(A)*alpha
   */
  float gain = powf(10.0f, gain_db / 40.0f);
  float omega = 2.0f * AUDIO_FILTER_BANK_PI * AUDIO_FILTER_BANK_BASS_HZ / sample_rate;
  float cosine = cosf(omega);
  float alpha =
      sinf(omega) * 0.5f * sqrtf(2.0f * (gain + 1.0f / gain));
  float root_gain = sqrtf(gain);
  audio_filter_bank_load(
      stage,
      gain * ((gain + 1.0f) - (gain - 1.0f) * cosine +
              2.0f * root_gain * alpha),
      2.0f * gain * ((gain - 1.0f) - (gain + 1.0f) * cosine),
      gain * ((gain + 1.0f) - (gain - 1.0f) * cosine -
              2.0f * root_gain * alpha),
      (gain + 1.0f) + (gain - 1.0f) * cosine + 2.0f * root_gain * alpha,
      -2.0f * ((gain - 1.0f) + (gain + 1.0f) * cosine),
      (gain + 1.0f) + (gain - 1.0f) * cosine -
          2.0f * root_gain * alpha);
}

static void audio_filter_bank_peak(audio_filter_bank_biquad_t *stage, float sample_rate,
                           float frequency, float quality, float gain_db) {
  /* RBJ peaking EQ:
   * A = 10^(gain_dB/40), alpha = sin(w0)/(2Q)
   * b0 = 1 + alpha*A, b1 = -2*cos(w0), b2 = 1 - alpha*A
   * a0 = 1 + alpha/A, a1 = -2*cos(w0), a2 = 1 - alpha/A
   */
  float gain = powf(10.0f, gain_db / 40.0f);
  float omega = 2.0f * AUDIO_FILTER_BANK_PI * frequency / sample_rate;
  float cosine = cosf(omega);
  float alpha = sinf(omega) / (2.0f * quality);
  audio_filter_bank_load(stage, 1.0f + alpha * gain, -2.0f * cosine,
                 1.0f - alpha * gain, 1.0f + alpha / gain,
                 -2.0f * cosine, 1.0f - alpha / gain);
}

static void audio_filter_bank_high_shelf(audio_filter_bank_biquad_t *stage,
                                 float sample_rate, float gain_db) {
  /* RBJ high shelf with slope S = 1:
   * A = 10^(gain_dB/40), w0 = 2*pi*f0/fs
   * alpha = sin(w0)/2 * sqrt(2*(A + 1/A))
   * b0 = A*((A+1) + (A-1)*cos(w0) + 2*sqrt(A)*alpha)
   * b1 = -2*A*((A-1) + (A+1)*cos(w0))
   * b2 = A*((A+1) + (A-1)*cos(w0) - 2*sqrt(A)*alpha)
   * a0 = (A+1) - (A-1)*cos(w0) + 2*sqrt(A)*alpha
   * a1 = 2*((A-1) - (A+1)*cos(w0))
   * a2 = (A+1) - (A-1)*cos(w0) - 2*sqrt(A)*alpha
   */
  float gain = powf(10.0f, gain_db / 40.0f);
  float omega = 2.0f * AUDIO_FILTER_BANK_PI * AUDIO_FILTER_BANK_TREBLE_HZ / sample_rate;
  float cosine = cosf(omega);
  float alpha =
      sinf(omega) * 0.5f * sqrtf(2.0f * (gain + 1.0f / gain));
  float root_gain = sqrtf(gain);
  audio_filter_bank_load(
      stage,
      gain * ((gain + 1.0f) + (gain - 1.0f) * cosine +
              2.0f * root_gain * alpha),
      -2.0f * gain * ((gain - 1.0f) + (gain + 1.0f) * cosine),
      gain * ((gain + 1.0f) + (gain - 1.0f) * cosine -
              2.0f * root_gain * alpha),
      (gain + 1.0f) - (gain - 1.0f) * cosine + 2.0f * root_gain * alpha,
      2.0f * ((gain - 1.0f) - (gain + 1.0f) * cosine),
      (gain + 1.0f) - (gain - 1.0f) * cosine -
          2.0f * root_gain * alpha);
}

void audio_filter_bank_reset(audio_filter_bank_t *dsp) {
  memset(dsp, 0, sizeof(*dsp));
  for (size_t i = 0U; i < 4U; ++i) {
    audio_filter_bank_bypass(&dsp->stage[i]);
  }
}

void audio_filter_bank_configure(audio_filter_bank_t *dsp, uint32_t sample_rate,
                         audio_filter_t filter, audio_eq_t equalizer) {
  if (dsp->configured && dsp->sample_rate == sample_rate &&
      dsp->filter == filter && dsp->equalizer.bass == equalizer.bass &&
      dsp->equalizer.mid == equalizer.mid &&
      dsp->equalizer.treble == equalizer.treble) {
    return;
  }

  switch (filter) {
  case AUDIO_FILTER_LOW_PASS:
    audio_filter_bank_low_pass(&dsp->stage[0], (float)sample_rate);
    break;
  case AUDIO_FILTER_HIGH_PASS:
    audio_filter_bank_high_pass(&dsp->stage[0], (float)sample_rate);
    break;
  default:
    audio_filter_bank_bypass(&dsp->stage[0]);
    break;
  }
  if (equalizer.bass == 0) {
    audio_filter_bank_bypass(&dsp->stage[1]);
  } else {
    audio_filter_bank_low_shelf(&dsp->stage[1], (float)sample_rate,
                        (float)equalizer.bass);
  }
  if (equalizer.mid == 0) {
    audio_filter_bank_bypass(&dsp->stage[2]);
  } else {
    audio_filter_bank_peak(&dsp->stage[2], (float)sample_rate, AUDIO_FILTER_BANK_MID_HZ,
                   AUDIO_FILTER_BANK_MID_Q, (float)equalizer.mid);
  }
  if (equalizer.treble == 0) {
    audio_filter_bank_bypass(&dsp->stage[3]);
  } else {
    audio_filter_bank_high_shelf(&dsp->stage[3], (float)sample_rate,
                         (float)equalizer.treble);
  }
  dsp->sample_rate = sample_rate;
  dsp->filter = filter;
  dsp->equalizer = equalizer;
  dsp->configured = true;
}

void audio_filter_bank_process(audio_filter_bank_t *dsp, int16_t *samples, size_t frames) {
  for (size_t stage_index = 0U; stage_index < 4U; ++stage_index) {
    audio_filter_bank_biquad_t *stage = &dsp->stage[stage_index];
    if (stage->b0 == 1.0f && stage->b1 == 0.0f && stage->b2 == 0.0f &&
        stage->a1 == 0.0f && stage->a2 == 0.0f) {
      continue;
    }
    for (size_t frame = 0U; frame < frames; ++frame) {
      for (size_t channel = 0U; channel < 2U; ++channel) {
        size_t index = frame * 2U + channel;
        /* Direct-form II transposed recurrence from audio_filter.h. */
        float input = (float)samples[index];
        float output = stage->b0 * input + stage->z1[channel];
        stage->z1[channel] =
            stage->b1 * input - stage->a1 * output + stage->z2[channel];
        stage->z2[channel] = stage->b2 * input - stage->a2 * output;
        float rounded = output >= 0.0f ? output + 0.5f : output - 0.5f;
        if (rounded > (float)INT16_MAX) {
          rounded = (float)INT16_MAX;
        } else if (rounded < (float)INT16_MIN) {
          rounded = (float)INT16_MIN;
        }
        samples[index] = (int16_t)rounded;
      }
    }
  }
}
