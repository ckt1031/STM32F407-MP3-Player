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

/* One 48-frame cycle at amplitude 3000, duplicated into stereo in SRAM.
   At the configured 48.165 kHz frame rate the tone is about 1003 Hz. */
#define SINE_CYCLE_FRAMES 48U
#define SINE_AMPLITUDE 3000.0f
#define SINE_TWO_PI 6.283185307179586f

static uint16_t sine_stereo[2 * SINE_CYCLE_FRAMES];
static bool test_playing;

static void audio_test_fill(uint8_t volume) {
  // Sanity check: volume is a percentage, so 0-100 is valid.
  volume = (volume > 100U) ? 100U : volume;

  for (size_t i = 0; i < SINE_CYCLE_FRAMES; ++i) {
    float phase = SINE_TWO_PI * (float)i / (float)SINE_CYCLE_FRAMES;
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
  audio_test_fill(100U);
}

bool audio_test_start(void) {
  test_playing = audio_output_start(sine_stereo, SINE_CYCLE_FRAMES);
  return test_playing;
}

void audio_test_stop(void) {
  (void)audio_output_stop();
  test_playing = false;
}

bool audio_test_set_volume(uint8_t volume) {
  if (volume > 100U) {
    return false;
  }
  bool was_playing = test_playing;
  if (!audio_output_stop()) {
    test_playing = false;
    return false;
  }
  test_playing = false;
  audio_test_fill(volume);
  return !was_playing || audio_test_start();
}
