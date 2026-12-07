#include "menu_native.h"

#include <stdio.h>
#include <string.h>


/* 26 px header and four 36 px rows fill the 170 px panel. Moving the
 * selection inside the window changes two rows and the counter only, so the
 * panel gets a small partial update per wheel step. */
#define HEADER_HEIGHT 26
#define ROW_HEIGHT    36
#define ROW_X         4
#define ROW_WIDTH     (CANVAS_NATIVE_WIDTH - ROW_X - 12)
#define ROW_BOX       (ROW_HEIGHT - 4)
#define ICON_BOX      28
#define ICON_X        (ROW_X + 8)
#define LABEL_X       (ICON_X + ICON_BOX + 10)
#define LABEL_WIDTH   (ROW_X + ROW_WIDTH - LABEL_X - 8)
#define BAR_X         (CANVAS_NATIVE_WIDTH - 5)
#define BAR_WIDTH     3

static TerfThemePalette menu_native_palette;
static bool menu_native_palette_set = false;

void menu_native_set_theme(const TerfTheme* theme) {
    terf_theme_palette(theme, &menu_native_palette);
    menu_native_palette_set = true;
}

static const TerfThemePalette* menu_native_colors(void) {
    if(!menu_native_palette_set) {
        const TerfTheme theme = {
            TERF_THEME_PRIMARY_DEFAULT,
            TERF_THEME_SECONDARY_DEFAULT,
            TERF_THEME_BACKGROUND_DEFAULT,
        };
        menu_native_set_theme(&theme);
    }
    return &menu_native_palette;
}

size_t menu_native_top(size_t top, size_t selected, size_t count) {
    if(count <= MENU_NATIVE_VISIBLE) return 0;
    if(selected < top) return selected;
    if(selected >= top + MENU_NATIVE_VISIBLE) return selected - MENU_NATIVE_VISIBLE + 1;
    if(top > count - MENU_NATIVE_VISIBLE) return count - MENU_NATIVE_VISIBLE;
    return top;
}

size_t menu_native_scroll_offset(uint32_t ticks, size_t overflow) {
    if(!overflow) return 0;
    const uint32_t moving = (overflow + MENU_NATIVE_SCROLL_STEP - 1) / MENU_NATIVE_SCROLL_STEP;
    const uint32_t cycle = MENU_NATIVE_SCROLL_PAUSE + moving + MENU_NATIVE_SCROLL_PAUSE;
    const uint32_t phase = ticks % cycle;
    if(phase < MENU_NATIVE_SCROLL_PAUSE) return 0;
    const size_t offset = (size_t)(phase - MENU_NATIVE_SCROLL_PAUSE) * MENU_NATIVE_SCROLL_STEP;
    return offset < overflow ? offset : overflow;
}

/* Draws text cut to width, ending in "..." when it does not fit. */
static void menu_native_draw_fit(Canvas* canvas, int32_t x, int32_t y, const char* text) {
    if(canvas_string_width(canvas, text) <= LABEL_WIDTH) {
        canvas_draw_str(canvas, x, y, text);
        return;
    }
    char buf[64];
    size_t len = strlen(text);
    if(len > sizeof(buf) - 4) len = sizeof(buf) - 4;
    const size_t dots = canvas_string_width(canvas, "...");
    while(len > 0) {
        memcpy(buf, text, len);
        buf[len] = '\0';
        if(canvas_string_width(canvas, buf) + dots <= LABEL_WIDTH) break;
        len--;
    }
    memcpy(buf + len, "...", 4);
    canvas_draw_str(canvas, x, y, buf);
}

static void menu_native_draw_icon(Canvas* canvas, IconAnimation* icon, int32_t y) {
    if(!icon) return;
    const uint8_t width = icon_animation_get_width(icon);
    const uint8_t height = icon_animation_get_height(icon);
    /* Menu icons are 14x14 (Flipper) or 10x10 (apps): double them. Larger
     * ones keep their size so they still fit the box. */
    const uint8_t zoom = (width * 2 <= ICON_BOX && height * 2 <= ICON_BOX) ? 2 : 1;
    const int32_t x = ICON_X + (ICON_BOX - width * zoom) / 2;
    const int32_t top = y + (ROW_BOX - height * zoom) / 2;
    canvas_draw_icon_animation_zoom(canvas, x, top, zoom, icon);
}

/* Returns how many pixels the label of a selected row does not fit by. */
static size_t menu_native_draw_row(
    Canvas* canvas,
    const MenuNativeRow* row,
    int32_t y,
    bool selected,
    uint32_t ticks) {
    const TerfThemePalette* colors = menu_native_colors();
    if(selected) {
        canvas_set_color_rgb(canvas, colors->primary);
        canvas_draw_rbox(canvas, ROW_X, y, ROW_WIDTH, ROW_BOX, 6);
    }

    canvas_set_color_rgb(canvas, selected ? colors->text_sel : colors->text);
    menu_native_draw_icon(canvas, row->icon, y);

    canvas_set_font(canvas, selected ? FontPrimary : FontSecondary);
    const int32_t baseline = y + ROW_BOX / 2 + 7;
    const size_t width = canvas_string_width(canvas, row->label);
    if(!selected || width <= LABEL_WIDTH) {
        menu_native_draw_fit(canvas, LABEL_X, baseline, row->label);
        return 0;
    }

    /* The selected label scrolls inside its box so it can be read whole. */
    const size_t overflow = width - LABEL_WIDTH;
    canvas_set_clip(canvas, LABEL_X, y, LABEL_WIDTH, ROW_BOX);
    canvas_draw_str(
        canvas, LABEL_X - (int32_t)menu_native_scroll_offset(ticks, overflow), baseline, row->label);
    canvas_reset_clip(canvas);
    return overflow;
}

size_t menu_native_draw(
    Canvas* canvas,
    const char* title,
    const Icon* mark,
    const MenuNativeRow* rows,
    size_t visible,
    size_t top,
    size_t selected,
    size_t count,
    uint32_t ticks) {
    const TerfThemePalette* colors = menu_native_colors();
    canvas_clear_rgb(canvas, colors->background);

    int32_t title_x = ROW_X + 4;
    if(mark) {
        canvas_set_color_rgb(canvas, colors->primary);
        /* Transparent: clear pixels would take the UI theme color. */
        canvas_set_bitmap_mode(canvas, true);
        canvas_draw_icon(canvas, title_x, (HEADER_HEIGHT - 2 - icon_get_height(mark)) / 2, mark);
        canvas_set_bitmap_mode(canvas, false);
        title_x += icon_get_width(mark) + 6;
    }
    canvas_set_color_rgb(canvas, colors->primary);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, title_x, 19, title);

    if(count) {
        char counter[16];
        snprintf(counter, sizeof(counter), "%u/%u", (unsigned)(selected + 1), (unsigned)count);
        canvas_set_color_rgb(canvas, colors->dim);
        canvas_set_font(canvas, FontBatteryPercent);
        canvas_draw_str_aligned(
            canvas, CANVAS_NATIVE_WIDTH - 8, 18, AlignRight, AlignBottom, counter);
    }
    canvas_set_color_rgb(canvas, colors->secondary);
    canvas_draw_box(canvas, ROW_X, HEADER_HEIGHT - 3, CANVAS_NATIVE_WIDTH - 2 * ROW_X, 1);

    if(!count) {
        canvas_set_color_rgb(canvas, colors->dim);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, LABEL_X, HEADER_HEIGHT + 24, "Empty");
        return 0;
    }

    size_t overflow = 0;
    for(size_t i = 0; i < visible && i < MENU_NATIVE_VISIBLE; i++) {
        const bool is_selected = top + i == selected;
        const size_t row_overflow = menu_native_draw_row(
            canvas, &rows[i], HEADER_HEIGHT + i * ROW_HEIGHT, is_selected, ticks);
        if(is_selected) overflow = row_overflow;
    }

    if(count > MENU_NATIVE_VISIBLE) {
        const size_t track = MENU_NATIVE_VISIBLE * ROW_HEIGHT - 4;
        size_t thumb = track * MENU_NATIVE_VISIBLE / count;
        if(thumb < 8) thumb = 8;
        const size_t offset = (track - thumb) * top / (count - MENU_NATIVE_VISIBLE);
        canvas_set_color_rgb(canvas, colors->track);
        canvas_draw_box(canvas, BAR_X, HEADER_HEIGHT, BAR_WIDTH, track);
        canvas_set_color_rgb(canvas, colors->secondary);
        canvas_draw_box(canvas, BAR_X, HEADER_HEIGHT + offset, BAR_WIDTH, thumb);
    }
    return overflow;
}
