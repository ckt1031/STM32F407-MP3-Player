#include "../../Application/Src/gui/pages/gui_music.c"
#include <assert.h>
#include <stdio.h>
static uint32_t requested[32];
static int requests;
static ble_player_command_t remote_commands[2];
static size_t remote_count;
static size_t remote_next;
static unsigned pauses;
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
  (void)obj;
  return "";
}
void lv_label_set_text_static(lv_obj_t *obj, const char *text) {
  (void)obj;
  (void)text;
}
static storage_result_t result;
const storage_result_t *storage_result(void) { return &result; }
bool audio_play(const char *name) {
  (void)name;
  return true;
}
void ble_player_set_title(const char *title) { (void)title; }
static lv_obj_t *active_screen;
lv_obj_t *lv_screen_active(void) { return active_screen; }
void lv_screen_load(lv_obj_t *screen) { active_screen = screen; }
bool audio_stop(void) { return true; }
void lv_label_set_text(lv_obj_t *obj, const char *text) {
  (void)obj;
  (void)text;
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
int main(void) {
  player_screen = (lv_obj_t *)(uintptr_t)1;
  music_screen = (lv_obj_t *)(uintptr_t)2;
  active_screen = player_screen;
  page = 1;
  selected_index = 1;
  selected_count = 4;
  selected_has_next = true;
  gui_music_navigate(true);
  assert(scan_pending && requests == 1 && requested[0] == 1);
  gui_music_navigate(true);
  gui_music_navigate(false);
  assert(requests == 1 && navigation_count == 2);
  result.count = 4;
  result.has_next = true;
  gui_music_ready();
  assert(requests == 2 && requested[1] == 0 && navigation_count == 1);
  gui_music_ready();
  assert(requests == 3 && requested[2] == 1 && navigation_count == 0);
  gui_music_ready();
  assert(!scan_pending && page == 1 && selected_index == 0);
  /* A bounded burst keeps eight requests and reports the next one as busy. */
  gui_music_navigate(false);
  for (unsigned i = 0; i < MUSIC_NAVIGATION_CAPACITY; ++i)
    gui_music_navigate(false);
  assert(navigation_count == MUSIC_NAVIGATION_CAPACITY && !command_busy);
  gui_music_navigate(false);
  assert(navigation_count == MUSIC_NAVIGATION_CAPACITY && command_busy);
  /* A storage error ends the pending sequence. */
  result.error = true;
  gui_music_ready();
  assert(!scan_pending && navigation_count == 0 && navigation_error);
  result.error = false;
  page = 0;
  selected_index = 0;
  selected_count = 4;
  selected_has_next = true;
  gui_music_navigate(true);
  assert(requested[requests - 1] == UINT32_MAX);
  result.page = 2;
  result.count = 2;
  result.has_next = false;
  gui_music_ready();
  assert(page == 2 && selected_index == 1 && !selected_has_next);
  gui_music_navigate(false);
  assert(requested[requests - 1] == 0);
  result.count = 4;
  result.has_next = true;
  gui_music_ready();
  assert(page == 0 && selected_index == 0);
  /* A later remote pause waits for the skip's scan and play command. */
  remote_commands[0].opcode = 4;
  remote_commands[1].opcode = 2;
  remote_count = 2;
  gui_music_remote_process(NULL);
  assert(navigation_pending && remote_next == 1 && pauses == 0);
  gui_music_remote_process(NULL);
  assert(remote_next == 1 && pauses == 0);
  gui_music_ready();
  gui_music_remote_process(NULL);
  assert(remote_next == 2 && pauses == 1);
  /* Wrap also selects the correct track when both ends are on one page. */
  selected_count = result.count = 1;
  selected_has_next = result.has_next = false;
  gui_music_navigate(true);
  result.page = 0;
  gui_music_ready();
  assert(page == 0 && selected_index == 0);
  gui_music_navigate(false);
  gui_music_ready();
  assert(page == 0 && selected_index == 0);
  /* Returning to the library while a last-page scan is pending reloads
   * the requested library page instead of displaying the last page as it. */
  selected_count = result.count = 4;
  selected_has_next = result.has_next = true;
  gui_music_navigate(true);
  assert(requested[requests - 1] == UINT32_MAX);
  gui_music_player_back(NULL);
  gui_music_enter(NULL);
  result.page = 2;
  result.count = 2;
  result.has_next = false;
  int prior_requests = requests;
  gui_music_ready();
  assert(scan_pending && requests == prior_requests + 1);
  assert(requested[requests - 1] == 0 && page == 0);
  result.page = 0;
  result.count = 4;
  result.has_next = true;
  gui_music_ready();
  assert(!scan_pending && page == 0);
  puts("Music navigation burst tests passed");
  return 0;
}
