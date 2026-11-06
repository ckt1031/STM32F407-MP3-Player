#include "audio_handler.h"
#include "audio_output.h"

bool audio_handler_start(uint16_t *samples, size_t frames, uint8_t volume) {
  if (samples == NULL || frames == 0U || frames > UINT16_MAX / 2U ||
      volume > 100U) {
    return false;
  }
  for (size_t i = 0; i < frames * 2U; ++i) {
    int32_t sample = (int16_t)samples[i];
    samples[i] = (uint16_t)(int16_t)(sample * volume / 100);
  }
  return audio_output_start(samples, frames);
}

bool audio_handler_stop(void) {
  return audio_output_stop();
}
