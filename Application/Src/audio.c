#include "audio.h"
#include "main.h"

#include <stdio.h>

#include "arm_math.h"

#define AUDIO_FRAME_COUNT 512U
#define AUDIO_SAMPLE_RATE 47619U
#define SINE_AMPLITUDE 9000.0f
#define TONE_MIN_HZ 400U
#define TONE_MAX_HZ 1000U
#define VOLUME_STEP_PERCENT 5

extern I2S_HandleTypeDef hi2s2;

static uint16_t audio_buffer[AUDIO_FRAME_COUNT * 2U];
static volatile uint8_t volume_percent = 25U;
static volatile bool playback_paused;
static volatile uint8_t speed_percent = 100U;
static float sine_phase;
static float sweep_frame;

static void fill_audio_frames(uint32_t first_frame, uint32_t frame_count) {
  if (playback_paused) {
    for (uint32_t frame = first_frame; frame < first_frame + frame_count;
         frame++) {
      audio_buffer[2U * frame] = 0U;
      audio_buffer[2U * frame + 1U] = 0U;
    }
    return;
  }

  const uint8_t gain = volume_percent;
  /* Snapshot the task-controlled speed once per DMA refill. Keep I2S fixed
     and advance source time faster/slower, including fractional frames. */
  const float speed = (float)speed_percent / 100.0f;
  float sweep_position = sweep_frame;
  if (sweep_position > AUDIO_SAMPLE_RATE) {
    sweep_position = 2U * AUDIO_SAMPLE_RATE - sweep_position;
  }

  /* Rise for one source second, then fall for one source second. */
  const float frequency_hz = TONE_MIN_HZ + (TONE_MAX_HZ - TONE_MIN_HZ) *
                                               sweep_position /
                                               AUDIO_SAMPLE_RATE;
  /* arm_sin_f32 takes radians; carry phase across DMA buffer refills. */
  const float phase_period = 2.0f * PI;
  const float phase_step =
      phase_period * frequency_hz * speed / AUDIO_SAMPLE_RATE;
  const float amplitude = SINE_AMPLITUDE * (float)gain / 100.0f;

  for (uint32_t frame = first_frame; frame < first_frame + frame_count;
       frame++) {
    int16_t sample = (int16_t)(amplitude * arm_sin_f32(sine_phase));
    audio_buffer[2U * frame] = (uint16_t)sample;
    audio_buffer[2U * frame + 1U] = (uint16_t)sample;

    sine_phase += phase_step;
    if (sine_phase >= phase_period) {
      sine_phase -= phase_period;
    }
  }

  sweep_frame += (float)frame_count * speed;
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
  fill_audio_frames(0U, AUDIO_FRAME_COUNT);

  if (HAL_I2S_Transmit_DMA(&hi2s2, audio_buffer, AUDIO_FRAME_COUNT * 2U) !=
      HAL_OK) {
    printf("I2S DMA start failed: %08lx\r\n", (unsigned long)hi2s2.ErrorCode);
    Error_Handler();
  }
}

bool audio_toggle_pause(void) {
  playback_paused = !playback_paused;
  return playback_paused;
}

uint8_t audio_toggle_speed(void) {
  /* 0.5x -> 1.0x -> 1.5x -> 2.0x -> 0.5x; default is 1.0x. */
  const uint8_t next = speed_percent == 200U ? 50U : speed_percent + 50U;
  speed_percent = next;
  return next;
}

uint8_t audio_get_speed(void) { return speed_percent; }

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
