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
