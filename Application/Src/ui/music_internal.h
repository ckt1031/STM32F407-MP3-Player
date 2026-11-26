#ifndef MUSIC_INTERNAL_H
#define MUSIC_INTERNAL_H

#include "storage.h"
#include "ui/screen.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Private music UI state. Every function and field below belongs to the UI
 * task; the Audio, Storage, and BLE tasks communicate through their public
 * queues and snapshot APIs.
 *
 * One scan is in flight at a time. page is the library page on screen,
 * scan_page the page storage was asked for, and scan_pending holds until
 * STORAGE_READY_FLAG arrives. selected_* copies the page that owns the current
 * track, because storage_result() is replaced by the next scan; Back and track
 * skipping read that copy instead of rescanning.
 */
typedef enum {
  MUSIC_REPEAT_OFF,
  MUSIC_REPEAT_ONE,
  MUSIC_REPEAT_ALL,
} music_repeat_mode_t;

typedef struct {
  music_repeat_mode_t repeat_mode;
  /* One-shot guard so a single AUDIO_FINISHED advances a repeat once. */
  bool finish_handled;
  uint32_t page;
  uint32_t selected_page;

  /* Page the in-flight scan was started for. */
  uint32_t scan_page;
  bool scan_pending;
  bool scan_start_failed;

  char selected_filename[STORAGE_NAME_SIZE];
  char selected_names[STORAGE_PAGE_SIZE][STORAGE_NAME_SIZE];
  int32_t encoder_partial_counts;

  /* The last audio command was rejected; the player shows PLAYER BUSY. */
  bool command_busy;

  /* A skip crossed a page edge and is waiting for that scan to finish. */
  bool navigation_pending;
  bool navigation_error;
  bool navigation_previous;

  size_t selected_index;
  size_t selected_count;
  bool selected_has_next;
} music_state_t;

extern music_state_t music_state;
extern const ui_screen_t music_library_screen;
extern const ui_screen_t music_player_screen;
extern const ui_screen_t music_equalizer_screen;

/* Partial redraw requests. A callback raises only the parts it changed;
 * MUSIC_PLAYER_ALL repaints every part after the screen has been cleared. */
enum {
  MUSIC_PLAYER_NAME = 1U << 0,
  MUSIC_PLAYER_STATUS = 1U << 1,
  MUSIC_PLAYER_PLAY = 1U << 2,
  MUSIC_PLAYER_PROGRESS = 1U << 3,
  MUSIC_PLAYER_SPEED = 1U << 4,
  MUSIC_PLAYER_FILTER = 1U << 5,
  MUSIC_PLAYER_VOLUME = 1U << 6,
  MUSIC_PLAYER_SPEAKER = 1U << 7,
  MUSIC_PLAYER_REPEAT = 1U << 8,
  MUSIC_PLAYER_ALL = (1U << 9) - 1U,
};

void music_library_open(uint32_t requested_page);
void music_equalizer_open(const ui_screen_t *return_screen);
void music_spectrum_open(const ui_screen_t *return_screen);
void music_settings_open(const ui_screen_t *return_screen);
bool music_settings_button_update(const ui_input_t *input);
void music_settings_button_draw(void);

void music_controller_select(size_t index);
void music_controller_toggle_playback(void);
void music_controller_navigate(bool previous);
void music_controller_handle_controls(const ui_input_t *input);
void music_controller_service(void);
void music_player_refresh(unsigned parts);

#endif
