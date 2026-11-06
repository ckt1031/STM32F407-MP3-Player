#ifndef AUDIO_HANDLER_H
#define AUDIO_HANDLER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Apply linear volume (0..100) in place and start repeating stereo PCM.
 * The caller supplies fresh signed 16-bit sample bit patterns in DMA-accessible
 * SRAM and retains the buffer unchanged until audio_handler_stop() succeeds.
 * Call from the output-owning task, only while stopped. */
bool audio_handler_start(uint16_t *samples, size_t frames, uint8_t volume);
bool audio_handler_stop(void);

#endif
