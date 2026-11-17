#ifndef UI_GFX_H
#define UI_GFX_H

#include <stdint.h>

/* A surface is a caller-owned, tightly packed row-major pixel buffer. Each
 * pixel occupies two bytes in RGB565 high-byte-first order, ready for the
 * display driver. The surface does not own or allocate its pixels. */
typedef struct {
  uint8_t *pixels;
  uint16_t width;
  uint16_t height;
} gfx_surface_t;

/* Fill the whole surface, or draw foreground glyph pixels into it. */
void gfx_fill(gfx_surface_t surface, uint16_t color);
/* Draw a single line on a 16-pixel-high surface. x may be negative for
 * horizontal clipping. Unset glyph bits leave existing pixels unchanged. */
void gfx_text(gfx_surface_t surface, int32_t x, const char *text,
              uint16_t color);

#endif
