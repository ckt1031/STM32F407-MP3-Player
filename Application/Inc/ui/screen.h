#ifndef UI_SCREEN_H
#define UI_SCREEN_H

#include <stdbool.h>
#include <stdint.h>

/* Rectangles use top-left coordinates and a width and height in pixels.
 * Hit tests include the left/top edges and exclude the right/bottom edges. */
typedef struct {
  uint16_t x;
  uint16_t y;
  uint16_t width;
  uint16_t height;
} ui_rect_t;

/* One UI-loop snapshot. touch_pressed is the transition into a press and
 * touch_active remains true while held. touch_x/y are display coordinates;
 * on release they are the last coordinates sampled while pressed, and
 * touch_irq_active is the sampled active-low controller IRQ level. */
typedef struct {
  bool play;
  bool previous;
  bool next;
  bool speed;
  bool speaker_toggle;
  bool cycle_repeat;
  bool storage_ready;
  int32_t encoder_delta;
  int16_t touch_x;
  int16_t touch_y;
  bool touch_pressed;
  bool touch_active;
  bool touch_irq_active;
} ui_input_t;

/* A screen draws itself when selected and handles snapshots in the UI task.
 * Screen objects must remain valid while selected. */
typedef struct {
  void (*draw)(void);
  void (*handle_input)(const ui_input_t *input);
} ui_screen_t;

/* Show a screen immediately, then route input snapshots to the visible
 * screen. Both run in the UI task. */
void ui_show_screen(const ui_screen_t *screen);
void ui_dispatch_input(const ui_input_t *input);
/* Compare screen identities without exposing the router's current pointer. */
bool ui_screen_is_visible(const ui_screen_t *screen);

static inline bool ui_input_contains(const ui_input_t *input, ui_rect_t rect) {
  int16_t x = input->touch_x;
  int16_t y = input->touch_y;
  return (uint16_t)x >= rect.x && (uint16_t)x < rect.x + rect.width &&
         (uint16_t)y >= rect.y && (uint16_t)y < rect.y + rect.height;
}
#endif
