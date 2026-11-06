#include "gui_audio_test.h"

#include "audio/audio.h"
#include "audio/audio_output.h"
#include "cmsis_os2.h"
#include "gpio/gpio_buttons.h"
#include "gpio/gpio_rotatary_enc.h"

#define BUTTON_DEBOUNCE_MS 50U
#define VOLUME_MAX 100

static lv_obj_t *audio_screen;
static lv_obj_t *audio_status;
static lv_obj_t *play_label;
static lv_obj_t *speed_label;
static lv_obj_t *source_menu;
static lv_obj_t *speaker_label;
static lv_obj_t *volume_slider;
static lv_obj_t *volume_label;
static bool playing;
static bool speaker_enabled = true;
static int32_t volume = VOLUME_MAX;
static int32_t encoder_partial_counts;
static bool play_press_seen;
static uint32_t last_play_tick;
static bool speed_press_seen;
static uint32_t last_speed_tick;
static uint8_t speed = 4U;
static audio_test_source_t source = AUDIO_TEST_SINE_FIXED;

static bool gui_audio_test_button_press(bool *seen, uint32_t *last_tick) {
  uint32_t now = osKernelGetTickCount();
  uint32_t debounce_ticks =
      (uint32_t)(((uint64_t)BUTTON_DEBOUNCE_MS * osKernelGetTickFreq() + 999U) /
                 1000U);
  if (*seen && (uint32_t)(now - *last_tick) < debounce_ticks) {
    return false;
  }
  *seen = true;
  *last_tick = now;
  return true;
}

static void gui_audio_test_source_changed(lv_event_t *event) {
  (void)event;
  /* Menu entries follow audio_test_source_t order. */
  audio_test_source_t selected =
      (audio_test_source_t)lv_dropdown_get_selected(source_menu);
  if (!audio_test_set_source(selected)) {
    lv_dropdown_set_selected(source_menu, (uint16_t)source);
    playing = false;
    lv_label_set_text(audio_status, "Audio error");
    lv_label_set_text(play_label, "Play");
    return;
  }
  source = selected;
}

static void gui_audio_test_speaker_clicked(lv_event_t *event) {
  (void)event;
  speaker_enabled = !speaker_enabled;
  audio_output_set_speaker_enabled(speaker_enabled);
  lv_label_set_text(speaker_label, speaker_enabled ? "Speaker Off" : "Speaker On");
}

static void gui_audio_test_volume_set(int32_t value) {
  if (value == volume) {
    return;
  }
  if (!audio_test_set_volume((uint8_t)value)) {
    playing = false;
    lv_label_set_text(audio_status, "Audio error");
    lv_label_set_text(play_label, "Play");
    lv_slider_set_value(volume_slider, volume, LV_ANIM_OFF);
    return;
  }
  volume = value;
  lv_slider_set_value(volume_slider, volume, LV_ANIM_OFF);
  lv_label_set_text_fmt(volume_label, "Volume: %d%%", (int)volume);
}

static void gui_audio_test_volume_changed(lv_event_t *event) {
  lv_obj_t *slider = lv_event_get_target(event);
  gui_audio_test_volume_set(lv_slider_get_value(slider));
}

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

static void gui_audio_test_speed_next(void) {
  uint8_t next = speed == 3U ? 4U : speed == 4U ? 5U : 3U;
  if (!audio_test_set_speed(next)) {
    playing = false;
    lv_label_set_text(audio_status, "Audio error");
    lv_label_set_text(play_label, "Play");
    return;
  }
  speed = next;
  lv_label_set_text(speed_label, speed == 3U ? "0.75x" :
                                speed == 4U ? "1.0x" : "1.25x");
}

static void gui_audio_test_speed_clicked(lv_event_t *event) {
  (void)event;
  gui_audio_test_speed_next();
}

void gui_audio_test_handle_input(uint32_t flags, int32_t encoder_delta) {
  if (lv_screen_active() != audio_screen) {
    return;
  }
  if ((flags & GPIO_ROTATARY_ENC_FLAG) != 0U) {
    int32_t value = gpio_rotatary_enc_adjust(
        volume, encoder_delta, &encoder_partial_counts, 0, VOLUME_MAX);
    gui_audio_test_volume_set(value);
  }
  if ((flags & GPIO_BUTTON_PLAY) != 0U &&
      gui_audio_test_button_press(&play_press_seen, &last_play_tick)) {
    gui_audio_test_toggle();
  }
  if ((flags & GPIO_BUTTON_SPEED) != 0U &&
      gui_audio_test_button_press(&speed_press_seen, &last_speed_tick)) {
    gui_audio_test_speed_next();
  }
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
  encoder_partial_counts = 0;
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
  lv_obj_align(audio_status, LV_ALIGN_TOP_MID, 0, 55);
  source_menu = lv_dropdown_create(screen);
  lv_dropdown_set_options(source_menu, "Fixed 1000 Hz\nSweep 750-1250 Hz\n"
                                      "Sweep 300-1200 Hz\nSweep 500-5000 Hz");
  lv_obj_set_width(source_menu, 210);
  lv_obj_align(source_menu, LV_ALIGN_TOP_MID, 0, 80);
  lv_obj_add_event_cb(source_menu, gui_audio_test_source_changed,
                      LV_EVENT_VALUE_CHANGED, NULL);

  lv_obj_t *play = lv_button_create(screen);
  lv_obj_set_size(play, 90, 45);
  lv_obj_set_pos(play, 22, 135);
  play_label = lv_label_create(play);
  lv_label_set_text(play_label, "Play");
  lv_obj_center(play_label);
  lv_obj_add_event_cb(play, gui_audio_test_clicked, LV_EVENT_CLICKED, NULL);

  lv_obj_t *speed_button = lv_button_create(screen);
  lv_obj_set_size(speed_button, 100, 45);
  lv_obj_set_pos(speed_button, 120, 135);
  speed_label = lv_label_create(speed_button);
  lv_label_set_text(speed_label, "1.0x");
  lv_obj_center(speed_label);
  lv_obj_add_event_cb(speed_button, gui_audio_test_speed_clicked,
                      LV_EVENT_CLICKED, NULL);

  lv_obj_t *speaker_button = lv_button_create(screen);
  lv_obj_set_size(speaker_button, 150, 40);
  lv_obj_align(speaker_button, LV_ALIGN_TOP_MID, 0, 190);
  speaker_label = lv_label_create(speaker_button);
  lv_label_set_text(speaker_label, "Speaker Off");
  lv_obj_center(speaker_label);
  lv_obj_add_event_cb(speaker_button, gui_audio_test_speaker_clicked,
                      LV_EVENT_CLICKED, NULL);

  volume_label = lv_label_create(screen);
  lv_label_set_text(volume_label, "Volume: 100%");
  lv_obj_align(volume_label, LV_ALIGN_TOP_MID, 0, 245);

  volume_slider = lv_slider_create(screen);
  lv_obj_set_size(volume_slider, 190, 12);
  lv_obj_align(volume_slider, LV_ALIGN_TOP_MID, 0, 275);
  lv_slider_set_range(volume_slider, 0, VOLUME_MAX);
  lv_slider_set_value(volume_slider, volume, LV_ANIM_OFF);
  lv_obj_add_event_cb(volume_slider, gui_audio_test_volume_changed,
                      LV_EVENT_VALUE_CHANGED, NULL);

  lv_obj_add_event_cb(screen, gui_audio_test_enter, LV_EVENT_SCREEN_LOAD_START,
                      NULL);
  lv_obj_add_event_cb(screen, gui_audio_test_leave,
                      LV_EVENT_SCREEN_UNLOAD_START, NULL);
}
