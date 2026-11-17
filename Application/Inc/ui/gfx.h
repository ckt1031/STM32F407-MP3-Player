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

/* Convert 8-bit RGB channels by retaining their most significant bits. */
uint16_t gfx_rgb565(uint8_t red, uint8_t green, uint8_t blue);
/* Fill the whole surface, or draw foreground glyph pixels into it. */
void gfx_fill(gfx_surface_t surface, uint16_t color);
/* Coordinates are relative to the surface and may be negative for clipping.
 * Text is NUL-terminated; newline starts another row. Each set font bit
 * becomes a scale by scale block; scale 0 is treated as 1. Unset bits leave
 * existing pixels unchanged, so fill a background first when needed. */
void gfx_text(gfx_surface_t surface, int32_t x, int32_t y, const char *text,
              uint16_t color, uint8_t scale);

#endif
