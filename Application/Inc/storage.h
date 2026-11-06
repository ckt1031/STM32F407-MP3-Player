#ifndef STORAGE_H
#define STORAGE_H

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

/* Register the filesystem before the UI requests its first scan. */
void storage_init(void);

/* UI task starts one scan at a time and reads the result only after the ready
 * flag. The result remains valid until the UI task requests the next scan. */
bool storage_request(uint32_t page);
const storage_result_t *storage_result(void);
/* Run exclusively in the Storage task. */
void storage_run(void);

#endif
