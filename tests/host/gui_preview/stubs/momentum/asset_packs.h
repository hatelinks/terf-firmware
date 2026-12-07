#pragma once

#include <canvas.h>

static inline const Icon* asset_packs_swap_icon(const Icon* requested) {
    return requested;
}
static inline const uint8_t* asset_packs_swap_font(Font font) {
    (void)font;
    return NULL;
}
static inline const CanvasFontParameters* asset_packs_swap_font_params(Font font) {
    (void)font;
    return NULL;
}
