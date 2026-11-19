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
static void audio_filter_bank_load(audio_filter_bank_biquad_t *stage, float a0,
                                   audio_biquad_coefficients_t coefficients) {
  const float inverse_a0 = 1.0f / a0;
  stage->coefficients.b0 = coefficients.b0 * inverse_a0;
  stage->coefficients.b1 = coefficients.b1 * inverse_a0;
  stage->coefficients.b2 = coefficients.b2 * inverse_a0;
  stage->coefficients.a1 = coefficients.a1 * inverse_a0;
  stage->coefficients.a2 = coefficients.a2 * inverse_a0;
  stage->enabled = true;
}

static void audio_filter_bank_bypass(audio_filter_bank_biquad_t *stage) {
  *stage = (audio_filter_bank_biquad_t){0};
}

static void audio_filter_bank_low_pass(audio_filter_bank_biquad_t *stage,
                                       float sample_rate) {
  /* RBJ low-pass, Q = 1/sqrt(2):
   * b0 = b2 = (1 - cos(w0)) / 2, b1 = 1 - cos(w0)
   * a0 = 1 + alpha, a1 = -2*cos(w0), a2 = 1 - alpha
   * alpha = sin(w0) / (2Q)
   */
  const float omega =
      2.0f * AUDIO_FILTER_BANK_PI * AUDIO_FILTER_BANK_LOW_PASS_HZ / sample_rate;
  const float cosine = cosf(omega);
  const float alpha = sinf(omega) / (2.0f * AUDIO_FILTER_BANK_FILTER_Q);
  audio_filter_bank_load(
      stage, 1.0f + alpha,
      (audio_biquad_coefficients_t){
          .b0 = (1.0f - cosine) * 0.5f,
          .b1 = 1.0f - cosine,
          .b2 = (1.0f - cosine) * 0.5f,
          .a1 = -2.0f * cosine,
          .a2 = 1.0f - alpha,
      });
}

static void audio_filter_bank_high_pass(audio_filter_bank_biquad_t *stage,
                                        float sample_rate) {
  /* RBJ high-pass, Q = 1/sqrt(2):
   * b0 = b2 = (1 + cos(w0)) / 2, b1 = -(1 + cos(w0))
   * a0 = 1 + alpha, a1 = -2*cos(w0), a2 = 1 - alpha
   * alpha = sin(w0) / (2Q)
   */
  const float omega = 2.0f * AUDIO_FILTER_BANK_PI *
                      AUDIO_FILTER_BANK_HIGH_PASS_HZ / sample_rate;
  const float cosine = cosf(omega);
  const float alpha = sinf(omega) / (2.0f * AUDIO_FILTER_BANK_FILTER_Q);
  audio_filter_bank_load(
      stage, 1.0f + alpha,
      (audio_biquad_coefficients_t){
          .b0 = (1.0f + cosine) * 0.5f,
          .b1 = -(1.0f + cosine),
          .b2 = (1.0f + cosine) * 0.5f,
          .a1 = -2.0f * cosine,
          .a2 = 1.0f - alpha,
      });
}

static void audio_filter_bank_low_shelf(audio_filter_bank_biquad_t *stage,
                                        float sample_rate, int8_t gain_db) {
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
  const float gain = powf(10.0f, (float)gain_db / 40.0f);
  const float omega =
      2.0f * AUDIO_FILTER_BANK_PI * AUDIO_FILTER_BANK_BASS_HZ / sample_rate;
  const float cosine = cosf(omega);
  const float alpha =
      sinf(omega) * 0.5f * sqrtf(2.0f * (gain + 1.0f / gain));
  const float root_gain = sqrtf(gain);
  audio_filter_bank_load(
      stage,
      (gain + 1.0f) + (gain - 1.0f) * cosine + 2.0f * root_gain * alpha,
      (audio_biquad_coefficients_t){
          .b0 = gain * ((gain + 1.0f) - (gain - 1.0f) * cosine +
                        2.0f * root_gain * alpha),
          .b1 =
              2.0f * gain * ((gain - 1.0f) - (gain + 1.0f) * cosine),
          .b2 = gain * ((gain + 1.0f) - (gain - 1.0f) * cosine -
                        2.0f * root_gain * alpha),
          .a1 = -2.0f * ((gain - 1.0f) + (gain + 1.0f) * cosine),
          .a2 = (gain + 1.0f) + (gain - 1.0f) * cosine -
                2.0f * root_gain * alpha,
      });
}

static void audio_filter_bank_peak(audio_filter_bank_biquad_t *stage,
                                   float sample_rate, float frequency,
                                   float quality, int8_t gain_db) {
  /* RBJ peaking EQ:
   * A = 10^(gain_dB/40), alpha = sin(w0)/(2Q)
   * b0 = 1 + alpha*A, b1 = -2*cos(w0), b2 = 1 - alpha*A
   * a0 = 1 + alpha/A, a1 = -2*cos(w0), a2 = 1 - alpha/A
   */
  const float gain = powf(10.0f, (float)gain_db / 40.0f);
  const float omega = 2.0f * AUDIO_FILTER_BANK_PI * frequency / sample_rate;
  const float cosine = cosf(omega);
  const float alpha = sinf(omega) / (2.0f * quality);
  audio_filter_bank_load(
      stage, 1.0f + alpha / gain,
      (audio_biquad_coefficients_t){
          .b0 = 1.0f + alpha * gain,
          .b1 = -2.0f * cosine,
          .b2 = 1.0f - alpha * gain,
          .a1 = -2.0f * cosine,
          .a2 = 1.0f - alpha / gain,
      });
}

static void audio_filter_bank_high_shelf(audio_filter_bank_biquad_t *stage,
                                         float sample_rate, int8_t gain_db) {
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
  const float gain = powf(10.0f, (float)gain_db / 40.0f);
  const float omega =
      2.0f * AUDIO_FILTER_BANK_PI * AUDIO_FILTER_BANK_TREBLE_HZ / sample_rate;
  const float cosine = cosf(omega);
  const float alpha =
      sinf(omega) * 0.5f * sqrtf(2.0f * (gain + 1.0f / gain));
  const float root_gain = sqrtf(gain);
  audio_filter_bank_load(
      stage,
      (gain + 1.0f) - (gain - 1.0f) * cosine + 2.0f * root_gain * alpha,
      (audio_biquad_coefficients_t){
          .b0 = gain * ((gain + 1.0f) + (gain - 1.0f) * cosine +
                        2.0f * root_gain * alpha),
          .b1 =
              -2.0f * gain * ((gain - 1.0f) + (gain + 1.0f) * cosine),
          .b2 = gain * ((gain + 1.0f) + (gain - 1.0f) * cosine -
                        2.0f * root_gain * alpha),
          .a1 = 2.0f * ((gain - 1.0f) - (gain + 1.0f) * cosine),
          .a2 = (gain + 1.0f) - (gain - 1.0f) * cosine -
                2.0f * root_gain * alpha,
      });
}

void audio_filter_bank_reset(audio_filter_bank_t *bank) {
  memset(bank, 0, sizeof(*bank));
}

void audio_filter_bank_configure(audio_filter_bank_t *bank,
                                 uint32_t sample_rate, audio_filter_t filter,
                                 audio_eq_t equalizer) {
  if (bank->configured && bank->sample_rate == sample_rate &&
      bank->filter == filter && bank->equalizer.bass == equalizer.bass &&
      bank->equalizer.mid == equalizer.mid &&
      bank->equalizer.treble == equalizer.treble) {
    return;
  }

  switch (filter) {
  case AUDIO_FILTER_LOW_PASS:
    audio_filter_bank_low_pass(&bank->stages[AUDIO_FILTER_STAGE_TONE],
                               (float)sample_rate);
    break;
  case AUDIO_FILTER_HIGH_PASS:
    audio_filter_bank_high_pass(&bank->stages[AUDIO_FILTER_STAGE_TONE],
                                (float)sample_rate);
    break;
  default:
    audio_filter_bank_bypass(&bank->stages[AUDIO_FILTER_STAGE_TONE]);
    break;
  }
  if (equalizer.bass == 0) {
    audio_filter_bank_bypass(&bank->stages[AUDIO_FILTER_STAGE_BASS]);
  } else {
    audio_filter_bank_low_shelf(&bank->stages[AUDIO_FILTER_STAGE_BASS],
                                (float)sample_rate, equalizer.bass);
  }
  if (equalizer.mid == 0) {
    audio_filter_bank_bypass(&bank->stages[AUDIO_FILTER_STAGE_MID]);
  } else {
    audio_filter_bank_peak(
        &bank->stages[AUDIO_FILTER_STAGE_MID], (float)sample_rate,
        AUDIO_FILTER_BANK_MID_HZ, AUDIO_FILTER_BANK_MID_Q, equalizer.mid);
  }
  if (equalizer.treble == 0) {
    audio_filter_bank_bypass(&bank->stages[AUDIO_FILTER_STAGE_TREBLE]);
  } else {
    audio_filter_bank_high_shelf(&bank->stages[AUDIO_FILTER_STAGE_TREBLE],
                                 (float)sample_rate, equalizer.treble);
  }
  bank->sample_rate = sample_rate;
  bank->filter = filter;
  bank->equalizer = equalizer;
  bank->configured = true;
}

void audio_filter_bank_process(audio_filter_bank_t *bank, int16_t *samples,
                               size_t frames) {
  for (size_t i = 0U; i < AUDIO_FILTER_STAGE_COUNT; ++i) {
    audio_filter_bank_biquad_t *stage = &bank->stages[i];
    if (!stage->enabled) {
      continue;
    }
    for (size_t frame = 0U; frame < frames; ++frame) {
      for (size_t channel = 0U; channel < 2U; ++channel) {
        audio_biquad_history_t *history = &stage->history[channel];
        const size_t index = frame * 2U + channel;
        const float input = (float)samples[index];
        const float output = stage->coefficients.b0 * input + history->z1;
        history->z1 =
            stage->coefficients.b1 * input -
            stage->coefficients.a1 * output + history->z2;
        history->z2 =
            stage->coefficients.b2 * input - stage->coefficients.a2 * output;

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
