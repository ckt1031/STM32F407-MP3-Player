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

/* One UI-loop snapshot. touch_pressed is the transition into a press;
 * touch_active remains true while held. Raw and filtered values are touch
 * controller readings, while touch_x/y are mapped display coordinates. */
typedef struct {
  bool play;
  bool previous;
  bool next;
  bool speed;
  bool speed_hold;
  bool storage_ready;
  bool storage_info_ready;
  int32_t encoder_delta;
  int16_t touch_x;
  int16_t touch_y;
  uint16_t touch_raw_x;
  uint16_t touch_raw_y;
  uint16_t touch_filtered_x;
  uint16_t touch_filtered_y;
  bool touch_sampled;
  bool touch_irq_active;
  bool touch_pressed;
  bool touch_active;
  bool navigation_mode;
} ui_input_t;

/* A screen draws itself when selected and handles snapshots in the UI task.
 * Screen objects must remain valid while selected. */
typedef struct {
  void (*draw)(void);
  void (*handle_input)(const ui_input_t *input);
} ui_screen_t;

void ui_set_screen(const ui_screen_t *screen);
bool ui_input_hit(const ui_input_t *input, ui_rect_t rect);
bool ui_navigation_mode(void);
void ui_navigation_toggle(void);

#endif
