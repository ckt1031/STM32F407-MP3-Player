#include "audio_sine.h"
#include <math.h>
#include <stddef.h>

#define SINE_AMPLITUDE 3000.0f
#define SINE_TWO_PI 6.283185307179586f

void audio_sine_fill(uint16_t *samples, audio_test_speed_t speed) {
  for (size_t i = 0; i < AUDIO_SINE_FRAMES; ++i) {
    float phase = SINE_TWO_PI * (float)speed * (float)i / AUDIO_SINE_FRAMES;
    int16_t sample = (int16_t)(SINE_AMPLITUDE * sinf(phase));
    samples[2 * i] = (uint16_t)sample;
    samples[2 * i + 1] = (uint16_t)sample;
  }
}
