#ifndef UI_PAGE_H
#define UI_PAGE_H

#include "ui/screen.h"

#define UI_PAGE_HEADER_HEIGHT 56U

void ui_page_draw(const char *title);
void ui_page_draw_back(void);
bool ui_page_back_pressed(const ui_input_t *input);

#endif
