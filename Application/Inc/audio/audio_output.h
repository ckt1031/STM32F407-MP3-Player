#ifndef AUDIO_OUTPUT_H
#define AUDIO_OUTPUT_H

#include "cmsis_os2.h"
#include <stdbool.h>
#include <stdint.h>

/* Each half holds 2304 stereo frames: 48 ms at 48 kHz. HAL counts 16-bit
 * samples, not bytes or stereo frames. Mono input is duplicated to both
 * channels; stereo input retains its left/right channels.
 */
#define AUDIO_OUTPUT_HALF_SAMPLES 4608U
#define AUDIO_OUTPUT_ERROR 2U

/* All functions below belong exclusively to the Audio task. The callbacks
 * publish completed-half indices through a queue created by init. */
bool audio_output_init(void);
/* The SRAM buffer remains borrowed until stop succeeds. Fill both halves
 * before start. A failed stop prohibits reuse and any further playback. */
bool audio_output_start(int16_t samples[2][AUDIO_OUTPUT_HALF_SAMPLES]);
bool audio_output_stop(void);
bool audio_output_pause(bool paused);
osStatus_t audio_output_wait(uint8_t *half, uint32_t timeout);
/* Copy staged PCM only into the inactive half, with a bounded copy margin.
 * Returns false on a missed deadline; the caller must stop playback. */
bool audio_output_refill(uint8_t half, const int16_t *samples);

#endif
