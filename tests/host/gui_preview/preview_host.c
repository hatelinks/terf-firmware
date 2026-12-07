// Host side of the canvas: display HAL in memory, frames written as PPM.
#include "preview_host.h"

#include <icon_i.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <canvas_i.h>
#include <icon_i.h>
#include <furi_hal.h>
#include <furi_hal_display_mono.h>
#include <momentum/settings.h>
#include <perf_probe.h>
#include <u8g2_glue.h>

#define PANEL_W 320
#define PANEL_H 170
#define SCALED_W 312
#define SCALED_H 156
#define MARGIN_X ((PANEL_W - SCALED_W) / 2)
#define MARGIN_Y ((PANEL_H - SCALED_H) / 2)

MomentumSettings momentum_settings = {.dark_mode = false};

static uint16_t native_buffers[2][PANEL_W * PANEL_H];
static int native_index = 0;
static uint16_t panel[PANEL_W * PANEL_H];
static uint16_t paper_color = 0xA0FD; // Flipper orange, bytes swapped
static uint16_t ink_color = 0x0000;
static size_t last_sent_pixels = 0;

static uint16_t pack(uint32_t rgb) {
    uint16_t v = (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
    return (uint16_t)((v << 8) | (v >> 8));
}

void preview_set_theme(uint32_t paper_rgb, uint32_t ink_rgb) {
    paper_color = pack(paper_rgb);
    ink_color = pack(ink_rgb);
}

size_t preview_last_sent_pixels(void) {
    return last_sent_pixels;
}

uint16_t furi_hal_display_get_fg_color(void) {
    return paper_color;
}

uint16_t furi_hal_display_get_bg_color(void) {
    return ink_color;
}

uint16_t* furi_hal_display_native_begin(void) {
    return native_buffers[native_index];
}

void furi_hal_display_native_commit(const FuriHalDisplaySpan* spans) {
    const uint16_t* frame = native_buffers[native_index];
    last_sent_pixels = 0;
    for(int y = 0; y < PANEL_H; y++) {
        int x0 = spans ? spans[y].x0 : 0;
        int x1 = spans ? spans[y].x1 : PANEL_W;
        for(int x = x0; x < x1; x++) {
            panel[y * PANEL_W + x] = frame[y * PANEL_W + x];
            last_sent_pixels++;
        }
    }
    // Partial redraw must leave the panel equal to the frame.
    if(memcmp(panel, frame, sizeof(panel)) != 0) {
        fprintf(stderr, "panel differs from the committed frame\n");
        exit(1);
    }
    native_index ^= 1;
}

void furi_hal_display_commit(const uint8_t* data, uint32_t size) {
    (void)size;
    uint8_t lut[SCALED_W];
    for(int sx = 0; sx < SCALED_W; sx++) lut[sx] = (uint8_t)(sx * DISPLAY_MONO_WIDTH / SCALED_W);
    for(int i = 0; i < PANEL_W * PANEL_H; i++) panel[i] = paper_color;
    for(int sy = 0; sy < SCALED_H; sy++) {
        display_mono_expand_row(
            data,
            (uint8_t)(sy * DISPLAY_MONO_HEIGHT / SCALED_H),
            lut,
            0,
            SCALED_W,
            ink_color,
            paper_color,
            &panel[(MARGIN_Y + sy) * PANEL_W + MARGIN_X]);
    }
    last_sent_pixels = PANEL_W * PANEL_H;
}

void preview_save(const char* path) {
    FILE* file = fopen(path, "wb");
    if(!file) {
        perror(path);
        exit(1);
    }
    fprintf(file, "P6\n%d %d\n255\n", PANEL_W, PANEL_H);
    for(int i = 0; i < PANEL_W * PANEL_H; i++) {
        const uint16_t v = (uint16_t)((panel[i] << 8) | (panel[i] >> 8));
        const uint8_t rgb[3] = {
            (uint8_t)(((v >> 11) & 0x1F) * 255 / 31),
            (uint8_t)(((v >> 5) & 0x3F) * 255 / 63),
            (uint8_t)((v & 0x1F) * 255 / 31),
        };
        fwrite(rgb, 1, 3, file);
    }
    fclose(file);
}

// --- pieces of the firmware the canvas links against ---------------------------

size_t perf_overlay_text(char* buf, size_t cap) {
    return (size_t)snprintf(buf, cap, "60.0fps 142k/6.9M lat 9ms");
}

struct CompressIcon {
    uint8_t unused;
};

CompressIcon* compress_icon_alloc(size_t decode_buf_size) {
    (void)decode_buf_size;
    return calloc(1, sizeof(CompressIcon));
}

void compress_icon_free(CompressIcon* instance) {
    free(instance);
}

void compress_icon_decode(CompressIcon* instance, const uint8_t* icon_data, uint8_t** output) {
    (void)instance;
    // The first byte tells whether the data is packed. Packed icons are left
    // blank here; the preview draws only plain ones.
    static uint8_t blank[1024];
    *output = icon_data[0] ? blank : (uint8_t*)&icon_data[1];
}

const uint8_t* icon_get_frame_data(const Icon* instance, uint32_t frame) {
    return instance->frames[frame];
}

uint16_t icon_get_width(const Icon* instance) {
    return instance->width;
}

uint16_t icon_get_height(const Icon* instance) {
    return instance->height;
}

struct IconAnimation {
    const Icon* icon;
};

IconAnimation* preview_icon_animation(const Icon* icon) {
    IconAnimation* animation = malloc(sizeof(IconAnimation));
    animation->icon = icon;
    return animation;
}

const uint8_t* icon_animation_get_data(const IconAnimation* instance) {
    return instance->icon->frames[0];
}

uint8_t icon_animation_get_width(const IconAnimation* instance) {
    return instance->icon->width;
}

uint8_t icon_animation_get_height(const IconAnimation* instance) {
    return instance->icon->height;
}

static const u8x8_display_info_t mono_display_info = {
    .tile_width = 16,
    .tile_height = 8,
    .pixel_width = 128,
    .pixel_height = 64,
};

static uint8_t mono_display_cb(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    (void)arg_int;
    (void)arg_ptr;
    if(msg == U8X8_MSG_DISPLAY_SETUP_MEMORY) {
        u8x8_d_helper_display_setup_memory(u8x8, &mono_display_info);
    }
    return 1;
}

uint8_t u8g2_gpio_and_delay_esp32(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    (void)u8x8;
    (void)msg;
    (void)arg_int;
    (void)arg_ptr;
    return 1;
}

uint8_t u8x8_hw_spi_esp32(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    (void)u8x8;
    (void)msg;
    (void)arg_int;
    (void)arg_ptr;
    return 1;
}

void u8g2_Setup_st756x_flipper(
    u8g2_t* u8g2,
    const u8g2_cb_t* rotation,
    u8x8_msg_cb byte_cb,
    u8x8_msg_cb gpio_and_delay_cb) {
    static uint8_t buffer[128 * 64 / 8];
    u8g2_SetupDisplay(u8g2, mono_display_cb, u8x8_dummy_cb, byte_cb, gpio_and_delay_cb);
    u8g2_SetupBuffer(u8g2, buffer, 8, u8g2_ll_hvline_vertical_top_lsb, rotation);
}

// --- frame helpers -------------------------------------------------------------

void preview_begin(Canvas* canvas, bool native) {
    canvas_set_native(canvas, native);
    canvas_reset(canvas);
    if(native) {
        canvas_frame_set(canvas, 0, 0, CANVAS_NATIVE_WIDTH, CANVAS_NATIVE_HEIGHT);
    } else {
        canvas_frame_set(canvas, 0, 0, 128, 64);
    }
}

// --- direct panel access (boot console) -----------------------------------------

uint32_t preview_tick = 0;

void furi_hal_display_blit_rgb565(
    uint16_t x,
    uint16_t y,
    uint16_t width,
    uint16_t height,
    const uint16_t* data) {
    if(x + width > PANEL_W || y + height > PANEL_H) {
        fprintf(stderr, "blit outside the panel\n");
        exit(1);
    }
    for(int row = 0; row < height; row++) {
        memcpy(&panel[(y + row) * PANEL_W + x], &data[row * width], width * sizeof(uint16_t));
    }
}

void furi_hal_display_invalidate(void) {
}
