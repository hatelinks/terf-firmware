/**
 * @file terf_theme.h
 * Colors of the TERF system screens, 0xRRGGBB.
 *
 * The three base colors come from the Bruce theme in bruce.conf, where they
 * are stored as RGB565: priColor, secColor and bgColor. To follow another
 * Bruce theme, convert its three values and change them here.
 */
#pragma once

/* priColor 0xA80F: selection and accents. */
#define TERF_THEME_PRIMARY 0xAD007B
/* secColor 0x880F: lines and the scrollbar thumb. */
#define TERF_THEME_SECONDARY 0x8C007B
/* bgColor 0x0000. */
#define TERF_THEME_BACKGROUND 0x000000

/* Text on the background and on the primary color. */
#define TERF_THEME_TEXT     0xD9D9D9
#define TERF_THEME_TEXT_SEL 0xFFFFFF
/* Hints, counters, the scrollbar track. */
#define TERF_THEME_DIM   0x7A7A7A
#define TERF_THEME_TRACK 0x262626
