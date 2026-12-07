/* Software renderer for Bruce JS: RGB565 surfaces with the TFT_eSPI drawing
 * model (GLCD 6x8 font, text datum, cursor printing) that Bruce scripts
 * expect. Colors passed in are standard RGB565 values as JS sees them. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The ST7789 takes big endian pixels; the device build stores the
 * framebuffer pre-swapped so presenting it is a plain copy. */
#if defined(ESP_PLATFORM) && !defined(BJS_FB_SWAP)
#define BJS_FB_SWAP
#endif
#ifdef BJS_FB_SWAP
#define BJS_PX(c) ((uint16_t)((((c) & 0xFF) << 8) | (((c) >> 8) & 0xFF)))
#else
#define BJS_PX(c) ((uint16_t)(c))
#endif

#define BJS_TFT_TRANSPARENT 0x0120

/* GLCD font cell, before text size scaling */
#define BJS_FONT_CELL_W 6
#define BJS_FONT_CELL_H 8

/* TFT_eSPI text datum values */
enum {
    BjsDatumTL = 0,
    BjsDatumTC = 1,
    BjsDatumTR = 2,
    BjsDatumML = 3,
    BjsDatumMC = 4,
    BjsDatumMR = 5,
    BjsDatumBL = 6,
    BjsDatumBC = 7,
    BjsDatumBR = 8,
    BjsDatumLBaseline = 9,
    BjsDatumCBaseline = 10,
    BjsDatumRBaseline = 11,
};

typedef struct {
    uint16_t* px;
    int w;
    int h;
    /* dirty band, in rows, since the last present (screen only) */
    int dirty_y0;
    int dirty_y1;
    /* text state */
    int cursor_x;
    int cursor_y;
    uint16_t text_fg;
    int32_t text_bg; /* -1: transparent */
    int text_size;
    int datum;
    bool wrap;
} BjsSurface;

void bjs_gfx_init_text(BjsSurface* s);
void bjs_gfx_mark(BjsSurface* s, int y0, int y1);

void bjs_gfx_fill(BjsSurface* s, uint16_t color);
void bjs_gfx_pixel(BjsSurface* s, int x, int y, uint16_t color);
void bjs_gfx_hline(BjsSurface* s, int x, int y, int w, uint16_t color);
void bjs_gfx_vline(BjsSurface* s, int x, int y, int h, uint16_t color);
void bjs_gfx_fill_rect(BjsSurface* s, int x, int y, int w, int h, uint16_t color);
void bjs_gfx_rect(BjsSurface* s, int x, int y, int w, int h, uint16_t color);
void bjs_gfx_gradient_rect(
    BjsSurface* s,
    int x,
    int y,
    int w,
    int h,
    uint16_t c1,
    uint16_t c2,
    bool vertical);
void bjs_gfx_line(BjsSurface* s, int x0, int y0, int x1, int y1, uint16_t color);
void bjs_gfx_wide_line(BjsSurface* s, int x0, int y0, int x1, int y1, int width, uint16_t color);
void bjs_gfx_circle(BjsSurface* s, int cx, int cy, int r, uint16_t color);
void bjs_gfx_fill_circle(BjsSurface* s, int cx, int cy, int r, uint16_t color);
void bjs_gfx_round_rect(BjsSurface* s, int x, int y, int w, int h, int r, uint16_t color);
void bjs_gfx_fill_round_rect(BjsSurface* s, int x, int y, int w, int h, int r, uint16_t color);
void bjs_gfx_triangle(BjsSurface* s, int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c);
void bjs_gfx_fill_triangle(
    BjsSurface* s,
    int x0,
    int y0,
    int x1,
    int y1,
    int x2,
    int y2,
    uint16_t c);
/* Ring segment between radii `ir` and `r`, angles in degrees, 0 at 6 o'clock
 * growing clockwise (TFT_eSPI convention). */
void bjs_gfx_arc(
    BjsSurface* s,
    int cx,
    int cy,
    int r,
    int ir,
    int start_deg,
    int end_deg,
    uint16_t fg);

/* 1 bit per pixel, LSB first in each byte, rows padded to whole bytes. */
void bjs_gfx_xbitmap(
    BjsSurface* s,
    int x,
    int y,
    const uint8_t* data,
    int w,
    int h,
    uint16_t fg,
    int32_t bg);
/* bpp 16 (little endian RGB565), 8 (RGB332), 4 (palette of 16) or
 * 1 (MSB first, palette[0] background, palette[1] foreground). */
void bjs_gfx_bitmap(
    BjsSurface* s,
    int x,
    int y,
    const uint8_t* data,
    int w,
    int h,
    int bpp,
    const uint16_t* palette,
    int palette_len);
/* Copies `src` onto `dst` at (x, y); pixels equal to `transparent` are
 * skipped unless transparent < 0. */
void bjs_gfx_blit(BjsSurface* dst, const BjsSurface* src, int x, int y, int32_t transparent);

/* Text. Strings are UTF-8; characters outside the font draw as '?'. */
int bjs_gfx_text_width(const BjsSurface* s, const char* text);
int bjs_gfx_text_height(const BjsSurface* s);
/* drawString: positions the text by the current datum. Returns its width. */
int bjs_gfx_draw_string(BjsSurface* s, const char* text, int x, int y);
/* print: draws at the cursor, handles '\n' and wraps at the right edge. */
void bjs_gfx_print(BjsSurface* s, const char* text);
/* Draws one line of text at (x, y) top left with explicit colors and size,
 * independent of the surface text state. Used by the built-in UI. */
void bjs_gfx_text_at(
    BjsSurface* s,
    int x,
    int y,
    const char* text,
    int size,
    uint16_t fg,
    int32_t bg);

uint16_t bjs_rgb565(int r, int g, int b);

#ifdef __cplusplus
}
#endif
