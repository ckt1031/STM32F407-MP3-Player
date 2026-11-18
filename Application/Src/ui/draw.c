#include "ui/draw.h"

#include "display/ili9341.h"
#include "main.h"
#include "ui/font8x16.h"
#include "ui/gfx.h"
#include "ui/theme.h"
#include <stddef.h>
#include <string.h>

/* Text is rendered in strips to bound RAM use. A full 240 x 320 RGB565
 * framebuffer alone would need 153,600 bytes, more than main SRAM. */
#define UI_TEXT_CHUNK_WIDTH 120U

static uint8_t text_pixels[UI_TEXT_CHUNK_WIDTH * UI_FONT8X16_HEIGHT * 2U];

static void check(HAL_StatusTypeDef status) {
  if (status != HAL_OK) {
    Error_Handler();
  }
}

void ui_draw_fill(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                  uint16_t color) {
  check(ili9341_fill_rect(x, y, width, height, color));
}

void ui_draw_border(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                    uint16_t thickness, uint16_t color) {
  /* Top and bottom span the width; the side strips cover only the space
   * between them. A border with no interior becomes a solid rectangle. */
  if (thickness * 2U >= width || thickness * 2U >= height) {
    ui_draw_fill(x, y, width, height, color);
    return;
  }

  ui_draw_fill(x, y, width, thickness, color);
  ui_draw_fill(x, (uint16_t)(y + height - thickness), width, thickness, color);
  ui_draw_fill(x, (uint16_t)(y + thickness), thickness,
               (uint16_t)(height - 2U * thickness), color);
  ui_draw_fill((uint16_t)(x + width - thickness), (uint16_t)(y + thickness),
               thickness, (uint16_t)(height - 2U * thickness), color);
}

void ui_draw_text(uint16_t x, uint16_t y, uint16_t width, const char *text,
                  uint16_t foreground, uint16_t background,
                  ui_align_t alignment) {
  if (width == 0U || width > ILI9341_WIDTH || x > ILI9341_WIDTH - width ||
      y > ILI9341_HEIGHT - UI_FONT8X16_HEIGHT) {
    Error_Handler();
    return;
  }

  /* Alignment uses the full text width. Overlong text starts at the left
   * edge and is clipped by the strip surfaces rather than wrapped. */
  int32_t text_width = (int32_t)strlen(text) * (int32_t)UI_FONT8X16_WIDTH;
  int32_t text_x = 0;
  if (alignment == UI_ALIGN_CENTER) {
    text_x = ((int32_t)width - text_width) / 2;
  } else if (alignment == UI_ALIGN_RIGHT) {
    text_x = (int32_t)width - text_width;
  }
  if (text_x < 0) {
    text_x = 0;
  }

  /* Render and send one strip at a time. Shift the text origin by offset so
   * each strip shows its part of the same line. The blocking driver call
   * finishes reading text_pixels before the next strip overwrites it. */
  for (uint16_t offset = 0U; offset < width; offset += UI_TEXT_CHUNK_WIDTH) {
    uint16_t chunk_width = width - offset;
    if (chunk_width > UI_TEXT_CHUNK_WIDTH) {
      chunk_width = UI_TEXT_CHUNK_WIDTH;
    }
    gfx_surface_t surface = {
        .pixels = text_pixels,
        .width = chunk_width,
        .height = UI_FONT8X16_HEIGHT,
    };
    gfx_fill(surface, background);
    gfx_text(surface, text_x - (int32_t)offset, text, foreground);
    check(ili9341_write_rgb565(
        (uint16_t)(x + offset), y, chunk_width, UI_FONT8X16_HEIGHT,
        text_pixels, (size_t)chunk_width * UI_FONT8X16_HEIGHT * 2U));
  }
}

void ui_draw_button(ui_rect_t rect, const char *label) {
  uint16_t label_y = rect.y + (rect.height - UI_FONT8X16_HEIGHT) / 2U;
  ui_draw_fill(rect.x, rect.y, rect.width, rect.height, UI_THEME_PANEL);
  ui_draw_border(rect.x, rect.y, rect.width, rect.height, 2U, UI_THEME_BORDER);
  ui_draw_text(rect.x, label_y, rect.width, label, UI_THEME_TEXT,
               UI_THEME_PANEL, UI_ALIGN_CENTER);
}
