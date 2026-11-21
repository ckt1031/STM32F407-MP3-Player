#ifndef AUDIO_DURATION_H
#define AUDIO_DURATION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Parse Xing/Info or VBRI frame metadata from the first decoded MP3 frame.
 * The sample count and rate are trusted values reported by minimp3. */
bool audio_duration_parse_vbr_header(const uint8_t *frame, size_t frame_bytes,
                                     uint8_t channels,
                                     uint32_t samples_per_frame,
                                     uint32_t sample_rate,
                                     uint32_t *duration_seconds);

/* Convert a trusted frame or byte count to the nearest whole second. */
uint32_t audio_duration_from_frames(uint64_t source_frames,
                                    uint32_t sample_rate);
uint32_t audio_duration_from_bytes(uint64_t byte_count,
                                   uint64_t bytes_per_second);

#endif
