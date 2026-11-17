#include "app_tasks.h"
#include "audio/audio.h"

#include "ble/ble_link.h"
#include "ble/ble_player.h"
#include "console.h"
#include "gpio/gpio_buttons.h"
#ifdef APP_UI_SELFTEST
#include "display/ili9341.h"
#include "display/spi1_bus.h"
#include "display/xpt2046.h"
#include "ui/display_selftest.h"
#else
#include "gpio/gpio_rotatary_enc.h"
#include "gui/gui.h"
#endif
#include "main.h"
#include "storage.h"

osThreadId_t UserInterfaceHandle;
osThreadId_t StorageHandle;

static void app_ui_task(void *argument) {
  (void)argument;

#ifdef APP_UI_SELFTEST
  if (spi1_bus_init() != HAL_OK || ili9341_init() != HAL_OK) {
    Error_Handler();
  }
  xpt2046_init();
  display_selftest_run();
#else
  // Initialize the rotary encoder GPIOs.
  // This must be done before initializing the GUI, as the GUI will read the
  // encoder state during initialization.
  if (gpio_rotatary_enc_init() != HAL_OK) {
    Error_Handler();
  }

  gui_init();

  for (;;) {
    gui_loop();
  }
#endif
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
#ifdef APP_UI_SELFTEST
      .stack_size = 2048,
#else
      /* LVGL touch, text and drawing calls share this stack. The ARM UI
       * exercise used about 3.5 KiB before real peripheral/RTOS overhead. */
      .stack_size = 8192,
#endif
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
  static const osThreadAttr_t esp32_attributes = {
      .name = "ESP32",
      .stack_size = 4096,
      .priority = osPriorityAboveNormal,
  };

  /* Keep tasks from running until their shared handles have been assigned. */
  int32_t lock = osKernelLock();
  if (lock < 0) {
    Error_Handler();
  }

  UserInterfaceHandle = osThreadNew(app_ui_task, NULL, &ui_attributes);
  osThreadId_t input =
      osThreadNew(gpio_buttons_run, UserInterfaceHandle, &input_attributes);
  gpio_buttons_set_task(input);
  StorageHandle = osThreadNew(app_storage_task, NULL, &storage_attributes);
  osThreadId_t audio = osThreadNew(app_audio_task, NULL, &audio_attributes);
  osThreadId_t esp32 = osThreadNew(ble_link_task, NULL, &esp32_attributes);

  if (UserInterfaceHandle == NULL || StorageHandle == NULL || audio == NULL ||
      esp32 == NULL || input == NULL) {
    Error_Handler();
  }
  if (osKernelRestoreLock(lock) < 0) {
    Error_Handler();
  }
}
