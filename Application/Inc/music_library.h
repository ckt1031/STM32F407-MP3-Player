#ifndef MUSIC_LIBRARY_H
#define MUSIC_LIBRARY_H

#include <stdbool.h>
#include <stddef.h>

#define MUSIC_LIBRARY_MAX_TRACKS 32U
#define MUSIC_LIBRARY_NAME_SIZE 128U
#define MUSIC_LIBRARY_READY_FLAG (1U << 5)

typedef struct {
  char names[MUSIC_LIBRARY_MAX_TRACKS][MUSIC_LIBRARY_NAME_SIZE];
  size_t count;
  bool truncated;
  bool error;
  bool folder_missing;
  bool restart_required;
} music_library_result_t;

/* UI task starts one scan at a time and reads the result only after the ready
 * flag. The result remains valid until the UI task requests the next scan. */
bool music_library_request(void);
const music_library_result_t *music_library_result(void);
/* Run exclusively in the Storage task. */
void music_library_run(void);

#endif
