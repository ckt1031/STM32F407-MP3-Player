#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>
#include <stdint.h>

/* Initialize decoder state before its first use; does not start playback. */
void audio_init(void);

/* UI task owns the test tone until audio_test_stop() completes. */
bool audio_test_start(void);
void audio_test_stop(void);
/* Set the test tone's linear volume from 0 to 100 percent. */
bool audio_test_set_volume(uint8_t volume);

typedef enum {
  AUDIO_TEST_SINE_FIXED,
  AUDIO_TEST_SINE_SWEEP,
  AUDIO_TEST_SINE_SWEEP_300_1200,
  AUDIO_TEST_SINE_SWEEP_500_5000,
} audio_test_source_t;

bool audio_test_set_source(audio_test_source_t source);
/* Playback speed in quarters: 3, 4, or 5 (0.75x, 1x, 1.25x). */
bool audio_test_set_speed(uint8_t speed);

#endif
