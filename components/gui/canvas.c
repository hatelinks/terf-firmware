#include "canvas_i.h"
#include "boot_console.h"
#include "canvas_surface.h"

#include <momentum/asset_packs.h>
#include "icon_animation_i.h"

#include <furi.h>
#include <furi_hal.h>
#include <momentum/settings.h>
#include <stdint.h>
#include <u8g2_glue.h>
#include <perf_probe.h>

const CanvasFontParameters canvas_font_params[FontTotalNumber] = {
    [FontPrimary] = {.leading_default = 12, .leading_min = 11, .height = 8, .descender = 2},
    [FontSecondary] = {.leading_default = 11, .leading_min = 9, .height = 7, .descender = 2},
    [FontKeyboard] = {.leading_default = 11, .leading_min = 9, .height = 7, .descender = 2},
    [FontBigNumbers] = {.leading_default = 18, .leading_min = 16, .height = 15, .descender = 0},
    [FontBatteryPercent] = {.leading_default = 11, .leading_min = 9, .height = 6, .descender = 0},
};

/* Native fonts: the panel is 2.5 times denser than the 128x64 layout, so the
 * same roles map to larger faces. */
const CanvasFontParameters canvas_native_font_params[FontTotalNumber] = {
    [FontPrimary] = {.leading_default = 20, .leading_min = 18, .height = 14, .descender = 4},
    [FontSecondary] = {.leading_default = 17, .leading_min = 15, .height = 12, .descender = 3},
    [FontKeyboard] = {.leading_default = 18, .leading_min = 16, .height = 11, .descender = 3},
    [FontBigNumbers] = {.leading_default = 46, .leading_min = 44, .height = 42, .descender = 0},
    [FontBatteryPercent] = {.leading_default = 13, .leading_min = 12, .height = 9, .descender = 2},
};

#define CANVAS_NATIVE_TILE_WIDTH  ((CANVAS_SURFACE_WIDTH + 7) / 8)
#define CANVAS_NATIVE_TILE_HEIGHT ((CANVAS_SURFACE_HEIGHT + 7) / 8)

_Static_assert(
    sizeof(CanvasSurfaceSpan) == sizeof(FuriHalDisplaySpan),
    "surface spans are handed to the display HAL as they are");

/* u8g2 calls the low level line callback without a context pointer. There is
 * one GUI canvas, so its surface is reachable from here. */
static CanvasSurface* canvas_native_surface = NULL;

static const u8x8_display_info_t canvas_native_display_info = {
    .tile_width = CANVAS_NATIVE_TILE_WIDTH,
    .tile_height = CANVAS_NATIVE_TILE_HEIGHT,
    .pixel_width = CANVAS_SURFACE_WIDTH,
    .pixel_height = CANVAS_SURFACE_HEIGHT,
};

static uint8_t
    canvas_native_display_cb(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    UNUSED(arg_int);
    UNUSED(arg_ptr);
    if(msg == U8X8_MSG_DISPLAY_SETUP_MEMORY) {
        u8x8_d_helper_display_setup_memory(u8x8, &canvas_native_display_info);
    }
    return 1;
}

/* Every u8g2 primitive (text, bitmaps, boxes, circles, lines) ends up here as
 * clipped horizontal and vertical runs. */
static void canvas_native_ll_hvline(
    u8g2_t* u8g2,
    u8g2_uint_t x,
    u8g2_uint_t y,
    u8g2_uint_t len,
    uint8_t dir) {
    CanvasSurface* surface = canvas_native_surface;
    /* The tile buffer height is rounded up to 8, so u8g2 clips a few rows
     * below the real panel height. */
    if(!surface || !surface->target || !len) return;
    if(x >= CANVAS_SURFACE_WIDTH || y >= CANVAS_SURFACE_HEIGHT) return;

    const CanvasSurfaceDraw draw = (CanvasSurfaceDraw)(u8g2->draw_color <= 2 ? u8g2->draw_color : 1);
    if(dir == 0) {
        if(x + len > CANVAS_SURFACE_WIDTH) len = CANVAS_SURFACE_WIDTH - x;
        canvas_surface_hline(surface, x, y, len, draw);
    } else {
        if(y + len > CANVAS_SURFACE_HEIGHT) len = CANVAS_SURFACE_HEIGHT - y;
        canvas_surface_vline(surface, x, y, len, draw);
    }
}

static inline uint16_t canvas_native_pack(uint32_t rgb) {
    const uint16_t v = (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
    /* The panel takes the high byte first. */
    return (uint16_t)((v << 8) | (v >> 8));
}

static void canvas_native_theme(Canvas* canvas) {
    /* Same pair as the compatibility layer: the HAL "fg" is the color of
     * clear pixels (paper), its "bg" the color of drawn pixels (ink). */
    canvas->surface->color[CanvasSurfaceDrawPaper] = furi_hal_display_get_fg_color();
    canvas->surface->color[CanvasSurfaceDrawInk] = furi_hal_display_get_bg_color();
}

bool canvas_set_native(Canvas* canvas, bool native) {
    furi_check(canvas);

    if(native) {
        uint16_t* pixels = furi_hal_display_native_begin();
        if(pixels && !canvas->surface) {
            canvas->surface = malloc(sizeof(CanvasSurface));
            canvas_surface_init(canvas->surface);
            canvas_native_surface = canvas->surface;
        }
        if(!pixels) native = false;
        if(native) {
            if(!canvas->native) canvas_surface_invalidate(canvas->surface);
            canvas_surface_begin(canvas->surface, pixels);
            canvas_native_theme(canvas);
        }
    }

    if(!native && canvas->surface) canvas->surface->target = NULL;
    canvas->native = native;
    canvas->active = native ? &canvas->native_fb : &canvas->fb;
    return native;
}

bool canvas_set_native_target(Canvas* canvas, uint16_t* pixels) {
    furi_check(canvas);
    furi_check(pixels);
    if(!canvas->surface) return false;

    canvas_surface_begin(canvas->surface, pixels);
    /* Nothing is known about the content of a caller-owned buffer. */
    canvas->surface->target->filled = false;
    /* This frame never reaches the panel, so the next real one cannot be
     * compared with it. */
    canvas_surface_invalidate(canvas->surface);
    canvas_native_theme(canvas);
    canvas->native = true;
    canvas->active = &canvas->native_fb;
    return true;
}

void canvas_frame_set_compat(Canvas* canvas) {
    furi_check(canvas);
    canvas_frame_set(
        canvas, (CANVAS_SURFACE_WIDTH - 128) / 2, (CANVAS_SURFACE_HEIGHT - 64) / 2, 128, 64);
}

bool canvas_is_native(const Canvas* canvas) {
    furi_check(canvas);
    return canvas->native;
}

void canvas_set_color_rgb(Canvas* canvas, uint32_t rgb) {
    furi_check(canvas);
    if(!canvas->native) {
        canvas_set_color(canvas, ColorBlack);
        return;
    }
    canvas->surface->color[CanvasSurfaceDrawInk] = canvas_native_pack(rgb);
    u8g2_SetDrawColor(canvas->active, 1);
}

void canvas_clear_rgb(Canvas* canvas, uint32_t rgb) {
    furi_check(canvas);
    if(!canvas->native) {
        canvas_clear(canvas);
        return;
    }
    const uint16_t color = canvas_native_pack(rgb);
    canvas->surface->color[CanvasSurfaceDrawPaper] = color;
    canvas_surface_clear(canvas->surface, color);
}

void canvas_draw_rgb565(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    const uint16_t* data) {
    furi_check(canvas);
    if(!canvas->native || !data) return;
    canvas_surface_blit(
        canvas->surface, x + canvas->offset_x, y + canvas->offset_y, width, height, data);
}

static void canvas_commit_native(Canvas* canvas) {
#ifndef PERF_OVERLAY_DISABLED
    if(momentum_settings.debug_overlay != DebugOverlayOff) {
        /* Debug overlay (perf_probe): fps, free heap/PSRAM, last input latency. */
        const bool large = momentum_settings.debug_overlay == DebugOverlayLarge;
        const u8g2_uint_t height = large ? 11 : 7;
        char perf_text[40];
        perf_overlay_text(perf_text, sizeof(perf_text));
        canvas_native_theme(canvas);
        u8g2_SetFont(canvas->active, large ? u8g2_font_6x10_tr : u8g2_font_4x6_tr);
        const u8g2_uint_t width = u8g2_GetStrWidth(canvas->active, perf_text) + 4;
        u8g2_SetDrawColor(canvas->active, 0);
        u8g2_DrawBox(canvas->active, 0, CANVAS_SURFACE_HEIGHT - height, width, height);
        u8g2_SetDrawColor(canvas->active, 1);
        u8g2_DrawStr(canvas->active, 2, CANVAS_SURFACE_HEIGHT - 1 - (large ? 1 : 0), perf_text);
    }
#endif
    CanvasSurfaceSpan spans[CANVAS_SURFACE_HEIGHT];
    if(canvas_surface_end(canvas->surface, spans)) {
        furi_hal_display_native_commit((const FuriHalDisplaySpan*)spans);
    } else {
        furi_hal_display_native_commit(NULL);
    }
    /* The buffer now belongs to the display until the next frame begins. */
    canvas->surface->target = NULL;
}

Canvas* canvas_init(void) {
    Canvas* canvas = malloc(sizeof(Canvas));
    canvas->compress_icon = compress_icon_alloc(ICON_DECOMPRESSOR_BUFFER_SIZE);

    // Initialize mutex
    canvas->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    // Initialize callback array
    CanvasCallbackPairArray_init(canvas->canvas_callback_pair);

    // Setup u8g2 - use ESP32 glue callbacks
    u8g2_Setup_st756x_flipper(&canvas->fb, U8G2_R0, u8x8_hw_spi_esp32, u8g2_gpio_and_delay_esp32);
    canvas->active = &canvas->fb;
    canvas->orientation = CanvasOrientationHorizontal;
    // Initialize display
    u8g2_InitDisplay(&canvas->fb);
    // Wake up display
    u8g2_SetPowerSave(&canvas->fb, 0);

    // Native color target: same u8g2 drawing code, pixels go to RGB565
    u8g2_SetupDisplay(
        &canvas->native_fb, canvas_native_display_cb, u8x8_dummy_cb, u8x8_dummy_cb, u8x8_dummy_cb);
    u8g2_SetupBuffer(
        &canvas->native_fb,
        NULL,
        CANVAS_NATIVE_TILE_HEIGHT,
        canvas_native_ll_hvline,
        U8G2_R0);

    // Clear buffer and send to device
    canvas_clear(canvas);
    canvas_commit(canvas);

    return canvas;
}

void canvas_free(Canvas* canvas) {
    furi_check(canvas);
    compress_icon_free(canvas->compress_icon);
    CanvasCallbackPairArray_clear(canvas->canvas_callback_pair);
    furi_mutex_free(canvas->mutex);
    free(canvas);
}

static void canvas_lock(Canvas* canvas) {
    furi_assert(canvas);
    furi_check(furi_mutex_acquire(canvas->mutex, FuriWaitForever) == FuriStatusOk);
}

static void canvas_unlock(Canvas* canvas) {
    furi_assert(canvas);
    furi_check(furi_mutex_release(canvas->mutex) == FuriStatusOk);
}

void canvas_reset(Canvas* canvas) {
    furi_check(canvas);

    canvas_clear(canvas);

    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_set_font_direction(canvas, CanvasDirectionLeftToRight);
}

void canvas_commit(Canvas* canvas) {
    furi_check(canvas);
    if(boot_console_is_active()) return;
    if(canvas->native) {
        canvas_commit_native(canvas);
        return;
    }
#ifndef PERF_OVERLAY_DISABLED
    if(momentum_settings.debug_overlay != DebugOverlayOff) {
        /* Debug overlay (perf_probe): fps, free heap/PSRAM, last input latency.
         * The 128x64 frame is scaled up on the panel, so even the large size
         * stays small here. */
        const bool large = momentum_settings.debug_overlay == DebugOverlayLarge;
        char perf_text[40];
        perf_overlay_text(perf_text, sizeof(perf_text));
        canvas_set_color(canvas, ColorWhite);
        if(large) {
            canvas_draw_box(canvas, 0, 57, 128, 7);
            canvas_set_color(canvas, ColorBlack);
            canvas_set_font(canvas, FontKeyboard);
            canvas_draw_str(canvas, 0, 63, perf_text);
        } else {
            canvas_draw_box(canvas, 0, 58, 128, 6);
            canvas_set_color(canvas, ColorBlack);
            u8g2_SetFont(canvas->active, u8g2_font_4x6_tr);
            canvas_draw_str(canvas, 0, 63, perf_text);
        }
    }
#endif
    u8g2_SendBuffer(&canvas->fb);

    // Send framebuffer to physical display
    uint8_t* buf = canvas_get_buffer(canvas);
    size_t buf_size = canvas_get_buffer_size(canvas);

    furi_hal_display_commit(buf, buf_size);

    // Iterate over callbacks
    canvas_lock(canvas);
    for
        M_EACH(p, canvas->canvas_callback_pair, CanvasCallbackPairArray_t) {
            p->callback(
                canvas_get_buffer(canvas),
                canvas_get_buffer_size(canvas),
                canvas_get_orientation(canvas),
                p->context);
        }
    canvas_unlock(canvas);
}

uint8_t* canvas_get_buffer(Canvas* canvas) {
    furi_check(canvas);
    return u8g2_GetBufferPtr(&canvas->fb);
}

size_t canvas_get_buffer_size(const Canvas* canvas) {
    furi_check(canvas);
    return u8g2_GetBufferTileWidth(&canvas->fb) * u8g2_GetBufferTileHeight(&canvas->fb) * 8;
}

void canvas_frame_set(
    Canvas* canvas,
    int32_t offset_x,
    int32_t offset_y,
    size_t width,
    size_t height) {
    furi_check(canvas);
    canvas->offset_x = offset_x;
    canvas->offset_y = offset_y;
    canvas->width = width;
    canvas->height = height;
}

size_t canvas_width(const Canvas* canvas) {
    furi_check(canvas);
    return canvas->width;
}

size_t canvas_height(const Canvas* canvas) {
    furi_check(canvas);
    return canvas->height;
}

size_t canvas_current_font_height(const Canvas* canvas) {
    furi_check(canvas);
    size_t font_height = u8g2_GetMaxCharHeight(canvas->active);

    if(canvas->active->font == u8g2_font_haxrcorp4089_tr) {
        font_height += 1;
    }

    return font_height;
}

size_t canvas_current_font_width(const Canvas* canvas) {
    furi_assert(canvas);
    return (size_t)u8g2_GetMaxCharWidth(canvas->active);
}

const CanvasFontParameters* canvas_get_font_params(const Canvas* canvas, Font font) {
    furi_check(canvas);
    furi_check(font < FontTotalNumber);
    if(canvas->native) return &canvas_native_font_params[font];
    const CanvasFontParameters* pack_params = asset_packs_swap_font_params(font);
    if(pack_params) return pack_params;
    return &canvas_font_params[font];
}

void canvas_clear(Canvas* canvas) {
    furi_check(canvas);
    if(canvas->native) {
        if(!canvas->surface->target) return;
        canvas_native_theme(canvas);
        canvas_surface_clear(
            canvas->surface,
            canvas->surface->color[momentum_settings.dark_mode ? CanvasSurfaceDrawInk :
                                                                 CanvasSurfaceDrawPaper]);
        return;
    }
    if(momentum_settings.dark_mode) {
        u8g2_FillBuffer(canvas->active);
    } else {
        u8g2_ClearBuffer(canvas->active);
    }
}

void canvas_set_color(Canvas* canvas, Color color) {
    furi_check(canvas);
    if(momentum_settings.dark_mode) {
        if(color == ColorBlack) {
            color = ColorWhite;
        } else if(color == ColorWhite) {
            color = ColorBlack;
        }
    }
    if(canvas->native) canvas_native_theme(canvas);
    u8g2_SetDrawColor(canvas->active, color);
}

void canvas_set_font_direction(Canvas* canvas, CanvasDirection dir) {
    furi_check(canvas);
    u8g2_SetFontDirection(canvas->active, dir);
}

void canvas_invert_color(Canvas* canvas) {
    if(canvas->active->draw_color == ColorXOR && momentum_settings.dark_mode) {
        canvas->active->draw_color = ColorBlack;
    } else {
        canvas->active->draw_color = !canvas->active->draw_color;
    }
}

void canvas_set_font(Canvas* canvas, Font font) {
    furi_check(canvas);
    u8g2_SetFontMode(canvas->active, 1);

    if(canvas->native) {
        static const uint8_t* const native_fonts[FontTotalNumber] = {
            [FontPrimary] = u8g2_font_helvB14_tr,
            [FontSecondary] = u8g2_font_helvR12_tr,
            [FontKeyboard] = u8g2_font_profont17_mr,
            [FontBigNumbers] = u8g2_font_logisoso42_tn,
            [FontBatteryPercent] = u8g2_font_helvB10_tr,
        };
        furi_check(font < FontTotalNumber);
        u8g2_SetFont(canvas->active, native_fonts[font]);
        return;
    }

    const uint8_t* pack_font = asset_packs_swap_font(font);
    if(pack_font) {
        u8g2_SetFont(canvas->active, pack_font);
        return;
    }
    if(font == FontPrimary) {
        u8g2_SetFont(canvas->active, u8g2_font_helvB08_tr);
    } else if(font == FontSecondary) {
        u8g2_SetFont(canvas->active, u8g2_font_haxrcorp4089_tr);
    } else if(font == FontKeyboard) {
        u8g2_SetFont(canvas->active, u8g2_font_profont11_mr);
    } else if(font == FontBigNumbers) {
        u8g2_SetFont(canvas->active, u8g2_font_profont22_tn);
    } else if(font == FontBatteryPercent) {
        u8g2_SetFont(canvas->active, u8g2_font_5x7_tr);
    } else {
        furi_crash();
    }
}

void canvas_set_custom_u8g2_font(Canvas* canvas, const uint8_t* font) {
    furi_check(canvas);
    u8g2_SetFontMode(canvas->active, 1);
    u8g2_SetFont(canvas->active, font);
}

void canvas_draw_str(Canvas* canvas, int32_t x, int32_t y, const char* str) {
    furi_check(canvas);
    if(!str) return;
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawUTF8(canvas->active, x, y, str);
}

void canvas_draw_str_aligned(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    Align horizontal,
    Align vertical,
    const char* str) {
    furi_check(canvas);
    if(!str) return;
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_t* fb = canvas->active;

    switch(horizontal) {
    case AlignLeft:
        break;
    case AlignRight:
        x -= u8g2_GetUTF8Width(fb, str);
        break;
    case AlignCenter:
        x -= (u8g2_GetUTF8Width(fb, str) / 2);
        break;
    default:
        furi_crash();
        break;
    }

    switch(vertical) {
    case AlignTop:
        y += u8g2_GetAscent(fb);
        break;
    case AlignBottom:
        break;
    case AlignCenter:
        y += (u8g2_GetAscent(fb) / 2);
        break;
    default:
        furi_crash();
        break;
    }

    u8g2_DrawUTF8(fb, x, y, str);
}

uint16_t canvas_string_width(Canvas* canvas, const char* str) {
    furi_check(canvas);
    if(!str) return 0;
    return u8g2_GetUTF8Width(canvas->active, str);
}

size_t canvas_glyph_width(Canvas* canvas, uint16_t symbol) {
    furi_check(canvas);
    return u8g2_GetGlyphWidth(canvas->active, symbol);
}

void canvas_draw_bitmap(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    const uint8_t* compressed_bitmap_data) {
    furi_check(canvas);

    x += canvas->offset_x;
    y += canvas->offset_y;
    uint8_t* bitmap_data = NULL;
    compress_icon_decode(canvas->compress_icon, compressed_bitmap_data, &bitmap_data);
    canvas_draw_u8g2_bitmap(
        canvas->active, x, y, width, height, bitmap_data, IconRotation0);
}

void canvas_draw_icon_animation(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    IconAnimation* icon_animation) {
    furi_check(canvas);
    furi_check(icon_animation);

    x += canvas->offset_x;
    y += canvas->offset_y;
    uint8_t* icon_data = NULL;
    compress_icon_decode(
        canvas->compress_icon, icon_animation_get_data(icon_animation), &icon_data);
    canvas_draw_u8g2_bitmap(
        canvas->active,
        x,
        y,
        icon_animation_get_width(icon_animation),
        icon_animation_get_height(icon_animation),
        icon_data,
        IconRotation0);
}

void canvas_draw_icon_animation_ex(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t width_scale,
    int32_t height_scale,
    IconAnimation* icon_animation) {
    furi_check(canvas);
    furi_check(icon_animation);
    // Ensure scale % is > 0
    furi_assert(width_scale > 0 && height_scale > 0);
    // Ensure scale % is <= 100: animated icons > 100% are buggy
    furi_assert(width_scale <= 100 && height_scale <= 100);

    x += canvas->offset_x;
    y += canvas->offset_y;

    uint8_t* icon_data = NULL;
    compress_icon_decode(
        canvas->compress_icon, icon_animation_get_data(icon_animation), &icon_data);

    const int32_t width = icon_animation_get_width(icon_animation);
    const int32_t height = icon_animation_get_height(icon_animation);

    canvas_draw_u8g2_bitmap(
        canvas->active,
        x,
        y,
        (width * width_scale) / 100,
        (height * height_scale) / 100,
        icon_data,
        IconRotation0);
}

void canvas_set_clip(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    if(x < 0) x = 0;
    if(y < 0) y = 0;
    u8g2_SetClipWindow(canvas->active, x, y, x + width, y + height);
}

void canvas_reset_clip(Canvas* canvas) {
    furi_check(canvas);
    u8g2_SetMaxClipWindow(canvas->active);
}

static void canvas_draw_u8g2_bitmap_int(
    u8g2_t* u8g2,
    u8g2_uint_t x,
    u8g2_uint_t y,
    u8g2_uint_t w,
    u8g2_uint_t h,
    bool mirror,
    bool rotation,
    const uint8_t* bitmap) {
    u8g2_uint_t blen;
    blen = w;
    blen += 7;
    blen >>= 3;

    if(rotation && !mirror) {
        x += w + 1;
    } else if(mirror && !rotation) {
        y += h - 1;
    }

    while(h > 0) {
        const uint8_t* b = bitmap;
        uint16_t len = w;
        uint16_t x0 = x;
        uint16_t y0 = y;
        uint8_t mask;
        uint8_t color = u8g2->draw_color;
        uint8_t ncolor = (color == 0 ? 1 : 0);
        mask = 1;

        while(len > 0) {
            if(u8x8_pgm_read(b) & mask) {
                u8g2->draw_color = color;
                u8g2_DrawHVLine(u8g2, x0, y0, 1, 0);
            } else if(u8g2->bitmap_transparency == 0) {
                u8g2->draw_color = ncolor;
                u8g2_DrawHVLine(u8g2, x0, y0, 1, 0);
            }

            if(rotation) {
                y0++;
            } else {
                x0++;
            }

            mask <<= 1;
            if(mask == 0) {
                mask = 1;
                b++;
            }
            len--;
        }

        u8g2->draw_color = color;
        bitmap += blen;

        if(mirror) {
            if(rotation) {
                x++;
            } else {
                y--;
            }
        } else {
            if(rotation) {
                x--;
            } else {
                y++;
            }
        }
        h--;
    }
}

void canvas_draw_u8g2_bitmap(
    u8g2_t* u8g2,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    const uint8_t* bitmap,
    IconRotation rotation) {
#ifdef U8G2_WITH_INTERSECTION
    if(u8g2_IsIntersection(u8g2, x, y, x + width, y + height) == 0) return;
#endif /* U8G2_WITH_INTERSECTION */

    switch(rotation) {
    case IconRotation0:
        canvas_draw_u8g2_bitmap_int(u8g2, x, y, width, height, 0, 0, bitmap);
        break;
    case IconRotation90:
        canvas_draw_u8g2_bitmap_int(u8g2, x, y, width, height, 0, 1, bitmap);
        break;
    case IconRotation180:
        canvas_draw_u8g2_bitmap_int(u8g2, x, y, width, height, 1, 0, bitmap);
        break;
    case IconRotation270:
        canvas_draw_u8g2_bitmap_int(u8g2, x, y, width, height, 1, 1, bitmap);
        break;
    default:
        break;
    }
}

void canvas_draw_icon_ex(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    const Icon* icon,
    IconRotation rotation) {
    furi_check(canvas);
    furi_check(icon);

    x += canvas->offset_x;
    y += canvas->offset_y;
    uint8_t* icon_data = NULL;
    icon = asset_packs_swap_icon(icon);
    compress_icon_decode(canvas->compress_icon, icon_get_frame_data(icon, 0), &icon_data);
    canvas_draw_u8g2_bitmap(
        canvas->active,
        x,
        y,
        icon_get_width(icon),
        icon_get_height(icon),
        icon_data,
        rotation);
}

void canvas_draw_icon(Canvas* canvas, int32_t x, int32_t y, const Icon* icon) {
    furi_check(canvas);
    furi_check(icon);

    x += canvas->offset_x;
    y += canvas->offset_y;
    uint8_t* icon_data = NULL;
    icon = asset_packs_swap_icon(icon);
    compress_icon_decode(canvas->compress_icon, icon_get_frame_data(icon, 0), &icon_data);
    canvas_draw_u8g2_bitmap(
        canvas->active,
        x,
        y,
        icon_get_width(icon),
        icon_get_height(icon),
        icon_data,
        IconRotation0);
}

/* XBM rows, least significant bit first. Runs of set pixels become boxes. */
static void canvas_draw_xbm_zoom(
    u8g2_t* u8g2,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    uint8_t zoom,
    const uint8_t* bitmap) {
    const size_t stride = (width + 7) / 8;
    for(size_t row = 0; row < height; row++) {
        const uint8_t* line = &bitmap[row * stride];
        size_t col = 0;
        while(col < width) {
            if(!(line[col / 8] & (1u << (col % 8)))) {
                col++;
                continue;
            }
            size_t end = col + 1;
            while(end < width && (line[end / 8] & (1u << (end % 8)))) end++;
            u8g2_DrawBox(u8g2, x + col * zoom, y + row * zoom, (end - col) * zoom, zoom);
            col = end;
        }
    }
}

void canvas_draw_icon_zoom(Canvas* canvas, int32_t x, int32_t y, const Icon* icon, uint8_t zoom) {
    furi_check(canvas);
    furi_check(icon);
    furi_check(zoom);

    uint8_t* icon_data = NULL;
    icon = asset_packs_swap_icon(icon);
    compress_icon_decode(canvas->compress_icon, icon_get_frame_data(icon, 0), &icon_data);
    canvas_draw_xbm_zoom(
        canvas->active,
        x + canvas->offset_x,
        y + canvas->offset_y,
        icon_get_width(icon),
        icon_get_height(icon),
        zoom,
        icon_data);
}

void canvas_draw_bitmap_zoom(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    const uint8_t* compressed_bitmap_data,
    uint8_t zoom) {
    furi_check(canvas);
    furi_check(zoom);

    uint8_t* bitmap_data = NULL;
    compress_icon_decode(canvas->compress_icon, compressed_bitmap_data, &bitmap_data);
    canvas_draw_xbm_zoom(
        canvas->active, x + canvas->offset_x, y + canvas->offset_y, width, height, zoom, bitmap_data);
}

void canvas_draw_icon_animation_zoom(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    IconAnimation* icon_animation,
    uint8_t zoom) {
    furi_check(canvas);
    furi_check(icon_animation);
    furi_check(zoom);

    uint8_t* icon_data = NULL;
    compress_icon_decode(
        canvas->compress_icon, icon_animation_get_data(icon_animation), &icon_data);
    canvas_draw_xbm_zoom(
        canvas->active,
        x + canvas->offset_x,
        y + canvas->offset_y,
        icon_animation_get_width(icon_animation),
        icon_animation_get_height(icon_animation),
        zoom,
        icon_data);
}

void canvas_draw_dot(Canvas* canvas, int32_t x, int32_t y) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawPixel(canvas->active, x, y);
}

void canvas_draw_overlay(Canvas* canvas) {
    furi_check(canvas);
    u8g2_t* fb = canvas->active;
    const uint8_t original_color = fb->draw_color;
    canvas_set_color(canvas, ColorWhite);
    for(size_t y = 0; y < canvas->height; y++) {
        const size_t offset = y % 2U;
        for(size_t x = offset; x < canvas->width; x += 2U) {
            canvas_draw_dot(canvas, x, y);
        }
    }
    fb->draw_color = original_color;
}

void canvas_draw_box(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawBox(canvas->active, x, y, width, height);
}

void canvas_draw_rbox(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    size_t radius) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawRBox(canvas->active, x, y, width, height, radius);
}

void canvas_draw_frame(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawFrame(canvas->active, x, y, width, height);
}

void canvas_draw_rframe(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    size_t radius) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawRFrame(canvas->active, x, y, width, height, radius);
}

void canvas_draw_line(Canvas* canvas, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    furi_check(canvas);
    x1 += canvas->offset_x;
    y1 += canvas->offset_y;
    x2 += canvas->offset_x;
    y2 += canvas->offset_y;
    u8g2_DrawLine(canvas->active, x1, y1, x2, y2);
}

void canvas_draw_circle(Canvas* canvas, int32_t x, int32_t y, size_t radius) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawCircle(canvas->active, x, y, radius, U8G2_DRAW_ALL);
}

void canvas_draw_disc(Canvas* canvas, int32_t x, int32_t y, size_t radius) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawDisc(canvas->active, x, y, radius, U8G2_DRAW_ALL);
}

void canvas_draw_triangle(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t base,
    size_t height,
    CanvasDirection dir) {
    furi_check(canvas);
    if(dir == CanvasDirectionBottomToTop) {
        canvas_draw_line(canvas, x - base / 2, y, x + base / 2, y);
        canvas_draw_line(canvas, x - base / 2, y, x, y - height + 1);
        canvas_draw_line(canvas, x, y - height + 1, x + base / 2, y);
    } else if(dir == CanvasDirectionTopToBottom) {
        canvas_draw_line(canvas, x - base / 2, y, x + base / 2, y);
        canvas_draw_line(canvas, x - base / 2, y, x, y + height - 1);
        canvas_draw_line(canvas, x, y + height - 1, x + base / 2, y);
    } else if(dir == CanvasDirectionRightToLeft) {
        canvas_draw_line(canvas, x, y - base / 2, x, y + base / 2);
        canvas_draw_line(canvas, x, y - base / 2, x - height + 1, y);
        canvas_draw_line(canvas, x - height + 1, y, x, y + base / 2);
    } else if(dir == CanvasDirectionLeftToRight) {
        canvas_draw_line(canvas, x, y - base / 2, x, y + base / 2);
        canvas_draw_line(canvas, x, y - base / 2, x + height - 1, y);
        canvas_draw_line(canvas, x + height - 1, y, x, y + base / 2);
    }
}

void canvas_draw_xbm(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    const uint8_t* bitmap) {
    furi_check(canvas);
    canvas_draw_xbm_ex(canvas, x, y, width, height, IconRotation0, bitmap);
}

void canvas_draw_xbm_ex(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    IconRotation rotation,
    const uint8_t* bitmap_data) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    canvas_draw_u8g2_bitmap(
        canvas->active, x, y, width, height, bitmap_data, rotation);
}

void canvas_draw_glyph(Canvas* canvas, int32_t x, int32_t y, uint16_t ch) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawGlyph(canvas->active, x, y, ch);
}

void canvas_draw_icon_bitmap(
    Canvas* canvas,
    uint8_t x,
    uint8_t y,
    int16_t w,
    int16_t h,
    const Icon* icon) {
    furi_assert(canvas);
    furi_assert(icon);

    x += canvas->offset_x;
    y += canvas->offset_y;
    uint8_t* icon_data = NULL;
    // Deliberately not asset-pack swapped: this draws with the caller's w/h
    // rather than the icon's own, so a replacement of a different size would
    // be decoded against the wrong stride.
    compress_icon_decode(canvas->compress_icon, icon_get_frame_data(icon, 0), &icon_data);
    u8g2_DrawXBM(canvas->active, x, y, w, h, icon_data);
}

void canvas_set_bitmap_mode(Canvas* canvas, bool alpha) {
    u8g2_SetBitmapMode(canvas->active, alpha ? 1 : 0);
}

void canvas_set_orientation(Canvas* canvas, CanvasOrientation orientation) {
    furi_check(canvas);
    const u8g2_cb_t* rotate_cb = NULL;
    bool need_swap = false;
    /* The native canvas is landscape only. */
    if(canvas->native) return;
    if(canvas->orientation != orientation) {
        switch(orientation) {
        case CanvasOrientationHorizontal:
            need_swap = canvas->orientation == CanvasOrientationVertical ||
                        canvas->orientation == CanvasOrientationVerticalFlip;
            rotate_cb = U8G2_R0;
            break;
        case CanvasOrientationHorizontalFlip:
            need_swap = canvas->orientation == CanvasOrientationVertical ||
                        canvas->orientation == CanvasOrientationVerticalFlip;
            rotate_cb = U8G2_R2;
            break;
        case CanvasOrientationVertical:
            need_swap = canvas->orientation == CanvasOrientationHorizontal ||
                        canvas->orientation == CanvasOrientationHorizontalFlip;
            rotate_cb = U8G2_R3;
            break;
        case CanvasOrientationVerticalFlip:
            need_swap = canvas->orientation == CanvasOrientationHorizontal ||
                        canvas->orientation == CanvasOrientationHorizontalFlip;
            rotate_cb = U8G2_R1;
            break;
        default:
            furi_crash();
        }

        if(need_swap) FURI_SWAP(canvas->width, canvas->height);
        u8g2_SetDisplayRotation(&canvas->fb, rotate_cb);
        canvas->orientation = orientation;
    }
}

CanvasOrientation canvas_get_orientation(const Canvas* canvas) {
    return canvas->orientation;
}

void canvas_add_framebuffer_callback(Canvas* canvas, CanvasCommitCallback callback, void* context) {
    furi_check(canvas);

    const CanvasCallbackPair p = {callback, context};

    canvas_lock(canvas);
    furi_check(!CanvasCallbackPairArray_count(canvas->canvas_callback_pair, p));
    CanvasCallbackPairArray_push_back(canvas->canvas_callback_pair, p);
    canvas_unlock(canvas);
}

void canvas_remove_framebuffer_callback(
    Canvas* canvas,
    CanvasCommitCallback callback,
    void* context) {
    furi_check(canvas);

    const CanvasCallbackPair p = {callback, context};

    canvas_lock(canvas);
    furi_check(CanvasCallbackPairArray_count(canvas->canvas_callback_pair, p) == 1);
    CanvasCallbackPairArray_remove_val(canvas->canvas_callback_pair, p);
    canvas_unlock(canvas);
}
