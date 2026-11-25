#ifndef UI_GUI_TEST_H
#define UI_GUI_TEST_H

#include "ui/screen.h"

/* Open the display and touch diagnostics page. Back returns to return_screen,
 * which must remain valid while this page is visible. */
void ui_open_gui_test(const ui_screen_t *return_screen);

#endif
