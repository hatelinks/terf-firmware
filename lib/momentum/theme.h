#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The three base colors of a theme, RGB565 as Bruce stores them in
 * bruce.conf and in its theme files (priColor, secColor, bgColor). */
typedef struct {
    uint16_t primary;
    uint16_t secondary;
    uint16_t background;
} TerfTheme;

/* Colors a screen draws with, 0xRRGGBB. Text colors are derived from the
 * base colors so every theme stays readable. */
typedef struct {
    uint32_t primary;
    uint32_t secondary;
    uint32_t background;
    uint32_t text;
    uint32_t text_sel;
    uint32_t dim;
    uint32_t track;
} TerfThemePalette;

typedef struct {
    const char* name;
    TerfTheme theme;
} TerfThemePreset;

/* The owner's Bruce theme from the device backup. */
#define TERF_THEME_PRIMARY_DEFAULT    0x8430U
#define TERF_THEME_SECONDARY_DEFAULT  0x4228U
#define TERF_THEME_BACKGROUND_DEFAULT 0x18A3U

#define TERF_THEME_HUE_STEPS 24U

extern const TerfThemePreset terf_theme_presets[];
extern const size_t terf_theme_preset_count;

typedef struct {
    const char* name;
    uint16_t color;
} TerfThemeBackground;

extern const TerfThemeBackground terf_theme_backgrounds[];
extern const size_t terf_theme_background_count;

uint32_t terf_theme_rgb565_to_rgb888(uint16_t color);
uint16_t terf_theme_rgb888_to_rgb565(uint32_t rgb);

/* Bruce's rule for a theme without secColor: primary minus 0x2000. */
uint16_t terf_theme_secondary_for(uint16_t primary);

/* Fully saturated color at one of TERF_THEME_HUE_STEPS hues. */
uint16_t terf_theme_hue_color(uint8_t step);
/* The hue step closest to a color. */
uint8_t terf_theme_hue_step(uint16_t color);

/* Index of the preset equal to the theme, or terf_theme_preset_count. */
size_t terf_theme_preset_find(const TerfTheme* theme);
/* Index of the background equal to the color, or terf_theme_background_count. */
size_t terf_theme_background_find(uint16_t color);

void terf_theme_palette(const TerfTheme* theme, TerfThemePalette* palette);

/* Reads priColor, secColor and bgColor from a Bruce theme file, bruce.conf
 * or a theme.json. Values are hex RGB565 ("A80F", "0xA80F") or "#RRGGBB".
 * Only priColor is required. Returns false and leaves the theme untouched
 * when no usable priColor is found. */
bool terf_theme_parse(const char* text, TerfTheme* theme);

#ifdef __cplusplus
}
#endif
