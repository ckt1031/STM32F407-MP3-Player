#include "audio_sine.h"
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
