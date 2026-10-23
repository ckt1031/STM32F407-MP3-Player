#include "stm32f4xx_hal.h"
#include <errno.h>
#include <stdint.h>

#define CONSOLE_TX_TIMEOUT_MS 100U

extern UART_HandleTypeDef huart4;

/* Newlib stdout/stderr hook. Use in task context or before scheduler startup,
   with interrupts enabled so the HAL timeout tick can advance. */
int _write(int file, char *ptr, int len) {
  (void)file;

  if (len < 0 || len > UINT16_MAX) {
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

  HAL_StatusTypeDef status = HAL_UART_Transmit(
      &huart4, (const uint8_t *)ptr, (uint16_t)len, CONSOLE_TX_TIMEOUT_MS);
  if (status == HAL_OK) {
    return len;
  }
  if (status == HAL_TIMEOUT) {
    errno = ETIMEDOUT;
  } else if (status == HAL_BUSY) {
    errno = EBUSY;
  } else {
    errno = EIO;
  }
  return -1;
}
