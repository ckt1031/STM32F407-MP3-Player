#include "stm32f4xx_hal.h"
#include "usbd_cdc_if.h"
#include <errno.h>
#include <stdint.h>
#include <string.h>

#define CONSOLE_BUFFER_SIZE 256U
#define CONSOLE_UART_TIMEOUT_MS 100U

extern USBD_HandleTypeDef hUsbDeviceFS;
extern UART_HandleTypeDef huart4;

/* CDC uses this buffer until the transfer completes. */
static uint8_t console_buffer[CONSOLE_BUFFER_SIZE];

/* Call from task context with interrupts enabled, or before scheduler startup.
 */
int _write(int file, char *ptr, int len) {
  (void)file;

  if (len < 0) {
    errno = EINVAL;
    return -1;
  }
  if (len == 0) {
    return 0;
  }
  if (ptr == NULL) {
    errno = EFAULT;
    return -1;
  }

  uint16_t size = len > (int)sizeof(console_buffer)
                      ? (uint16_t)sizeof(console_buffer)
                      : (uint16_t)len;
  uint8_t status = USBD_FAIL;
  int error = ENOTCONN;

  /* USB callbacks can change class data or finish a transfer at any time. */
  uint32_t interrupt_mask = __get_PRIMASK();
  __disable_irq();
  if (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED &&
      hUsbDeviceFS.pClassData != NULL) {
    USBD_CDC_HandleTypeDef *cdc = hUsbDeviceFS.pClassData;
    if (cdc->TxState == 0U) {
      memcpy(console_buffer, ptr, size);
      status = CDC_Transmit_FS(console_buffer, size);
      error = EIO;
    } else {
      error = EAGAIN;
    }
  }
  __set_PRIMASK(interrupt_mask);

  HAL_StatusTypeDef uart_status = HAL_UART_Transmit(
      &huart4, (const uint8_t *)ptr, size, CONSOLE_UART_TIMEOUT_MS);

  /* Either output can work independently of the other. */
  if (status == USBD_OK || uart_status == HAL_OK) {
    return (int)size;
  }
  if (uart_status == HAL_TIMEOUT) {
    error = ETIMEDOUT;
  } else if (uart_status == HAL_BUSY) {
    error = EAGAIN;
  } else if (uart_status == HAL_ERROR) {
    error = EIO;
  }
  errno = error;
  return -1;
}
