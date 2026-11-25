#ifndef UI_BUTTON_H
#define UI_BUTTON_H

#include "ui/screen.h"
#include <stdbool.h>
#include <stdint.h>

/* A button owns its pressed state. Set disabled to suppress input and use
 * muted text, or borderless to omit the border and its press feedback. */
typedef struct {
  ui_rect_t rect;
  uint16_t face;
  bool pressed;
  bool disabled;
  bool borderless;
} ui_button_t;

/* Draw a complete text button. Alignment is centred. */
void ui_button_draw(const ui_button_t *button, const char *label,
                    uint16_t text_color);

/* Draw the face and optional border for a button with custom content. */
void ui_button_draw_frame(const ui_button_t *button);

/* Update press feedback and return true once when a press is released inside
 * the button. A release elsewhere cancels the click. */
bool ui_button_update(ui_button_t *button, const ui_input_t *input);

#endif
