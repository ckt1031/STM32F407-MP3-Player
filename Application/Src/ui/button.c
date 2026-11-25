#include "ui/button.h"

#include "ui/draw.h"
#include "ui/font8x16.h"
#include "ui/theme.h"

/* Repaint only the border. The centre is untouched so labels and icons
 * survive a press without a full-screen redraw. */
static void ui_button_border(const ui_button_t *button, bool pressed) {
  const ui_rect_t *rect = &button->rect;
  uint16_t color = pressed ? UI_THEME_TEXT : UI_THEME_BUTTON_BORDER;
  ui_draw_fill(rect->x, rect->y, rect->width, 1U, color);
  ui_draw_fill(rect->x, (uint16_t)(rect->y + rect->height - 1U), rect->width,
               1U, color);
  ui_draw_fill(rect->x, rect->y, 1U, rect->height, color);
  ui_draw_fill((uint16_t)(rect->x + rect->width - 1U), rect->y, 1U,
               rect->height, color);
}

void ui_button_draw_frame(const ui_button_t *button) {
  ui_draw_fill(button->rect.x, button->rect.y, button->rect.width,
               button->rect.height, button->face);
  if (!button->borderless) {
    ui_button_border(button, button->pressed && !button->disabled);
  }
}

void ui_button_draw(const ui_button_t *button, const char *label,
                    uint16_t text_color) {
  ui_button_draw_frame(button);
  uint16_t label_y =
      (uint16_t)(button->rect.y +
                 (button->rect.height - UI_FONT8X16_HEIGHT) / 2U);
  ui_draw_text((uint16_t)(button->rect.x + 1U), label_y,
               (uint16_t)(button->rect.width - 2U), label,
               button->disabled ? UI_THEME_MUTED : text_color, button->face,
               UI_ALIGN_CENTER);
}

bool ui_button_update(ui_button_t *button, const ui_input_t *input) {
  if (button->disabled) {
    button->pressed = false;
    return false;
  }
  if (!button->pressed) {
    if (input->touch_pressed && ui_input_contains(input, button->rect)) {
      button->pressed = true;
      if (!button->borderless) {
        ui_button_border(button, true);
      }
    }
    return false;
  }

  if (input->touch_active) {
    return false;
  }

  button->pressed = false;
  if (!button->borderless) {
    ui_button_border(button, false);
  }
  return ui_input_contains(input, button->rect);
}
