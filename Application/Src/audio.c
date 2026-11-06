#include "audio.h"
#include "audio_handler.h"
#include "audio_sine.h"
#include "minimp3.h"
#include <string.h>

/* CCM is CPU-only RAM: use it for decoder state, never for buffers passed to
   I2S/SD DMA. Startup does not clear .ccmram, so audio_init() zeroes the
   decoder before mp3dec_init().
 */
#define CPU_RAM __attribute__((section(".ccmram"), aligned(8)))
static CPU_RAM mp3dec_t mp3d_decoder;

static uint16_t sine_stereo[2 * AUDIO_SINE_FRAMES];
static bool test_playing;
static uint8_t test_volume = 100U;
static audio_test_speed_t test_speed = AUDIO_TEST_SPEED_100;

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
  audio_sine_fill(sine_stereo, test_speed);
  test_playing = audio_handler_start(sine_stereo, AUDIO_SINE_FRAMES, test_volume);
  return test_playing;
}

void audio_test_stop(void) {
  (void)audio_handler_stop();
  test_playing = false;
}

static bool audio_test_configure(uint8_t volume, audio_test_speed_t speed) {
  bool was_playing = test_playing;
  if (!audio_handler_stop()) {
    test_playing = false;
    return false;
  }
  test_playing = false;
  test_volume = volume;
  test_speed = speed;
  return !was_playing || audio_test_start();
}

bool audio_test_set_volume(uint8_t volume) {
  return volume <= 100U && audio_test_configure(volume, test_speed);
}

bool audio_test_set_speed(audio_test_speed_t speed) {
  if (speed != AUDIO_TEST_SPEED_075 && speed != AUDIO_TEST_SPEED_100 &&
      speed != AUDIO_TEST_SPEED_125) {
    return false;
  }
  return audio_test_configure(test_volume, speed);
}
