#include "storage.h"

#include "app_tasks.h"
#include "fatfs.h"
#include <stdio.h>
#include <string.h>

#define STORAGE_SCAN_FLAG (1U << 0)
#define STORAGE_INFO_FLAG (1U << 1)
#define STORAGE_SECTOR_BYTES 512U
#define STORAGE_READ_BYTES (4U * STORAGE_SECTOR_BYTES)

_Static_assert(STORAGE_NAME_SIZE == _MAX_LFN + 1U,
               "Storage filenames must match the FatFs long-name limit");

typedef enum {
  STORAGE_STATE_UNPROBED,
  STORAGE_STATE_AVAILABLE,
  STORAGE_STATE_UNAVAILABLE,
} storage_state_t;

extern SD_HandleTypeDef hsd;

static storage_result_t result;
static storage_card_info_t card_info_result = {0, 0, true, "Unknown"};
static storage_state_t storage_state = STORAGE_STATE_UNPROBED;
static bool card_info_loaded;
static osMutexId_t filesystem_mutex;
static uint32_t requested_page;
static bool requested_last;
/* Only the Audio task uses this stream. SDIO DMA requires aligned main SRAM;
 * reads are copied into the caller's decoder buffer, which may be in CCM. */
static FIL music_file;
static bool music_file_open;
static _Alignas(4) uint8_t music_read_buffer[STORAGE_READ_BYTES];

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
static void storage_check_result(FRESULT result) {
  if (result == FR_DISK_ERR) {
    (void)HAL_SD_Abort(&hsd);
    storage_state = STORAGE_STATE_UNAVAILABLE;
  }
}

bool storage_music_open(const char *filename) {
  char path[sizeof SDPath + sizeof "music/" + STORAGE_NAME_SIZE];
  snprintf(path, sizeof(path), "%smusic/%s", SDPath, filename);
  if (osMutexAcquire(filesystem_mutex, osWaitForever) != osOK) {
    return false;
  }
  FRESULT result = storage_state == STORAGE_STATE_UNAVAILABLE
                       ? FR_NOT_READY
                       : f_open(&music_file, path, FA_READ);
  music_file_open = result == FR_OK;
  storage_check_result(result);
  (void)osMutexRelease(filesystem_mutex);
  if (result != FR_OK) {
    printf("Storage: could not open music file (%d)\r\n", (int)result);
  }
  return music_file_open;
}

uint64_t storage_music_size(void) { return f_size(&music_file); }

bool storage_music_read(uint8_t *data, size_t capacity, size_t *read_size,
                        bool *eof) {
  *read_size = 0U;
  *eof = false;
  if (osMutexAcquire(filesystem_mutex, osWaitForever) != osOK) {
    return false;
  }
  FRESULT result =
      storage_state == STORAGE_STATE_UNAVAILABLE ? FR_NOT_READY : FR_OK;
  while (result == FR_OK && capacity >= STORAGE_SECTOR_BYTES && !*eof) {
    size_t request = capacity;
    if (request > sizeof(music_read_buffer)) {
      request = sizeof(music_read_buffer);
    }
    request -= request % STORAGE_SECTOR_BYTES;
    UINT received = 0U;
    /* request is bounded by the 2048-byte buffer before narrowing to UINT. */
    result = f_read(&music_file, music_read_buffer, (UINT)request, &received);
    if (result == FR_OK) {
      memcpy(data + *read_size, music_read_buffer, received);
      *read_size += received;
      capacity -= received;
      *eof = received < request;
    }
  }
  storage_check_result(result);
  (void)osMutexRelease(filesystem_mutex);
  if (result != FR_OK) {
    printf("Storage: music read failed (%d)\r\n", (int)result);
  }
  return result == FR_OK;
}

bool storage_music_close(void) {
  if (!music_file_open) {
    return true;
  }
  if (osMutexAcquire(filesystem_mutex, osWaitForever) != osOK) {
    return false;
  }
  FRESULT result = f_close(&music_file);
  music_file_open = false;
  storage_check_result(result);
  (void)osMutexRelease(filesystem_mutex);
  if (result != FR_OK) {
    printf("Storage: could not close music file (%d)\r\n", (int)result);
  }
  return result == FR_OK;
}

static const char *storage_filesystem_name(BYTE type) {
  switch (type) {
  case FS_FAT12:
    return "FAT12";
  case FS_FAT16:
    return "FAT16";
  case FS_FAT32:
    return "FAT32";
  case FS_EXFAT:
    return "exFAT";
  default:
    return "Unknown";
  }
}

static void storage_read_card_info(void) {
  if (card_info_loaded || storage_state == STORAGE_STATE_UNAVAILABLE) {
    return;
  }

  storage_card_info_t info = {0, 0, true, "Unknown"};

  FATFS *fs;
  DWORD fre_clust;
  FRESULT res = f_getfree(SDPath, &fre_clust, &fs);

  if (res != FR_OK) {
    printf("Failed to get SD card free space: %d\r\n", (int)res);
    storage_check_result(res);
    card_info_result = info;
    storage_state = STORAGE_STATE_UNAVAILABLE;
    return;
  }

  /* Calculate total sectors and free sectors */
  /* Total and free space in KB (assuming 512-byte sectors) */
  info.total_kb = ((fs->n_fatent - 2) * fs->csize) / 2;
  info.free_kb = (fre_clust * fs->csize) / 2;
  info.failed = false;
  info.filesystem_name = storage_filesystem_name(fs->fs_type);

  card_info_result = info;
  card_info_loaded = true;
  storage_state = STORAGE_STATE_AVAILABLE;
}

bool storage_request(uint32_t page) {
  requested_page = page;
  requested_last = false;
  return (osThreadFlagsSet(StorageHandle, STORAGE_SCAN_FLAG) & osFlagsError) ==
         0U;
}

bool storage_request_last(void) {
  requested_last = true;
  return (osThreadFlagsSet(StorageHandle, STORAGE_SCAN_FLAG) & osFlagsError) ==
         0U;
}

const storage_result_t *storage_result(void) { return &result; }

bool storage_request_info(void) {
  return (osThreadFlagsSet(StorageHandle, STORAGE_INFO_FLAG) & osFlagsError) ==
         0U;
}

const storage_card_info_t *storage_info_result(void) {
  return &card_info_result;
}

typedef void (*storage_file_cb_t)(const char *filename, void *context);

static FRESULT storage_scan(storage_file_cb_t callback, void *context,
                            uint64_t offset, size_t limit) {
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
    // Skip directories and non-MP3 files
    if ((fno.fattrib & AM_DIR) != 0U || !is_filename_mp3(fno.fname)) {
      continue;
    }

    // Ignore macOS hidden files (e.g., ".DS_Store", "._filename")
    if (fno.fname[0] == '.') {
      continue;
    }

    if (offset > 0U) {
      --offset;
      continue;
    }

    callback(fno.fname, context);

    // Stop if we have reached the limit of files to process
    if (limit > 0U && --limit == 0U) {
      break;
    }
  }

  if (res != FR_DISK_ERR) {
    FRESULT close_res = f_closedir(&dir);
    if (res == FR_OK) {
      res = close_res;
    }
  }
  return res;
}

static void storage_add_file(const char *filename, void *context) {
  storage_result_t *page = context;
  if (page->count == STORAGE_PAGE_SIZE) {
    page->has_next = true;
    return;
  }

  size_t length = strlen(filename);
  if (length >= STORAGE_NAME_SIZE) {
    length = STORAGE_NAME_SIZE - 1U;
  }
  memcpy(page->names[page->count], filename, length);
  page->names[page->count][length] = '\0';
  ++page->count;
}

static void storage_add_last_file(const char *filename, void *context) {
  storage_result_t *page = context;
  if (page->count == STORAGE_PAGE_SIZE) {
    page->count = 0U;
    ++page->page;
  }
  storage_add_file(filename, context);
}

static void storage_scan_page(void) {
  result.count = 0;
  result.page = requested_last ? 0U : requested_page;
  result.has_next = false;
  result.error = false;
  result.folder_missing = false;
  result.restart_required = false;
  if (storage_state == STORAGE_STATE_UNAVAILABLE) {
    result.error = true;
    return;
  }
  if (retSD != 0U) {
    result.error = true;
    storage_state = STORAGE_STATE_UNAVAILABLE;
    return;
  }

  uint64_t offset = (uint64_t)requested_page * STORAGE_PAGE_SIZE;
  FRESULT res = requested_last
                    ? storage_scan(storage_add_last_file, &result, 0U, 0U)
                    : storage_scan(storage_add_file, &result, offset,
                                   STORAGE_PAGE_SIZE + 1U);
  result.folder_missing = res == FR_NO_PATH || res == FR_NO_FILE;
  result.error = res != FR_OK;
  storage_state =
      result.error ? STORAGE_STATE_UNAVAILABLE : STORAGE_STATE_AVAILABLE;
  if (res == FR_DISK_ERR) {
    /* The generated SD driver can time out without aborting DMA or draining
     * its completion queue. Stop the transfer and do not reuse the volume.
     */
    result.restart_required = true;
    storage_check_result(res);
  }
}

void storage_run(void) {
  for (;;) {
    uint32_t flags = osThreadFlagsWait(STORAGE_SCAN_FLAG | STORAGE_INFO_FLAG,
                                       osFlagsWaitAny, osWaitForever);
    if ((flags & osFlagsError) == 0U &&
        osMutexAcquire(filesystem_mutex, osWaitForever) == osOK) {
      if ((flags & STORAGE_SCAN_FLAG) != 0U) {
        storage_scan_page();
        (void)osThreadFlagsSet(UserInterfaceHandle, STORAGE_READY_FLAG);
      }
      if ((flags & STORAGE_INFO_FLAG) != 0U) {
        storage_read_card_info();
        (void)osThreadFlagsSet(UserInterfaceHandle, STORAGE_INFO_READY_FLAG);
      }
      (void)osMutexRelease(filesystem_mutex);
    }
  }
}
