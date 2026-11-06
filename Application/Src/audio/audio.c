#include "audio/audio.h"
#include "audio/audio_handler.h"
#include "audio/audio_sine.h"
#include "minimp3.h"
#include <string.h>

/* CCM is CPU-only RAM: use it for decoder state, never for buffers passed to
   I2S/SD DMA. Startup does not clear .ccmram, so audio_init() zeroes the
   decoder before mp3dec_init().
 */
#define CPU_RAM __attribute__((section(".ccmram"), aligned(8)))
static CPU_RAM mp3dec_t mp3d_decoder;

#define AUDIO_TEST_CAPACITY_FRAMES (AUDIO_SINE_SWEEP_FRAMES * 4U / 3U)
static uint16_t sine_stereo[2 * AUDIO_TEST_CAPACITY_FRAMES];
static bool test_playing;
static uint8_t test_volume = 100U;
static uint8_t test_speed = 4U;
static audio_test_source_t test_source = AUDIO_TEST_SINE_FIXED;

void audio_init(void) {
  // mp3dec_init() only resets the frame header; clear the full CCM state first.
  memset(&mp3d_decoder, 0, sizeof(mp3d_decoder));
  mp3dec_init(&mp3d_decoder);
}

bool audio_test_start(void) {
  if (!audio_handler_stop()) {
    test_playing = false;
    return false;
  }
  size_t frames;
  if (test_source == AUDIO_TEST_SINE_FIXED) {
    audio_sine_fixed_fill(sine_stereo);
    frames = AUDIO_SINE_FIXED_FRAMES;
  } else {
    uint16_t low_hz = test_source == AUDIO_TEST_SINE_SWEEP            ? 750U
                      : test_source == AUDIO_TEST_SINE_SWEEP_300_1200 ? 300U
                                                                      : 500U;
    uint16_t high_hz = test_source == AUDIO_TEST_SINE_SWEEP            ? 1250U
                       : test_source == AUDIO_TEST_SINE_SWEEP_300_1200 ? 1200U
                                                                       : 5000U;
    audio_sine_sweep_fill(sine_stereo, low_hz, high_hz);
    frames = AUDIO_SINE_SWEEP_FRAMES;
  }
  test_playing = audio_handler_start(sine_stereo, frames, AUDIO_TEST_CAPACITY_FRAMES,
                                     test_volume, test_speed);
  return test_playing;
}

void audio_test_stop(void) {
  (void)audio_handler_stop();
  test_playing = false;
}

static bool audio_test_configure(uint8_t volume, audio_test_source_t source,
                                 uint8_t speed) {
  bool was_playing = test_playing;
  if (!audio_handler_stop()) {
    test_playing = false;
    return false;
  }
  test_playing = false;
  test_volume = volume;
  test_source = source;
  test_speed = speed;
  return !was_playing || audio_test_start();
}

bool audio_test_set_volume(uint8_t volume) {
  return volume <= 100U && audio_test_configure(volume, test_source, test_speed);
}

bool audio_test_set_source(audio_test_source_t source) {
  if (source != AUDIO_TEST_SINE_FIXED && source != AUDIO_TEST_SINE_SWEEP &&
      source != AUDIO_TEST_SINE_SWEEP_300_1200 &&
      source != AUDIO_TEST_SINE_SWEEP_500_5000) {
    return false;
  }
  return audio_test_configure(test_volume, source, test_speed);
}

bool audio_test_set_speed(uint8_t speed) {
  if (speed != 3U && speed != 4U && speed != 5U) {
    return false;
  }
  return audio_test_configure(test_volume, test_source, speed);
}
