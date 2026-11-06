#ifndef AUDIO_SINE_H
#define AUDIO_SINE_H

#include <stdint.h>

/* 48 kHz stereo PCM: a 1 kHz tone and a 100 ms frequency sweep. */
#define AUDIO_SINE_FIXED_FRAMES 240U
#define AUDIO_SINE_SWEEP_FRAMES 4800U

void audio_sine_fixed_fill(uint16_t *samples);
/* The selected endpoints must average a multiple of 10 Hz for a seamless wrap.
 */
void audio_sine_sweep_fill(uint16_t *samples, uint16_t low_hz,
                           uint16_t high_hz);

#endif
