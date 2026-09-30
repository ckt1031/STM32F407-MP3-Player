#include "storage.h"

#include <stdio.h>

#include "fatfs.h"
#include "main.h"

extern SD_HandleTypeDef hsd;

void storage_load_test_text(char *buffer, size_t buffer_size) {
  const char *stage = "mount";
  FRESULT result = f_mount(&SDFatFS, SDPath, 1);
  if (result == FR_OK) {
    stage = "open";
    result = f_open(&SDFile, "test.txt", FA_READ);
    if (result == FR_OK) {
      UINT bytes_read = 0;
      stage = "read";
      result = f_read(&SDFile, buffer, buffer_size - 1U, &bytes_read);
      FRESULT close_result = f_close(&SDFile);
      if (result == FR_OK) {
        result = close_result;
        stage = "close";
      }
      if (result == FR_OK) {
        buffer[bytes_read] = '\0';
        return;
      }
    }
  }

  if (result == FR_NOT_READY) {
    snprintf(buffer, buffer_size, "Please plug SD card");
    printf("Please plug SD card\r\n");
    return;
  }

  snprintf(buffer, buffer_size, "SD %s: FatFs %d, HAL %08lx", stage, result,
           (unsigned long)hsd.ErrorCode);
  printf("SD %s: FatFs %d, HAL %08lx\r\n", stage, result,
         (unsigned long)hsd.ErrorCode);
}
