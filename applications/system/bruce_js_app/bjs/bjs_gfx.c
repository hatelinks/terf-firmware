#include "bjs_gfx.h"
#include "bjs_font.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define BJS_MIN(a, b) ((a) < (b) ? (a) : (b))
#define BJS_MAX(a, b) ((a) > (b) ? (a) : (b))

uint16_t bjs_rgb565(int r, int g, int b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xFF) >> 3));
}

void bjs_gfx_init_text(BjsSurface* s) {
    s->cursor_x = 0;
    s->cursor_y = 0;
    s->text_fg = 0xFFFF;
    s->text_bg = -1;
    s->text_size = 1;
    s->datum = BjsDatumTL;
    s->wrap = true;
}

void bjs_gfx_mark(BjsSurface* s, int y0, int y1) {
    if(y0 < 0) y0 = 0;
    if(y1 > s->h) y1 = s->h;
    if(y0 >= y1) return;
    if(s->dirty_y0 >= s->dirty_y1) {
        s->dirty_y0 = y0;
        s->dirty_y1 = y1;
    } else {
        if(y0 < s->dirty_y0) s->dirty_y0 = y0;
        if(y1 > s->dirty_y1) s->dirty_y1 = y1;
    }
}

static inline void put(BjsSurface* s, int x, int y, uint16_t px) {
    if((unsigned)x < (unsigned)s->w && (unsigned)y < (unsigned)s->h) s->px[y * s->w + x] = px;
}

void bjs_gfx_fill(BjsSurface* s, uint16_t color) {
    if(!s->px) return;
    uint16_t px = BJS_PX(color);
    int n = s->w * s->h;
    for(int i = 0; i < n; i++) s->px[i] = px;
    bjs_gfx_mark(s, 0, s->h);
}

static void fill_rect_raw(BjsSurface* s, int x, int y, int w, int h, uint16_t px) {
    if(w < 0) {
        x += w;
        w = -w;
    }
    if(h < 0) {
        y += h;
        h = -h;
    }
    int x0 = BJS_MAX(x, 0), y0 = BJS_MAX(y, 0);
    int x1 = BJS_MIN(x + w, s->w), y1 = BJS_MIN(y + h, s->h);
    if(x0 >= x1 || y0 >= y1) return;
    for(int yy = y0; yy < y1; yy++) {
        uint16_t* row = s->px + yy * s->w;
        for(int xx = x0; xx < x1; xx++) row[xx] = px;
    }
    bjs_gfx_mark(s, y0, y1);
}

void bjs_gfx_fill_rect(BjsSurface* s, int x, int y, int w, int h, uint16_t color) {
    if(!s->px) return;
    fill_rect_raw(s, x, y, w, h, BJS_PX(color));
}

void bjs_gfx_pixel(BjsSurface* s, int x, int y, uint16_t color) {
    if(!s->px) return;
    if((unsigned)x < (unsigned)s->w && (unsigned)y < (unsigned)s->h) {
        s->px[y * s->w + x] = BJS_PX(color);
        bjs_gfx_mark(s, y, y + 1);
    }
}

void bjs_gfx_hline(BjsSurface* s, int x, int y, int w, uint16_t color) {
    bjs_gfx_fill_rect(s, x, y, w, 1, color);
}

void bjs_gfx_vline(BjsSurface* s, int x, int y, int h, uint16_t color) {
    bjs_gfx_fill_rect(s, x, y, 1, h, color);
}

void bjs_gfx_rect(BjsSurface* s, int x, int y, int w, int h, uint16_t color) {
    if(w <= 0 || h <= 0) return;
    bjs_gfx_hline(s, x, y, w, color);
    bjs_gfx_hline(s, x, y + h - 1, w, color);
    bjs_gfx_vline(s, x, y, h, color);
    bjs_gfx_vline(s, x + w - 1, y, h, color);
}

static uint16_t blend565(uint16_t c1, uint16_t c2, int num, int den) {
    if(den <= 0) return c1;
    int r1 = (c1 >> 11) & 0x1F, g1 = (c1 >> 5) & 0x3F, b1 = c1 & 0x1F;
    int r2 = (c2 >> 11) & 0x1F, g2 = (c2 >> 5) & 0x3F, b2 = c2 & 0x1F;
    int r = r1 + (r2 - r1) * num / den;
    int g = g1 + (g2 - g1) * num / den;
    int b = b1 + (b2 - b1) * num / den;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

void bjs_gfx_gradient_rect(
    BjsSurface* s,
    int x,
    int y,
    int w,
    int h,
    uint16_t c1,
    uint16_t c2,
    bool vertical) {
    if(w <= 0 || h <= 0) return;
    if(vertical) {
        for(int i = 0; i < h; i++) bjs_gfx_hline(s, x, y + i, w, blend565(c1, c2, i, h - 1));
    } else {
        for(int i = 0; i < w; i++) bjs_gfx_vline(s, x + i, y, h, blend565(c1, c2, i, w - 1));
    }
}

void bjs_gfx_line(BjsSurface* s, int x0, int y0, int x1, int y1, uint16_t color) {
    if(!s->px) return;
    if(y0 == y1) {
        if(x1 < x0) {
            int t = x0;
            x0 = x1;
            x1 = t;
        }
        bjs_gfx_hline(s, x0, y0, x1 - x0 + 1, color);
        return;
    }
    if(x0 == x1) {
        if(y1 < y0) {
            int t = y0;
            y0 = y1;
            y1 = t;
        }
        bjs_gfx_vline(s, x0, y0, y1 - y0 + 1, color);
        return;
    }
    uint16_t px = BJS_PX(color);
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    bjs_gfx_mark(s, BJS_MIN(y0, y1), BJS_MAX(y0, y1) + 1);
    /* Bounded so a line with huge coordinates cannot stall the script. */
    for(int guard = 0; guard < 4096; guard++) {
        put(s, x0, y0, px);
        if(x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if(e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if(e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void bjs_gfx_wide_line(BjsSurface* s, int x0, int y0, int x1, int y1, int width, uint16_t color) {
    if(width <= 1) {
        bjs_gfx_line(s, x0, y0, x1, y1, color);
        return;
    }
    /* A filled quad around the segment plus round caps. */
    double dx = x1 - x0, dy = y1 - y0;
    double len = sqrt(dx * dx + dy * dy);
    double r = width / 2.0;
    if(len < 0.5) {
        bjs_gfx_fill_circle(s, x0, y0, (int)r, color);
        return;
    }
    double nx = -dy / len * r, ny = dx / len * r;
    int ax = (int)lround(x0 + nx), ay = (int)lround(y0 + ny);
    int bx = (int)lround(x1 + nx), by = (int)lround(y1 + ny);
    int cx = (int)lround(x1 - nx), cy = (int)lround(y1 - ny);
    int ex = (int)lround(x0 - nx), ey = (int)lround(y0 - ny);
    bjs_gfx_fill_triangle(s, ax, ay, bx, by, cx, cy, color);
    bjs_gfx_fill_triangle(s, ax, ay, cx, cy, ex, ey, color);
    bjs_gfx_fill_circle(s, x0, y0, (int)r, color);
    bjs_gfx_fill_circle(s, x1, y1, (int)r, color);
}

static void circle_points(BjsSurface* s, int cx, int cy, int x, int y, uint16_t px) {
    put(s, cx + x, cy + y, px);
    put(s, cx - x, cy + y, px);
    put(s, cx + x, cy - y, px);
    put(s, cx - x, cy - y, px);
    put(s, cx + y, cy + x, px);
    put(s, cx - y, cy + x, px);
    put(s, cx + y, cy - x, px);
    put(s, cx - y, cy - x, px);
}

void bjs_gfx_circle(BjsSurface* s, int cx, int cy, int r, uint16_t color) {
    if(!s->px || r < 0) return;
    uint16_t px = BJS_PX(color);
    int x = 0, y = r, d = 1 - r;
    while(x <= y) {
        circle_points(s, cx, cy, x, y, px);
        if(d < 0) {
            d += 2 * x + 3;
        } else {
            d += 2 * (x - y) + 5;
            y--;
        }
        x++;
    }
    bjs_gfx_mark(s, cy - r, cy + r + 1);
}

void bjs_gfx_fill_circle(BjsSurface* s, int cx, int cy, int r, uint16_t color) {
    if(!s->px || r < 0) return;
    uint16_t px = BJS_PX(color);
    int x = 0, y = r, d = 1 - r;
    while(x <= y) {
        fill_rect_raw(s, cx - x, cy + y, 2 * x + 1, 1, px);
        fill_rect_raw(s, cx - x, cy - y, 2 * x + 1, 1, px);
        fill_rect_raw(s, cx - y, cy + x, 2 * y + 1, 1, px);
        fill_rect_raw(s, cx - y, cy - x, 2 * y + 1, 1, px);
        if(d < 0) {
            d += 2 * x + 3;
        } else {
            d += 2 * (x - y) + 5;
            y--;
        }
        x++;
    }
}

/* Quarter circle helpers for rounded rectangles: `corners` bit 0 top left,
 * 1 top right, 2 bottom right, 3 bottom left. */
static void
    corner_outline(BjsSurface* s, int cx, int cy, int r, int corner, uint16_t px) {
    int x = 0, y = r, d = 1 - r;
    while(x <= y) {
        int sx1 = (corner == 1 || corner == 2) ? 1 : -1;
        int sy1 = (corner == 2 || corner == 3) ? 1 : -1;
        put(s, cx + sx1 * x, cy + sy1 * y, px);
        put(s, cx + sx1 * y, cy + sy1 * x, px);
        if(d < 0) {
            d += 2 * x + 3;
        } else {
            d += 2 * (x - y) + 5;
            y--;
        }
        x++;
    }
}

void bjs_gfx_round_rect(BjsSurface* s, int x, int y, int w, int h, int r, uint16_t color) {
    if(!s->px || w <= 0 || h <= 0) return;
    int maxr = BJS_MIN(w, h) / 2;
    if(r > maxr) r = maxr;
    if(r < 0) r = 0;
    bjs_gfx_hline(s, x + r, y, w - 2 * r, color);
    bjs_gfx_hline(s, x + r, y + h - 1, w - 2 * r, color);
    bjs_gfx_vline(s, x, y + r, h - 2 * r, color);
    bjs_gfx_vline(s, x + w - 1, y + r, h - 2 * r, color);
    uint16_t px = BJS_PX(color);
    corner_outline(s, x + r, y + r, r, 0, px);
    corner_outline(s, x + w - r - 1, y + r, r, 1, px);
    corner_outline(s, x + w - r - 1, y + h - r - 1, r, 2, px);
    corner_outline(s, x + r, y + h - r - 1, r, 3, px);
    bjs_gfx_mark(s, y, y + h);
}

void bjs_gfx_fill_round_rect(BjsSurface* s, int x, int y, int w, int h, int r, uint16_t color) {
    if(!s->px || w <= 0 || h <= 0) return;
    int maxr = BJS_MIN(w, h) / 2;
    if(r > maxr) r = maxr;
    if(r < 0) r = 0;
    uint16_t px = BJS_PX(color);
    fill_rect_raw(s, x, y + r, w, h - 2 * r, px);
    int xx = 0, yy = r, d = 1 - r;
    while(xx <= yy) {
        int left = x + r, right = x + w - r - 1;
        int top = y + r, bottom = y + h - r - 1;
        fill_rect_raw(s, left - yy, top - xx, right - left + 2 * yy + 1, 1, px);
        fill_rect_raw(s, left - xx, top - yy, right - left + 2 * xx + 1, 1, px);
        fill_rect_raw(s, left - yy, bottom + xx, right - left + 2 * yy + 1, 1, px);
        fill_rect_raw(s, left - xx, bottom + yy, right - left + 2 * xx + 1, 1, px);
        if(d < 0) {
            d += 2 * xx + 3;
        } else {
            d += 2 * (xx - yy) + 5;
            yy--;
        }
        xx++;
    }
}

void bjs_gfx_triangle(BjsSurface* s, int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
    bjs_gfx_line(s, x0, y0, x1, y1, c);
    bjs_gfx_line(s, x1, y1, x2, y2, c);
    bjs_gfx_line(s, x2, y2, x0, y0, c);
}

void bjs_gfx_fill_triangle(
    BjsSurface* s,
    int x0,
    int y0,
    int x1,
    int y1,
    int x2,
    int y2,
    uint16_t c) {
    if(!s->px) return;
    /* sort by y */
    int t;
    if(y0 > y1) {
        t = y0, y0 = y1, y1 = t;
        t = x0, x0 = x1, x1 = t;
    }
    if(y1 > y2) {
        t = y1, y1 = y2, y2 = t;
        t = x1, x1 = x2, x2 = t;
    }
    if(y0 > y1) {
        t = y0, y0 = y1, y1 = t;
        t = x0, x0 = x1, x1 = t;
    }
    uint16_t px = BJS_PX(c);
    if(y0 == y2) {
        int a = BJS_MIN(x0, BJS_MIN(x1, x2)), b = BJS_MAX(x0, BJS_MAX(x1, x2));
        fill_rect_raw(s, a, y0, b - a + 1, 1, px);
        return;
    }
    int ystart = BJS_MAX(y0, 0), yend = BJS_MIN(y2, s->h - 1);
    for(int y = ystart; y <= yend; y++) {
        /* x on the long edge 0-2 */
        long xa = x0 + (long)(x2 - x0) * (y - y0) / (y2 - y0);
        long xb;
        if(y < y1) {
            xb = (y1 == y0) ? x1 : x0 + (long)(x1 - x0) * (y - y0) / (y1 - y0);
        } else {
            xb = (y2 == y1) ? x1 : x1 + (long)(x2 - x1) * (y - y1) / (y2 - y1);
        }
        if(xa > xb) {
            long tt = xa;
            xa = xb;
            xb = tt;
        }
        fill_rect_raw(s, (int)xa, y, (int)(xb - xa + 1), 1, px);
    }
}

void bjs_gfx_arc(
    BjsSurface* s,
    int cx,
    int cy,
    int r,
    int ir,
    int start_deg,
    int end_deg,
    uint16_t fg) {
    if(!s->px || r <= 0) return;
    if(ir < 0) ir = 0;
    if(ir > r) {
        int t = ir;
        ir = r;
        r = t;
    }
    start_deg %= 360;
    end_deg %= 360;
    if(start_deg < 0) start_deg += 360;
    if(end_deg < 0) end_deg += 360;
    bool full = start_deg == end_deg;
    uint16_t px = BJS_PX(fg);
    long r2 = (long)r * r, ir2 = (long)ir * ir;
    for(int dy = -r; dy <= r; dy++) {
        int y = cy + dy;
        if(y < 0 || y >= s->h) continue;
        for(int dx = -r; dx <= r; dx++) {
            long d2 = (long)dx * dx + (long)dy * dy;
            if(d2 > r2 || d2 < ir2) continue;
            if(!full) {
                /* 0 degrees at the bottom, clockwise */
                double a = atan2(-(double)dx, (double)dy) * 180.0 / M_PI;
                if(a < 0) a += 360.0;
                bool in = start_deg < end_deg ? (a >= start_deg && a <= end_deg) :
                                                (a >= start_deg || a <= end_deg);
                if(!in) continue;
            }
            put(s, cx + dx, y, px);
        }
    }
    bjs_gfx_mark(s, cy - r, cy + r + 1);
}

void bjs_gfx_xbitmap(
    BjsSurface* s,
    int x,
    int y,
    const uint8_t* data,
    int w,
    int h,
    uint16_t fg,
    int32_t bg) {
    if(!s->px || !data || w <= 0 || h <= 0) return;
    int row_bytes = (w + 7) / 8;
    uint16_t pfg = BJS_PX(fg);
    uint16_t pbg = BJS_PX((uint16_t)bg);
    for(int j = 0; j < h; j++) {
        int yy = y + j;
        if(yy < 0 || yy >= s->h) continue;
        for(int i = 0; i < w; i++) {
            bool on = (data[j * row_bytes + i / 8] >> (i & 7)) & 1;
            if(on) {
                put(s, x + i, yy, pfg);
            } else if(bg >= 0) {
                put(s, x + i, yy, pbg);
            }
        }
    }
    bjs_gfx_mark(s, y, y + h);
}

static uint16_t rgb332_to_565(uint8_t c) {
    /* TFT_eSPI color8to16 */
    static const uint8_t lut3to5[8] = {0, 4, 9, 13, 18, 22, 27, 31};
    static const uint8_t lut3to6[8] = {0, 9, 18, 27, 36, 45, 54, 63};
    static const uint8_t lut2to5[4] = {0, 10, 21, 31};
    return (uint16_t)((lut3to5[(c >> 5) & 7] << 11) | (lut3to6[(c >> 2) & 7] << 5) | lut2to5[c & 3]);
}

void bjs_gfx_bitmap(
    BjsSurface* s,
    int x,
    int y,
    const uint8_t* data,
    int w,
    int h,
    int bpp,
    const uint16_t* palette,
    int palette_len) {
    if(!s->px || !data || w <= 0 || h <= 0) return;
    for(int j = 0; j < h; j++) {
        int yy = y + j;
        if(yy < 0 || yy >= s->h) continue;
        for(int i = 0; i < w; i++) {
            int xx = x + i;
            if(xx < 0 || xx >= s->w) continue;
            uint16_t c;
            int idx = j * w + i;
            if(bpp == 16) {
                c = (uint16_t)(data[idx * 2] | (data[idx * 2 + 1] << 8));
            } else if(bpp == 8) {
                c = rgb332_to_565(data[idx]);
            } else if(bpp == 4) {
                uint8_t b = data[idx / 2];
                int v = (idx & 1) ? (b & 0x0F) : (b >> 4);
                if(palette && v < palette_len) {
                    c = palette[v];
                } else {
                    int g = v * 255 / 15;
                    c = bjs_rgb565(g, g, g);
                }
            } else {
                int row_bytes = (w + 7) / 8;
                bool on = (data[j * row_bytes + i / 8] >> (7 - (i & 7))) & 1;
                if(palette && palette_len >= 2) {
                    c = palette[on ? 1 : 0];
                } else {
                    c = on ? 0xFFFF : 0x0000;
                }
            }
            s->px[yy * s->w + xx] = BJS_PX(c);
        }
    }
    bjs_gfx_mark(s, y, y + h);
}

void bjs_gfx_blit(BjsSurface* dst, const BjsSurface* src, int x, int y, int32_t transparent) {
    if(!dst->px || !src->px) return;
    uint16_t key = BJS_PX((uint16_t)transparent);
    for(int j = 0; j < src->h; j++) {
        int yy = y + j;
        if(yy < 0 || yy >= dst->h) continue;
        const uint16_t* srow = src->px + j * src->w;
        uint16_t* drow = dst->px + yy * dst->w;
        int i0 = BJS_MAX(0, -x), i1 = BJS_MIN(src->w, dst->w - x);
        if(i0 >= i1) continue;
        if(transparent < 0) {
            memcpy(drow + x + i0, srow + i0, (size_t)(i1 - i0) * sizeof(uint16_t));
        } else {
            for(int i = i0; i < i1; i++) {
                if(srow[i] != key) drow[x + i] = srow[i];
            }
        }
    }
    bjs_gfx_mark(dst, y, y + src->h);
}

/* ---- text ---- */

/* Decodes one UTF-8 code point and advances *p. */
static uint32_t utf8_next(const char** p) {
    const unsigned char* s = (const unsigned char*)*p;
    uint32_t c = s[0];
    int n = 0;
    if(c < 0x80) {
        n = 0;
    } else if((c & 0xE0) == 0xC0) {
        c &= 0x1F;
        n = 1;
    } else if((c & 0xF0) == 0xE0) {
        c &= 0x0F;
        n = 2;
    } else if((c & 0xF8) == 0xF0) {
        c &= 0x07;
        n = 3;
    } else {
        *p += 1;
        return '?';
    }
    for(int i = 1; i <= n; i++) {
        if((s[i] & 0xC0) != 0x80) {
            *p += i;
            return '?';
        }
        c = (c << 6) | (s[i] & 0x3F);
    }
    *p += n + 1;
    return c;
}

static const uint8_t* glyph_for(uint32_t cp) {
    if(cp < 32 || cp > 126) cp = '?';
    return bjs_font_5x7[cp - 32];
}

static void draw_glyph(
    BjsSurface* s,
    int x,
    int y,
    uint32_t cp,
    int size,
    uint16_t pfg,
    int32_t bg) {
    const uint8_t* g = glyph_for(cp);
    if(bg >= 0) fill_rect_raw(s, x, y, BJS_FONT_CELL_W * size, BJS_FONT_CELL_H * size, BJS_PX((uint16_t)bg));
    for(int col = 0; col < BJS_FONT_GLYPH_W; col++) {
        uint8_t bits = g[col];
        for(int row = 0; row < BJS_FONT_GLYPH_H + 1; row++) {
            if(!(bits & (1 << row))) continue;
            if(size == 1) {
                put(s, x + col, y + row, pfg);
            } else {
                fill_rect_raw(s, x + col * size, y + row * size, size, size, pfg);
            }
        }
    }
}

static int text_size(const BjsSurface* s) {
    return s->text_size < 1 ? 1 : s->text_size;
}

int bjs_gfx_text_width(const BjsSurface* s, const char* text) {
    int n = 0;
    const char* p = text;
    while(*p) {
        uint32_t c = utf8_next(&p);
        if(c == '\n' || c == '\r') continue;
        n++;
    }
    return n * BJS_FONT_CELL_W * text_size(s);
}

int bjs_gfx_text_height(const BjsSurface* s) {
    return BJS_FONT_CELL_H * text_size(s);
}

static void draw_run(BjsSurface* s, int x, int y, const char* text, int size, uint16_t fg, int32_t bg) {
    uint16_t pfg = BJS_PX(fg);
    const char* p = text;
    int cx = x;
    while(*p) {
        uint32_t c = utf8_next(&p);
        if(c == '\n' || c == '\r') continue;
        draw_glyph(s, cx, y, c, size, pfg, bg);
        cx += BJS_FONT_CELL_W * size;
    }
    bjs_gfx_mark(s, y, y + BJS_FONT_CELL_H * size);
}

int bjs_gfx_draw_string(BjsSurface* s, const char* text, int x, int y) {
    if(!s->px || !text) return 0;
    int size = text_size(s);
    int w = bjs_gfx_text_width(s, text);
    int h = BJS_FONT_CELL_H * size;
    int d = s->datum;
    if(d < 0 || d > BjsDatumRBaseline) d = BjsDatumTL;
    int col = d >= BjsDatumLBaseline ? d - BjsDatumLBaseline : d % 3;
    if(col == 1) x -= w / 2;
    if(col == 2) x -= w;
    if(d >= BjsDatumLBaseline) {
        y -= (BJS_FONT_GLYPH_H)*size;
    } else if(d / 3 == 1) {
        y -= h / 2;
    } else if(d / 3 == 2) {
        y -= h;
    }
    draw_run(s, x, y, text, size, s->text_fg, s->text_bg);
    return w;
}

void bjs_gfx_print(BjsSurface* s, const char* text) {
    if(!s->px || !text) return;
    int size = text_size(s);
    int cw = BJS_FONT_CELL_W * size, ch = BJS_FONT_CELL_H * size;
    uint16_t pfg = BJS_PX(s->text_fg);
    const char* p = text;
    while(*p) {
        uint32_t c = utf8_next(&p);
        if(c == '\r') continue;
        if(c == '\n') {
            s->cursor_x = 0;
            s->cursor_y += ch;
            continue;
        }
        if(s->wrap && s->cursor_x + cw > s->w) {
            s->cursor_x = 0;
            s->cursor_y += ch;
        }
        draw_glyph(s, s->cursor_x, s->cursor_y, c, size, pfg, s->text_bg);
        bjs_gfx_mark(s, s->cursor_y, s->cursor_y + ch);
        s->cursor_x += cw;
    }
}

void bjs_gfx_text_at(
    BjsSurface* s,
    int x,
    int y,
    const char* text,
    int size,
    uint16_t fg,
    int32_t bg) {
    if(!s->px || !text) return;
    draw_run(s, x, y, text, size < 1 ? 1 : size, fg, bg);
}
