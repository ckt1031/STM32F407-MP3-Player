#include "audio.h"
#include "audio_output.h"
#include "minimp3.h"
#include <math.h>
#include <string.h>

/* CCM is CPU-only RAM: use it for decoder state, never for buffers passed to
   I2S/SD DMA. Startup does not clear .ccmram, so audio_init() zeroes the
   decoder before mp3dec_init().
 */
#define CPU_RAM __attribute__((section(".ccmram"), aligned(8)))
static CPU_RAM mp3dec_t mp3d_decoder;

/* Four nominal 48-frame cycles; 3, 4 or 5 cycles fit exactly in this buffer
   at 0.75x, 1x or 1.25x, so the DMA wrap remains continuous. */
#define SINE_BUFFER_FRAMES 192U
#define SINE_AMPLITUDE 3000.0f
#define SINE_TWO_PI 6.283185307179586f

static uint16_t sine_stereo[2 * SINE_BUFFER_FRAMES];
static bool test_playing;
static uint8_t test_volume = 100U;
static audio_test_speed_t test_speed = AUDIO_TEST_SPEED_100;

static void audio_test_fill(uint8_t volume, audio_test_speed_t speed) {
  for (size_t i = 0; i < SINE_BUFFER_FRAMES; ++i) {
    float phase = SINE_TWO_PI * (float)speed * (float)i / SINE_BUFFER_FRAMES;
    int16_t sample =
        (int16_t)(SINE_AMPLITUDE * ((float)volume / 100.0f) * sinf(phase));
    sine_stereo[2 * i] = (uint16_t)sample;
    sine_stereo[2 * i + 1] = (uint16_t)sample;
  }
}

void audio_init(void) {
  // mp3dec_init() only resets the frame header; clear the full CCM state first.
  memset(&mp3d_decoder, 0, sizeof(mp3d_decoder));
  mp3dec_init(&mp3d_decoder);
  audio_test_fill(test_volume, test_speed);
}

bool audio_test_start(void) {
  test_playing = audio_output_start(sine_stereo, SINE_BUFFER_FRAMES);
  return test_playing;
}

void audio_test_stop(void) {
  (void)audio_output_stop();
  test_playing = false;
}

static bool audio_test_configure(uint8_t volume, audio_test_speed_t speed) {
  bool was_playing = test_playing;
  if (!audio_output_stop()) {
    test_playing = false;
    return false;
  }
  test_playing = false;
  audio_test_fill(volume, speed);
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
