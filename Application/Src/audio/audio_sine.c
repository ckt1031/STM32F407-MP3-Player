#include "audio/audio_sine.h"
#include <math.h>
#include <stddef.h>

#define SINE_AMPLITUDE 3000.0f
#define SINE_TWO_PI 6.283185307179586f

void audio_sine_fixed_fill(uint16_t *samples) {
  for (size_t i = 0; i < AUDIO_SINE_FIXED_FRAMES; ++i) {
    float phase = SINE_TWO_PI * (float)i / 48.0f;
    int16_t sample = (int16_t)(SINE_AMPLITUDE * sinf(phase));
    samples[2 * i] = (uint16_t)sample;
    samples[2 * i + 1] = (uint16_t)sample;
  }
}

void audio_sine_sweep_fill(uint16_t *samples, uint16_t low_hz,
                           uint16_t high_hz) {
  float low = (float)low_hz;
  float span = (float)high_hz - low;
  for (size_t i = 0; i < AUDIO_SINE_SWEEP_FRAMES; ++i) {
    float t = (float)i / AUDIO_SINE_SWEEP_FRAMES;
    float cycles = 0.1f * (t < 0.5f ? low * t + span * t * t
        : (low + 2.0f * span) * t - span * t * t - 0.5f * span);
    int16_t sample = (int16_t)(SINE_AMPLITUDE * sinf(SINE_TWO_PI * cycles));
    samples[2 * i] = (uint16_t)sample;
    samples[2 * i + 1] = (uint16_t)sample;
  }
}
