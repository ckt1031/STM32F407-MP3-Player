#include "ui/screen.h"

#include "ui/music.h"

static const ui_screen_t *visible_screen;

void ui_show_screen(const ui_screen_t *screen) {
  visible_screen = screen;
  music_screen_entered(screen);
  visible_screen->draw();
}

void ui_dispatch_input(const ui_input_t *input) {
  visible_screen->handle_input(input);
}

#ifdef AUDIO_BENCHMARK_INTEGRATION
void ui_test_tap(int16_t x, int16_t y) {
  ui_input_t input = {
      .touch_x = x,
      .touch_y = y,
      .touch_pressed = true,
      .touch_active = true,
  };
  ui_dispatch_input(&input);
  input.touch_pressed = false;
  input.touch_active = false;
  ui_dispatch_input(&input);
}
#endif
