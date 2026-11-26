#include "ui/music.h"

#include "music_internal.h"

void music_open(void) { music_library_open(0U); }

void music_handle_controls(const ui_input_t *input) {
  music_controller_handle_controls(input);
}

void music_service(void) { music_controller_service(); }
