#include "../../Application/Src/gui/pages/gui_music.c"
#include <assert.h>
#include <stdio.h>
static uint32_t requested[32];
static int requests;
static ble_player_command_t remote_commands[2];
static size_t remote_count;
static size_t remote_next;
static unsigned pauses;
static char played[STORAGE_NAME_SIZE];
static char displayed_track[STORAGE_NAME_SIZE];
static bool reject_play;
void audio_set_volume(uint8_t value) { (void)value; }
void audio_set_filter(audio_filter_t value) { (void)value; }
audio_filter_t audio_get_filter(void) { return AUDIO_FILTER_BYPASS; }
bool audio_set_eq(audio_eq_t value) { (void)value; return true; }
audio_eq_t audio_get_eq(void) { return (audio_eq_t){0}; }
void lv_slider_set_value(lv_obj_t *obj, int32_t value, lv_anim_enable_t anim) {
  (void)obj; (void)value; (void)anim;
}
bool ble_player_take_command(ble_player_command_t *command) {
  if (remote_next == remote_count)
    return false;
  *command = remote_commands[remote_next++];
  return true;
}
bool audio_set_playing(bool playing, const char *filename) {
  (void)filename;
  if (!playing)
    ++pauses;
  return true;
}
bool storage_request(uint32_t target) {
  requested[requests++] = target;
  return true;
}
bool storage_request_last(void) {
  requested[requests++] = UINT32_MAX;
  return true;
}
audio_state_t audio_get_state(void) { return AUDIO_STOPPED; }
char *lv_label_get_text(const lv_obj_t *obj) {
  return obj == player_name ? displayed_track : "";
}
void lv_label_set_text_static(lv_obj_t *obj, const char *text) {
  (void)obj;
  (void)text;
}
static storage_result_t result;
const storage_result_t *storage_result(void) { return &result; }
bool audio_play(const char *name) {
  if (reject_play) return false;
  strcpy(played, name);
  return true;
}
void ble_player_set_title(const char *title) { (void)title; }
static lv_obj_t *active_screen;
lv_obj_t *lv_screen_active(void) { return active_screen; }
void lv_screen_load(lv_obj_t *screen) { active_screen = screen; }
bool audio_stop(void) { return true; }
void lv_label_set_text(lv_obj_t *obj, const char *text) {
  if (obj == player_name) strcpy(displayed_track, text);
}
lv_color_t lv_color_white(void) { return (lv_color_t){0}; }
lv_color_t lv_color_black(void) { return (lv_color_t){0}; }
void lv_label_set_text_fmt(lv_obj_t *obj, const char *fmt, ...) {
  (void)obj;
  (void)fmt;
}
void lv_obj_add_state(lv_obj_t *obj, lv_state_t state) {
  (void)obj;
  (void)state;
}
void lv_obj_remove_state(lv_obj_t *obj, lv_state_t state) {
  (void)obj;
  (void)state;
}
void lv_obj_set_clickable(lv_obj_t *obj, bool enabled) {
  (void)obj;
  (void)enabled;
}
void lv_obj_set_hidden(lv_obj_t *obj, bool enabled) {
  (void)obj;
  (void)enabled;
}
void lv_obj_set_style_bg_opa(lv_obj_t *obj, lv_opa_t value,
                             lv_style_selector_t selector) {
  (void)obj;
  (void)value;
  (void)selector;
}
void lv_obj_set_style_text_color(lv_obj_t *obj, lv_color_t value,
                                 lv_style_selector_t selector) {
  (void)obj;
  (void)value;
  (void)selector;
}
static void set_result(uint32_t result_page, size_t count, bool has_next) {
  memset(&result, 0, sizeof(result));
  result.page = result_page;
  result.count = count;
  result.has_next = has_next;
  for (size_t i = 0; i < count; ++i)
    snprintf(result.names[i], sizeof(result.names[i]), "%lu-%zu",
             (unsigned long)result_page, i);
}

int main(void) {
  player_screen = (lv_obj_t *)(uintptr_t)1;
  music_screen = (lv_obj_t *)(uintptr_t)2;
  player_name = (lv_obj_t *)(uintptr_t)3;
  active_screen = player_screen;
  page = 1;
  selected_index = 1;
  selected_count = 4;
  selected_has_next = true;
  set_result(1, 4, true);
  memcpy(selected_names, result.names, sizeof(selected_names));

  /* Within a page no storage scan is needed, in either direction. */
  gui_music_navigate(true);
  assert(requests == 0 && selected_index == 0 && strcmp(played, "1-0") == 0);
  assert(strcmp(displayed_track, "1-0") == 0);
  gui_music_navigate(false);
  assert(requests == 0 && selected_index == 1 && strcmp(played, "1-1") == 0);
  /* A rejected audio command keeps the old selection. */
  reject_play = true;
  gui_music_navigate(false);
  assert(command_busy && selected_index == 1);
  assert(strcmp(displayed_track, "1-1") == 0);
  reject_play = false;

  /* Repeated skips wait for a boundary scan, then consume cached tracks. */
  selected_index = 0;
  gui_music_navigate(true);
  assert(scan_pending && requests == 1 && requested[0] == 0);
  gui_music_navigate(true);
  gui_music_navigate(false);
  assert(navigation_count == 2);
  set_result(0, 4, true);
  gui_music_ready();
  assert(!scan_pending && page == 0 && selected_index == 3);
  assert(navigation_count == 0 && strcmp(played, "0-3") == 0);
  assert(strcmp(displayed_track, "0-3") == 0);
  assert(requests == 1);

  /* A bounded burst reports busy; an error clears pending skips. */
  gui_music_navigate(false);
  assert(scan_pending && requested[1] == 1);
  for (unsigned i = 0; i < MUSIC_NAVIGATION_CAPACITY; ++i)
    gui_music_navigate(false);
  gui_music_navigate(false);
  assert(navigation_count == MUSIC_NAVIGATION_CAPACITY && command_busy);
  set_result(1, 4, true);
  result.error = true;
  gui_music_ready();
  assert(!scan_pending && navigation_count == 0 && navigation_error);

  /* Wrap from first to last page and back. */
  page = 0;
  selected_index = 0;
  selected_count = 4;
  selected_has_next = true;
  gui_music_navigate(true);
  assert(requested[requests - 1] == UINT32_MAX);
  set_result(2, 2, false);
  gui_music_ready();
  assert(page == 2 && selected_index == 1 && strcmp(played, "2-1") == 0);
  gui_music_navigate(false);
  assert(requested[requests - 1] == 0);
  set_result(0, 4, true);
  gui_music_ready();
  assert(page == 0 && selected_index == 0 && strcmp(played, "0-0") == 0);

  /* A rejected boundary play keeps the old page and its cached names. */
  selected_index = 3;
  gui_music_navigate(false);
  set_result(1, 4, true);
  reject_play = true;
  gui_music_ready();
  assert(command_busy && page == 0 && selected_index == 3);
  assert(strcmp(selected_names[3], "0-3") == 0);
  reject_play = false;

  /* A remote pause stays behind a skip waiting for its scan. */
  selected_index = 3;
  remote_commands[0].opcode = 4;
  remote_commands[1].opcode = 2;
  remote_count = 2;
  gui_music_remote_process(NULL);
  assert(navigation_pending && remote_next == 1 && pauses == 0);
  set_result(1, 4, true);
  gui_music_ready();
  gui_music_remote_process(NULL);
  assert(remote_next == 2 && pauses == 1);

  /* Single-page wrap uses the cached names. */
  page = 0;
  selected_index = 0;
  selected_count = 2;
  selected_has_next = false;
  strcpy(selected_names[0], "first");
  strcpy(selected_names[1], "last");
  int prior_requests = requests;
  gui_music_navigate(true);
  assert(requests == prior_requests && selected_index == 1 && strcmp(played, "last") == 0);
  gui_music_navigate(false);
  assert(requests == prior_requests && selected_index == 0 && strcmp(played, "first") == 0);

  /* Leaving during a last-page scan reloads the library page. */
  selected_count = 4;
  selected_has_next = true;
  gui_music_navigate(true);
  assert(requested[requests - 1] == UINT32_MAX);
  gui_music_player_back(NULL);
  gui_music_enter(NULL);
  set_result(2, 2, false);
  prior_requests = requests;
  gui_music_ready();
  assert(scan_pending && requests == prior_requests + 1);
  assert(requested[requests - 1] == 0 && page == 0);
  set_result(0, 4, true);
  gui_music_ready();
  assert(!scan_pending && page == 0);
  puts("Music navigation tests passed");
  return 0;
}
