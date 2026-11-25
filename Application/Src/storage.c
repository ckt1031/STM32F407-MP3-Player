#include "storage.h"

#include "app_tasks.h"
#include "fatfs.h"
#include <stdio.h>
#include <string.h>

#define STORAGE_SCAN_FLAG (1U << 0)
#define STORAGE_LAST_PAGE UINT32_MAX
#define STORAGE_SECTOR_BYTES 512U
#define STORAGE_READ_BYTES (4U * STORAGE_SECTOR_BYTES)
#define STORAGE_SEEK_MAP_ENTRIES 64U

_Static_assert(STORAGE_NAME_SIZE == _MAX_LFN + 1U,
               "Storage filenames must match the FatFs long-name limit");

extern SD_HandleTypeDef hsd;

static storage_result_t scan_result;
static bool filesystem_unavailable;
static osMutexId_t filesystem_mutex;
static uint32_t requested_page;
/* Only the Audio task uses this stream. SDIO DMA requires aligned main SRAM;
 * reads are copied into the caller's decoder buffer, which may be in CCM. */
static FIL music_file;
static bool music_file_open;
static _Alignas(4) uint8_t music_read_buffer[STORAGE_READ_BYTES];
#if _USE_FASTSEEK
static DWORD music_seek_map[STORAGE_SEEK_MAP_ENTRIES];
#endif

/**
 * Check if a filename ends with ".mp3" (case-sensitive).
 * This is used to filter the files in the music library to only include MP3
 * files.
 */
static bool is_filename_mp3(const char *const filename) {
  size_t len = strlen(filename);
  return len >= 4 && memcmp(filename + len - 4, ".mp3", 4) == 0;
}

bool storage_init(void) {
  const osMutexAttr_t attributes = {.attr_bits = osMutexPrioInherit};
  filesystem_mutex = osMutexNew(&attributes);
  if (filesystem_mutex == NULL) {
    return false;
  }
  // Registers filesystem, does not access SD card yet
  // opt = 0 means Register now, mount lazily on first file operation
  // opt = 1 means Register and mount now, fail if mount fails
  FRESULT res = f_mount(&SDFatFS, SDPath, 0);

  if (res != FR_OK) {
    printf("Failed to mount SD card: %d\r\n", (int)res);
    return false;
  }
  return true;
}

/* Called while holding filesystem_mutex. The generated SD driver does not
 * abort a timed-out DMA read. Abort before releasing ownership, then forbid
 * further card access until restart so stale SD tokens cannot be reused. */
static void storage_check_result(FRESULT operation_result) {
  if (operation_result == FR_DISK_ERR) {
    (void)HAL_SD_Abort(&hsd);
    filesystem_unavailable = true;
  }
}

/* Build the optional cluster map used by f_lseek(). Failure leaves the file on
 * FatFs's normal seek path rather than rejecting playback. */
static void storage_music_prepare_seek(void) {
#if _USE_FASTSEEK
  music_seek_map[0] = STORAGE_SEEK_MAP_ENTRIES;
  music_file.cltbl = music_seek_map;
  const FRESULT map_result = f_lseek(&music_file, CREATE_LINKMAP);
  if (map_result != FR_OK) {
    music_file.cltbl = NULL;
    printf("Storage: could not build music seek map (%d)\r\n",
           (int)map_result);
  }
#endif
}

bool storage_music_open(const char *filename) {
  char path[sizeof SDPath + sizeof "music/" + STORAGE_NAME_SIZE];
  snprintf(path, sizeof(path), "%smusic/%s", SDPath, filename);
  if (osMutexAcquire(filesystem_mutex, osWaitForever) != osOK) {
    return false;
  }
  FRESULT open_result = filesystem_unavailable
                            ? FR_NOT_READY
                            : f_open(&music_file, path, FA_READ);
  music_file_open = open_result == FR_OK;
  if (music_file_open) {
    storage_music_prepare_seek();
  }
  storage_check_result(open_result);
  (void)osMutexRelease(filesystem_mutex);
  if (open_result != FR_OK) {
    printf("Storage: could not open music file (%d)\r\n", (int)open_result);
  }
  return music_file_open;
}

uint64_t storage_music_size(void) { return f_size(&music_file); }

bool storage_music_seek(uint64_t offset) {
  if (osMutexAcquire(filesystem_mutex, osWaitForever) != osOK) {
    return false;
  }
  FRESULT seek_result =
      filesystem_unavailable ? FR_NOT_READY : f_lseek(&music_file, offset);
  storage_check_result(seek_result);
  (void)osMutexRelease(filesystem_mutex);
  if (seek_result != FR_OK) {
    printf("Storage: music seek failed (%d)\r\n", (int)seek_result);
  }
  return seek_result == FR_OK;
}

bool storage_music_read(uint8_t *data, size_t capacity, size_t *read_size,
                        bool *eof) {
  *read_size = 0U;
  *eof = false;
  if (osMutexAcquire(filesystem_mutex, osWaitForever) != osOK) {
    return false;
  }
  FRESULT read_result = filesystem_unavailable ? FR_NOT_READY : FR_OK;
  while (read_result == FR_OK && capacity >= STORAGE_SECTOR_BYTES && !*eof) {
    size_t request = capacity;
    if (request > sizeof(music_read_buffer)) {
      request = sizeof(music_read_buffer);
    }
    request -= request % STORAGE_SECTOR_BYTES;
    UINT received = 0U;
    /* request is bounded by the 2048-byte buffer before narrowing to UINT. */
    read_result =
        f_read(&music_file, music_read_buffer, (UINT)request, &received);
    if (read_result == FR_OK) {
      memcpy(data + *read_size, music_read_buffer, received);
      *read_size += received;
      capacity -= received;
      *eof = received < request;
    }
  }
  storage_check_result(read_result);
  (void)osMutexRelease(filesystem_mutex);
  if (read_result != FR_OK) {
    printf("Storage: music read failed (%d)\r\n", (int)read_result);
  }
  return read_result == FR_OK;
}

bool storage_music_close(void) {
  if (!music_file_open) {
    return true;
  }
  if (osMutexAcquire(filesystem_mutex, osWaitForever) != osOK) {
    return false;
  }
  FRESULT close_result = f_close(&music_file);
  music_file_open = false;
  storage_check_result(close_result);
  (void)osMutexRelease(filesystem_mutex);
  if (close_result != FR_OK) {
    printf("Storage: could not close music file (%d)\r\n", (int)close_result);
  }
  return close_result == FR_OK;
}

bool storage_request(uint32_t page) {
  requested_page = page;
  return (osThreadFlagsSet(StorageHandle, STORAGE_SCAN_FLAG) & osFlagsError) ==
         0U;
}

bool storage_request_last(void) { return storage_request(STORAGE_LAST_PAGE); }

const storage_result_t *storage_result(void) { return &scan_result; }

static FRESULT storage_scan(uint64_t offset, bool last_page) {
  DIR dir;
  FILINFO fno;

  /* FATFS_LinkDriver supplies a drive prefix such as "0:/". */
  char music_path[sizeof SDPath + sizeof "music" - 1U];
  snprintf(music_path, sizeof music_path, "%smusic", SDPath);
  FRESULT res = f_opendir(&dir, music_path);

  if (res != FR_OK) {
    return res;
  }

  while ((res = f_readdir(&dir, &fno)) == FR_OK && fno.fname[0] != '\0') {
    if ((fno.fattrib & AM_DIR) != 0U || fno.fname[0] == '.' ||
        !is_filename_mp3(fno.fname)) {
      continue;
    }

    if (offset > 0U) {
      --offset;
      continue;
    }

    if (scan_result.count == STORAGE_PAGE_SIZE) {
      if (!last_page) {
        scan_result.has_next = true;
        break;
      }
      scan_result.count = 0U;
      ++scan_result.page;
    }
    strcpy(scan_result.names[scan_result.count], fno.fname);
    ++scan_result.count;
  }

  if (res != FR_DISK_ERR) {
    FRESULT close_res = f_closedir(&dir);
    if (res == FR_OK) {
      res = close_res;
    }
  }
  return res;
}

static void storage_scan_page(void) {
  bool last_page = requested_page == STORAGE_LAST_PAGE;
  scan_result.count = 0;
  scan_result.page = last_page ? 0U : requested_page;
  scan_result.has_next = false;
  scan_result.error = false;
  scan_result.folder_missing = false;
  scan_result.restart_required = false;
  if (filesystem_unavailable || retSD != 0U) {
    scan_result.error = true;
    scan_result.restart_required = true;
    filesystem_unavailable = true;
    return;
  }

  uint64_t offset = (uint64_t)scan_result.page * STORAGE_PAGE_SIZE;
  FRESULT res = storage_scan(offset, last_page);
  scan_result.folder_missing = res == FR_NO_PATH || res == FR_NO_FILE;
  scan_result.error = res != FR_OK;
  scan_result.restart_required = res == FR_DISK_ERR;
  storage_check_result(res);
}

void storage_run(void) {
  for (;;) {
    uint32_t flags =
        osThreadFlagsWait(STORAGE_SCAN_FLAG, osFlagsWaitAny, osWaitForever);
    if ((flags & osFlagsError) == 0U &&
        osMutexAcquire(filesystem_mutex, osWaitForever) == osOK) {
      storage_scan_page();
      (void)osThreadFlagsSet(UserInterfaceHandle, STORAGE_READY_FLAG);
      (void)osMutexRelease(filesystem_mutex);
    }
  }
}
