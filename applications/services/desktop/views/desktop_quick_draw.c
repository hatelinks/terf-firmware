#include "desktop_quick_draw.h"

#include <stdio.h>

#define QUICK_COLOR_ROW      0x15181C
#define QUICK_COLOR_ROW_SEL  0x2B323B
#define QUICK_COLOR_TEXT     0xD1D5DB
#define QUICK_COLOR_TEXT_SEL 0xFFFFFF
#define QUICK_COLOR_TRACK    0x4B5563
#define QUICK_COLOR_ACCENT   0x60A5FA
#define QUICK_COLOR_ADJUST   0xFBBF24
#define QUICK_COLOR_ON       0x34D399
#define QUICK_COLOR_OFF      0x6B7280

#define QUICK_HEADER_HEIGHT 26
#define QUICK_ROW_HEIGHT    34
#define QUICK_ROW_X         6
#define QUICK_ROW_WIDTH     (CANVAS_NATIVE_WIDTH - 2 * QUICK_ROW_X - 8)
#define QUICK_SLIDER_WIDTH  96

static void desktop_quick_draw_row(
    Canvas* canvas,
    const DesktopQuickRow* row,
    int32_t y,
    bool selected,
    bool adjusting) {
    const int32_t right = QUICK_ROW_X + QUICK_ROW_WIDTH - 10;
    const int32_t baseline = y + 21;

    canvas_set_color_rgb(canvas, selected ? QUICK_COLOR_ROW_SEL : QUICK_COLOR_ROW);
    canvas_draw_rbox(canvas, QUICK_ROW_X, y, QUICK_ROW_WIDTH, QUICK_ROW_HEIGHT - 4, 6);
    if(selected) {
        canvas_set_color_rgb(canvas, adjusting ? QUICK_COLOR_ADJUST : QUICK_COLOR_ACCENT);
        canvas_draw_box(canvas, QUICK_ROW_X, y + 6, 4, QUICK_ROW_HEIGHT - 16);
    }

    canvas_set_color_rgb(canvas, selected ? QUICK_COLOR_TEXT_SEL : QUICK_COLOR_TEXT);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, QUICK_ROW_X + 14, baseline, row->label);

    if(row->kind == DesktopQuickRowSlider) {
        const uint8_t value = row->value > 100 ? 100 : row->value;
        char text[8];
        snprintf(text, sizeof(text), "%u%%", value);
        canvas_set_font(canvas, FontBatteryPercent);
        canvas_draw_str_aligned(canvas, right, baseline - 1, AlignRight, AlignBottom, text);

        const int32_t track_x = right - 40 - QUICK_SLIDER_WIDTH;
        const size_t fill = (size_t)value * QUICK_SLIDER_WIDTH / 100;
        canvas_set_color_rgb(canvas, QUICK_COLOR_TRACK);
        canvas_draw_rbox(canvas, track_x, y + 11, QUICK_SLIDER_WIDTH, 8, 3);
        canvas_set_color_rgb(
            canvas, selected && adjusting ? QUICK_COLOR_ADJUST : QUICK_COLOR_ACCENT);
        if(fill >= 6) {
            canvas_draw_rbox(canvas, track_x, y + 11, fill, 8, 3);
        } else if(fill) {
            canvas_draw_box(canvas, track_x, y + 13, fill, 4);
        }
    } else if(row->kind == DesktopQuickRowToggle) {
        /* Switch: the knob sits on the right when on. */
        const int32_t x = right - 34;
        canvas_set_color_rgb(canvas, row->on ? QUICK_COLOR_ON : QUICK_COLOR_OFF);
        canvas_draw_rbox(canvas, x, y + 7, 34, 16, 8);
        canvas_set_color_rgb(canvas, QUICK_COLOR_ROW);
        canvas_draw_disc(canvas, row->on ? x + 25 : x + 8, y + 15, 5);
    } else {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, right, baseline, AlignRight, AlignBottom, ">");
    }
}

void desktop_quick_draw(
    Canvas* canvas,
    const DesktopQuickRow* rows,
    uint8_t count,
    uint8_t top,
    uint8_t selected,
    bool adjusting) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, QUICK_ROW_X + 2, 19, "Quick settings");

    for(uint8_t i = 0; i < DESKTOP_QUICK_VISIBLE; i++) {
        const uint8_t index = top + i;
        if(index >= count) break;
        desktop_quick_draw_row(
            canvas,
            &rows[index],
            QUICK_HEADER_HEIGHT + i * QUICK_ROW_HEIGHT,
            index == selected,
            adjusting);
    }

    if(count > DESKTOP_QUICK_VISIBLE) {
        const int32_t x = CANVAS_NATIVE_WIDTH - 7;
        const size_t track = DESKTOP_QUICK_VISIBLE * QUICK_ROW_HEIGHT - 4;
        const size_t thumb = track * DESKTOP_QUICK_VISIBLE / count;
        const size_t offset = (track - thumb) * top / (count - DESKTOP_QUICK_VISIBLE);
        canvas_set_color_rgb(canvas, QUICK_COLOR_TRACK);
        canvas_draw_box(canvas, x, QUICK_HEADER_HEIGHT, 3, track);
        canvas_set_color_rgb(canvas, QUICK_COLOR_ROW);
        canvas_draw_box(canvas, x, QUICK_HEADER_HEIGHT + offset, 3, thumb);
    }
}

void desktop_quick_draw_spi_test(Canvas* canvas, uint8_t seconds_left) {
    static const uint32_t bars[] = {
        0xFFFFFF, 0xFFFF00, 0x00FFFF, 0x00FF00, 0xFF00FF, 0xFF0000, 0x0000FF, 0x000000};
    const size_t bar_width = CANVAS_NATIVE_WIDTH / COUNT_OF(bars);

    canvas_clear_rgb(canvas, 0x000000);
    for(size_t i = 0; i < COUNT_OF(bars); i++) {
        canvas_set_color_rgb(canvas, bars[i]);
        canvas_draw_box(canvas, i * bar_width, 0, bar_width, 44);
    }

    /* One pixel wide stripes and a checkerboard: the first to break. */
    canvas_set_color_rgb(canvas, 0xFFFFFF);
    for(int32_t x = 0; x < CANVAS_NATIVE_WIDTH / 2; x += 2) {
        canvas_draw_line(canvas, x, 48, x, 87);
    }
    for(int32_t y = 48; y < 88; y++) {
        for(int32_t x = CANVAS_NATIVE_WIDTH / 2 + (y & 1); x < CANVAS_NATIVE_WIDTH; x += 2) {
            canvas_draw_dot(canvas, x, y);
        }
    }

    char text[40];
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, CANVAS_NATIVE_WIDTH / 2, 112, AlignCenter, AlignBottom, "Display at 80 MHz");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas,
        CANVAS_NATIVE_WIDTH / 2,
        134,
        AlignCenter,
        AlignBottom,
        "Picture clean? Press OK to keep");
    snprintf(text, sizeof(text), "Back to 40 MHz in %u s", seconds_left);
    canvas_set_color_rgb(canvas, QUICK_COLOR_ADJUST);
    canvas_draw_str_aligned(canvas, CANVAS_NATIVE_WIDTH / 2, 156, AlignCenter, AlignBottom, text);
}
