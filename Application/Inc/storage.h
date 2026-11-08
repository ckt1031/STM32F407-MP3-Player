#ifndef STORAGE_H
#define STORAGE_H

#include "fatfs.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define STORAGE_PAGE_SIZE 6U
#define STORAGE_NAME_SIZE 128U
#define STORAGE_READY_FLAG (1U << 5)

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
void storage_init(void);

/* Check SD card information and return total and free space in KB, filesystem
 * type, and whether the card is failed. */
storage_card_info_t storage_card_info(void);

/* UI task starts one scan at a time and reads the result only after the ready
 * flag. The result remains valid until the UI task requests the next scan. */
bool storage_request(uint32_t page);
const storage_result_t *storage_result(void);
/* Run exclusively in the Storage task. */
void storage_run(void);

#endif
