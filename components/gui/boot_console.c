#include "boot_console.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <furi.h>
#include <furi_hal.h>
#include <u8g2.h>

#define CONSOLE_WIDTH       320
#define CONSOLE_HEIGHT      170
#define CONSOLE_LINE_HEIGHT 13
#define CONSOLE_ROWS        (CONSOLE_HEIGHT / CONSOLE_LINE_HEIGHT)
#define CONSOLE_TOP         (CONSOLE_HEIGHT - CONSOLE_ROWS * CONSOLE_LINE_HEIGHT)
#define CONSOLE_BASELINE    10
#define CONSOLE_GLYPH_WIDTH 7
#define CONSOLE_MARGIN      2
#define CONSOLE_TIME_CHARS  9
#define CONSOLE_HISTORY     64
/* A full screen scrolls by this many rows at once: one redraw of the screen
 * then serves several lines. */
#define CONSOLE_SCROLL_ROWS (CONSOLE_ROWS / 2)

typedef struct {
    BootConsoleConfig config;
    BootConsoleLine lines[CONSOLE_HISTORY];
    size_t line_count;
    uint8_t shown[CONSOLE_ROWS];
    uint8_t shown_count;
    u8g2_t u8g2;
    uint16_t* strip;
    uint16_t ink;
} BootConsole;

static BootConsole* console = NULL;
static volatile bool console_active = false;

static const u8x8_display_info_t console_display_info = {
    .tile_width = CONSOLE_WIDTH / 8,
    .tile_height = (CONSOLE_LINE_HEIGHT + 7) / 8,
    .pixel_width = CONSOLE_WIDTH,
    .pixel_height = CONSOLE_LINE_HEIGHT,
};

static uint8_t console_display_cb(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    UNUSED(arg_int);
    UNUSED(arg_ptr);
    if(msg == U8X8_MSG_DISPLAY_SETUP_MEMORY) {
        u8x8_d_helper_display_setup_memory(u8x8, &console_display_info);
    }
    return 1;
}

/* Glyphs arrive as runs; they go into the one-line pixel strip. */
static void
    console_ll_hvline(u8g2_t* u8g2, u8g2_uint_t x, u8g2_uint_t y, u8g2_uint_t len, uint8_t dir) {
    UNUSED(u8g2);
    if(x >= CONSOLE_WIDTH || y >= CONSOLE_LINE_HEIGHT) return;
    if(dir == 0) {
        if(x + len > CONSOLE_WIDTH) len = CONSOLE_WIDTH - x;
        uint16_t* p = &console->strip[y * CONSOLE_WIDTH + x];
        while(len--) *p++ = console->ink;
    } else {
        if(y + len > CONSOLE_LINE_HEIGHT) len = CONSOLE_LINE_HEIGHT - y;
        uint16_t* p = &console->strip[y * CONSOLE_WIDTH + x];
        while(len--) {
            *p = console->ink;
            p += CONSOLE_WIDTH;
        }
    }
}

static uint16_t console_pack(uint32_t rgb) {
    const uint16_t v =
        (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
    /* The panel takes the high byte first. */
    return (uint16_t)((v << 8) | (v >> 8));
}

static void console_strip_clear(void) {
    const uint16_t background = console_pack(console->config.color_background);
    for(size_t i = 0; i < CONSOLE_WIDTH * CONSOLE_LINE_HEIGHT; i++) {
        console->strip[i] = background;
    }
}

static uint32_t console_level_color(uint8_t level) {
    switch(level) {
    case BootConsoleLevelOk:
        return console->config.color_ok;
    case BootConsoleLevelWarn:
        return console->config.color_warn;
    case BootConsoleLevelError:
        return console->config.color_error;
    default:
        return console->config.color_text;
    }
}

/* Draws one screen row; line NULL leaves the row empty. */
static void console_draw_row(uint8_t row, const BootConsoleLine* line) {
    console_strip_clear();
    if(line) {
        char time[CONSOLE_TIME_CHARS + 1];
        snprintf(
            time,
            sizeof(time),
            "[%2u.%03u]",
            (unsigned)((line->time_ms / 1000) % 100),
            (unsigned)(line->time_ms % 1000));
        console->ink = console_pack(console->config.color_time);
        u8g2_DrawStr(&console->u8g2, CONSOLE_MARGIN, CONSOLE_BASELINE, time);
        console->ink = console_pack(console_level_color(line->level));
        u8g2_DrawStr(
            &console->u8g2,
            CONSOLE_MARGIN + CONSOLE_TIME_CHARS * CONSOLE_GLYPH_WIDTH,
            CONSOLE_BASELINE,
            line->text);
    }
    furi_hal_display_blit_rgb565(
        0,
        CONSOLE_TOP + row * CONSOLE_LINE_HEIGHT,
        CONSOLE_WIDTH,
        CONSOLE_LINE_HEIGHT,
        console->strip);
}

static bool console_draws(void) {
    return console && console->strip;
}

static void console_show(uint8_t index) {
    if(console->shown_count == CONSOLE_ROWS) {
        console->shown_count -= CONSOLE_SCROLL_ROWS;
        memmove(console->shown, &console->shown[CONSOLE_SCROLL_ROWS], console->shown_count);
        for(uint8_t row = 0; row < CONSOLE_ROWS; row++) {
            console_draw_row(
                row, row < console->shown_count ? &console->lines[console->shown[row]] : NULL);
        }
    }
    console->shown[console->shown_count] = index;
    console_draw_row(console->shown_count, &console->lines[index]);
    console->shown_count++;
}

void boot_console_config_default(BootConsoleConfig* config) {
    furi_check(config);
    config->mode = BootConsoleModeBrief;
    config->color_background = 0x000000;
    config->color_text = 0xD1D5DB;
    config->color_time = 0x6B7280;
    config->color_ok = 0x34D399;
    config->color_warn = 0xFBBF24;
    config->color_error = 0xF87171;
    config->hold_ms = 0;
}

void boot_console_start(const BootConsoleConfig* config) {
    if(console) return;
    console = malloc(sizeof(BootConsole));
    memset(console, 0, sizeof(BootConsole));
    if(config) {
        console->config = *config;
    } else {
        boot_console_config_default(&console->config);
    }
    if(console->config.hold_ms > BOOT_CONSOLE_HOLD_MAX_MS) {
        console->config.hold_ms = BOOT_CONSOLE_HOLD_MAX_MS;
    }
    if(console->config.mode == BootConsoleModeOff) return;

    console->strip = malloc(CONSOLE_WIDTH * CONSOLE_LINE_HEIGHT * sizeof(uint16_t));
    u8g2_SetupDisplay(
        &console->u8g2, console_display_cb, u8x8_dummy_cb, u8x8_dummy_cb, u8x8_dummy_cb);
    u8g2_SetupBuffer(
        &console->u8g2, NULL, console_display_info.tile_height, console_ll_hvline, U8G2_R0);
    u8g2_SetFont(&console->u8g2, u8g2_font_7x13_mr);
    u8g2_SetFontMode(&console->u8g2, 1);
    u8g2_SetDrawColor(&console->u8g2, 1);

    console_active = true;
    console_strip_clear();
    if(CONSOLE_TOP) {
        furi_hal_display_blit_rgb565(0, 0, CONSOLE_WIDTH, CONSOLE_TOP, console->strip);
    }
    for(uint8_t row = 0; row < CONSOLE_ROWS; row++) {
        console_draw_row(row, NULL);
    }
}

void boot_console_print(BootConsoleLevel level, const char* format, ...) {
    if(!console || console->line_count >= CONSOLE_HISTORY) return;

    BootConsoleLine* line = &console->lines[console->line_count];
    line->time_ms = furi_get_tick() * 1000 / furi_kernel_get_tick_frequency();
    line->level = (uint8_t)level;
    va_list args;
    va_start(args, format);
    vsnprintf(line->text, sizeof(line->text), format, args);
    va_end(args);

    const bool shown = console->config.mode == BootConsoleModeFull ||
                       level != BootConsoleLevelDetail;
    if(shown && console_draws()) console_show((uint8_t)console->line_count);
    console->line_count++;
}

void boot_console_finish(void) {
    if(!console_draws()) return;
    if(console->config.hold_ms) furi_delay_ms(console->config.hold_ms);
    free(console->strip);
    console->strip = NULL;
    console_active = false;
    furi_hal_display_invalidate();
}

bool boot_console_is_active(void) {
    return console_active;
}

size_t boot_console_line_count(void) {
    return console ? console->line_count : 0;
}

const BootConsoleLine* boot_console_get_line(size_t index) {
    if(!console || index >= console->line_count) return NULL;
    return &console->lines[index];
}

void boot_console_free(void) {
    if(!console) return;
    boot_console_finish();
    free(console);
    console = NULL;
}
