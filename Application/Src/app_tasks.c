#include "app_tasks.h"
#include "app_util.h"
#include "audio/audio.h"

#include "ble/ble_host.h"
#include "ble/ble_player.h"
#include "console.h"
#include "display/ili9341.h"
#include "display/spi1_bus.h"
#include "display/xpt2046.h"
#include "gpio/gpio_buttons.h"
#include "gpio/gpio_rotary_enc.h"
#include "main.h"
#include "storage.h"
#include "ui/music.h"
#include "ui/screen.h"

#define UI_WAKE_FLAGS                                                          \
  (GPIO_BUTTONS_FLAGS | GPIO_BUTTON_SPEED_LONG | GPIO_ROTARY_ENC_FLAG |        \
   STORAGE_READY_FLAG | TOUCH_IRQ_FLAG)

#ifndef CONTROL_TASK_PRIORITY
#define CONTROL_TASK_PRIORITY osPriorityNormal
#endif
#ifndef STORAGE_TASK_PRIORITY
#define STORAGE_TASK_PRIORITY osPriorityAboveNormal
#endif
#ifndef AUDIO_TASK_PRIORITY
#define AUDIO_TASK_PRIORITY osPriorityHigh
#endif
#ifndef BLE_TASK_PRIORITY
#define BLE_TASK_PRIORITY osPriorityAboveNormal
#endif

osThreadId_t UserInterfaceHandle;
osThreadId_t StorageHandle;

static void app_ui_task(void *argument) {
  (void)argument;

  if (spi1_bus_init() != HAL_OK || ili9341_init() != HAL_OK) {
    Error_Handler();
  }
  xpt2046_init();

  if (gpio_rotary_enc_init() != HAL_OK) {
    Error_Handler();
  }

  xpt2046_sample_t sample = {0};
  bool touch_was_down = false;

  gpio_rotary_enc_snapshot();
  music_open();

  /* Input flags wake the UI task; the timeout also polls touch. All screen
   * drawing and touch SPI activity stay in this task. */
  for (;;) {
    uint32_t flags = osThreadFlagsWait(UI_WAKE_FLAGS, osFlagsWaitAny,
                                       APP_MS_TO_TICKS(UI_TOUCH_PERIOD_MS));
    if ((flags & osFlagsError) != 0U) {
      flags = 0U;
    }

    if (xpt2046_poll(&sample) != HAL_OK) {
      Error_Handler();
    }
    ui_input_t input = {
        .play = (flags & GPIO_BUTTON_PLAY) != 0U,
        .previous = (flags & GPIO_BUTTON_PREV) != 0U,
        .next = (flags & GPIO_BUTTON_NEXT) != 0U,
        .speed = (flags & GPIO_BUTTON_SPEED) != 0U,
        .speaker_toggle = (flags & GPIO_BUTTON_SPEED_LONG) != 0U,
        .storage_ready = (flags & STORAGE_READY_FLAG) != 0U,
        .encoder_delta = (flags & GPIO_ROTARY_ENC_FLAG) != 0U
                             ? gpio_rotary_enc_read_delta()
                             : 0,
        .touch_x = sample.x,
        .touch_y = sample.y,
        .touch_pressed = sample.pressed && !touch_was_down,
        .touch_active = sample.pressed,
    };
    touch_was_down = sample.pressed;
    music_handle_controls(&input);
    music_service();
    ui_dispatch_input(&input);
  }
}

static void app_storage_task(void *argument) {
  (void)argument;
  storage_run();
}

static void app_audio_task(void *argument) {
  (void)argument;
  audio_run();
}

void app_tasks_start(void) {
  if (!console_init() || !storage_init() || !audio_init() ||
      !ble_player_init()) {
    Error_Handler();
  }

  static const osThreadAttr_t ui_attributes = {
      .name = "UserInterface",
      /* Drawing, text formatting, and music navigation share this stack. */
      .stack_size = 4096,
      .priority = CONTROL_TASK_PRIORITY,
  };
  static const osThreadAttr_t input_attributes = {
      .name = "Input",
      .stack_size = 1024,
      .priority = CONTROL_TASK_PRIORITY,
  };
  static const osThreadAttr_t storage_attributes = {
      .name = "Storage",
      .stack_size = 4096,
      .priority = STORAGE_TASK_PRIORITY,
  };
  static const osThreadAttr_t audio_attributes = {
      .name = "Audio",
      .stack_size = 24576,
      .priority = AUDIO_TASK_PRIORITY,
  };
  static const osThreadAttr_t ble_attributes = {
      .name = "BLE",
      /* BTstack run loop, GATT database setup, and ATT callbacks. */
      .stack_size = 6144,
      .priority = BLE_TASK_PRIORITY,
  };

  /* Keep tasks from running until their shared handles have been assigned. */
  int32_t lock = osKernelLock();
  if (lock < 0) {
    Error_Handler();
  }

  UserInterfaceHandle = osThreadNew(app_ui_task, NULL, &ui_attributes);
  xpt2046_set_task(UserInterfaceHandle);
  osThreadId_t input =
      osThreadNew(gpio_buttons_run, UserInterfaceHandle, &input_attributes);
  gpio_buttons_set_task(input);
  StorageHandle = osThreadNew(app_storage_task, NULL, &storage_attributes);
  osThreadId_t audio = osThreadNew(app_audio_task, NULL, &audio_attributes);
  osThreadId_t ble = osThreadNew(ble_host_task, NULL, &ble_attributes);

  if (UserInterfaceHandle == NULL || StorageHandle == NULL || audio == NULL ||
      ble == NULL || input == NULL) {
    Error_Handler();
  }
  if (osKernelRestoreLock(lock) < 0) {
    Error_Handler();
  }
}
