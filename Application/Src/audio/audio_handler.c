#include "audio/audio_handler.h"
#include "audio/audio_output.h"

// Speed and input position use quarters, so 1x is represented by 4.
#define SPEED_SCALE 4U

static void scale_samples_volume(uint16_t *samples, size_t frames,
                                 uint8_t volume) {
  // Each stereo frame has two signed samples, stored as uint16_t bit patterns.
  for (size_t i = 0; i < frames * 2U; ++i) {
    int32_t sample = (int16_t)samples[i];
    samples[i] = (uint16_t)(int16_t)(sample * volume / 100);
  }
}

static void modify_samples_speed(uint16_t *samples, size_t frames,
                                 size_t output_frames, uint8_t speed) {
  if (speed == SPEED_SCALE) {
    return;
  }

  // Example for one channel, at speed = 3 (0.75x):
  // Input frame:      0       1       2       3       4
  // Input sample:     0     100     200     300     400
  // Output frame:     0       1       2       3       4
  // Input position:   0    0.75     1.5    2.25       3
  // Output sample:    0      75     150     225     300
  // The output advances by speed / 4 input frames per output frame.

  for (size_t n = 0; n < output_frames; ++n) {
    // Expansion writes backwards, shrinking writes forwards.
    // This keeps unread input intact while reusing the same buffer for output.
    size_t output_frame = speed < SPEED_SCALE ? output_frames - 1U - n : n;

    // At 0.75x, output frame 2 reads input position 2 * 0.75 = 1.5.
    // Store that position as 6 quarters: input frame 1 plus 2/4.
    size_t input_position_quarters = output_frame * speed;
    size_t input_frame = input_position_quarters / SPEED_SCALE;

    // This buffer repeats, so the frame after the last is the first frame.
    size_t next_input_frame = (input_frame + 1U) % frames;
    int32_t fraction_quarters =
        (int32_t)(input_position_quarters % SPEED_SCALE);

    // Interpolate each channel separately between adjacent input frames.
    //
    // L and R channels are interleaved,
    // so channel 0 is at index 0, channel 1 is at index 1, etc.
    for (size_t channel = 0; channel < 2U; ++channel) {
      int32_t current = (int16_t)samples[input_frame * 2U + channel];
      int32_t next = (int16_t)samples[next_input_frame * 2U + channel];
      samples[output_frame * 2U + channel] =
          (uint16_t)(int16_t)(current + (next - current) * fraction_quarters /
                                            (int32_t)SPEED_SCALE);
    }
  }
}

bool audio_handler_start(uint16_t *samples, size_t frames, size_t capacity,
                         uint8_t volume, uint8_t speed) {
  if (samples == NULL || frames == 0U || frames > UINT16_MAX / 2U ||
      volume > 100U || (speed != 3U && speed != 4U && speed != 5U) ||
      (frames * SPEED_SCALE) % speed != 0U) {
    return false;
  }

  // 1.0x speed = 4, 0.75x speed = 3, 1.25x speed = 5
  // Higher speed means fewer output frames, lower speed means more output
  // frames. Same speed means same number of output frames.
  size_t output_frames = frames * SPEED_SCALE / speed;
  if (frames > capacity || output_frames > capacity ||
      output_frames > UINT16_MAX / 2U) {
    return false;
  }

  modify_samples_speed(samples, frames, output_frames, speed);
  scale_samples_volume(samples, output_frames, volume);
  return audio_output_start(samples, output_frames);
}

bool audio_handler_stop(void) { return audio_output_stop(); }
