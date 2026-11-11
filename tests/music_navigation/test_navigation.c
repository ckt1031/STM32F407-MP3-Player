#include "../../Application/Src/gui/pages/gui_music.c"
#include <assert.h>
#include <stdio.h>
static uint32_t requested[32];
static int requests;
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
lv_obj_t *lv_screen_active(void) { return player_screen; }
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
  puts("Music navigation burst tests passed");
  return 0;
}
