#include "furi_hal_display_mono.h"

bool display_mono_diff(const uint8_t* prev, const uint8_t* cur, DisplayRect* out) {
    uint16_t x0 = DISPLAY_MONO_WIDTH;
    uint16_t x1 = 0;
    uint16_t y0 = DISPLAY_MONO_HEIGHT;
    uint16_t y1 = 0;

    for(uint16_t page = 0; page < DISPLAY_MONO_HEIGHT / 8; page++) {
        const uint8_t* p = prev + page * DISPLAY_MONO_WIDTH;
        const uint8_t* c = cur + page * DISPLAY_MONO_WIDTH;
        /* OR of every changed bit in this page: gives the changed rows. */
        uint8_t rows = 0;
        for(uint16_t x = 0; x < DISPLAY_MONO_WIDTH; x++) {
            const uint8_t diff = p[x] ^ c[x];
            if(diff) {
                rows |= diff;
                if(x < x0) x0 = x;
                if(x >= x1) x1 = x + 1;
            }
        }
        if(rows) {
            uint16_t top = 0;
            while(!(rows & (1u << top))) top++;
            uint16_t bottom = 7;
            while(!(rows & (1u << bottom))) bottom--;
            if(page * 8 + top < y0) y0 = page * 8 + top;
            if(page * 8 + bottom + 1 > y1) y1 = page * 8 + bottom + 1;
        }
    }

    if(x1 == 0) return false;
    out->x0 = x0;
    out->y0 = y0;
    out->x1 = x1;
    out->y1 = y1;
    return true;
}

/* First scaled index whose source (s * mono_size) / scaled_size is >= m. */
static uint16_t display_mono_first_scaled(uint16_t m, uint16_t mono_size, uint16_t scaled_size) {
    return (uint16_t)(((uint32_t)m * scaled_size + mono_size - 1) / mono_size);
}

void display_mono_map_rect(
    const DisplayRect* mono,
    uint16_t scaled_w,
    uint16_t scaled_h,
    DisplayRect* out) {
    out->x0 = display_mono_first_scaled(mono->x0, DISPLAY_MONO_WIDTH, scaled_w);
    out->x1 = display_mono_first_scaled(mono->x1, DISPLAY_MONO_WIDTH, scaled_w);
    out->y0 = display_mono_first_scaled(mono->y0, DISPLAY_MONO_HEIGHT, scaled_h);
    out->y1 = display_mono_first_scaled(mono->y1, DISPLAY_MONO_HEIGHT, scaled_h);
}

void display_mono_expand_row(
    const uint8_t* mono,
    uint8_t mono_y,
    const uint8_t* x_lut,
    uint16_t sx0,
    uint16_t count,
    uint16_t ink,
    uint16_t paper,
    uint16_t* dst) {
    const uint8_t* page = mono + (size_t)(mono_y >> 3) * DISPLAY_MONO_WIDTH;
    const uint8_t mask = (uint8_t)(1u << (mono_y & 7));
    const uint8_t* lut = x_lut + sx0;
    for(uint16_t i = 0; i < count; i++) {
        dst[i] = (page[lut[i]] & mask) ? ink : paper;
    }
}
