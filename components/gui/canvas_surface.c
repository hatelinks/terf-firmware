#include "canvas_surface.h"

#include <string.h>

#define SURFACE_W CANVAS_SURFACE_WIDTH
#define SURFACE_H CANVAS_SURFACE_HEIGHT

#define HASH_PRIME 16777619u

static inline uint32_t surface_hash_mix(uint32_t hash, uint32_t value) {
    return (hash ^ value) * HASH_PRIME;
}

static inline void surface_fill(uint16_t* dst, uint16_t color, size_t count) {
    for(size_t i = 0; i < count; i++) dst[i] = color;
}

static inline void surface_extend(CanvasSurfaceSpan* span, uint16_t x0, uint16_t x1) {
    if(span->x0 >= span->x1) {
        span->x0 = x0;
        span->x1 = x1;
    } else {
        if(x0 < span->x0) span->x0 = x0;
        if(x1 > span->x1) span->x1 = x1;
    }
}

static void surface_reset_rows(CanvasSurface* surface, uint16_t clear_color) {
    /* The clear color seeds the hash: the same spans on another background
     * are different pixels. */
    const uint32_t seed = surface_hash_mix(2166136261u, clear_color);
    for(size_t y = 0; y < SURFACE_H; y++) surface->hash[y] = seed;
}

void canvas_surface_init(CanvasSurface* surface) {
    memset(surface, 0, sizeof(CanvasSurface));
}

void canvas_surface_begin(CanvasSurface* surface, uint16_t* pixels) {
    CanvasSurfaceBuffer* buffer = NULL;
    for(size_t i = 0; i < 2; i++) {
        if(surface->buffers[i].pixels == pixels) buffer = &surface->buffers[i];
    }
    if(!buffer) {
        /* Unknown buffer: take a free slot, or the one not used last. */
        if(!surface->buffers[0].pixels) {
            buffer = &surface->buffers[0];
        } else if(!surface->buffers[1].pixels) {
            buffer = &surface->buffers[1];
        } else {
            buffer = (surface->target == &surface->buffers[0]) ? &surface->buffers[1] :
                                                                 &surface->buffers[0];
        }
        buffer->pixels = pixels;
        buffer->filled = false;
    }
    surface->target = buffer;
}

void canvas_surface_clear(CanvasSurface* surface, uint16_t color) {
    CanvasSurfaceBuffer* buffer = surface->target;
    if(!buffer) return;

    if(buffer->filled && buffer->clear_color == color) {
        for(size_t y = 0; y < SURFACE_H; y++) {
            CanvasSurfaceSpan* span = &buffer->painted[y];
            if(span->x0 < span->x1) {
                surface_fill(buffer->pixels + y * SURFACE_W + span->x0, color, span->x1 - span->x0);
            }
        }
    } else {
        surface_fill(buffer->pixels, color, (size_t)SURFACE_W * SURFACE_H);
        buffer->filled = true;
        buffer->clear_color = color;
    }

    memset(buffer->painted, 0, sizeof(buffer->painted));
    surface_reset_rows(surface, color);
}

void canvas_surface_hline(
    CanvasSurface* surface,
    uint16_t x,
    uint16_t y,
    uint16_t length,
    CanvasSurfaceDraw draw) {
    CanvasSurfaceBuffer* buffer = surface->target;
    uint16_t* dst = buffer->pixels + (size_t)y * SURFACE_W + x;

    if(draw == CanvasSurfaceDrawXor) {
        const uint16_t flip = surface->color[0] ^ surface->color[1];
        for(uint16_t i = 0; i < length; i++) dst[i] ^= flip;
        surface->hash[y] = surface_hash_mix(
            surface_hash_mix(surface->hash[y], ((uint32_t)length << 16) | x), 0x10000u | flip);
    } else {
        const uint16_t color = surface->color[draw];
        surface_fill(dst, color, length);
        surface->hash[y] =
            surface_hash_mix(surface_hash_mix(surface->hash[y], ((uint32_t)length << 16) | x), color);
    }
    surface_extend(&buffer->painted[y], x, x + length);
}

void canvas_surface_vline(
    CanvasSurface* surface,
    uint16_t x,
    uint16_t y,
    uint16_t length,
    CanvasSurfaceDraw draw) {
    CanvasSurfaceBuffer* buffer = surface->target;
    uint16_t* dst = buffer->pixels + (size_t)y * SURFACE_W + x;
    const uint16_t flip = surface->color[0] ^ surface->color[1];
    const uint16_t color = (draw == CanvasSurfaceDrawXor) ? flip : surface->color[draw];
    const uint32_t tag = (draw == CanvasSurfaceDrawXor) ? (0x10000u | flip) : color;
    const uint32_t where = (1u << 16) | x;

    for(uint16_t i = 0; i < length; i++) {
        if(draw == CanvasSurfaceDrawXor) {
            *dst ^= color;
        } else {
            *dst = color;
        }
        dst += SURFACE_W;
        surface->hash[y + i] = surface_hash_mix(surface_hash_mix(surface->hash[y + i], where), tag);
        surface_extend(&buffer->painted[y + i], x, x + 1);
    }
}

void canvas_surface_blit(
    CanvasSurface* surface,
    int32_t x,
    int32_t y,
    uint16_t width,
    uint16_t height,
    const uint16_t* data) {
    CanvasSurfaceBuffer* buffer = surface->target;
    if(!buffer || !data) return;

    int32_t x0 = x < 0 ? 0 : x;
    int32_t y0 = y < 0 ? 0 : y;
    int32_t x1 = x + width > SURFACE_W ? SURFACE_W : x + width;
    int32_t y1 = y + height > SURFACE_H ? SURFACE_H : y + height;
    if(x0 >= x1 || y0 >= y1) return;

    const size_t count = (size_t)(x1 - x0);
    for(int32_t row = y0; row < y1; row++) {
        const uint16_t* src = data + (size_t)(row - y) * width + (x0 - x);
        uint16_t* dst = buffer->pixels + (size_t)row * SURFACE_W + x0;
        uint32_t hash = surface_hash_mix(surface->hash[row], 0x20000u | (uint32_t)x0);
        for(size_t i = 0; i < count; i++) {
            dst[i] = src[i];
            hash = surface_hash_mix(hash, src[i]);
        }
        surface->hash[row] = hash;
        surface_extend(&buffer->painted[row], (uint16_t)x0, (uint16_t)x1);
    }
}

bool canvas_surface_end(CanvasSurface* surface, CanvasSurfaceSpan* spans) {
    CanvasSurfaceBuffer* buffer = surface->target;
    if(!buffer) return false;

    const bool comparable = surface->prev_valid;
    const bool same_clear = surface->prev_clear_color == buffer->clear_color;

    if(comparable) {
        for(size_t y = 0; y < SURFACE_H; y++) {
            CanvasSurfaceSpan span = {0, 0};
            if(!same_clear) {
                span.x1 = SURFACE_W;
            } else if(surface->hash[y] != surface->prev_hash[y]) {
                /* Outside both frames' drawn columns the row is background in
                 * both, so only their union can differ. */
                span = buffer->painted[y];
                const CanvasSurfaceSpan* prev = &surface->prev_painted[y];
                if(prev->x0 < prev->x1) surface_extend(&span, prev->x0, prev->x1);
            }
            spans[y] = span;
        }
    }

    memcpy(surface->prev_hash, surface->hash, sizeof(surface->hash));
    memcpy(surface->prev_painted, buffer->painted, sizeof(buffer->painted));
    surface->prev_clear_color = buffer->clear_color;
    surface->prev_valid = true;
    return comparable;
}

void canvas_surface_invalidate(CanvasSurface* surface) {
    surface->prev_valid = false;
}
