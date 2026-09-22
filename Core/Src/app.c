#include "app.h"

#include <stdio.h>

#include "fatfs.h"
#include "lcd.h"
#include "lvgl.h"
#include "main.h"

#define TEXT_LIMIT 500

extern I2S_HandleTypeDef hi2s2;
extern SD_HandleTypeDef hsd;

/* Eight periods of a 64-sample sine wave, in interleaved left/right slots.
 * At the configured 44.117 kHz sample rate this is about 689 Hz. */
static const int16_t sine_samples[64] = {
    0,     882,   1756,  2613,  3444,  4243,  5000,  5710,  6364,  6957,  7483,
    7937,  8315,  8612,  8827,  8957,  9000,  8957,  8827,  8612,  8315,  7937,
    7483,  6957,  6364,  5710,  5000,  4243,  3444,  2613,  1756,  882,   0,
    -882,  -1756, -2613, -3444, -4243, -5000, -5710, -6364, -6957, -7483, -7937,
    -8315, -8612, -8827, -8957, -9000, -8957, -8827, -8612, -8315, -7937, -7483,
    -6957, -6364, -5710, -5000, -4243, -3444, -2613, -1756, -882,
};
static uint16_t audio_buffer[512 * 2];
static char text_buffer[TEXT_LIMIT + 1];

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
  for (unsigned int frame = 0; frame < 512; frame++) {
    /* Keep this first hardware test quiet to reduce amplifier supply load. */
    uint16_t sample = (uint16_t)(sine_samples[frame % 64] / 4);
    audio_buffer[2 * frame] = sample;
    audio_buffer[2 * frame + 1] = sample;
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
  lv_obj_t *label = lv_label_create(screen);
  lv_obj_set_width(label, lv_pct(100));
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);
  load_test_text();
  lv_label_set_text_static(label, text_buffer);

  printf("__FPU_PRESENT = %d\r\n", __FPU_PRESENT);
}

void app_process(void) {
  /* The blocking transfer also gives LVGL's tick time to advance. */
  lv_timer_handler();
  if (HAL_I2S_Transmit(&hi2s2, audio_buffer, 512 * 2, 100) != HAL_OK) {
    Error_Handler();
  }
}

//not test yet
void  read_MP3file_from_SD(void) {
  DIR directory;
  FILINFO file_info;
  FRESULT result;
  result = f_findfirst(&directory, &file_info, "", "*.mp3");

  if (result == FR_OK && file_info.fname[0] != '\0') {
    printf("Find MP3: %s\r\n", file_info.fname);

    result = f_open(&SDFile, file_info.fname, FA_READ);

    if (result == FR_OK) {
        // TODO
        // Read and decode the MP3 here
        // Then send decoded samples through I2S

        f_close(&SDFile);
    }
}

f_closedir(&directory);
}

//use for 3.5mm output test, dont delete this function first
void pcm5102_output(void) {
  if (HAL_I2S_Transmit(&hi2s2, audio_buffer, 512 * 2, 100) != HAL_OK) {
    Error_Handler();
  }
}
