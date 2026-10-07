#include "ui_status.h"

#include "cmsis_os2.h"
#include "lcd.h"
#include <stdint.h>

extern osMessageQueueId_t UserInterfaceQueueHandle;

enum { UI_STATUS_FAILED = 0U, UI_STATUS_OK = 1U };

void ui_post_esp_connection_status(bool connected) {
  uint16_t status = connected ? UI_STATUS_OK : UI_STATUS_FAILED;
  if (UserInterfaceQueueHandle != NULL) {
    (void)osMessageQueuePut(UserInterfaceQueueHandle, &status, 0U, 0U);
  }
}

void ui_process_messages(void) {
  uint16_t status;
  bool have_status = false;

  if (UserInterfaceQueueHandle == NULL) {
    return;
  }

  /* Apply only the newest queued status if several checks arrived at once. */
  while (osMessageQueueGet(UserInterfaceQueueHandle, &status, NULL, 0U) ==
         osOK) {
    have_status = true;
  }

  if (have_status) {
    lcd_set_esp_connection_status(status == UI_STATUS_OK);
  }
}
