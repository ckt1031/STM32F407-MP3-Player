#ifndef STORAGE_H
#define STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define STORAGE_PAGE_SIZE 4U
#define STORAGE_NAME_SIZE 256U
#define STORAGE_READY_FLAG (1U << 5)
#define STORAGE_INFO_READY_FLAG (1U << 6)

typedef struct {
  char names[STORAGE_PAGE_SIZE][STORAGE_NAME_SIZE];
  size_t count;
  uint32_t page;
  bool has_next;
  bool error;
  bool folder_missing;
  bool restart_required;
} storage_result_t;

typedef struct {
  uint32_t total_kb;
  uint32_t free_kb;
  bool failed;
  const char *filesystem_name; /* Static label owned by storage. */
} storage_card_info_t;

/* Register the filesystem before the UI requests its first scan. */
bool storage_init(void);

/* One music stream, called exclusively by the Audio task. Storage owns the
 * file and SD DMA buffer. Pass a base filename from the library, close before
 * opening another, and retain no file handles outside storage.c. */
bool storage_music_open(const char *filename);
/* Size in bytes of the stream just opened by the Audio task. */
uint64_t storage_music_size(void);
/* Fill available capacity in whole 512-byte sectors, using requests of up to
 * four sectors. The final read may be shorter at EOF. The destination is
 * borrowed only during this call and may be in CCM or unaligned. A capacity
 * below one sector reads nothing and does not indicate EOF. On failure,
 * discard any partially returned data and close the stream. */
bool storage_music_read(uint8_t *data, size_t capacity, size_t *read_size,
                        bool *eof);
/* Succeeds when no music file is open. */
bool storage_music_close(void);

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
/* Scan to the final page; result.page identifies it. */
bool storage_request_last(void);
const storage_result_t *storage_result(void);
/* Run exclusively in the Storage task. */
void storage_run(void);

#endif
