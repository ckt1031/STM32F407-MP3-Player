#include "cmsis_os.h"
#include "stm32f4xx_hal.h"
#include "usbd_cdc_if.h"
#include <errno.h>
#include <stdint.h>
#include <string.h>

#define CONSOLE_UART_TIMEOUT_MS 100U

extern USBD_HandleTypeDef hUsbDeviceFS;
extern UART_HandleTypeDef huart4;

int _write(int file, char *ptr, int len) {
  // Prevent zero-length processing loops
  if (len <= 0)
    return 0;

  uint8_t usb_status = USBD_FAIL;

  // Attempt USB CDC Transmission if configured
  if (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED) {
    uint32_t start_tick = osKernelGetTickCount();
    const uint32_t timeout_ms = 100;

    // Capture the status return of the transmit call
    while ((usb_status = CDC_Transmit_FS((uint8_t *)ptr, len)) == USBD_BUSY) {
      osDelay(1);

      if ((osKernelGetTickCount() - start_tick) > timeout_ms) {
        break; // USB choked or timed out
      }
    }
  }

  HAL_StatusTypeDef uart_status = HAL_UART_Transmit(
      &huart4, (const uint8_t *)ptr, len, CONSOLE_UART_TIMEOUT_MS);

  // Clear tracking logic: If either hardware path succeeded, tell printf it's a
  // success
  if (usb_status == USBD_OK || uart_status == HAL_OK) {
    return len;
  }

  // Total hardware failure fallback
  errno = EIO;
  return -1;
}
