#ifndef AUDIO_OUTPUT_H
#define AUDIO_OUTPUT_H

#include "cmsis_os2.h"
#include <stdbool.h>
#include <stdint.h>

/* HAL counts 16-bit samples, not bytes or stereo frames. Mono input is
 * duplicated to both channels; stereo input retains its left/right channels.
 * Benchmark builds override the default 2304 stereo-frame half. */
#ifndef AUDIO_OUTPUT_HALF_SAMPLES
#define AUDIO_OUTPUT_HALF_SAMPLES 4608U
#endif

/* All functions below belong exclusively to the Audio task. The callbacks
 * publish completed-half indices through a queue created by init. */
bool audio_output_init(void);
/* The SRAM buffer remains borrowed until stop succeeds. Fill both halves
 * before start and pass the decoded track's sample rate, 44100 or 48000 Hz.
 * Call only while stopped.
 * A failed stop prohibits reuse and any further playback. */
bool audio_output_start(int16_t samples[2][AUDIO_OUTPUT_HALF_SAMPLES],
                        uint32_t sample_rate);
bool audio_output_stop(void);
bool audio_output_pause(bool paused);
/* Controls the MAX98357A without stopping the shared I2S stream. The setting
 * persists across pause, stop, and restart. Call from the Audio task. */
void audio_output_set_speaker_enabled(bool enabled);
osStatus_t audio_output_wait(uint8_t *half, uint32_t timeout);

/* Copy staged PCM only into the inactive half, with a bounded copy margin.
 * Use the half returned by audio_output_wait with the scheduler unlocked.
 * Returns false on a missed deadline; the caller must stop playback. */
bool audio_output_refill(uint8_t half, const int16_t *samples);

#endif
