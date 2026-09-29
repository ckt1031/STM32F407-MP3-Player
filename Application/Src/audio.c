#include "audio.h"

#include <math.h>
#include <stdio.h>

#include "main.h"

#define AUDIO_FRAME_COUNT 512U
#define AUDIO_SAMPLE_RATE 47619U
#define SINE_SAMPLE_COUNT 64U
#define SINE_AMPLITUDE 9000.0f
#define SINE_PHASE_SCALE 65536U
#define TONE_MIN_HZ 400U
#define TONE_MAX_HZ 1000U
#define VOLUME_STEP_PERCENT 5

extern I2S_HandleTypeDef hi2s2;

/* One sine period is reused at different playback rates to change pitch. */
static int16_t sine_samples[SINE_SAMPLE_COUNT];
static uint16_t audio_buffer[AUDIO_FRAME_COUNT * 2U];
static volatile uint8_t volume_percent = 25U;
static uint32_t sine_phase;
static uint32_t sweep_frame;

/* Generate the waveform once before starting DMA; callbacks only read it. */
static void generate_sine_samples(void) {
  for (uint32_t i = 0; i < SINE_SAMPLE_COUNT; i++) {
    /* Convert the sample position to radians within one full sine cycle. */
    float phase = 2.0f * M_PI * (float)i / (float)SINE_SAMPLE_COUNT;
    sine_samples[i] = (int16_t)lroundf(SINE_AMPLITUDE * sinf(phase));
  }
}

static void fill_audio_frames(uint32_t first_frame, uint32_t frame_count) {
  const uint8_t gain = volume_percent;
  uint32_t sweep_position = sweep_frame;
  if (sweep_position > AUDIO_SAMPLE_RATE) {
    sweep_position = 2U * AUDIO_SAMPLE_RATE - sweep_position;
  }

  /* Rise for one second, then fall for one second. */
  const uint32_t frequency_hz =
      TONE_MIN_HZ + (TONE_MAX_HZ - TONE_MIN_HZ) * sweep_position /
                        AUDIO_SAMPLE_RATE;
  const uint32_t phase_period = SINE_SAMPLE_COUNT * SINE_PHASE_SCALE;
  const uint32_t phase_step = frequency_hz * phase_period / AUDIO_SAMPLE_RATE;

  for (uint32_t frame = first_frame; frame < first_frame + frame_count;
       frame++) {
    int16_t sample =
        (int16_t)((int32_t)sine_samples[sine_phase / SINE_PHASE_SCALE] * gain /
                  100);
    audio_buffer[2U * frame] = (uint16_t)sample;
    audio_buffer[2U * frame + 1U] = (uint16_t)sample;

    sine_phase += phase_step;
    if (sine_phase >= phase_period) {
      sine_phase -= phase_period;
    }
  }

  sweep_frame += frame_count;
  if (sweep_frame >= 2U * AUDIO_SAMPLE_RATE) {
    sweep_frame -= 2U * AUDIO_SAMPLE_RATE;
  }
}

void HAL_I2S_TxHalfCpltCallback(I2S_HandleTypeDef *hi2s) {
  if (hi2s == &hi2s2) {
    fill_audio_frames(0U, AUDIO_FRAME_COUNT / 2U);
  }
}

void HAL_I2S_TxCpltCallback(I2S_HandleTypeDef *hi2s) {
  if (hi2s == &hi2s2) {
    fill_audio_frames(AUDIO_FRAME_COUNT / 2U, AUDIO_FRAME_COUNT / 2U);
  }
}

void audio_init(void) {
  generate_sine_samples();
  fill_audio_frames(0U, AUDIO_FRAME_COUNT);

  if (HAL_I2S_Transmit_DMA(&hi2s2, audio_buffer, AUDIO_FRAME_COUNT * 2U) !=
      HAL_OK) {
    printf("I2S DMA start failed: %08lx\r\n", (unsigned long)hi2s2.ErrorCode);
    Error_Handler();
  }
}

bool audio_adjust_volume(int32_t detents) {
  int32_t next_volume = (int32_t)volume_percent + detents * VOLUME_STEP_PERCENT;
  if (next_volume < 0) {
    next_volume = 0;
  } else if (next_volume > 100) {
    next_volume = 100;
  }

  if (next_volume == volume_percent) {
    return false;
  }
  volume_percent = (uint8_t)next_volume;
  return true;
}

uint8_t audio_get_volume(void) { return volume_percent; }

void audio_check_error(void) {
  if (HAL_I2S_GetError(&hi2s2) != HAL_I2S_ERROR_NONE) {
    printf("I2S DMA failed: %08lx\r\n", (unsigned long)hi2s2.ErrorCode);
    Error_Handler();
  }
}
