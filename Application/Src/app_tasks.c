#include "app_tasks.h"
#include "audio/audio.h"

#include "ble/ble_host.h"
#include "ble/ble_player.h"
#include "console.h"
#include "display/ili9341.h"
#include "display/spi1_bus.h"
#include "display/xpt2046.h"
#include "gpio/gpio_buttons.h"
#include "gpio/gpio_rotatary_enc.h"
#include "main.h"
#include "storage.h"
#include "ui/native_ui.h"

osThreadId_t UserInterfaceHandle;
osThreadId_t StorageHandle;

static void app_ui_task(void *argument) {
  (void)argument;

  if (spi1_bus_init() != HAL_OK || ili9341_init() != HAL_OK) {
    Error_Handler();
  }
  xpt2046_init();

  if (gpio_rotatary_enc_init() != HAL_OK) {
    Error_Handler();
  }
  native_ui_run();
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
      !ble_player_init() || !ble_host_debug_init()) {
    Error_Handler();
  }

  static const osThreadAttr_t ui_attributes = {
      .name = "UserInterface",
      /* Native drawing, text formatting, and music navigation share this
       * stack. */
      .stack_size = 4096,
      .priority = osPriorityNormal,
  };
  static const osThreadAttr_t input_attributes = {
      .name = "Input",
      .stack_size = 1024,
      .priority = osPriorityNormal,
  };
  static const osThreadAttr_t storage_attributes = {
      .name = "Storage",
      .stack_size = 4096,
      .priority = osPriorityAboveNormal,
  };
  static const osThreadAttr_t audio_attributes = {
      .name = "Audio",
      .stack_size = 24576,
      .priority = osPriorityHigh,
  };
  static const osThreadAttr_t ble_attributes = {
      .name = "BLE",
      /* BTstack run loop, GATT database setup, and ATT callbacks. */
      .stack_size = 6144,
      .priority = osPriorityAboveNormal,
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
