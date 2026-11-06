#include "audio.h"
#include "main.h"
#include "minimp3.h"
#include <math.h>
#include <string.h>

/* CCM is CPU-only RAM: use it for decoder state, never for buffers passed to
   I2S/SD DMA. Startup does not clear .ccmram, so audio_init() zeroes the
   decoder before mp3dec_init().
 */
#define CPU_RAM __attribute__((section(".ccmram"), aligned(8)))
static CPU_RAM mp3dec_t mp3d_decoder;

extern I2S_HandleTypeDef hi2s2;

/* One 48-frame cycle at amplitude 3000, duplicated into stereo in SRAM.
   At the configured 48.165 kHz frame rate the tone is about 1003 Hz. */
#define SINE_CYCLE_FRAMES 48U
#define SINE_AMPLITUDE 3000.0f
#define SINE_TWO_PI 6.283185307179586f

static uint16_t sine_stereo[2 * SINE_CYCLE_FRAMES];
static bool test_started;
static bool test_stop_failed;

void audio_init(void) {
  // mp3dec_init() only resets the frame header; clear the full CCM state first.
  memset(&mp3d_decoder, 0, sizeof(mp3d_decoder));
  mp3dec_init(&mp3d_decoder);

  for (size_t i = 0; i < SINE_CYCLE_FRAMES; ++i) {
    float phase = SINE_TWO_PI * (float)i / (float)SINE_CYCLE_FRAMES;
    int16_t sample = (int16_t)(SINE_AMPLITUDE * sinf(phase));
    sine_stereo[2 * i] = (uint16_t)sample;
    sine_stereo[2 * i + 1] = (uint16_t)sample;
  }
}

bool audio_test_start(void) {
  if (test_stop_failed) {
    return false;
  }

  /* Release the open-drain shutdown pin before DMA can report an error. */
  HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_SET);
  test_started = true;
  if (HAL_I2S_Transmit_DMA(&hi2s2, sine_stereo,
                           sizeof(sine_stereo) / sizeof(sine_stereo[0])) !=
      HAL_OK) {
    test_started = false;
    HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);
    return false;
  }

  return true;
}

void audio_test_stop(void) {
  HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);

  if (test_started) {
    test_stop_failed = HAL_I2S_DMAStop(&hi2s2) != HAL_OK;
    test_started = false;
  }
}

void HAL_I2S_ErrorCallback(I2S_HandleTypeDef *hi2s) {
  if (hi2s == &hi2s2) {
    HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);
  }
}
