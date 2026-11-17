#ifndef UI_PAGE_H
#define UI_PAGE_H

#include "ui/screen.h"

#define UI_PAGE_HEADER_HEIGHT 56U
#define UI_PAGE_BACK_X 8U
#define UI_PAGE_BACK_Y 8U
#define UI_PAGE_BACK_WIDTH 52U
#define UI_PAGE_BACK_HEIGHT 44U

void ui_page_draw(const char *title);
bool ui_page_back_pressed(const ui_input_t *input);

#endif
