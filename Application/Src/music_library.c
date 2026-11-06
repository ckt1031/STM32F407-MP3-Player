#include "music_library.h"

#include "cmsis_os2.h"
#include "fatfs.h"
#include <string.h>

#define MUSIC_LIBRARY_SCAN_FLAG (1U << 0)

extern osThreadId_t StorageHandle;
extern osThreadId_t UserInterfaceHandle;
extern SD_HandleTypeDef hsd;

static music_library_result_t result;
static bool disk_failed;
static uint32_t requested_page;

static bool music_library_is_mp3(const char *name) {
  size_t length = strlen(name);
  if (length < 4U || (name[0] == '.' && name[1] == '_') ||
      name[length - 4U] != '.') {
    return false;
  }
  char m = name[length - 3U];
  char p = name[length - 2U];
  return (m == 'm' || m == 'M') && (p == 'p' || p == 'P') &&
         name[length - 1U] == '3';
}

bool music_library_request(uint32_t page) {
  requested_page = page;
  return (osThreadFlagsSet(StorageHandle, MUSIC_LIBRARY_SCAN_FLAG) &
          osFlagsError) == 0U;
}

const music_library_result_t *music_library_result(void) { return &result; }

static void music_library_scan(void) {
  DIR dir;
  FILINFO info;
  uint64_t skip = (uint64_t)requested_page * MUSIC_LIBRARY_PAGE_SIZE;
  result.count = 0;
  result.has_next = false;
  result.error = false;
  result.folder_missing = false;
  result.restart_required = disk_failed;
  if (disk_failed) {
    result.error = true;
    return;
  }
  if (retSD != 0U) {
    result.error = true;
    return;
  }

  /* FATFS_LinkDriver supplies a drive prefix such as "0:/". */
  char music_path[sizeof SDPath + sizeof "music" - 1U];
  memcpy(music_path, SDPath, sizeof SDPath - 1U);
  memcpy(music_path + sizeof SDPath - 1U, "music", sizeof "music");

  FRESULT status = f_mount(&SDFatFS, SDPath, 1);
  if (status == FR_OK) {
    status = f_opendir(&dir, music_path);
    result.folder_missing = status == FR_NO_PATH || status == FR_NO_FILE;
    if (status == FR_OK) {
      while ((status = f_readdir(&dir, &info)) == FR_OK && info.fname[0]) {
        if ((info.fattrib & AM_DIR) != 0U ||
            !music_library_is_mp3(info.fname)) {
          continue;
        }
        if (skip > 0U) {
          --skip;
          continue;
        }
        if (result.count == MUSIC_LIBRARY_PAGE_SIZE) {
          result.has_next = true;
          break;
        }
        size_t length = strlen(info.fname);
        if (length >= MUSIC_LIBRARY_NAME_SIZE) {
          length = MUSIC_LIBRARY_NAME_SIZE - 1U;
        }
        memcpy(result.names[result.count], info.fname, length);
        result.names[result.count][length] = '\0';
        ++result.count;
      }
      if (status != FR_DISK_ERR) {
        FRESULT close_status = f_closedir(&dir);
        if (status == FR_OK) {
          status = close_status;
        }
      }
    }
  }
  result.error = status != FR_OK;
  if (status == FR_DISK_ERR) {
    /* The generated SD driver can time out without aborting DMA or draining
     * its completion queue. Stop the transfer and do not reuse the volume. */
    disk_failed = true;
    result.restart_required = true;
    (void)HAL_SD_Abort(&hsd);
    return;
  }
  (void)f_mount(NULL, SDPath, 0);
}

void music_library_run(void) {
  for (;;) {
    uint32_t flags = osThreadFlagsWait(MUSIC_LIBRARY_SCAN_FLAG, osFlagsWaitAny,
                                       osWaitForever);
    if ((flags & osFlagsError) == 0U) {
      music_library_scan();
      (void)osThreadFlagsSet(UserInterfaceHandle, MUSIC_LIBRARY_READY_FLAG);
    }
  }
}
