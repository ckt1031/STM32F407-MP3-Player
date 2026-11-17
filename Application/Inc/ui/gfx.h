#ifndef UI_GFX_H
#define UI_GFX_H

#include <stdint.h>

typedef struct {
  uint8_t *pixels;
  uint16_t width;
  uint16_t height;
} gfx_surface_t;

uint16_t gfx_rgb565(uint8_t red, uint8_t green, uint8_t blue);
void gfx_fill(gfx_surface_t surface, uint16_t color);
void gfx_text(gfx_surface_t surface, int32_t x, int32_t y, const char *text,
              uint16_t color, uint8_t scale);

#endif
