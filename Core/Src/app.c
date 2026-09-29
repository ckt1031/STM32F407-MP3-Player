#include "app.h"

#include <stdio.h>

#include "cmsis_os2.h"
#include "fatfs.h"
#include "lcd.h"
#include "lvgl.h"
#include "main.h"

#define TEXT_LIMIT 500

extern I2S_HandleTypeDef hi2s2;
extern SD_HandleTypeDef hsd;

#define AUDIO_FRAME_COUNT 512U
#define ENCODER_COUNTS_PER_DETENT 4
#define VOLUME_STEP_PERCENT 5U

static TIM_HandleTypeDef htim4;

/* Eight periods of a 64-sample sine wave, in interleaved left/right slots.
 * At the configured 47.619 kHz sample rate this is about 744 Hz. */
static const int16_t sine_samples[64] = {
    0,     882,   1756,  2613,  3444,  4243,  5000,  5710,  6364,  6957,  7483,
    7937,  8315,  8612,  8827,  8957,  9000,  8957,  8827,  8612,  8315,  7937,
    7483,  6957,  6364,  5710,  5000,  4243,  3444,  2613,  1756,  882,   0,
    -882,  -1756, -2613, -3444, -4243, -5000, -5710, -6364, -6957, -7483, -7937,
    -8315, -8612, -8827, -8957, -9000, -8957, -8827, -8612, -8315, -7937, -7483,
    -6957, -6364, -5710, -5000, -4243, -3444, -2613, -1756, -882,
};
static uint16_t audio_buffer[AUDIO_FRAME_COUNT * 2U];
static char text_buffer[TEXT_LIMIT + 1];
static volatile uint8_t volume_percent = 25U;
static lv_obj_t *volume_label;
static uint16_t encoder_last_count;
static int32_t encoder_count_remainder;

static void update_volume_label(void) {
  char label_text[16];
  snprintf(label_text, sizeof(label_text), "Volume: %u%%",
           (unsigned int)volume_percent);
  lv_label_set_text(volume_label, label_text);
}

static void init_volume_encoder(void) {
  TIM_Encoder_InitTypeDef encoder_config = {0};

  __HAL_RCC_TIM4_CLK_ENABLE();

  htim4.Instance = TIM4;
  htim4.Init = (TIM_Base_InitTypeDef){
      .Prescaler = 0U,
      .Period = 0xFFFFU,
  };

  encoder_config.EncoderMode = TIM_ENCODERMODE_TI12;
  encoder_config.IC1Polarity = TIM_ICPOLARITY_RISING;
  encoder_config.IC1Selection = TIM_ICSELECTION_DIRECTTI;
  encoder_config.IC1Prescaler = TIM_ICPSC_DIV1;
  encoder_config.IC1Filter = 8U;
  encoder_config.IC2Polarity = TIM_ICPOLARITY_RISING;
  encoder_config.IC2Selection = TIM_ICSELECTION_DIRECTTI;
  encoder_config.IC2Prescaler = TIM_ICPSC_DIV1;
  encoder_config.IC2Filter = 8U;

  if (HAL_TIM_Encoder_Init(&htim4, &encoder_config) != HAL_OK ||
      HAL_TIM_Encoder_Start(&htim4, TIM_CHANNEL_ALL) != HAL_OK) {
    printf("TIM4 encoder init failed\r\n");
    Error_Handler();
  }

  encoder_last_count = (uint16_t)__HAL_TIM_GET_COUNTER(&htim4);
}

static void fill_audio_frames(uint32_t first_frame, uint32_t frame_count) {
  const uint8_t gain = volume_percent;

  for (uint32_t frame = first_frame; frame < first_frame + frame_count;
       frame++) {
    int16_t sample = (int16_t)((int32_t)sine_samples[frame % 64U] * gain / 100);
    audio_buffer[2U * frame] = (uint16_t)sample;
    audio_buffer[2U * frame + 1U] = (uint16_t)sample;
  }
}

static void update_volume_from_encoder(void) {
  uint16_t count = (uint16_t)__HAL_TIM_GET_COUNTER(&htim4);
  int16_t delta = (int16_t)(uint16_t)(count - encoder_last_count);
  encoder_last_count = count;
  encoder_count_remainder += delta;

  while (encoder_count_remainder >= ENCODER_COUNTS_PER_DETENT) {
    if (volume_percent <= 100U - VOLUME_STEP_PERCENT) {
      volume_percent += VOLUME_STEP_PERCENT;
      update_volume_label();
      printf("Volume: %u%%\r\n", (unsigned int)volume_percent);
    }
    encoder_count_remainder -= ENCODER_COUNTS_PER_DETENT;
  }
  while (encoder_count_remainder <= -ENCODER_COUNTS_PER_DETENT) {
    if (volume_percent >= VOLUME_STEP_PERCENT) {
      volume_percent -= VOLUME_STEP_PERCENT;
      update_volume_label();
      printf("Volume: %u%%\r\n", (unsigned int)volume_percent);
    }
    encoder_count_remainder += ENCODER_COUNTS_PER_DETENT;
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

static void load_test_text(void) {
  const char *stage = "mount";
  FRESULT result = f_mount(&SDFatFS, SDPath, 1);
  if (result == FR_OK) {
    stage = "open";
    result = f_open(&SDFile, "test.txt", FA_READ);
    if (result == FR_OK) {
      UINT bytes_read = 0;
      stage = "read";
      result = f_read(&SDFile, text_buffer, TEXT_LIMIT, &bytes_read);
      FRESULT close_result = f_close(&SDFile);
      if (result == FR_OK) {
        result = close_result;
        stage = "close";
      }
      if (result == FR_OK) {
        text_buffer[bytes_read] = '\0';
        return;
      }
    }
  }

  snprintf(text_buffer, sizeof(text_buffer), "SD %s: FatFs %d, HAL %08lx",
           stage, result, (unsigned long)hsd.ErrorCode);
  printf("SD %s: FatFs %d, HAL %08lx\r\n", stage, result,
         (unsigned long)hsd.ErrorCode);
}

void app_init(void) {
  init_volume_encoder();
  fill_audio_frames(0U, AUDIO_FRAME_COUNT);

  if (HAL_I2S_Transmit_DMA(&hi2s2, audio_buffer, AUDIO_FRAME_COUNT * 2U) !=
      HAL_OK) {
    printf("I2S DMA start failed: %08lx\r\n", (unsigned long)hi2s2.ErrorCode);
    Error_Handler();
  }

  /* Follow LVGL's porting order after CubeMX initializes the peripherals.
   * https://lvgl.io/docs/open/getting_started/porting */
  lv_init();
  /* STM32 HAL_GetTick supplies the millisecond tick LVGL needs for delays
   * and timers. See https://lvgl.io/docs/open/integration/overview */
  lv_tick_set_cb(HAL_GetTick);
  lcd_init();

  lv_obj_t *screen = lv_screen_active();
  lv_obj_set_style_pad_all(screen, 8, 0);
  volume_label = lv_label_create(screen);
  lv_obj_align(volume_label, LV_ALIGN_TOP_LEFT, 0, 0);
  update_volume_label();

  lv_obj_t *label = lv_label_create(screen);
  lv_obj_set_width(label, lv_pct(100));
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 24);
  load_test_text();
  lv_label_set_text_static(label, text_buffer);

  printf("__FPU_PRESENT = %d\r\n", __FPU_PRESENT);
}

void app_process(void) {
  update_volume_from_encoder();
  lv_timer_handler();
  if (HAL_I2S_GetError(&hi2s2) != HAL_I2S_ERROR_NONE) {
    printf("I2S DMA failed: %08lx\r\n", (unsigned long)hi2s2.ErrorCode);
    Error_Handler();
  }
  osDelay(5);
}
