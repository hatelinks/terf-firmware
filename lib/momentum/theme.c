#include "theme.h"

#include <stdlib.h>
#include <string.h>

const TerfThemePreset terf_theme_presets[] = {
    {"TERF",
     {TERF_THEME_PRIMARY_DEFAULT, TERF_THEME_SECONDARY_DEFAULT, TERF_THEME_BACKGROUND_DEFAULT}},
    {"Bruce", {0xA80F, 0x880F, 0x0000}},
    {"Pink", {0xF9EF, 0xB96B, 0x0000}},
    {"Purple", {0x901F, 0x6817, 0x0000}},
    {"Blue", {0x2C7F, 0x1B57, 0x0000}},
    {"Cyan", {0x07FF, 0x05F7, 0x0000}},
    {"Green", {0x07E0, 0x05E0, 0x0000}},
    {"Yellow", {0xFFE0, 0xBDE0, 0x0000}},
    {"Orange", {0xFD20, 0xBBE0, 0x0000}},
    {"Red", {0xF800, 0xB800, 0x0000}},
    {"White", {0xFFFF, 0xBDF7, 0x0000}},
    {"Paper", {0x2C7F, 0x1B57, 0xFFFF}},
};

const size_t terf_theme_preset_count = sizeof(terf_theme_presets) / sizeof(terf_theme_presets[0]);

const TerfThemeBackground terf_theme_backgrounds[] = {
    {"Black", 0x0000},
    {"Slate", 0x18A3},
    {"Charcoal", 0x18E3},
    {"Navy", 0x000B},
    {"Wine", 0x3003},
    {"Forest", 0x0160},
    {"White", 0xFFFF},
};

const size_t terf_theme_background_count =
    sizeof(terf_theme_backgrounds) / sizeof(terf_theme_backgrounds[0]);

uint32_t terf_theme_rgb565_to_rgb888(uint16_t color) {
    const uint32_t r5 = (color >> 11) & 0x1FU;
    const uint32_t g6 = (color >> 5) & 0x3FU;
    const uint32_t b5 = color & 0x1FU;
    const uint32_t r = (r5 << 3) | (r5 >> 2);
    const uint32_t g = (g6 << 2) | (g6 >> 4);
    const uint32_t b = (b5 << 3) | (b5 >> 2);
    return (r << 16) | (g << 8) | b;
}

uint16_t terf_theme_rgb888_to_rgb565(uint32_t rgb) {
    const uint32_t r = (rgb >> 16) & 0xFFU;
    const uint32_t g = (rgb >> 8) & 0xFFU;
    const uint32_t b = rgb & 0xFFU;
    return (uint16_t)(((r & 0xF8U) << 8) | ((g & 0xFCU) << 3) | (b >> 3));
}

uint16_t terf_theme_secondary_for(uint16_t primary) {
    const uint32_t rgb = terf_theme_rgb565_to_rgb888(primary);
    const uint32_t r = ((rgb >> 16) & 0xFFU) * 3U / 4U;
    const uint32_t g = ((rgb >> 8) & 0xFFU) * 3U / 4U;
    const uint32_t b = (rgb & 0xFFU) * 3U / 4U;
    return terf_theme_rgb888_to_rgb565((r << 16) | (g << 8) | b);
}

uint16_t terf_theme_hue_color(uint8_t step) {
    step %= TERF_THEME_HUE_STEPS;
    /* Six sectors of four steps each, value and saturation at full. */
    const uint32_t sector = step / 4U;
    const uint32_t rise = (step % 4U) * 255U / 4U;
    const uint32_t fall = 255U - rise;
    uint32_t r = 0, g = 0, b = 0;
    switch(sector) {
    case 0:
        r = 255, g = rise;
        break;
    case 1:
        r = fall, g = 255;
        break;
    case 2:
        g = 255, b = rise;
        break;
    case 3:
        g = fall, b = 255;
        break;
    case 4:
        r = rise, b = 255;
        break;
    default:
        r = 255, b = fall;
        break;
    }
    return terf_theme_rgb888_to_rgb565((r << 16) | (g << 8) | b);
}

uint8_t terf_theme_hue_step(uint16_t color) {
    const uint32_t rgb = terf_theme_rgb565_to_rgb888(color);
    const int32_t r = (int32_t)((rgb >> 16) & 0xFFU);
    const int32_t g = (int32_t)((rgb >> 8) & 0xFFU);
    const int32_t b = (int32_t)(rgb & 0xFFU);
    int32_t max = r > g ? r : g;
    max = max > b ? max : b;
    int32_t min = r < g ? r : g;
    min = min < b ? min : b;
    const int32_t delta = max - min;
    if(delta == 0) return 0;

    /* Hue in 1/6 sectors, scaled to 0..1535. */
    int32_t hue;
    if(max == r) {
        hue = (g - b) * 256 / delta;
        if(hue < 0) hue += 1536;
    } else if(max == g) {
        hue = 512 + (b - r) * 256 / delta;
    } else {
        hue = 1024 + (r - g) * 256 / delta;
    }
    const int32_t step_size = 1536 / (int32_t)TERF_THEME_HUE_STEPS;
    return (uint8_t)(((hue + step_size / 2) / step_size) % (int32_t)TERF_THEME_HUE_STEPS);
}

size_t terf_theme_preset_find(const TerfTheme* theme) {
    for(size_t i = 0; i < terf_theme_preset_count; i++) {
        const TerfTheme* preset = &terf_theme_presets[i].theme;
        if(preset->primary == theme->primary && preset->secondary == theme->secondary &&
           preset->background == theme->background) {
            return i;
        }
    }
    return terf_theme_preset_count;
}

size_t terf_theme_background_find(uint16_t color) {
    for(size_t i = 0; i < terf_theme_background_count; i++) {
        if(terf_theme_backgrounds[i].color == color) return i;
    }
    return terf_theme_background_count;
}

static uint32_t luma(uint32_t rgb) {
    return (((rgb >> 16) & 0xFFU) * 299U + ((rgb >> 8) & 0xFFU) * 587U + (rgb & 0xFFU) * 114U) /
           1000U;
}

/* weight / 256 of the way from a to b. */
static uint32_t mix(uint32_t a, uint32_t b, uint32_t weight) {
    uint32_t out = 0;
    for(uint32_t shift = 0; shift <= 16; shift += 8) {
        const uint32_t ca = (a >> shift) & 0xFFU;
        const uint32_t cb = (b >> shift) & 0xFFU;
        out |= ((ca * (256U - weight) + cb * weight) / 256U) << shift;
    }
    return out;
}

void terf_theme_palette(const TerfTheme* theme, TerfThemePalette* palette) {
    palette->primary = terf_theme_rgb565_to_rgb888(theme->primary);
    palette->secondary = terf_theme_rgb565_to_rgb888(theme->secondary);
    palette->background = terf_theme_rgb565_to_rgb888(theme->background);
    palette->text = luma(palette->background) < 128U ? 0xD9D9D9U : 0x262626U;
    palette->text_sel = luma(palette->primary) > 150U ? 0x000000U : 0xFFFFFFU;
    palette->dim = mix(palette->background, palette->text, 144U);
    palette->track = mix(palette->background, palette->text, 45U);
}

static int hex_digit(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Finds "key" : value and reads the value as a color. */
static bool parse_color(const char* text, const char* key, uint16_t* color) {
    const size_t key_len = strlen(key);
    for(const char* at = strchr(text, '"'); at; at = strchr(at + 1, '"')) {
        if(strncmp(at + 1, key, key_len) != 0 || at[1 + key_len] != '"') continue;

        const char* cursor = at + key_len + 2;
        while(*cursor == ' ' || *cursor == '\t' || *cursor == '\r' || *cursor == '\n')
            cursor++;
        if(*cursor != ':') continue;
        cursor++;
        while(*cursor == ' ' || *cursor == '\t' || *cursor == '\r' || *cursor == '\n')
            cursor++;
        if(*cursor == '"') cursor++;

        bool rgb888 = false;
        if(*cursor == '#') {
            rgb888 = true;
            cursor++;
        } else if(cursor[0] == '0' && (cursor[1] == 'x' || cursor[1] == 'X')) {
            cursor += 2;
        }

        uint32_t value = 0;
        size_t digits = 0;
        for(int digit; (digit = hex_digit(*cursor)) >= 0; cursor++) {
            value = (value << 4) | (uint32_t)digit;
            if(++digits > 6) return false;
        }
        if(rgb888) {
            if(digits != 6) return false;
            *color = terf_theme_rgb888_to_rgb565(value);
            return true;
        }
        if(digits == 0 || digits > 4) return false;
        *color = (uint16_t)value;
        return true;
    }
    return false;
}

bool terf_theme_parse(const char* text, TerfTheme* theme) {
    if(!text || !theme) return false;

    TerfTheme parsed;
    if(!parse_color(text, "priColor", &parsed.primary)) return false;
    if(!parse_color(text, "secColor", &parsed.secondary)) {
        /* Bruce derives a missing secColor this way. */
        parsed.secondary = parsed.primary >= 0x2000U ? (uint16_t)(parsed.primary - 0x2000U) :
                                                       terf_theme_secondary_for(parsed.primary);
    }
    if(!parse_color(text, "bgColor", &parsed.background)) parsed.background = 0x0000;

    *theme = parsed;
    return true;
}
