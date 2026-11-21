#ifndef UI_BUTTON_H
#define UI_BUTTON_H

#include "ui/screen.h"
#include <stdbool.h>
#include <stdint.h>

/* A button owns its pressed state. The border turns white while pressed and
 * the centre stays free for a label or a caller-drawn icon. */
typedef struct {
  ui_rect_t rect;
  uint16_t face;
  bool pressed;
} ui_button_t;

/* Draw a complete text button. Alignment is centred. */
void ui_button_draw(const ui_button_t *button, const char *label,
                    uint16_t text_color);

/* Draw only the face and bevel for a button with custom content. */
void ui_button_draw_frame(const ui_button_t *button);

/* Update press feedback and return true once when a press is released. */
bool ui_button_update(ui_button_t *button, const ui_input_t *input);

#endif
