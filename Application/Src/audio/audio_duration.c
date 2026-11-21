#include "audio/audio_duration.h"

#include <string.h>

static uint32_t audio_big_endian_u32(const uint8_t *bytes) {
  return ((uint32_t)bytes[0] << 24U) | ((uint32_t)bytes[1] << 16U) |
         ((uint32_t)bytes[2] << 8U) | (uint32_t)bytes[3];
}

static bool audio_parse_frame_count(const uint8_t *frame, size_t frame_bytes,
                                    uint8_t channels, uint32_t *frame_count) {
  if (frame_bytes < 4U) {
    return false;
  }

  /*
   * Offsets below are relative to the start of the MPEG frame, not the file.
   *
   * Stereo, no CRC:
   *   00  FF FB 54 00          MPEG-1 Layer III header
   *   04  ...                 32-byte side information
   *   24  58 69 6E 67         "Xing"
   *   28  00 00 00 0F         flags, frame count present
   *   2C  00 00 04 E3         frame count = 1251
   *
   * Mono, no CRC:
   *   00  FF FB B4 C0          MPEG-1 Layer III header
   *   04  ...                 17-byte side information
   *   15  49 6E 66 6F         "Info"
   *   19  00 00 00 0F         flags, frame count present
   *   1D  00 00 00 1F         frame count = 31
   *
   * If the frame header's protection bit is clear, a 2-byte CRC follows the
   * header and shifts Xing/Info by two bytes:
   *   stereo 0x24 -> 0x26
   *   mono   0x15 -> 0x17
   *
   * VBRI is fixed at 0x24 in an MPEG-1 Layer III frame:
   *   24  56 42 52 49         "VBRI"
   *   28  00 01               version
   *   2A  00 00               encoder delay
   *   2C  00 19               quality
   *   2E  00 00 00 00         stream byte count
   *   32  00 00 01 90         frame count = 400
   */
  const size_t xing_offset =
      4U + ((frame[1] & 1U) == 0U ? 2U : 0U) + (channels == 1U ? 17U : 32U);
  if (frame_bytes >= xing_offset + 12U &&
      (memcmp(frame + xing_offset, "Xing", 4U) == 0 ||
       memcmp(frame + xing_offset, "Info", 4U) == 0) &&
      (frame[xing_offset + 7U] & 1U) != 0U) {
    *frame_count = audio_big_endian_u32(frame + xing_offset + 8U);
    return *frame_count != 0U;
  }

  const size_t vbri_offset = 36U;
  const size_t vbri_frame_count_offset = 14U;
  if (frame_bytes >= vbri_offset + vbri_frame_count_offset + 4U &&
      memcmp(frame + vbri_offset, "VBRI", 4U) == 0) {
    *frame_count =
        audio_big_endian_u32(frame + vbri_offset + vbri_frame_count_offset);
    return *frame_count != 0U;
  }
  return false;
}

bool audio_duration_parse_vbr_header(const uint8_t *frame, size_t frame_bytes,
                                     uint8_t channels,
                                     uint32_t samples_per_frame,
                                     uint32_t sample_rate,
                                     uint32_t *duration_seconds) {
  uint32_t frame_count;
  if (!audio_parse_frame_count(frame, frame_bytes, channels, &frame_count)) {
    return false;
  }
  *duration_seconds = audio_duration_from_frames(
      (uint64_t)frame_count * samples_per_frame, sample_rate);
  return true;
}

uint32_t audio_duration_from_frames(uint64_t source_frames,
                                    uint32_t sample_rate) {
  return (uint32_t)((source_frames + sample_rate / 2U) / sample_rate);
}

uint32_t audio_duration_from_bytes(uint64_t byte_count,
                                   uint64_t bytes_per_second) {
  return (uint32_t)((byte_count + bytes_per_second / 2U) / bytes_per_second);
}
