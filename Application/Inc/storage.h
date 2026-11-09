#ifndef STORAGE_H
#define STORAGE_H

#include "fatfs.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define STORAGE_PAGE_SIZE 6U
#define STORAGE_NAME_SIZE (_MAX_LFN + 1U)
#define STORAGE_READY_FLAG (1U << 5)
#define STORAGE_INFO_READY_FLAG (1U << 6)

typedef struct {
  char names[STORAGE_PAGE_SIZE][STORAGE_NAME_SIZE];
  size_t count;
  bool has_next;
  bool error;
  bool folder_missing;
  bool restart_required;
} storage_result_t;

typedef struct {
  uint32_t total_kb;
  uint32_t free_kb;
  bool failed;
  BYTE fs_type;
} storage_card_info_t;

/* Register the filesystem before the UI requests its first scan. */
bool storage_init(void);

/* Audio task owns its FIL. These operations serialize with library scans and
 * card-error cleanup. Reads must use a word-aligned buffer in main SRAM. */
FRESULT storage_file_open(FIL *file, const char *path);
FRESULT storage_file_read(FIL *file, void *buffer, UINT size, UINT *read_size);
FRESULT storage_file_close(FIL *file);

/* The first request determines card availability. Later information requests
 * are ignored after a successful read; all storage requests are ignored after
 * an SD failure. The UI task reads the result only after
 * STORAGE_INFO_READY_FLAG. */
bool storage_request_info(void);
const storage_card_info_t *storage_info_result(void);

/* UI task starts one scan at a time and reads the result only after the ready
 * flag. The result remains valid until the UI task requests the next scan.
 * Scanning is ignored after an SD failure and requires a restart to retry. */
bool storage_request(uint32_t page);
const storage_result_t *storage_result(void);
/* Run exclusively in the Storage task. */
void storage_run(void);

#endif
