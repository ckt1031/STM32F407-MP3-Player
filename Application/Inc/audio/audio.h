#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>
#include <stdint.h>

#define AUDIO_DEFAULT_VOLUME 50U

typedef enum {
  AUDIO_SPEED_0_75X,
  AUDIO_SPEED_1_0X,
  AUDIO_SPEED_1_25X,
  AUDIO_SPEED_COUNT,
} audio_speed_t;

typedef enum {
  AUDIO_STOPPED,
  AUDIO_LOADING,
  AUDIO_PLAYING,
  AUDIO_PAUSED,
  AUDIO_FINISHED,
  AUDIO_ERROR,
} audio_state_t;

/* Create the command queue before starting application tasks. */
bool audio_init(void);
/* Owns decoding and I2S output and calls storage's music-stream API.
 * Runs only in the Audio task. */
void audio_run(void);

/* UI-task commands. Names are copied into a bounded queue, so callers retain
 * ownership. A full queue returns false; the UI must report busy. */
bool audio_play(const char *filename);
bool audio_toggle_pause(void);
bool audio_stop(void);
/* Linear PCM amplitude, 0..100 percent; applies to newly prepared audio. */
void audio_set_volume(uint8_t volume);
uint8_t audio_get_volume(void);
/* Playback speed applies to newly prepared audio and remains selected between
 * tracks. Linear interpolation changes pitch as well as duration. */
void audio_set_speed(audio_speed_t speed);
audio_speed_t audio_get_speed(void);
audio_state_t audio_get_state(void);

#endif
