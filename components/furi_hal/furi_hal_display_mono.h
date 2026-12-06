/**
 * @file furi_hal_display_mono.h
 * Compatibility layer math: 128x64 mono frame to the scaled RGB565 area.
 *
 * Pure C with no platform dependencies, so the host tests cover it.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DISPLAY_MONO_WIDTH  128
#define DISPLAY_MONO_HEIGHT 64
#define DISPLAY_MONO_SIZE   (DISPLAY_MONO_WIDTH * DISPLAY_MONO_HEIGHT / 8)

/** Half-open rectangle: columns [x0, x1), rows [y0, y1). */
typedef struct {
    uint16_t x0;
    uint16_t y0;
    uint16_t x1;
    uint16_t y1;
} DisplayRect;

/** Bounding box of the pixels that differ between two mono frames.
 *
 * Frames use the u8g2 tile layout: 8 pages of 128 bytes, each byte holds
 * 8 vertical pixels with the LSB on top.
 *
 * @param      prev  previous frame, DISPLAY_MONO_SIZE bytes
 * @param      cur   new frame, DISPLAY_MONO_SIZE bytes
 * @param      out   changed area in mono pixels
 *
 * @return     false when the frames are identical
 */
bool display_mono_diff(const uint8_t* prev, const uint8_t* cur, DisplayRect* out);

/** Map a mono rectangle to the scaled pixels that sample it.
 *
 * A scaled pixel s samples mono pixel (s * mono_size) / scaled_size, so the
 * result is the exact set of scaled pixels whose source lies in the rectangle.
 *
 * @param      mono      rectangle in mono pixels
 * @param      scaled_w  width of the scaled area
 * @param      scaled_h  height of the scaled area
 * @param      out       rectangle in scaled pixels, relative to the scaled area
 */
void display_mono_map_rect(
    const DisplayRect* mono,
    uint16_t scaled_w,
    uint16_t scaled_h,
    DisplayRect* out);

/** Expand part of one scaled row to RGB565.
 *
 * @param      mono     mono frame
 * @param      mono_y   source row
 * @param      x_lut    scaled column to mono column
 * @param      sx0      first scaled column
 * @param      count    number of pixels
 * @param      ink      color of set pixels
 * @param      paper    color of clear pixels
 * @param      dst      output, count pixels
 */
void display_mono_expand_row(
    const uint8_t* mono,
    uint8_t mono_y,
    const uint8_t* x_lut,
    uint16_t sx0,
    uint16_t count,
    uint16_t ink,
    uint16_t paper,
    uint16_t* dst);

#ifdef __cplusplus
}
#endif
