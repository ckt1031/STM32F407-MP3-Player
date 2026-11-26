#include "music_internal.h"

#include "audio/audio.h"
#include "ble/ble_player.h"
#include "gpio/gpio_rotary_enc.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

music_state_t music_state;

static void music_handle_storage_ready(void);

/* Start a track and arm the finished guard. A rejected command sets
 * command_busy instead of retrying; the player page reports PLAYER BUSY. */
static void music_play_selection(const char *filename, size_t index) {
  music_state.command_busy = !audio_play(filename);
  if (!music_state.command_busy) {
    music_state.finish_handled = true;
    music_state.selected_index = index;
    snprintf(music_state.selected_filename,
             sizeof(music_state.selected_filename), "%.*s",
             (int)(sizeof(music_state.selected_filename) - 1U), filename);
    ble_player_set_title(music_state.selected_filename);
  }
}

void music_controller_select(size_t index) {
  audio_state_t state = audio_get_state();
  const storage_result_t *result = storage_result();
  const char *filename = result->names[index];
  /* Reopening the loaded track keeps it playing instead of restarting it. */
  bool current_track =
      strcmp(music_state.selected_filename, filename) == 0 &&
      (state == AUDIO_LOADING || state == AUDIO_PLAYING ||
       state == AUDIO_PAUSED);
  music_state.navigation_error = false;
  music_state.selected_index = index;
  /* Copy this page: storage_result() is replaced by the next scan, but Back
   * and track skipping still need the names that belong to this track. */
  music_state.selected_page = music_state.page;
  memcpy(music_state.selected_names, result->names,
         sizeof(music_state.selected_names));
  music_state.selected_count = result->count;
  music_state.selected_has_next = result->has_next;
  snprintf(music_state.selected_filename, sizeof(music_state.selected_filename),
           "%.*s", (int)(sizeof(music_state.selected_filename) - 1U), filename);
  ble_player_set_title(music_state.selected_filename);
  music_state.encoder_partial_counts = 0;
  gpio_rotary_enc_snapshot();
  if (!current_track) {
    music_state.command_busy = !audio_play(music_state.selected_filename);
    if (!music_state.command_busy) {
      music_state.finish_handled = true;
    }
  }
  ui_show_screen(&music_player_screen);
}

void music_controller_toggle_playback(void) {
  audio_state_t state = audio_get_state();
  if (state == AUDIO_PLAYING || state == AUDIO_PAUSED) {
    music_state.command_busy = !audio_toggle_pause();
  } else if (music_state.selected_filename[0] != '\0') {
    music_state.command_busy = !audio_play(music_state.selected_filename);
    if (!music_state.command_busy) {
      music_state.finish_handled = true;
    }
  }
  music_player_refresh(MUSIC_PLAYER_STATUS | MUSIC_PLAYER_PLAY);
}

void music_controller_navigate(bool previous) {
  if (music_state.scan_pending || music_state.selected_count == 0U) {
    return;
  }
  music_state.navigation_error = false;
  /* Inside the page, walk the cached names. At an edge, either wrap on a
   * single-page library or scan the neighbouring page and play its first or
   * last track once the scan arrives. */
  if ((previous && music_state.selected_index > 0U) ||
      (!previous && music_state.selected_index + 1U < music_state.selected_count)) {
    size_t index = previous ? music_state.selected_index - 1U
                            : music_state.selected_index + 1U;
    music_play_selection(music_state.selected_names[index], index);
    music_player_refresh(MUSIC_PLAYER_NAME);
  } else if (music_state.selected_page == 0U && !music_state.selected_has_next) {
    size_t index = previous ? music_state.selected_count - 1U : 0U;
    music_play_selection(music_state.selected_names[index], index);
    music_player_refresh(MUSIC_PLAYER_NAME);
  } else {
    if (previous) {
      music_state.scan_pending =
          music_state.selected_page == 0U
              ? storage_request_last()
              : storage_request(music_state.selected_page - 1U);
    } else if (!music_state.selected_has_next) {
      music_state.scan_pending = storage_request(0U);
    } else if (music_state.selected_page < UINT32_MAX - 1U) {
      music_state.scan_pending =
          storage_request(music_state.selected_page + 1U);
    } else {
      return;
    }
    music_state.navigation_pending = music_state.scan_pending;
    music_state.navigation_previous = previous;
    music_state.command_busy = !music_state.scan_pending;
  }
  music_player_refresh(MUSIC_PLAYER_STATUS | MUSIC_PLAYER_PLAY);
}

static void music_set_volume(int32_t value) {
  if (value < 0) {
    value = 0;
  } else if (value > (int32_t)AUDIO_MAX_VOLUME) {
    value = AUDIO_MAX_VOLUME;
  }
  audio_set_volume((uint8_t)value);
  music_player_refresh(MUSIC_PLAYER_VOLUME);
}

void music_controller_handle_controls(const ui_input_t *input) {
  if (input->storage_ready) {
    music_handle_storage_ready();
  }
  if (input->play) {
    music_controller_toggle_playback();
  }
  if (input->speed) {
    switch (audio_get_speed()) {
    case AUDIO_SPEED_0_5X:
      audio_set_speed(AUDIO_SPEED_0_75X);
      break;
    case AUDIO_SPEED_0_75X:
      audio_set_speed(AUDIO_SPEED_1_0X);
      break;
    case AUDIO_SPEED_1_25X:
      audio_set_speed(AUDIO_SPEED_1_5X);
      break;
    case AUDIO_SPEED_1_5X:
      audio_set_speed(AUDIO_SPEED_2_0X);
      break;
    case AUDIO_SPEED_2_0X:
      audio_set_speed(AUDIO_SPEED_0_5X);
      break;
    default:
      audio_set_speed(AUDIO_SPEED_1_25X);
      break;
    }
    music_player_refresh(MUSIC_PLAYER_SPEED);
  }
  if (input->speaker_toggle &&
      audio_set_speaker_enabled(!audio_get_speaker_enabled()) &&
      ui_screen_is_visible(&music_player_screen)) {
    music_player_refresh(MUSIC_PLAYER_SPEAKER);
  }
  if (input->previous) {
    music_controller_navigate(true);
  }
  if (input->cycle_repeat) {
    music_state.repeat_mode = music_state.repeat_mode == MUSIC_REPEAT_ALL
                                  ? MUSIC_REPEAT_OFF
                                  : music_state.repeat_mode + 1;
    music_player_refresh(MUSIC_PLAYER_REPEAT);
  }
  if (input->next) {
    music_controller_navigate(false);
  }
  if (input->encoder_delta != 0) {
    int32_t value =
        gpio_rotary_enc_adjust(audio_get_volume(), input->encoder_delta,
                               &music_state.encoder_partial_counts, 0,
                               AUDIO_MAX_VOLUME);
    music_set_volume(value);
  }
}

/* Finish a skip that crossed a page edge: play the first track of the new page,
 * or its last one when skipping backwards. */
static void music_navigation_ready(const storage_result_t *result) {
  if (result->error || result->count == 0U) {
    music_state.navigation_error = true;
    music_player_refresh(MUSIC_PLAYER_STATUS);
    return;
  }
  size_t index = music_state.navigation_previous ? result->count - 1U : 0U;
  music_play_selection(result->names[index], index);
  if (music_state.command_busy) {
    music_player_refresh(MUSIC_PLAYER_STATUS);
    return;
  }
  music_state.selected_page = result->page;
  music_state.selected_count = result->count;
  music_state.selected_has_next = result->has_next;
  memcpy(music_state.selected_names, result->names,
         sizeof(music_state.selected_names));
  music_player_refresh(MUSIC_PLAYER_NAME | MUSIC_PLAYER_STATUS |
                       MUSIC_PLAYER_PLAY);
}

static void music_handle_storage_ready(void) {
  music_state.scan_pending = false;
  if (music_state.navigation_pending) {
    music_state.navigation_pending = false;
    music_navigation_ready(storage_result());
    if (ui_screen_is_visible(&music_library_screen)) {
      music_library_open(music_state.page);
    }
    return;
  }
  if (ui_screen_is_visible(&music_library_screen)) {
    /* The user moved to another page while this scan was in flight; start
     * that page's scan instead of drawing a result they already left. */
    if (music_state.page != music_state.scan_page) {
      music_library_open(music_state.page);
    } else {
      music_library_screen.draw();
    }
  }
}

void music_controller_service(void) {
  ble_player_command_t command;
  /* Keep remote play/pause in order with an in-flight track change. */
  while (!music_state.navigation_pending &&
         ble_player_take_command(&command)) {
    switch (command.opcode) {
    case BLE_PLAYER_OP_PLAY:
      if (music_state.selected_filename[0] != '\0') {
        music_state.command_busy =
            !audio_set_playing(true, music_state.selected_filename);
        music_state.finish_handled |= !music_state.command_busy;
      }
      break;
    case BLE_PLAYER_OP_PAUSE:
      music_state.command_busy =
          !audio_set_playing(false, music_state.selected_filename);
      music_state.finish_handled |= !music_state.command_busy;
      break;
    case BLE_PLAYER_OP_PREVIOUS:
    case BLE_PLAYER_OP_NEXT:
      music_controller_navigate(command.opcode == BLE_PLAYER_OP_PREVIOUS);
      break;
    case BLE_PLAYER_OP_SET_VOLUME:
      music_set_volume(command.value[0]);
      break;
    case BLE_PLAYER_OP_SET_FILTER:
      audio_set_filter((audio_filter_t)command.value[0]);
      if (ui_screen_is_visible(&music_player_screen)) {
        music_player_refresh(MUSIC_PLAYER_FILTER);
      }
      break;
    case BLE_PLAYER_OP_SET_EQ: {
      audio_eq_t equalizer = {(int8_t)command.value[0],
                              (int8_t)command.value[1],
                              (int8_t)command.value[2]};
      (void)audio_set_eq(equalizer);
      if (ui_screen_is_visible(&music_equalizer_screen)) {
        music_equalizer_screen.draw();
      }
      break;
    }
    case BLE_PLAYER_OP_SET_SPEED:
      audio_set_speed((audio_speed_t)command.value[0]);
      if (ui_screen_is_visible(&music_player_screen)) {
        music_player_refresh(MUSIC_PLAYER_SPEED);
      }
      break;
    default:
      break;
    }
  }
  /* AUDIO_FINISHED stays asserted until the next command, so consume the edge
   * once and let the repeat mode decide whether to replay or advance. */
  if (audio_get_state() != AUDIO_FINISHED) {
    music_state.finish_handled = false;
  } else if (!music_state.finish_handled && !music_state.scan_pending &&
             music_state.selected_count != 0U) {
    music_state.finish_handled = true;
    if (music_state.repeat_mode == MUSIC_REPEAT_ONE) {
      music_state.command_busy = !audio_play(music_state.selected_filename);
    } else if (music_state.repeat_mode == MUSIC_REPEAT_ALL) {
      music_controller_navigate(false);
    }
  }
}
