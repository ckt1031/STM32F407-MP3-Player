#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>

/* Initialize decoder state before its first use; does not start playback. */
void audio_init(void);

/* UI task owns the test tone until audio_test_stop() completes. */
bool audio_test_start(void);
void audio_test_stop(void);

#endif
