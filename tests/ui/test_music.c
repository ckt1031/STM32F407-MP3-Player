#include "../../Application/Src/ui/music.c"
#include "../../Application/Src/ui/music_controller.c"
#include "../../Application/Src/ui/music_equalizer.c"
#include "../../Application/Src/ui/music_library.c"
#include "../../Application/Src/ui/music_player.c"
#include "../../Application/Src/ui/music_settings.c"
#include "../../Application/Src/ui/music_spectrum.c"

#include "unity.h"
#include <stdio.h>
#include <string.h>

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
static const ui_screen_t *gui_test_return_screen;
static bool back_clicked;
static const ui_screen_t *ble_settings_return_screen;
static const ui_screen_t *performance_return_screen;
static unsigned draw_calls;
static uint16_t skip_bar_x[2];
static uint16_t skip_bar_y[2];
static size_t skip_bar_count;
const uint8_t test_tim4 = 0U;
TIM_HandleTypeDef htim4 = {.Instance = TIM4};
osThreadId_t UserInterfaceHandle = &htim4;
static osKernelState_t kernel_state;
static uint32_t encoder_flags;

uint32_t SystemCoreClock = 168000000U;

uint32_t osKernelGetTickCount(void) { return 0U; }
uint32_t osKernelGetTickFreq(void) { return 1000U; }
osKernelState_t osKernelGetState(void) { return kernel_state; }

uint32_t osThreadFlagsSet(osThreadId_t thread, uint32_t flags) {
  TEST_ASSERT_EQUAL_PTR(UserInterfaceHandle, thread);
  encoder_flags |= flags;
  return encoder_flags;
}

HAL_StatusTypeDef HAL_TIM_Encoder_Start_IT(TIM_HandleTypeDef *timer,
                                           uint32_t channel) {
  TEST_ASSERT_EQUAL_PTR(&htim4, timer);
  TEST_ASSERT_EQUAL_UINT(TIM_CHANNEL_ALL, channel);
  return HAL_OK;
}

void ui_draw_fill(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                  uint16_t color) {
  TEST_ASSERT_TRUE((uint32_t)x + width <= ILI9341_WIDTH);
  TEST_ASSERT_TRUE((uint32_t)y + height <= ILI9341_HEIGHT);
  ++draw_calls;
  if (color == UI_THEME_TEXT && width == 3U && height == 16U &&
      skip_bar_count < 2U) {
    skip_bar_x[skip_bar_count] = x;
    skip_bar_y[skip_bar_count] = y;
    ++skip_bar_count;
  }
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

void ui_show_screen(const ui_screen_t *screen) {
  active_test_screen = screen;
  screen->draw();
}

bool ui_screen_is_visible(const ui_screen_t *screen) {
  return active_test_screen == screen;
}

void ui_draw_triangle(uint16_t x, uint16_t y, bool right, uint16_t color) {
  for (uint16_t column = 0U; column < 8U; ++column) {
    const uint16_t inset = right ? column : 7U - column;
    ui_draw_fill((uint16_t)(x + column), (uint16_t)(y + inset), 1U,
                 (uint16_t)(16U - 2U * inset), color);
  }
}

bool ui_page_back_clicked(const ui_input_t *input) {
  (void)input;
  return back_clicked;
}

void ui_page_draw(const char *title) { (void)title; }

void ui_page_draw_back(void) { ++draw_calls; }

void ui_open_gui_test(const ui_screen_t *return_screen) {
  gui_test_return_screen = return_screen;
}

void ui_open_ble_settings(const ui_screen_t *return_screen) {
  ble_settings_return_screen = return_screen;
}

void ui_open_performance(const ui_screen_t *parent) {
  performance_return_screen = parent;
}

static void background_test_draw(void) {}
static const ui_screen_t background_screen = {.draw = background_test_draw};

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

bool audio_spectrum_read(audio_spectrum_frame_t *frame) {
  (void)frame;
  return false;
}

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

static bool library_result_valid(void) {
  const storage_result_t *result = storage_result();
  return !music_state.scan_pending && !music_state.scan_start_failed &&
         result->page == music_state.page && !result->error && result->count > 0U;
}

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

void setUp(void) {
  set_result(0U, 0U, false);
  requests = draw_calls = pauses = 0;
  skip_bar_count = 0U;
  remote_count = remote_next = 0U;
  active_test_screen = NULL;
  gui_test_return_screen = NULL;
  back_clicked = false;
  ble_settings_return_screen = NULL;
  performance_return_screen = NULL;
  played[0] = '\0';
  memset(&music_state, 0, sizeof(music_state));
  reject_play = reject_scan = saw_scan_error = false;
  speed = AUDIO_SPEED_1_0X;
  volume = 50U;
  speaker_enabled = true;
  displayed_speaker_enabled = false;
  audio_state = AUDIO_STOPPED;
  htim4.counter = 0U;
  gpio_rotary_enc_snapshot();
  kernel_state = osKernelReady;
  encoder_flags = 0U;
}
void tearDown(void) {}

static void test_encoder_counter_wraps_in_both_directions(void) {
  TEST_ASSERT_EQUAL_INT(HAL_OK, gpio_rotary_enc_init());
  htim4.counter = UINT16_MAX - 1U;
  gpio_rotary_enc_snapshot();
  htim4.counter = 2U;
  TEST_ASSERT_EQUAL_INT32(4, gpio_rotary_enc_read_delta());
  htim4.counter = UINT16_MAX - 2U;
  TEST_ASSERT_EQUAL_INT32(-5, gpio_rotary_enc_read_delta());
  TEST_ASSERT_EQUAL_INT32(0, gpio_rotary_enc_read_delta());
}

static void test_player_skip_icons_have_end_bars(void) {
  music_player_draw();
  TEST_ASSERT_EQUAL_UINT(2U, skip_bar_count);
  TEST_ASSERT_TRUE(skip_bar_x[0] + 3U <=
                   player_previous_button.rect.x +
                       player_previous_button.rect.width / 2U);
  TEST_ASSERT_TRUE(skip_bar_x[1] >=
                   player_next_button.rect.x +
                       player_next_button.rect.width / 2U);
  TEST_ASSERT_EQUAL_UINT16(
      skip_bar_y[0],
      player_previous_button.rect.y +
          (player_previous_button.rect.height - 16U) / 2U);
  TEST_ASSERT_EQUAL_UINT16(
      skip_bar_y[1],
      player_next_button.rect.y + (player_next_button.rect.height - 16U) / 2U);
}

static void test_encoder_discards_outward_counts_at_volume_limit(void) {
  int32_t partial = 0;
  TEST_ASSERT_EQUAL_INT32(
      AUDIO_MAX_VOLUME,
      gpio_rotary_enc_adjust(AUDIO_MAX_VOLUME - 1U, 7, &partial, 0,
                             AUDIO_MAX_VOLUME));
  TEST_ASSERT_EQUAL_INT32(0, partial);
  TEST_ASSERT_EQUAL_INT32(
      AUDIO_MAX_VOLUME - 1U,
      gpio_rotary_enc_adjust(AUDIO_MAX_VOLUME, -4, &partial, 0,
                             AUDIO_MAX_VOLUME));
}

static void test_encoder_interrupt_only_notifies_ui_when_kernel_is_active(void) {
  HAL_TIM_IC_CaptureCallback(&htim4);
  TEST_ASSERT_EQUAL_UINT32(0U, encoder_flags);
  kernel_state = osKernelRunning;
  TIM_HandleTypeDef other = {0};
  HAL_TIM_IC_CaptureCallback(&other);
  TEST_ASSERT_EQUAL_UINT32(0U, encoder_flags);
  HAL_TIM_IC_CaptureCallback(&htim4);
  TEST_ASSERT_EQUAL_UINT32(GPIO_ROTARY_ENC_FLAG, encoder_flags);
}

static void test_navigation_handles_page_boundaries_busy_and_scan_errors(void) {
  set_result(1U, 4U, true);
  music_state.page = 1U;
  music_state.selected_page = 1U;
  music_state.selected_index = 1U;
  music_state.selected_count = 4U;
  music_state.selected_has_next = true;
  active_test_screen = &music_player_screen;
  memcpy(music_state.selected_names, result.names, sizeof(music_state.selected_names));

  music_controller_navigate(true);
  TEST_ASSERT_TRUE(requests == 0 && music_state.selected_index == 0U);
  TEST_ASSERT_EQUAL_STRING("1-0", played);
  TEST_ASSERT_EQUAL_STRING("1-0", player_name_text);

  music_controller_navigate(false);
  TEST_ASSERT_TRUE(requests == 0 && music_state.selected_index == 1U);
  TEST_ASSERT_EQUAL_STRING("1-1", played);

  reject_play = true;
  music_controller_navigate(false);
  TEST_ASSERT_TRUE(music_state.command_busy && music_state.selected_index == 1U);
  TEST_ASSERT_EQUAL_STRING("1-1", player_name_text);
  reject_play = false;

  music_state.selected_index = 0U;
  music_controller_navigate(true);
  TEST_ASSERT_TRUE(music_state.scan_pending && requests == 1 && requested[0] == 0U);
  music_controller_navigate(true);
  music_controller_navigate(false);
  TEST_ASSERT_TRUE(music_state.navigation_pending && requests == 1);
  set_result(0U, 4U, true);
  music_handle_storage_ready();
  TEST_ASSERT_TRUE(!music_state.scan_pending && music_state.selected_page == 0U &&
                   music_state.selected_index == 3U);
  TEST_ASSERT_TRUE(!music_state.navigation_pending && strcmp(played, "0-3") == 0);
  TEST_ASSERT_TRUE(requests == 1);

  music_controller_navigate(false);
  TEST_ASSERT_TRUE(music_state.scan_pending && requested[1] == 1U);
  set_result(1U, 4U, true);
  result.error = true;
  music_handle_storage_ready();
  TEST_ASSERT_TRUE(!music_state.scan_pending && !music_state.navigation_pending &&
                   music_state.navigation_error);

  music_state.selected_index = 3U;
  music_controller_navigate(false);
  set_result(1U, 4U, true);
  reject_play = true;
  music_handle_storage_ready();
  TEST_ASSERT_TRUE(music_state.command_busy && music_state.selected_page == 0U &&
                   music_state.selected_index == 3U);
  TEST_ASSERT_EQUAL_STRING("0-3", music_state.selected_names[3]);
  reject_play = false;

  music_state.selected_index = 3U;
  remote_commands[0].opcode = 4U;
  remote_commands[1].opcode = 2U;
  remote_count = 2U;
  remote_next = 0U;
  music_service();
  TEST_ASSERT_TRUE(music_state.navigation_pending && remote_next == 1U && pauses == 0U);
  set_result(1U, 4U, true);
  music_handle_storage_ready();
  TEST_ASSERT_TRUE(!music_state.navigation_pending && !music_state.scan_pending &&
                   music_state.selected_index == 0U);
  TEST_ASSERT_EQUAL_STRING("1-0", played);
  music_service();
  TEST_ASSERT_TRUE(remote_next == 2U && pauses == 1U);
  remote_commands[0] =
      (ble_player_command_t){.opcode = 0x13U, .value = {AUDIO_SPEED_0_75X}};
  remote_count = 1U;
  remote_next = 0U;
  music_service();
  TEST_ASSERT_TRUE(speed == AUDIO_SPEED_0_75X);
}

static void test_navigation_wraps_and_preserves_library_scan(void) {
  set_result(0U, 4U, true);
  music_state.page = 0U;
  music_controller_select(0U);
  remote_commands[0].opcode = 3U;
  remote_count = 1U;
  remote_next = 0U;
  music_service();
  TEST_ASSERT_TRUE(music_state.navigation_pending && requested[requests - 1] == UINT32_MAX);
  set_result(2U, 2U, false);
  music_handle_storage_ready();
  TEST_ASSERT_TRUE(!music_state.navigation_pending &&
                   music_state.selected_page == 2U &&
                   music_state.selected_index == 1U);
  TEST_ASSERT_EQUAL_STRING("2-1", played);

  const ui_input_t next_button = {.next = true};
  music_handle_controls(&next_button);
  TEST_ASSERT_TRUE(music_state.navigation_pending && requested[requests - 1] == 0U);
  set_result(0U, 4U, true);
  music_handle_storage_ready();
  TEST_ASSERT_TRUE(!music_state.navigation_pending &&
                   music_state.selected_page == 0U &&
                   music_state.selected_index == 0U);
  TEST_ASSERT_EQUAL_STRING("0-0", played);

  music_state.page = 0U;
  music_state.selected_page = 0U;
  music_state.selected_index = 0U;
  music_state.selected_count = 2U;
  music_state.selected_has_next = false;
  snprintf(music_state.selected_names[0], sizeof(music_state.selected_names[0]), "%s", "first");
  snprintf(music_state.selected_names[1], sizeof(music_state.selected_names[1]), "%s", "last");
  int prior_requests = requests;
  music_controller_navigate(true);
  TEST_ASSERT_TRUE(requests == prior_requests && music_state.selected_index == 1U);
  TEST_ASSERT_EQUAL_STRING("last", played);
  music_controller_navigate(false);
  TEST_ASSERT_TRUE(requests == prior_requests && music_state.selected_index == 0U);
  TEST_ASSERT_EQUAL_STRING("first", played);

  music_state.selected_count = 4U;
  music_state.selected_index = 3U;
  music_state.selected_has_next = true;
  music_controller_navigate(false);
  TEST_ASSERT_TRUE(requests == prior_requests + 1 && requested[requests - 1] == 1U);
  music_library_open(music_state.page);
  TEST_ASSERT_TRUE(music_state.navigation_pending && music_state.scan_pending);
  TEST_ASSERT_TRUE(requests == prior_requests + 1);
  TEST_ASSERT_TRUE(active_test_screen == &music_library_screen);
  set_result(1U, 4U, true);
  music_handle_storage_ready();
  TEST_ASSERT_TRUE(music_state.scan_pending && requested[requests - 1] == 0U);
  set_result(0U, 4U, true);
  music_handle_storage_ready();
  TEST_ASSERT_TRUE(library_result_valid());
}

static void test_background_navigation_completes_while_equalizer_visible(void) {
  music_state.page = 0U;
  music_state.selected_page = 0U;
  music_state.selected_index = 3U;
  music_state.selected_count = 4U;
  music_state.selected_has_next = true;
  active_test_screen = &music_player_screen;
  music_controller_navigate(false);
  TEST_ASSERT_TRUE(music_state.navigation_pending);
  ui_show_screen(&music_equalizer_screen);
  set_result(1U, 4U, true);
  unsigned before_completion = draw_calls;
  const ui_input_t ready = {.storage_ready = true};
  music_handle_controls(&ready);
  music_equalizer_handle_input(&ready);
  TEST_ASSERT_TRUE(!music_state.navigation_pending && !music_state.scan_pending);
  TEST_ASSERT_EQUAL_STRING("1-0", played);
  TEST_ASSERT_TRUE(draw_calls == before_completion);
  ui_show_screen(&music_player_screen);
  TEST_ASSERT_EQUAL_STRING("1-0", player_name_text);
}

static void test_background_playback_keeps_controls_and_library_independent(void) {
  set_result(0U, 4U, true);
  reject_scan = true;
  music_library_open(0U);
  TEST_ASSERT_TRUE(saw_scan_error && music_state.scan_start_failed &&
                   !library_result_valid());
  reject_scan = false;
  music_library_open(1U);
  TEST_ASSERT_TRUE(music_state.scan_pending && !music_state.scan_start_failed);
  TEST_ASSERT_TRUE(music_state.page == 1U && music_state.scan_page == 1U &&
                   requested[requests - 1] == 1U);

  /* A scan finishing on another screen must not paint a hidden music page. */
  ui_show_screen(&background_screen);
  const ui_input_t ready = {.storage_ready = true};
  unsigned before_background = draw_calls;
  set_result(1U, 4U, true);
  music_handle_controls(&ready);
  TEST_ASSERT_TRUE(!music_state.scan_pending && draw_calls == before_background);

  /* Hardware controls also work before selecting a track. */
  music_state.selected_filename[0] = '\0';
  music_state.selected_count = 0U;
  const ui_input_t no_track = {.play = true, .previous = true, .next = true};
  int prior_requests = requests;
  music_handle_controls(&no_track);
  TEST_ASSERT_TRUE(requests == prior_requests && !music_state.scan_pending);

  /* Background playback keeps its own page while the user browses another. */
  music_state.selected_page = 0U;
  music_state.page = 5U;
  music_state.selected_index = 0U;
  music_state.selected_count = 2U;
  music_state.selected_has_next = false;
  strcpy(music_state.selected_names[0], "first");
  strcpy(music_state.selected_names[1], "second");
  strcpy(music_state.selected_filename, "first");
  audio_state = AUDIO_PLAYING;
  speed = AUDIO_SPEED_1_0X;
  volume = 50U;
  const ui_input_t background = {
      .play = true, .speed = true, .encoder_delta = 4};
  music_handle_controls(&background);
  TEST_ASSERT_TRUE(audio_state == AUDIO_PAUSED && speed == AUDIO_SPEED_1_25X);
  TEST_ASSERT_TRUE(volume == 51U && draw_calls == before_background);
  volume = AUDIO_MAX_VOLUME - 1U;
  const ui_input_t raise_volume = {.encoder_delta = 8};
  music_handle_controls(&raise_volume);
  TEST_ASSERT_TRUE(volume == AUDIO_MAX_VOLUME &&
                   draw_calls == before_background);
  const ui_input_t next_track = {.next = true};
  music_handle_controls(&next_track);
  TEST_ASSERT_TRUE(strcmp(played, "second") == 0 && music_state.selected_index == 1U);
  TEST_ASSERT_TRUE(requests == prior_requests && draw_calls == before_background);

  /* Complete a cross-page skip while another screen is visible. */
  music_state.selected_count = 4U;
  music_state.selected_index = 3U;
  music_state.selected_has_next = true;
  music_handle_controls(&next_track);
  TEST_ASSERT_TRUE(music_state.navigation_pending && requested[requests - 1] == 1U);
  set_result(1U, 4U, true);
  music_handle_controls(&ready);
  TEST_ASSERT_TRUE(strcmp(played, "1-0") == 0 && music_state.selected_page == 1U);
  TEST_ASSERT_TRUE(active_test_screen == &background_screen &&
                   draw_calls == before_background);

  music_open();
  TEST_ASSERT_TRUE(active_test_screen == &music_library_screen);
  ui_show_screen(&music_player_screen);
  TEST_ASSERT_EQUAL_STRING("1-0", player_name_text);
  const ui_input_t play_button = {.play = true};
  music_handle_controls(&play_button);
  music_player_handle_input(&play_button);
  TEST_ASSERT_TRUE(audio_state == AUDIO_PAUSED); /* One press must toggle only once. */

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
  TEST_ASSERT_TRUE(player_play_button.pressed && audio_state == AUDIO_PLAYING);
  const ui_input_t release = {
      .touch_x = touch_x,
      .touch_y = touch_y,
  };
  music_player_handle_input(&release);
  TEST_ASSERT_TRUE(!player_play_button.pressed && audio_state == AUDIO_PAUSED);

  /* Releasing outside the button cancels the click. */
  audio_state = AUDIO_PLAYING;
  music_player_handle_input(&press);
  const ui_input_t release_outside = {
      .touch_x = (int16_t)(player_play_button.rect.x + 300U),
      .touch_y = touch_y,
  };
  music_player_handle_input(&release_outside);
  TEST_ASSERT_TRUE(!player_play_button.pressed &&
                   audio_state == AUDIO_PLAYING);
  audio_state = AUDIO_PAUSED;

  const ui_input_t speaker_button = {.speaker_toggle = true};
  TEST_ASSERT_TRUE(speaker_enabled && displayed_speaker_enabled);
  music_handle_controls(&speaker_button);
  TEST_ASSERT_TRUE(!speaker_enabled && !displayed_speaker_enabled);
  TEST_ASSERT_TRUE(speed == AUDIO_SPEED_1_25X && audio_state == AUDIO_PAUSED);
  music_handle_controls(&speaker_button);
  TEST_ASSERT_TRUE(speaker_enabled && displayed_speaker_enabled);
}

static void test_speed_button_cycles_all_speeds(void) {
  speed = AUDIO_SPEED_1_0X;
  const audio_speed_t expected_speeds[] = {
      AUDIO_SPEED_1_25X, AUDIO_SPEED_1_5X,  AUDIO_SPEED_2_0X,
      AUDIO_SPEED_0_5X,  AUDIO_SPEED_0_75X, AUDIO_SPEED_1_0X};
  const int16_t x =
      (int16_t)(player_speed_button.rect.x + player_speed_button.rect.width / 2U);
  const int16_t y =
      (int16_t)(player_speed_button.rect.y + player_speed_button.rect.height / 2U);
  const ui_input_t press = {
      .touch_x = x, .touch_y = y, .touch_pressed = true, .touch_active = true};
  const ui_input_t release = {.touch_x = x, .touch_y = y};
  for (size_t i = 0U; i < sizeof(expected_speeds) / sizeof(expected_speeds[0]);
       ++i) {
    music_player_handle_input(&press);
    music_player_handle_input(&release);
    TEST_ASSERT_TRUE(speed == expected_speeds[i]);
  }
}

static void test_equalizer_bars_follow_touch(void) {
  equalizer = (audio_eq_t){0};
  ui_show_screen(&music_equalizer_screen);

  ui_input_t drag = {
      .touch_x =
          (int16_t)(equalizer_bars[0].x + equalizer_bars[0].width - 1U),
      .touch_y =
          (int16_t)(equalizer_bars[0].y + equalizer_bars[0].height / 2U),
      .touch_pressed = true,
      .touch_active = true,
  };
  music_equalizer_handle_input(&drag);
  TEST_ASSERT_EQUAL_INT(AUDIO_EQ_GAIN_MAX_DB, equalizer.bass);

  drag.touch_x = (int16_t)(equalizer_bars[0].x + equalizer_bars[0].width / 2U);
  music_equalizer_handle_input(&drag);
  TEST_ASSERT_EQUAL_INT(0, equalizer.bass);

  drag.touch_x = (int16_t)equalizer_bars[1].x;
  drag.touch_y = (int16_t)(equalizer_bars[1].y - 8U);
  music_equalizer_handle_input(&drag);
  TEST_ASSERT_EQUAL_INT(AUDIO_EQ_GAIN_MIN_DB, equalizer.mid);
  TEST_ASSERT_EQUAL_INT(0, equalizer.bass);

  drag.touch_x = (int16_t)(equalizer_bars[2].x + equalizer_bars[2].width / 2U);
  drag.touch_y = (int16_t)equalizer_bars[2].y;
  music_equalizer_handle_input(&drag);
  TEST_ASSERT_EQUAL_INT(0, equalizer.treble);
  TEST_ASSERT_EQUAL_INT(AUDIO_EQ_GAIN_MIN_DB, equalizer.mid);

  drag.touch_x = 0;
  drag.touch_y =
      (int16_t)(equalizer_bars[0].y + equalizer_bars[0].height / 2U);
  music_equalizer_handle_input(&drag);
  TEST_ASSERT_EQUAL_INT(0, equalizer.treble);

  equalizer = (audio_eq_t){.bass = 3, .mid = -4, .treble = 5};
  const ui_input_t reset_press = {
      .touch_x =
          (int16_t)(equalizer_reset_button.rect.x +
                    equalizer_reset_button.rect.width / 2U),
      .touch_y =
          (int16_t)(equalizer_reset_button.rect.y +
                    equalizer_reset_button.rect.height / 2U),
      .touch_pressed = true,
      .touch_active = true,
  };
  music_equalizer_handle_input(&reset_press);
  const ui_input_t reset_release = {
      .touch_x = reset_press.touch_x,
      .touch_y = reset_press.touch_y,
  };
  music_equalizer_handle_input(&reset_release);
  TEST_ASSERT_TRUE(equalizer.bass == 0 && equalizer.mid == 0 &&
                   equalizer.treble == 0);
}

static void test_list_rows_activate_on_release(void) {
  /* List rows use the same press feedback and release activation. */
  set_result(0U, 2U, false);
  music_state.page = 0U;
  music_state.scan_pending = false;
  music_state.scan_start_failed = false;
  music_state.selected_filename[0] = '\0';
  music_library_draw();
  const ui_input_t row_press = {
      .touch_x = MUSIC_ROW_X + 10,
      .touch_y = MUSIC_ROW_TOP + 10,
      .touch_pressed = true,
      .touch_active = true,
  };
  music_library_handle_input(&row_press);
  TEST_ASSERT_TRUE(library_row_buttons[0].pressed &&
                   music_state.selected_filename[0] == '\0');
  const ui_input_t row_release = {
      .touch_x = MUSIC_ROW_X + 10,
      .touch_y = MUSIC_ROW_TOP + 10,
  };
  music_library_handle_input(&row_release);
  TEST_ASSERT_TRUE(!library_row_buttons[0].pressed &&
                   active_test_screen == &music_player_screen);
  TEST_ASSERT_EQUAL_STRING("0-0", music_state.selected_filename);
}

static void test_settings_hub_opens_from_library_and_player(void) {
  set_result(0U, 2U, false);
  music_state.page = 0U;
  music_state.scan_pending = false;
  music_state.scan_start_failed = false;
  music_library_draw();

  const int16_t settings_x =
      (int16_t)(settings_button.rect.x + settings_button.rect.width / 2U);
  const int16_t settings_y =
      (int16_t)(settings_button.rect.y + settings_button.rect.height / 2U);
  const ui_input_t settings_press = {
      .touch_x = settings_x,
      .touch_y = settings_y,
      .touch_pressed = true,
      .touch_active = true,
  };
  music_library_handle_input(&settings_press);
  TEST_ASSERT_TRUE(settings_button.pressed);
  const ui_input_t settings_release = {
      .touch_x = settings_x,
      .touch_y = settings_y,
  };
  music_library_handle_input(&settings_release);
  TEST_ASSERT_TRUE(active_test_screen == &settings_screen);

  ui_show_screen(&music_player_screen);
  music_player_handle_input(&settings_press);
  music_player_handle_input(&settings_release);
  TEST_ASSERT_TRUE(active_test_screen == &settings_screen);

  const int16_t gui_x = (int16_t)(settings_gui_test_button.rect.x +
                                  settings_gui_test_button.rect.width / 2U);
  const int16_t gui_y = (int16_t)(settings_gui_test_button.rect.y +
                                  settings_gui_test_button.rect.height / 2U);
  const ui_input_t gui_press = {
      .touch_x = gui_x,
      .touch_y = gui_y,
      .touch_pressed = true,
      .touch_active = true,
  };
  music_settings_handle_input(&gui_press);
  const ui_input_t gui_release = {.touch_x = gui_x, .touch_y = gui_y};
  music_settings_handle_input(&gui_release);
  TEST_ASSERT_TRUE(gui_test_return_screen == &settings_screen);

  ui_show_screen(&settings_screen);
  const int16_t ble_x = (int16_t)(settings_ble_button.rect.x +
                                  settings_ble_button.rect.width / 2U);
  const int16_t ble_y = (int16_t)(settings_ble_button.rect.y +
                                  settings_ble_button.rect.height / 2U);
  const ui_input_t ble_press = {
      .touch_x = ble_x,
      .touch_y = ble_y,
      .touch_pressed = true,
      .touch_active = true,
  };
  music_settings_handle_input(&ble_press);
  const ui_input_t ble_release = {.touch_x = ble_x, .touch_y = ble_y};
  music_settings_handle_input(&ble_release);
  TEST_ASSERT_TRUE(ble_settings_return_screen == &settings_screen);

  const int16_t perf_x = (int16_t)(settings_perf_button.rect.x +
                                   settings_perf_button.rect.width / 2U);
  const int16_t perf_y = (int16_t)(settings_perf_button.rect.y +
                                   settings_perf_button.rect.height / 2U);
  const ui_input_t perf_press = {
      .touch_x = perf_x,
      .touch_y = perf_y,
      .touch_pressed = true,
      .touch_active = true,
  };
  music_settings_handle_input(&perf_press);
  const ui_input_t perf_release = {.touch_x = perf_x, .touch_y = perf_y};
  music_settings_handle_input(&perf_release);
  TEST_ASSERT_TRUE(performance_return_screen == &settings_screen);
}

static void test_settings_back_reloads_library_after_background_scan(void) {
  set_result(0U, 4U, true);
  music_state.page = 0U;
  music_state.scan_pending = false;
  music_state.scan_start_failed = false;
  music_state.selected_page = 0U;
  music_state.selected_index = 3U;
  music_state.selected_count = 4U;
  music_state.selected_has_next = true;
  memcpy(music_state.selected_names, result.names, sizeof(music_state.selected_names));

  music_settings_open(&music_library_screen);
  music_controller_navigate(false);
  TEST_ASSERT_TRUE(music_state.navigation_pending && music_state.scan_pending);

  set_result(1U, 4U, true);
  const ui_input_t ready = {.storage_ready = true};
  music_handle_controls(&ready);
  TEST_ASSERT_TRUE(!music_state.navigation_pending && !music_state.scan_pending);
  TEST_ASSERT_TRUE(storage_result()->page == 1U && music_state.page == 0U);

  int prior_requests = requests;
  back_clicked = true;
  const ui_input_t back = {0};
  music_settings_handle_input(&back);
  TEST_ASSERT_TRUE(active_test_screen == &music_library_screen);
  TEST_ASSERT_TRUE(music_state.scan_pending && music_state.scan_page == 0U);
  TEST_ASSERT_TRUE(requests == prior_requests + 1);
  TEST_ASSERT_TRUE(requested[requests - 1] == 0U);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_encoder_counter_wraps_in_both_directions);
  RUN_TEST(test_encoder_discards_outward_counts_at_volume_limit);
  RUN_TEST(test_encoder_interrupt_only_notifies_ui_when_kernel_is_active);
  RUN_TEST(test_player_skip_icons_have_end_bars);
  RUN_TEST(test_navigation_handles_page_boundaries_busy_and_scan_errors);
  RUN_TEST(test_navigation_wraps_and_preserves_library_scan);
  RUN_TEST(test_background_navigation_completes_while_equalizer_visible);
  RUN_TEST(test_background_playback_keeps_controls_and_library_independent);
  RUN_TEST(test_speed_button_cycles_all_speeds);
  RUN_TEST(test_equalizer_bars_follow_touch);
  RUN_TEST(test_list_rows_activate_on_release);
  RUN_TEST(test_settings_hub_opens_from_library_and_player);
  RUN_TEST(test_settings_back_reloads_library_after_background_scan);
  return UNITY_END();
}
