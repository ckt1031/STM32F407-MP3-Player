#ifndef AUDIO_HANDLER_H
#define AUDIO_HANDLER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Resample repeating stereo PCM at speed/4 and apply volume (0..100).
 * The caller supplies fresh signed 16-bit sample bit patterns in DMA-accessible
 * SRAM with capacity for frames * 4 / speed frames and retains the buffer
 * unchanged until audio_handler_stop() succeeds. Speed is 3, 4, or 5; frames
 * must yield an integer output frame count. This changes pitch and is intended
 * for periodic buffers, not independently processed streaming chunks.
 * Call from the output-owning task, only while stopped. */
bool audio_handler_start(uint16_t *samples, size_t frames, size_t capacity,
                         uint8_t volume, uint8_t speed);
bool audio_handler_stop(void);

#endif
