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
  AUDIO_TEST_SPEED_075 = 3,
  AUDIO_TEST_SPEED_100 = 4,
  AUDIO_TEST_SPEED_125 = 5,
} audio_test_speed_t;

/* Set the sine test's playback speed; this also changes its pitch. */
bool audio_test_set_speed(audio_test_speed_t speed);

#endif
