// Host tests for the display pipeline math: mono frame diff and scaling,
// and the change tracking of the native RGB565 surface.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "canvas_surface.h"
#include "furi_hal_display_mono.h"

#define SCALED_W 312
#define SCALED_H 156

static void mono_set(uint8_t* frame, int x, int y) {
    frame[(y / 8) * DISPLAY_MONO_WIDTH + x] |= (uint8_t)(1u << (y % 8));
}

static void test_mono_diff(void) {
    uint8_t a[DISPLAY_MONO_SIZE] = {0};
    uint8_t b[DISPLAY_MONO_SIZE] = {0};
    DisplayRect r;

    assert(!display_mono_diff(a, b, &r));

    mono_set(b, 5, 9);
    assert(display_mono_diff(a, b, &r));
    assert(r.x0 == 5 && r.x1 == 6 && r.y0 == 9 && r.y1 == 10);

    mono_set(b, 127, 63);
    mono_set(b, 0, 0);
    assert(display_mono_diff(a, b, &r));
    assert(r.x0 == 0 && r.x1 == 128 && r.y0 == 0 && r.y1 == 64);

    // Equal bits outside the change do not widen the box.
    memcpy(a, b, sizeof(a));
    mono_set(b, 40, 20);
    mono_set(b, 44, 31);
    assert(display_mono_diff(a, b, &r));
    assert(r.x0 == 40 && r.x1 == 45 && r.y0 == 20 && r.y1 == 32);
}

// Every scaled pixel whose source lies in the mono rectangle must be inside
// the mapped rectangle, and no pixel outside may sample it.
static void test_mono_map(void) {
    for(int trial = 0; trial < 4000; trial++) {
        DisplayRect m;
        m.x0 = (uint16_t)(rand() % DISPLAY_MONO_WIDTH);
        m.x1 = (uint16_t)(m.x0 + 1 + rand() % (DISPLAY_MONO_WIDTH - m.x0));
        m.y0 = (uint16_t)(rand() % DISPLAY_MONO_HEIGHT);
        m.y1 = (uint16_t)(m.y0 + 1 + rand() % (DISPLAY_MONO_HEIGHT - m.y0));
        DisplayRect s;
        display_mono_map_rect(&m, SCALED_W, SCALED_H, &s);
        assert(s.x0 < s.x1 && s.x1 <= SCALED_W);
        assert(s.y0 < s.y1 && s.y1 <= SCALED_H);
        for(int sx = 0; sx < SCALED_W; sx++) {
            int mx = sx * DISPLAY_MONO_WIDTH / SCALED_W;
            int inside = mx >= m.x0 && mx < m.x1;
            assert(inside == (sx >= s.x0 && sx < s.x1));
        }
        for(int sy = 0; sy < SCALED_H; sy++) {
            int my = sy * DISPLAY_MONO_HEIGHT / SCALED_H;
            int inside = my >= m.y0 && my < m.y1;
            assert(inside == (sy >= s.y0 && sy < s.y1));
        }
    }
}

static void test_mono_expand(void) {
    uint8_t frame[DISPLAY_MONO_SIZE] = {0};
    uint8_t lut[SCALED_W];
    for(int sx = 0; sx < SCALED_W; sx++) lut[sx] = (uint8_t)(sx * DISPLAY_MONO_WIDTH / SCALED_W);
    mono_set(frame, 10, 17);
    mono_set(frame, 11, 17);

    uint16_t row[SCALED_W];
    display_mono_expand_row(frame, 17, lut, 0, SCALED_W, 0x1111, 0x2222, row);
    for(int sx = 0; sx < SCALED_W; sx++) {
        int set = lut[sx] == 10 || lut[sx] == 11;
        assert(row[sx] == (set ? 0x1111 : 0x2222));
    }

    // A partial row matches the same columns of the full row.
    uint16_t part[40];
    display_mono_expand_row(frame, 17, lut, 20, 40, 0x1111, 0x2222, part);
    assert(memcmp(part, row + 20, sizeof(part)) == 0);

    display_mono_expand_row(frame, 16, lut, 0, SCALED_W, 0x1111, 0x2222, row);
    for(int sx = 0; sx < SCALED_W; sx++) assert(row[sx] == 0x2222);
}

// --- surface -----------------------------------------------------------------

#define W CANVAS_SURFACE_WIDTH
#define H CANVAS_SURFACE_HEIGHT

static uint16_t buf_a[W * H];
static uint16_t buf_b[W * H];
static uint16_t panel[W * H];
static CanvasSurface surface;
static int frame_no;

typedef void (*DrawFn)(CanvasSurface* s, int arg);

// Draw a frame, apply only the reported spans to the simulated panel and
// check the panel then equals the frame: this is the property the partial
// redraw depends on. Returns the number of pixels sent.
static size_t frame(uint16_t clear, DrawFn draw, int arg) {
    uint16_t* target = (frame_no++ & 1) ? buf_b : buf_a;
    CanvasSurfaceSpan spans[H];
    size_t sent = 0;

    canvas_surface_begin(&surface, target);
    canvas_surface_clear(&surface, clear);
    if(draw) draw(&surface, arg);

    if(canvas_surface_end(&surface, spans)) {
        for(int y = 0; y < H; y++) {
            for(int x = spans[y].x0; x < spans[y].x1; x++) {
                panel[y * W + x] = target[y * W + x];
                sent++;
            }
        }
    } else {
        memcpy(panel, target, sizeof(panel));
        sent = W * H;
    }
    assert(memcmp(panel, target, sizeof(panel)) == 0);
    return sent;
}

static void draw_list(CanvasSurface* s, int selected) {
    for(int item = 0; item < 6; item++) {
        const uint16_t y = (uint16_t)(10 + item * 24);
        if(item == selected) {
            for(uint16_t row = 0; row < 20; row++) {
                canvas_surface_hline(s, 4, y + row, 300, CanvasSurfaceDrawInk);
            }
        }
        // "text": a few runs, drawn in XOR so it shows on the selection too
        for(uint16_t i = 0; i < 12; i++) {
            canvas_surface_hline(
                s, (uint16_t)(12 + i * 9), (uint16_t)(y + 8), (uint16_t)(3 + item), CanvasSurfaceDrawXor);
            canvas_surface_vline(s, (uint16_t)(12 + i * 9), (uint16_t)(y + 4), 10, CanvasSurfaceDrawXor);
        }
    }
}

static void draw_random(CanvasSurface* s, int seed) {
    srand((unsigned)seed);
    for(int i = 0; i < 60; i++) {
        const uint16_t x = (uint16_t)(rand() % W);
        const uint16_t y = (uint16_t)(rand() % H);
        const CanvasSurfaceDraw draw = (CanvasSurfaceDraw)(rand() % 3);
        s->color[1] = (uint16_t)rand();
        if(rand() & 1) {
            canvas_surface_hline(s, x, y, (uint16_t)(1 + rand() % (W - x)), draw);
        } else {
            canvas_surface_vline(s, x, y, (uint16_t)(1 + rand() % (H - y)), draw);
        }
    }
}

static void draw_image(CanvasSurface* s, int offset) {
    uint16_t image[20 * 10];
    for(int i = 0; i < 200; i++) image[i] = (uint16_t)(i * 7 + 1);
    canvas_surface_blit(s, offset, 50, 20, 10, image);
    canvas_surface_blit(s, -5, -3, 20, 10, image); // clipped at the corner
    canvas_surface_blit(s, W - 8, H - 4, 20, 10, image);
}

static void test_surface(void) {
    canvas_surface_init(&surface);
    surface.color[0] = 0xFFFF;
    surface.color[1] = 0x0000;
    memset(panel, 0x55, sizeof(panel));
    frame_no = 0;

    // First frame goes out completely.
    assert(frame(0xFFFF, draw_list, 0) == W * H);
    // An identical frame sends nothing.
    assert(frame(0xFFFF, draw_list, 0) == 0);
    assert(frame(0xFFFF, draw_list, 0) == 0);

    // Moving the selection touches only the two affected items.
    size_t sent = frame(0xFFFF, draw_list, 1);
    assert(sent > 0 && sent <= 2 * 20 * 300);
    sent = frame(0xFFFF, draw_list, 5);
    assert(sent > 0 && sent <= 2 * 20 * 300);

    // Changing the background repaints everything.
    assert(frame(0x1234, draw_list, 5) == W * H);
    assert(frame(0x1234, draw_list, 5) == 0);

    // Content that disappears is erased on the panel.
    sent = frame(0x1234, NULL, 0);
    assert(sent > 0);
    assert(frame(0x1234, NULL, 0) == 0);

    // Random frames, including repeats and XOR over earlier spans.
    for(int i = 0; i < 300; i++) {
        surface.color[0] = 0x1234;
        frame(0x1234, draw_random, i / 3);
    }

    // Images, with clipping.
    surface.color[1] = 0;
    for(int i = 0; i < 20; i++) frame(0x1234, draw_image, 100 + i * 3);

    // After an invalidate the whole frame is sent again.
    canvas_surface_invalidate(&surface);
    memset(panel, 0xAA, sizeof(panel));
    assert(frame(0x1234, draw_image, 10) == W * H);

    // A second clear inside a frame drops what was drawn before it.
    uint16_t* target = (frame_no++ & 1) ? buf_b : buf_a;
    CanvasSurfaceSpan spans[H];
    canvas_surface_begin(&surface, target);
    canvas_surface_clear(&surface, 0x1234);
    draw_list(&surface, 2);
    canvas_surface_clear(&surface, 0x1234);
    canvas_surface_end(&surface, spans);
    for(int i = 0; i < W * H; i++) assert(target[i] == 0x1234);
}

int main(void) {
    test_mono_diff();
    test_mono_map();
    test_mono_expand();
    test_surface();
    printf("display pipeline tests passed\n");
    return 0;
}
