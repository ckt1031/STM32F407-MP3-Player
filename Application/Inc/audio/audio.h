#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>
#include <stdint.h>

#define AUDIO_DEFAULT_VOLUME 50U
#define AUDIO_MAX_VOLUME 100U
#define AUDIO_EQ_GAIN_MIN_DB (-12)
#define AUDIO_EQ_GAIN_MAX_DB 12

/* Existing values are part of the BLE protocol; append new rates. */
typedef enum {
  AUDIO_SPEED_0_75X,
  AUDIO_SPEED_1_0X,
  AUDIO_SPEED_1_25X,
  AUDIO_SPEED_0_5X,
  AUDIO_SPEED_1_5X,
  AUDIO_SPEED_2_0X,
  AUDIO_SPEED_COUNT,
#ifdef AUDIO_BENCHMARK_AUTORUN
  /* Benchmark rates are outside the range accepted by UI and BLE commands. */
  AUDIO_BENCH_SPEED_2_5X = AUDIO_SPEED_COUNT,
  AUDIO_BENCH_SPEED_3_0X,
  AUDIO_BENCH_SPEED_4_0X,
  AUDIO_BENCH_SPEED_5_0X,
  AUDIO_BENCH_SPEED_6_0X,
  AUDIO_BENCH_SPEED_8_0X,
  AUDIO_BENCH_SPEED_10_0X,
  AUDIO_BENCH_SPEED_12_0X,
  AUDIO_BENCH_SPEED_16_0X,
#endif
} audio_speed_t;

typedef enum {
  AUDIO_FILTER_BYPASS,
  AUDIO_FILTER_LOW_PASS,
  AUDIO_FILTER_HIGH_PASS,
  AUDIO_FILTER_COUNT,
} audio_filter_t;

typedef struct {
  int8_t bass;
  int8_t mid;
  int8_t treble;
} audio_eq_t;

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
/* Explicit remote play/pause; play starts filename if no track is active. */
bool audio_set_playing(bool playing, const char *filename);
bool audio_stop(void);
/* Linear PCM amplitude, up to AUDIO_MAX_VOLUME percent. Applies to newly
 * prepared audio. */
void audio_set_volume(uint8_t volume);
uint8_t audio_get_volume(void);
/* Enable or mute the MAX98357A through SD_MODE. The PCM5102A headphone stream
 * remains active. Returns false if the command queue is full or a silent
 * benchmark build disallows enabling the speaker. */
bool audio_set_speaker_enabled(bool enabled);
bool audio_get_speaker_enabled(void);
/* Playback speed applies to newly prepared audio and remains selected between
 * tracks. Linear interpolation changes pitch as well as duration. */
void audio_set_speed(audio_speed_t speed);
audio_speed_t audio_get_speed(void);
/* Applies to newly prepared audio. Invalid filter values are ignored. */
void audio_set_filter(audio_filter_t filter);
audio_filter_t audio_get_filter(void);
/* Each gain is -12..+12 dB. Invalid settings are ignored and return false. */
bool audio_set_eq(audio_eq_t equalizer);
audio_eq_t audio_get_eq(void);
audio_state_t audio_get_state(void);
/* Position in original-track seconds. Duration uses an MP3 VBR header when
 * available, otherwise it is estimated until playback finishes. A zero
 * duration means no estimate is available. */
uint32_t audio_get_position_seconds(void);
uint32_t audio_get_duration_seconds(void);

#endif
