#include "console.h"

#include "FreeRTOS.h"
#include "cmsis_os2.h"
#include "semphr.h"
#include "stm32f4xx_hal.h"
#include "usbd_cdc_if.h"

#include <stdint.h>
#include <string.h>

#define CONSOLE_CHUNK_SIZE 128U

extern UART_HandleTypeDef huart4;
extern USBD_HandleTypeDef hUsbDeviceFS;

static StaticSemaphore_t mutex_storage;
static osMutexId_t console_mutex;
static uint8_t uart_buffer[CONSOLE_CHUNK_SIZE];
static uint8_t usb_buffer[CONSOLE_CHUNK_SIZE];

bool console_init(void) {
  static const osMutexAttr_t attributes = {
      .cb_mem = &mutex_storage,
      .cb_size = sizeof(mutex_storage),
  };
  console_mutex = osMutexNew(&attributes);
  return console_mutex != NULL;
}

static bool console_write_usb(const char *data, uint16_t size) {
  bool sent = false;

  /* USB reset and CDC completion run in OTG_FS_IRQn. Keep the class state
   * stable while checking it, copying the buffer, and starting the transfer. */
  int32_t lock = osKernelLock();
  if (lock < 0) {
    return false;
  }
  uint32_t irq_enabled = NVIC_GetEnableIRQ(OTG_FS_IRQn);
  NVIC_DisableIRQ(OTG_FS_IRQn);

  USBD_CDC_HandleTypeDef *cdc = hUsbDeviceFS.pClassData;
  if (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED && cdc != NULL &&
      cdc->TxState == 0U) {
    memcpy(usb_buffer, data, size);
    sent = CDC_Transmit_FS(usb_buffer, size) == USBD_OK;
  }

  if (irq_enabled != 0U) {
    NVIC_EnableIRQ(OTG_FS_IRQn);
  }
  (void)osKernelRestoreLock(lock);
  return sent;
}

int _write(int file, char *ptr, int len) {
  (void)file;

  if (len == 0) {
    return 0;
  }

  if (console_mutex == NULL || osMutexAcquire(console_mutex, 0U) != osOK) {
    return -1;
  }

  uint16_t size =
      (uint16_t)((size_t)len < CONSOLE_CHUNK_SIZE ? (size_t)len
                                                  : CONSOLE_CHUNK_SIZE);
  bool sent = console_write_usb(ptr, size);

  /* HAL leaves gState busy until its IRQ has finished reading uart_buffer. */
  if (huart4.gState == HAL_UART_STATE_READY) {
    memcpy(uart_buffer, ptr, size);
    sent = (HAL_UART_Transmit_IT(&huart4, uart_buffer, size) == HAL_OK) || sent;
  }

  (void)osMutexRelease(console_mutex);
  return sent ? (int)size : -1;
}
