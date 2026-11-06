#ifndef AUDIO_OUTPUT_H
#define AUDIO_OUTPUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Start repeating interleaved signed 16-bit stereo PCM at the configured I2S
 * frame rate. Each uint16_t holds the bit pattern of one PCM sample. The
 * caller supplies 1..32767 frames in DMA-accessible main SRAM and keeps the
 * buffer unchanged and alive until audio_output_stop() succeeds. One task owns
 * the output, starts only when stopped, and serializes all start/stop calls. */
bool audio_output_start(uint16_t *samples, size_t frames);

/* A failed stop prevents restart; keep the buffer unchanged and alive. */
bool audio_output_stop(void);

/* Enable or mute the speaker amplifier. The PCM stream continues; the setting
 * persists across output stops and starts. Call from the output-owning task. */
void audio_output_set_speaker_enabled(bool enabled);

#endif
