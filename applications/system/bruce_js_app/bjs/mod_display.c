/* display.* and Sprite (display_js.cpp in Bruce). */
#include "bjs_i.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    BjsSurface surface;
} BjsSprite;

/* The surface a call draws on: the Sprite in `this`, else the screen. */
static BjsSurface* target(JSContext* ctx, JSValue* this_val) {
    if(this_val && JS_IsObject(ctx, *this_val) &&
       JS_GetClassID(ctx, *this_val) == BJS_CLASS_SPRITE) {
        BjsSprite* sp = JS_GetOpaque(ctx, *this_val);
        if(sp && sp->surface.px) return &sp->surface;
        return NULL;
    }
    if(!bjs_rt.screen.px) return NULL;
    return &bjs_rt.screen;
}

#define ARG(i) bjs_arg_int(ctx, argc, argv, (i), 0)

JSValue bjs_display_color(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int r = ARG(0), g = ARG(1), b = ARG(2);
    int mode = bjs_arg_int(ctx, argc, argv, 3, 16);
    int c = bjs_rgb565(r, g, b);
    if(mode == 16) return JS_NewInt32(ctx, c);
    return JS_NewInt32(ctx, ((c & 0xE000) >> 8) | ((c & 0x0700) >> 6) | ((c & 0x0018) >> 3));
}

JSValue bjs_display_fill(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_fill(s, (uint16_t)ARG(0));
    return JS_UNDEFINED;
}

JSValue bjs_display_set_cursor(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) {
        s->cursor_x = ARG(0);
        s->cursor_y = ARG(1);
    }
    return JS_UNDEFINED;
}

static JSValue print_common(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv, bool newline) {
    BjsSurface* s = target(ctx, this_val);
    /* Bruce mirrors display.print to the serial console as well. */
    for(int i = 0; i < argc && i < 20; i++) {
        if(i) {
            if(s) bjs_gfx_print(s, " ");
            bjs_port_serial_write(" ", 1);
        }
        char* text = NULL;
        size_t len = 0;
        if(JS_IsNumber(ctx, argv[i])) {
            double d = 0;
            JS_ToNumber(ctx, &d, argv[i]);
            char buf[32];
            snprintf(buf, sizeof(buf), "%g", d);
            len = strlen(buf);
            text = bjs_port_malloc_large(len + 1);
            if(text) memcpy(text, buf, len + 1);
        } else {
            text = bjs_value_dup(ctx, argv[i], &len);
        }
        if(text) {
            if(s) bjs_gfx_print(s, text);
            bjs_port_serial_write(text, len);
            bjs_port_free_large(text);
        }
    }
    if(newline) {
        if(s) bjs_gfx_print(s, "\n");
        bjs_port_serial_write("\r\n", 2);
    }
    return JS_UNDEFINED;
}

JSValue bjs_display_print(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    return print_common(ctx, this_val, argc, argv, false);
}

JSValue bjs_display_println(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    return print_common(ctx, this_val, argc, argv, true);
}

JSValue bjs_display_set_text_color(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) {
        s->text_fg = (uint16_t)ARG(0);
        s->text_bg = bjs_arg_int(ctx, argc, argv, 1, -1);
        if(s->text_bg > 0xFFFF) s->text_bg &= 0xFFFF;
    }
    return JS_UNDEFINED;
}

JSValue bjs_display_set_text_size(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) {
        int size = ARG(0);
        if(size < 1) size = 1;
        if(size > 7) size = 7;
        s->text_size = size;
    }
    return JS_UNDEFINED;
}

static int parse_align(JSContext* ctx, int argc, JSValue* argv, int i, const char* letters) {
    if(i >= argc) return 0;
    if(JS_IsString(ctx, argv[i])) {
        char buf[16];
        if(!bjs_arg_str(ctx, argc, argv, i, buf, sizeof(buf))) return 0;
        const char* p = strchr(letters, buf[0]);
        return p && buf[0] ? (int)(p - letters) : 0;
    }
    return ARG(i);
}

JSValue bjs_display_set_text_align(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    int align = parse_align(ctx, argc, argv, 0, "lcr");
    int baseline = parse_align(ctx, argc, argv, 1, "tmba");
    BjsSurface* s = target(ctx, this_val);
    if(s) s->datum = align + baseline * 3;
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_string(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    if(argc < 1) return JS_UNDEFINED;
    if(!(JS_IsString(ctx, argv[0]) || JS_IsNumber(ctx, argv[0]) || JS_IsBool(argv[0]) ||
         JS_IsObject(ctx, argv[0]))) {
        return JS_UNDEFINED;
    }
    char* text = bjs_value_dup(ctx, argv[0], NULL);
    if(!text) return JS_UNDEFINED;
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_draw_string(s, text, ARG(1), ARG(2));
    bjs_port_free_large(text);
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_pixel(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_pixel(s, ARG(0), ARG(1), (uint16_t)ARG(2));
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_line(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_line(s, ARG(0), ARG(1), ARG(2), ARG(3), (uint16_t)ARG(4));
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_wide_line(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_wide_line(s, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), (uint16_t)ARG(5));
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_fast_vline(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_vline(s, ARG(0), ARG(1), ARG(2), (uint16_t)ARG(3));
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_fast_hline(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_hline(s, ARG(0), ARG(1), ARG(2), (uint16_t)ARG(3));
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_rect(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_rect(s, ARG(0), ARG(1), ARG(2), ARG(3), (uint16_t)ARG(4));
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_fill_rect(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_fill_rect(s, ARG(0), ARG(1), ARG(2), ARG(3), (uint16_t)ARG(4));
    return JS_UNDEFINED;
}

JSValue
    bjs_display_draw_fill_rect_gradient(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    char mode[4] = "h";
    bjs_arg_str(ctx, argc, argv, 6, mode, sizeof(mode));
    BjsSurface* s = target(ctx, this_val);
    if(s) {
        bjs_gfx_gradient_rect(
            s, ARG(0), ARG(1), ARG(2), ARG(3), (uint16_t)ARG(4), (uint16_t)ARG(5), mode[0] != 'h');
    }
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_round_rect(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_round_rect(s, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), (uint16_t)ARG(5));
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_fill_round_rect(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_fill_round_rect(s, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), (uint16_t)ARG(5));
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_triangle(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_triangle(s, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), (uint16_t)ARG(6));
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_fill_triangle(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) {
        bjs_gfx_fill_triangle(s, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), (uint16_t)ARG(6));
    }
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_circle(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_circle(s, ARG(0), ARG(1), ARG(2), (uint16_t)ARG(3));
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_fill_circle(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_fill_circle(s, ARG(0), ARG(1), ARG(2), (uint16_t)ARG(3));
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_arc(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_arc(s, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), (uint16_t)ARG(6));
    return JS_UNDEFINED;
}

static bool is_buffer(JSContext* ctx, JSValue v) {
    int cid = JS_GetClassID(ctx, v);
    return cid >= JS_CLASS_ARRAY_BUFFER && cid <= JS_CLASS_FLOAT64_ARRAY;
}

/* Copies bitmap bytes from a string or typed array argument. */
static uint8_t* bitmap_arg(JSContext* ctx, JSValue v, size_t* len) {
    if(JS_IsString(ctx, v)) return (uint8_t*)bjs_value_dup(ctx, v, len);
    if(is_buffer(ctx, v)) {
        const char* p = JS_GetTypedArrayBuffer(ctx, len, v);
        if(!p) return NULL;
        uint8_t* copy = bjs_port_malloc_large(*len + 1);
        if(copy) memcpy(copy, p, *len);
        return copy;
    }
    return NULL;
}

JSValue bjs_display_draw_bitmap(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    int w = ARG(3), h = ARG(4);
    int bpp = bjs_arg_int(ctx, argc, argv, 5, 8);
    size_t expected;
    if(w < 0 || h < 0) w = h = 0;
    if(bpp == 16) {
        expected = (size_t)w * h * 2;
    } else if(bpp == 8) {
        expected = (size_t)w * h;
    } else if(bpp == 4) {
        expected = ((size_t)w * h + 1) / 2;
    } else if(bpp == 1) {
        expected = (size_t)((w + 7) / 8) * h;
    } else {
        return JS_ThrowTypeError(ctx, "drawBitmap: Unsupported bpp value! Use 16, 8, 4, or 1.");
    }
    if(argc < 3) {
        return JS_ThrowTypeError(
            ctx, "drawBitmap: Expected string/ArrayBuffer/Uint8Array for bitmap data");
    }
    size_t len = 0;
    uint8_t* data = bitmap_arg(ctx, argv[2], &len);
    if(!data) {
        return JS_ThrowTypeError(
            ctx, "drawBitmap: Expected string/ArrayBuffer/Uint8Array for bitmap data");
    }
    if(len != expected) {
        bjs_port_free_large(data);
        return JS_ThrowTypeError(
            ctx,
            "drawBitmap: Bitmap size mismatch! Got %lu bytes, expected %lu bytes for %dx%d at %dbpp.",
            (unsigned long)len,
            (unsigned long)expected,
            w,
            h,
            bpp);
    }
    uint16_t* palette = NULL;
    size_t palette_len = 0;
    if((bpp == 4 || bpp == 1) && argc > 6 && is_buffer(ctx, argv[6])) {
        size_t plen = 0;
        const char* p = JS_GetTypedArrayBuffer(ctx, &plen, argv[6]);
        if(p && plen >= 2) {
            palette_len = plen / 2;
            palette = bjs_port_malloc_large(palette_len * 2);
            if(palette) memcpy(palette, p, palette_len * 2);
        }
    }
    BjsSurface* s = target(ctx, this_val);
    if(s) bjs_gfx_bitmap(s, ARG(0), ARG(1), data, w, h, bpp, palette, (int)palette_len);
    if(palette) bjs_port_free_large(palette);
    bjs_port_free_large(data);
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_xbitmap(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    int w = ARG(3), h = ARG(4);
    if(w < 0 || h < 0) w = h = 0;
    if(argc < 3) {
        return JS_ThrowTypeError(
            ctx, "drawXBitmap: Expected string/ArrayBuffer/Uint8Array for bitmap data");
    }
    size_t len = 0;
    uint8_t* data = bitmap_arg(ctx, argv[2], &len);
    if(!data) {
        return JS_ThrowTypeError(
            ctx, "drawXBitmap: Expected string/ArrayBuffer/Uint8Array for bitmap data");
    }
    size_t expected = (size_t)((w + 7) / 8) * h;
    if(len != expected) {
        bjs_port_free_large(data);
        return JS_ThrowTypeError(
            ctx, "Bitmap size mismatch, len: %d, expected: %d", (int)len, (int)expected);
    }
    BjsSurface* s = target(ctx, this_val);
    if(s) {
        bjs_gfx_xbitmap(
            s, ARG(0), ARG(1), data, w, h, (uint16_t)ARG(5), bjs_arg_int(ctx, argc, argv, 6, -1));
    }
    bjs_port_free_large(data);
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_jpg(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    /* No JPEG decoder in this firmware yet: the call is accepted and draws
     * nothing, so scripts with a decorative image still run. */
    bjs_port_serial_write("drawJpg: not supported\r\n", 24);
    (void)ctx;
    return JS_UNDEFINED;
}

JSValue bjs_display_draw_gif(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    return bjs_display_draw_jpg(ctx, this_val, argc, argv);
}

JSValue bjs_display_gif_open(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return JS_ThrowTypeError(ctx, "Failed to open GIF file");
}

JSValue bjs_display_width(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)argc;
    (void)argv;
    BjsSurface* s = target(ctx, this_val);
    return JS_NewInt32(ctx, s ? s->w : bjs_port_screen_width());
}

JSValue bjs_display_height(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)argc;
    (void)argv;
    BjsSurface* s = target(ctx, this_val);
    return JS_NewInt32(ctx, s ? s->h : bjs_port_screen_height());
}

JSValue bjs_display_get_rotation(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    /* Landscape, wheel on the right: Bruce's rotation for the T-Embed. */
    return JS_NewInt32(ctx, 3);
}

JSValue bjs_display_get_brightness(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return JS_NewInt32(ctx, bjs_port_get_brightness());
}

JSValue bjs_display_set_brightness(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int b = ARG(0);
    if(b < 0) b = 0;
    if(b > 100) b = 100;
    bool save = false;
    if(argc > 1 && JS_IsObject(ctx, argv[1])) {
        JSValue v = JS_GetPropertyStr(ctx, argv[1], "save");
        if(!JS_IsUndefined(v)) save = JS_ToBool(ctx, v);
    }
    bjs_port_set_brightness((uint8_t)b, save);
    return JS_NewInt32(ctx, 1);
}

JSValue bjs_display_restore_brightness(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)ctx;
    (void)this_val;
    (void)argc;
    (void)argv;
    bjs_port_restore_brightness();
    return JS_UNDEFINED;
}

/* ---- Sprite ---- */

void bjs_sprite_finalizer(JSContext* ctx, void* opaque) {
    (void)ctx;
    BjsSprite* sp = opaque;
    if(!sp) return;
    if(sp->surface.px) bjs_port_free_large(sp->surface.px);
    free(sp);
}

JSValue bjs_display_create_sprite(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int w = bjs_arg_int(ctx, argc, argv, 0, bjs_port_screen_width());
    int h = bjs_arg_int(ctx, argc, argv, 1, bjs_port_screen_height());
    if(w < 1) w = 1;
    if(h < 1) h = 1;
    if(w > 1024) w = 1024;
    if(h > 1024) h = 1024;
    BjsSprite* sp = calloc(1, sizeof(BjsSprite));
    if(!sp) return JS_ThrowOutOfMemory(ctx);
    sp->surface.w = w;
    sp->surface.h = h;
    sp->surface.px = bjs_port_malloc_large((size_t)w * h * sizeof(uint16_t));
    if(!sp->surface.px) {
        free(sp);
        return JS_ThrowOutOfMemory(ctx);
    }
    bjs_gfx_init_text(&sp->surface);
    bjs_gfx_fill(&sp->surface, 0);
    JSValue obj = JS_NewObjectClassUser(ctx, BJS_CLASS_SPRITE);
    if(JS_IsException(obj)) {
        bjs_sprite_finalizer(ctx, sp);
        return obj;
    }
    JS_SetOpaque(ctx, obj, sp);
    return obj;
}

JSValue bjs_display_push_sprite(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    if(!this_val || !JS_IsObject(ctx, *this_val) ||
       JS_GetClassID(ctx, *this_val) != BJS_CLASS_SPRITE) {
        return JS_UNDEFINED;
    }
    BjsSprite* sp = JS_GetOpaque(ctx, *this_val);
    if(!sp || !sp->surface.px || !bjs_rt.screen.px) return JS_UNDEFINED;
    int x = ARG(0), y = ARG(1);
    int transparent = bjs_arg_int(ctx, argc, argv, 2, BJS_TFT_TRANSPARENT);
    bjs_gfx_blit(&bjs_rt.screen, &sp->surface, x, y, transparent);
    /* A pushed sprite is a finished frame: show it now. */
    bjs_present(true);
    return JS_UNDEFINED;
}

JSValue bjs_display_delete_sprite(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    JSValue obj = JS_UNDEFINED;
    if(argc > 0 && JS_IsObject(ctx, argv[0])) {
        obj = argv[0];
    } else if(this_val && JS_IsObject(ctx, *this_val)) {
        obj = *this_val;
    }
    if(JS_IsUndefined(obj) || JS_GetClassID(ctx, obj) != BJS_CLASS_SPRITE) {
        return JS_NewInt32(ctx, 0);
    }
    void* opaque = JS_GetOpaque(ctx, obj);
    if(!opaque) return JS_NewInt32(ctx, 0);
    bjs_sprite_finalizer(ctx, opaque);
    JS_SetOpaque(ctx, obj, NULL);
    return JS_NewInt32(ctx, 1);
}
