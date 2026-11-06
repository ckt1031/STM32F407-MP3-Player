#include "gui_audio_test.h"

#include "audio.h"
#include "cmsis_os2.h"
#include "gpio/gpio_buttons.h"

#define PLAY_DEBOUNCE_MS 50U

static lv_obj_t *audio_screen;
static lv_obj_t *audio_status;
static lv_obj_t *play_label;
static bool playing;
static bool play_press_seen;
static uint32_t last_play_tick;

static void gui_audio_test_toggle(void) {
  if (playing) {
    audio_test_stop();
    playing = false;
    lv_label_set_text(audio_status, "Paused");
  } else {
    playing = audio_test_start();
    lv_label_set_text(audio_status,
                      playing ? "Playing" : "Could not start audio");
  }
  lv_label_set_text(play_label, playing ? "Pause" : "Play");
}

void gui_audio_test_handle_input(uint32_t flags) {
  if ((flags & GPIO_BUTTON_PLAY) == 0U || lv_screen_active() != audio_screen) {
    return;
  }
  uint32_t now = osKernelGetTickCount();
  uint32_t debounce_ticks =
      (uint32_t)(((uint64_t)PLAY_DEBOUNCE_MS * osKernelGetTickFreq() + 999U) /
                 1000U);
  if (play_press_seen && (uint32_t)(now - last_play_tick) < debounce_ticks) {
    return;
  }
  play_press_seen = true;
  last_play_tick = now;
  gui_audio_test_toggle();
}

static void gui_audio_test_clicked(lv_event_t *event) {
  (void)event;
  gui_audio_test_toggle();
}

static void gui_audio_test_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_audio_test_enter(lv_event_t *event) {
  (void)event;
  playing = audio_test_start();
  lv_label_set_text(audio_status,
                    playing ? "Playing" : "Could not start audio");
  lv_label_set_text(play_label, playing ? "Pause" : "Play");
}

static void gui_audio_test_leave(lv_event_t *event) {
  (void)event;
  audio_test_stop();
  playing = false;
}

void gui_audio_test_create(lv_obj_t *screen, lv_obj_t *home) {
  audio_screen = screen;
  lv_obj_t *back = lv_button_create(screen);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_audio_test_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text(title, "Sine Wave Test");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

  audio_status = lv_label_create(screen);
  lv_label_set_text(audio_status, "Paused");
  lv_obj_align(audio_status, LV_ALIGN_TOP_MID, 0, 80);
  lv_obj_t *description = lv_label_create(screen);
  lv_label_set_text(description, "Approx. 1 kHz\nLow level, both channels");
  lv_obj_align(description, LV_ALIGN_TOP_MID, 0, 115);

  lv_obj_t *play = lv_button_create(screen);
  lv_obj_set_size(play, 120, 45);
  lv_obj_align(play, LV_ALIGN_TOP_MID, 0, 175);
  play_label = lv_label_create(play);
  lv_label_set_text(play_label, "Play");
  lv_obj_center(play_label);
  lv_obj_add_event_cb(play, gui_audio_test_clicked, LV_EVENT_CLICKED, NULL);

  lv_obj_add_event_cb(screen, gui_audio_test_enter, LV_EVENT_SCREEN_LOAD_START,
                      NULL);
  lv_obj_add_event_cb(screen, gui_audio_test_leave,
                      LV_EVENT_SCREEN_UNLOAD_START, NULL);
}
