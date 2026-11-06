#ifndef AUDIO_SINE_H
#define AUDIO_SINE_H

#include "audio.h"
#include <stdint.h>

/* Each speed completes an integer number of cycles in this buffer. */
#define AUDIO_SINE_FRAMES 192U

/* Fill interleaved signed 16-bit stereo PCM at the configured I2S rate. */
void audio_sine_fill(uint16_t *samples, audio_test_speed_t speed);

#endif
