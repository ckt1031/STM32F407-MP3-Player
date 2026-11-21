#include "../../Application/Src/ui/music.c"

#include <assert.h>
#include <stdio.h>

static uint32_t requested[32];
static int requests;
static ble_player_command_t remote_commands[2];
static size_t remote_count;
static size_t remote_next;
static unsigned pauses;
static char played[STORAGE_NAME_SIZE];
static bool reject_play;
static bool reject_scan;
static bool saw_scan_error;
static storage_result_t result;
static audio_speed_t speed;
static audio_filter_t filter;
static audio_eq_t equalizer;
static audio_state_t audio_state;
static uint8_t volume = 50U;
static bool speaker_enabled = true;
static bool displayed_speaker_enabled;
static const ui_screen_t *active_test_screen;
static unsigned draw_calls;

uint32_t osKernelGetTickCount(void) { return 0U; }
uint32_t osKernelGetTickFreq(void) { return 1000U; }

void ui_draw_fill(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                  uint16_t color) {
  assert((uint32_t)x + width <= ILI9341_WIDTH);
  assert((uint32_t)y + height <= ILI9341_HEIGHT);
  ++draw_calls;
  (void)x;
  (void)y;
  (void)width;
  (void)height;
  (void)color;
}

void ui_draw_text(uint16_t x, uint16_t y, uint16_t width, const char *text,
                  uint16_t foreground, uint16_t background,
                  ui_align_t alignment) {
  ++draw_calls;
  if (strcmp(text, "UNABLE TO START SD SCAN") == 0) {
    saw_scan_error = true;
  } else if (strcmp(text, "SPK ON") == 0) {
    displayed_speaker_enabled = true;
  } else if (strcmp(text, "SPK OFF") == 0) {
    displayed_speaker_enabled = false;
  }
  (void)x;
  (void)y;
  (void)width;
  (void)text;
  (void)foreground;
  (void)background;
  (void)alignment;
}

void ui_set_screen(const ui_screen_t *screen) {
  active_test_screen = screen;
  music_screen_changed(screen);
  screen->draw();
}

bool ui_page_back_clicked(const ui_input_t *input) {
  (void)input;
  return false;
}

void ui_page_draw(const char *title) { (void)title; }

void ui_page_draw_back(void) { ++draw_calls; }

static void home_test_draw(void) {}
const ui_screen_t home_screen = {.draw = home_test_draw};

void gpio_rotatary_enc_snapshot(void) {}

int32_t gpio_rotatary_enc_adjust(int32_t value, int32_t delta,
                                 int32_t *partial_counts, int32_t min,
                                 int32_t max) {
  *partial_counts += delta;
  value += *partial_counts / 4;
  *partial_counts %= 4;
  if (value < min) {
    value = min;
  } else if (value > max) {
    value = max;
  }
  return value;
}

bool audio_play(const char *filename) {
  if (reject_play) {
    return false;
  }
  snprintf(played, sizeof(played), "%s", filename);
  audio_state = AUDIO_PLAYING;
  return true;
}

bool audio_toggle_pause(void) {
  audio_state = audio_state == AUDIO_PLAYING ? AUDIO_PAUSED : AUDIO_PLAYING;
  return true;
}

bool audio_set_playing(bool playing, const char *filename) {
  (void)filename;
  if (!playing) {
    ++pauses;
    audio_state = AUDIO_PAUSED;
  } else {
    audio_state = AUDIO_PLAYING;
  }
  return true;
}

bool audio_stop(void) {
  audio_state = AUDIO_STOPPED;
  return true;
}

audio_state_t audio_get_state(void) { return audio_state; }
uint32_t audio_get_position_seconds(void) { return 42U; }
uint32_t audio_get_duration_seconds(void) { return 198U; }

void audio_set_volume(uint8_t value) { volume = value; }
uint8_t audio_get_volume(void) { return volume; }

bool audio_set_speaker_enabled(bool enabled) {
  speaker_enabled = enabled;
  return true;
}

bool audio_get_speaker_enabled(void) { return speaker_enabled; }

void audio_set_speed(audio_speed_t value) { speed = value; }
audio_speed_t audio_get_speed(void) { return speed; }

void audio_set_filter(audio_filter_t value) { filter = value; }
audio_filter_t audio_get_filter(void) { return filter; }

bool audio_set_eq(audio_eq_t value) {
  equalizer = value;
  return true;
}

audio_eq_t audio_get_eq(void) { return equalizer; }

bool ble_player_take_command(ble_player_command_t *command) {
  if (remote_next == remote_count) {
    return false;
  }
  *command = remote_commands[remote_next++];
  return true;
}

void ble_player_set_title(const char *title) { (void)title; }

bool storage_request(uint32_t page) {
  requested[requests++] = page;
  return !reject_scan;
}

bool storage_request_last(void) { return storage_request(UINT32_MAX); }

const storage_result_t *storage_result(void) { return &result; }

static void set_result(uint32_t result_page, size_t count, bool has_next) {
  memset(&result, 0, sizeof(result));
  result.page = result_page;
  result.count = count;
  result.has_next = has_next;
  for (size_t i = 0U; i < count; ++i) {
    snprintf(result.names[i], sizeof(result.names[i]), "%lu-%zu",
             (unsigned long)result_page, i);
  }
}

int main(void) {
  set_result(1U, 4U, true);
  page = 1U;
  selected_page = 1U;
  selected_index = 1U;
  selected_count = 4U;
  selected_has_next = true;
  music_view = MUSIC_VIEW_PLAYER;
  memcpy(selected_names, result.names, sizeof(selected_names));

  music_navigate(true);
  assert(requests == 0 && selected_index == 0U);
  assert(strcmp(played, "1-0") == 0);
  assert(strcmp(player_name_text, "1-0") == 0);

  music_navigate(false);
  assert(requests == 0 && selected_index == 1U);
  assert(strcmp(played, "1-1") == 0);

  reject_play = true;
  music_navigate(false);
  assert(command_busy && selected_index == 1U);
  assert(strcmp(player_name_text, "1-1") == 0);
  reject_play = false;

  selected_index = 0U;
  music_navigate(true);
  assert(scan_pending && requests == 1 && requested[0] == 0U);
  music_navigate(true);
  music_navigate(false);
  assert(navigation_pending && requests == 1);
  set_result(0U, 4U, true);
  music_handle_storage_ready();
  assert(!scan_pending && selected_page == 0U && selected_index == 3U);
  assert(!navigation_pending && strcmp(played, "0-3") == 0);
  assert(requests == 1);

  music_navigate(false);
  assert(scan_pending && requested[1] == 1U);
  set_result(1U, 4U, true);
  result.error = true;
  music_handle_storage_ready();
  assert(!scan_pending && !navigation_pending && navigation_error);

  selected_index = 3U;
  music_navigate(false);
  set_result(1U, 4U, true);
  reject_play = true;
  music_handle_storage_ready();
  assert(command_busy && selected_page == 0U && selected_index == 3U);
  assert(strcmp(selected_names[3], "0-3") == 0);
  reject_play = false;

  selected_index = 3U;
  remote_commands[0].opcode = 4U;
  remote_commands[1].opcode = 2U;
  remote_count = 2U;
  remote_next = 0U;
  music_service();
  assert(navigation_pending && remote_next == 1U && pauses == 0U);
  set_result(1U, 4U, true);
  music_handle_storage_ready();
  assert(!navigation_pending && !scan_pending && selected_index == 0U);
  assert(strcmp(played, "1-0") == 0);
  music_service();
  assert(remote_next == 2U && pauses == 1U);
  remote_commands[0] =
      (ble_player_command_t){.opcode = 0x13U, .value = {AUDIO_SPEED_0_75X}};
  remote_count = 1U;
  remote_next = 0U;
  music_service();
  assert(speed == AUDIO_SPEED_0_75X);

  set_result(0U, 4U, true);
  page = 0U;
  music_player_open(0U);
  remote_commands[0].opcode = 3U;
  remote_count = 1U;
  remote_next = 0U;
  music_service();
  assert(navigation_pending && requested[requests - 1] == UINT32_MAX);
  set_result(2U, 2U, false);
  music_handle_storage_ready();
  assert(!navigation_pending && selected_page == 2U && selected_index == 1U);
  assert(strcmp(played, "2-1") == 0);

  const ui_input_t next_button = {.next = true};
  music_handle_controls(&next_button);
  assert(navigation_pending && requested[requests - 1] == 0U);
  set_result(0U, 4U, true);
  music_handle_storage_ready();
  assert(!navigation_pending && selected_page == 0U && selected_index == 0U);
  assert(strcmp(played, "0-0") == 0);

  page = 0U;
  selected_page = 0U;
  selected_index = 0U;
  selected_count = 2U;
  selected_has_next = false;
  snprintf(selected_names[0], sizeof(selected_names[0]), "%s", "first");
  snprintf(selected_names[1], sizeof(selected_names[1]), "%s", "last");
  int prior_requests = requests;
  music_navigate(true);
  assert(requests == prior_requests && selected_index == 1U);
  assert(strcmp(played, "last") == 0);
  music_navigate(false);
  assert(requests == prior_requests && selected_index == 0U);
  assert(strcmp(played, "first") == 0);

  selected_count = 4U;
  selected_index = 3U;
  selected_has_next = true;
  music_navigate(false);
  assert(requests == prior_requests + 1 && requested[requests - 1] == 1U);
  music_library_open(page);
  assert(navigation_pending && scan_pending);
  assert(requests == prior_requests + 1);
  assert(active_test_screen == &library_screen);
  set_result(1U, 4U, true);
  music_handle_storage_ready();
  assert(scan_pending && requested[requests - 1] == 0U);
  set_result(0U, 4U, true);
  music_handle_storage_ready();
  assert(!scan_pending && music_library_result_valid());

  page = 0U;
  selected_page = 0U;
  selected_index = 3U;
  selected_count = 4U;
  selected_has_next = true;
  music_view = MUSIC_VIEW_PLAYER;
  music_navigate(false);
  assert(navigation_pending);
  ui_set_screen(&equalizer_screen);
  set_result(1U, 4U, true);
  unsigned before_completion = draw_calls;
  const ui_input_t ready = {.storage_ready = true};
  music_handle_controls(&ready);
  music_equalizer_handle_input(&ready);
  assert(!navigation_pending && !scan_pending);
  assert(strcmp(played, "1-0") == 0);
  assert(draw_calls == before_completion);
  ui_set_screen(&player_screen);
  assert(strcmp(player_name_text, "1-0") == 0);

  set_result(0U, 4U, true);
  reject_scan = true;
  music_library_open(0U);
  assert(saw_scan_error && scan_start_failed && !music_library_result_valid());
  reject_scan = false;
  music_library_open(1U);
  assert(scan_pending && !scan_start_failed);
  assert(page == 1U && scan_page == 1U && requested[requests - 1] == 1U);

  /* A scan finishing on Home must not paint a hidden music page. */
  ui_set_screen(&home_screen);
  unsigned before_background = draw_calls;
  set_result(1U, 4U, true);
  music_handle_controls(&ready);
  assert(!scan_pending && draw_calls == before_background);

  /* Hardware controls also work before selecting a track. */
  selected_filename[0] = '\0';
  selected_count = 0U;
  const ui_input_t no_track = {.play = true, .previous = true, .next = true};
  prior_requests = requests;
  music_handle_controls(&no_track);
  assert(requests == prior_requests && !scan_pending);

  /* Background playback keeps its own page while the user browses another. */
  selected_page = 0U;
  page = 5U;
  selected_index = 0U;
  selected_count = 2U;
  selected_has_next = false;
  strcpy(selected_names[0], "first");
  strcpy(selected_names[1], "second");
  strcpy(selected_filename, "first");
  audio_state = AUDIO_PLAYING;
  speed = AUDIO_SPEED_1_0X;
  volume = 50U;
  const ui_input_t background = {
      .play = true, .speed = true, .encoder_delta = 4};
  music_handle_controls(&background);
  assert(audio_state == AUDIO_PAUSED && speed == AUDIO_SPEED_1_25X);
  assert(volume == 51U && draw_calls == before_background);
  volume = 199U;
  const ui_input_t raise_volume = {.encoder_delta = 8};
  music_handle_controls(&raise_volume);
  assert(volume == 200U && draw_calls == before_background);
  const ui_input_t next_track = {.next = true};
  music_handle_controls(&next_track);
  assert(strcmp(played, "second") == 0 && selected_index == 1U);
  assert(requests == prior_requests && draw_calls == before_background);

  /* Complete a cross-page skip while another screen is visible. */
  selected_count = 4U;
  selected_index = 3U;
  selected_has_next = true;
  music_handle_controls(&next_track);
  assert(navigation_pending && requested[requests - 1] == 1U);
  set_result(1U, 4U, true);
  music_handle_controls(&ready);
  assert(strcmp(played, "1-0") == 0 && selected_page == 1U);
  assert(active_test_screen == &home_screen && draw_calls == before_background);

  ui_open_music();
  assert(active_test_screen == &player_screen);
  assert(strcmp(player_name_text, "1-0") == 0);
  const ui_input_t play_button = {.play = true};
  music_handle_controls(&play_button);
  music_player_handle_input(&play_button);
  assert(audio_state == AUDIO_PAUSED); /* One press must toggle only once. */

  /* A touch press only shows feedback; the click lands on release. */
  audio_state = AUDIO_PLAYING;
  const int16_t touch_x =
      (int16_t)(player_play_button.rect.x + player_play_button.rect.width / 2U);
  const int16_t touch_y =
      (int16_t)(player_play_button.rect.y + player_play_button.rect.height / 2U);
  const ui_input_t press = {
      .touch_x = touch_x,
      .touch_y = touch_y,
      .touch_pressed = true,
      .touch_active = true,
  };
  music_player_handle_input(&press);
  assert(player_play_button.pressed && audio_state == AUDIO_PLAYING);
  const ui_input_t release = {
      .touch_x = touch_x,
      .touch_y = touch_y,
  };
  music_player_handle_input(&release);
  assert(!player_play_button.pressed && audio_state == AUDIO_PAUSED);

  /* The release is the click; lift-off coordinates are not required. */
  audio_state = AUDIO_PLAYING;
  music_player_handle_input(&press);
  const ui_input_t release_outside = {
      .touch_x = (int16_t)(player_play_button.rect.x + 300U),
      .touch_y = touch_y,
  };
  music_player_handle_input(&release_outside);
  assert(!player_play_button.pressed && audio_state == AUDIO_PAUSED);

  const ui_input_t speaker_button = {.speaker_toggle = true};
  assert(speaker_enabled && displayed_speaker_enabled);
  music_handle_controls(&speaker_button);
  assert(!speaker_enabled && !displayed_speaker_enabled);
  assert(speed == AUDIO_SPEED_1_25X && audio_state == AUDIO_PAUSED);
  music_handle_controls(&speaker_button);
  assert(speaker_enabled && displayed_speaker_enabled);

  speed = AUDIO_SPEED_1_0X;
  const audio_speed_t expected_speeds[] = {
      AUDIO_SPEED_1_25X, AUDIO_SPEED_1_5X,  AUDIO_SPEED_2_0X,
      AUDIO_SPEED_0_5X,  AUDIO_SPEED_0_75X, AUDIO_SPEED_1_0X};
  for (size_t i = 0U; i < sizeof(expected_speeds) / sizeof(expected_speeds[0]);
       ++i) {
    music_cycle_speed();
    assert(speed == expected_speeds[i]);
  }

  /* Equalizer bands use release-activated minus and plus buttons. */
  equalizer = (audio_eq_t){0};
  ui_set_screen(&equalizer_screen);
  const ui_input_t slider_press = {
      .touch_x = 120,
      .touch_y = 108,
      .touch_pressed = true,
      .touch_active = true,
  };
  music_equalizer_handle_input(&slider_press);
  const ui_input_t slider_release = {
      .touch_x = 120,
      .touch_y = 108,
  };
  music_equalizer_handle_input(&slider_release);
  assert(equalizer.bass == 0 && equalizer.mid == 0 && equalizer.treble == 0);

  const int16_t plus_x =
      (int16_t)(equalizer_plus_buttons[0].rect.x +
                equalizer_plus_buttons[0].rect.width / 2U);
  const int16_t plus_y =
      (int16_t)(equalizer_plus_buttons[0].rect.y +
                equalizer_plus_buttons[0].rect.height / 2U);
  const ui_input_t bass_plus_press = {
      .touch_x = plus_x,
      .touch_y = plus_y,
      .touch_pressed = true,
      .touch_active = true,
  };
  music_equalizer_handle_input(&bass_plus_press);
  assert(equalizer_plus_buttons[0].pressed && equalizer.bass == 0);
  const ui_input_t bass_plus_release = {
      .touch_x = plus_x,
      .touch_y = plus_y,
  };
  music_equalizer_handle_input(&bass_plus_release);
  assert(!equalizer_plus_buttons[0].pressed && equalizer.bass == 1);

  const int16_t minus_x =
      (int16_t)(equalizer_minus_buttons[1].rect.x +
                equalizer_minus_buttons[1].rect.width / 2U);
  const int16_t minus_y =
      (int16_t)(equalizer_minus_buttons[1].rect.y +
                equalizer_minus_buttons[1].rect.height / 2U);
  const ui_input_t mid_minus_press = {
      .touch_x = minus_x,
      .touch_y = minus_y,
      .touch_pressed = true,
      .touch_active = true,
  };
  music_equalizer_handle_input(&mid_minus_press);
  const ui_input_t mid_minus_release = {
      .touch_x = minus_x,
      .touch_y = minus_y,
  };
  music_equalizer_handle_input(&mid_minus_release);
  assert(equalizer.mid == -1);

  equalizer = (audio_eq_t){.bass = AUDIO_EQ_GAIN_MAX_DB};
  music_equalizer_handle_input(&bass_plus_press);
  music_equalizer_handle_input(&bass_plus_release);
  assert(equalizer.bass == AUDIO_EQ_GAIN_MAX_DB);

  /* List rows use the same press feedback and release activation. */
  set_result(0U, 2U, false);
  page = 0U;
  scan_pending = false;
  scan_start_failed = false;
  selected_filename[0] = '\0';
  music_library_draw();
  const ui_input_t row_press = {
      .touch_x = MUSIC_ROW_X + 10,
      .touch_y = MUSIC_ROW_TOP + 10,
      .touch_pressed = true,
      .touch_active = true,
  };
  music_library_handle_input(&row_press);
  assert(library_row_buttons[0].pressed && selected_filename[0] == '\0');
  const ui_input_t row_release = {
      .touch_x = MUSIC_ROW_X + 10,
      .touch_y = MUSIC_ROW_TOP + 10,
  };
  music_library_handle_input(&row_release);
  assert(!library_row_buttons[0].pressed && active_test_screen == &player_screen);
  assert(strcmp(selected_filename, "0-0") == 0);

  puts("Native music navigation tests passed");
  return 0;
}
