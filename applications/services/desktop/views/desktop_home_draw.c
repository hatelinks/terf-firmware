#include "desktop_home_draw.h"

#include <stdio.h>
#include <u8g2.h>

/* Home screen palette. The background and the clock follow the UI theme;
 * the status chips keep their own colors so the states read the same on any
 * theme. */
#define HOME_COLOR_CHIP 0x15181C
#define HOME_COLOR_OFF  0x6B7280
#define HOME_COLOR_INFO 0x60A5FA
#define HOME_COLOR_GOOD 0x34D399
#define HOME_COLOR_WARN 0xFBBF24
#define HOME_COLOR_BAD  0xF87171

#define HOME_CHIP_Y      8
#define HOME_CHIP_HEIGHT 22
#define HOME_CHIP_GAP    6

static void desktop_home_draw_chip_box(Canvas* canvas, int32_t x, size_t width) {
    canvas_set_color_rgb(canvas, HOME_COLOR_CHIP);
    canvas_draw_rbox(canvas, x, HOME_CHIP_Y, width, HOME_CHIP_HEIGHT, 6);
}

/* Draws a labelled chip at x and returns the x of the next one. */
static int32_t desktop_home_draw_chip(Canvas* canvas, int32_t x, const char* label, uint32_t color) {
    const size_t width = canvas_string_width(canvas, label) + 16;
    desktop_home_draw_chip_box(canvas, x, width);
    canvas_set_color_rgb(canvas, color);
    canvas_draw_str(canvas, x + 8, HOME_CHIP_Y + 16, label);
    return x + width + HOME_CHIP_GAP;
}

static void desktop_home_draw_battery(Canvas* canvas, const DesktopMainStatus* status) {
    char text[8];
    snprintf(text, sizeof(text), "%u%%", status->battery > 100 ? 100 : status->battery);

    const uint32_t color = status->charging      ? HOME_COLOR_INFO :
                           status->battery > 50  ? HOME_COLOR_GOOD :
                           status->battery > 20  ? HOME_COLOR_WARN :
                                                   HOME_COLOR_BAD;
    const size_t text_width = canvas_string_width(canvas, text);
    const size_t width = 8 + 26 + 6 + text_width + 8;
    const int32_t x = CANVAS_NATIVE_WIDTH - 8 - width;

    desktop_home_draw_chip_box(canvas, x, width);
    canvas_set_color_rgb(canvas, color);
    /* Cell outline with the terminal on the right, filled to the charge. */
    canvas_draw_frame(canvas, x + 8, HOME_CHIP_Y + 5, 24, 12);
    canvas_draw_box(canvas, x + 32, HOME_CHIP_Y + 8, 2, 6);
    const size_t level = (size_t)(status->battery > 100 ? 100 : status->battery) * 20 / 100;
    if(level) canvas_draw_box(canvas, x + 10, HOME_CHIP_Y + 7, level, 8);
    canvas_draw_str(canvas, x + 8 + 26 + 6, HOME_CHIP_Y + 16, text);
}

void desktop_home_draw(Canvas* canvas, const DesktopMainStatus* status) {
    char time[8];
    snprintf(time, sizeof(time), "%02u:%02u", status->hour, status->minute);

    if(!canvas_is_native(canvas)) {
        /* No memory for the color canvas: plain clock on the mono one. */
        canvas_set_font(canvas, FontBigNumbers);
        canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignCenter, time);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 50, AlignCenter, AlignCenter, status->date);
        return;
    }

    canvas_set_font(canvas, FontBatteryPercent);
    int32_t x = 8;
    x = desktop_home_draw_chip(
        canvas, x, "SD", status->sd_ok ? HOME_COLOR_GOOD : HOME_COLOR_BAD);
    x = desktop_home_draw_chip(
        canvas, x, "WiFi", status->wifi_on ? HOME_COLOR_INFO : HOME_COLOR_OFF);
    desktop_home_draw_chip(canvas, x, "BT", status->bt_on ? HOME_COLOR_INFO : HOME_COLOR_OFF);
    desktop_home_draw_battery(canvas, status);

    canvas_set_color(canvas, ColorBlack);
    canvas_set_custom_u8g2_font(canvas, u8g2_font_logisoso62_tn);
    canvas_draw_str_aligned(
        canvas, CANVAS_NATIVE_WIDTH / 2, 122, AlignCenter, AlignBottom, time);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, CANVAS_NATIVE_WIDTH / 2, 152, AlignCenter, AlignBottom, status->date);
}
