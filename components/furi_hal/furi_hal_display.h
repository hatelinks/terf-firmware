/**
 * @file furi_hal_display.h
 * Display HAL API (ESP32-S3, ST7789 via esp_lcd)
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <esp_lcd_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize display hardware (ST7789V2 via SPI + esp_lcd)
 */
void furi_hal_display_init(void);

/** Commit a compatibility frame
 *
 * Takes a u8g2 mono framebuffer (128x64, 1bpp tile format), scales it
 * aspect-fit to RGB565 and sends the area that changed since the previous
 * frame. The frame is copied and sent by the flush task: the call returns as
 * soon as the previous frame has left the bus.
 *
 * @param      data  pointer to u8g2 framebuffer data
 * @param      size  size of framebuffer data in bytes
 */
void furi_hal_display_commit(const uint8_t* data, uint32_t size);

/** Changed columns [x0, x1) of one row of a native frame. x0 >= x1 means the
 * row did not change. */
typedef struct {
    uint16_t x0;
    uint16_t x1;
} FuriHalDisplaySpan;

/** Get the buffer for the next native frame
 *
 * The buffer holds h_res * v_res RGB565 pixels, byte-swapped for the panel,
 * row by row. Two buffers alternate: the returned one is never the one being
 * sent. Its content is undefined, the caller draws the whole frame.
 *
 * @return     frame buffer or NULL when out of memory
 */
uint16_t* furi_hal_display_native_begin(void);

/** Commit the native frame drawn into the buffer from
 * furi_hal_display_native_begin()
 *
 * Returns as soon as the previous frame has left the bus; the frame itself is
 * sent by the flush task.
 *
 * @param      spans  changed columns for each of the v_res rows, relative to
 *                    the previously committed native frame, or NULL to send
 *                    the whole frame
 */
void furi_hal_display_native_commit(const FuriHalDisplaySpan* spans);

/** Forget what the panel shows: the next frame is sent completely.
 *
 * Call after drawing to the panel behind the GUI's back.
 */
void furi_hal_display_invalidate(void);

/** Block until the frame in flight, if any, is completely on the panel. */
void furi_hal_display_wait_idle(void);

/** Current panel SPI clock in Hz. */
uint32_t furi_hal_display_get_spi_speed(void);

/** Switch the panel SPI clock between the default 40 MHz and 80 MHz
 *
 * 80 MHz is outside the ST7789 datasheet range and works on most but not all
 * panels, so the caller must let the user confirm the picture and switch back
 * otherwise. Re-initializes the panel, the screen goes black for a moment.
 *
 * @param      fast  true for 80 MHz
 *
 * @return     false if the panel could not be set up at the requested speed
 */
bool furi_hal_display_set_fast_spi(bool fast);

/** Remember the SPI clock choice for the next boot. */
bool furi_hal_display_store_fast_spi(bool fast);

/** Set display backlight brightness
 *
 * @param      brightness  brightness level [0-255]
 */
void furi_hal_display_set_backlight(uint8_t brightness);

/** Put the display panel into sleep mode (ST7789 SLPIN + display off).
 *
 * Intended for the power-off / deep-sleep path: the panel keeps drawing
 * ~10-15 mA while idle otherwise. Safe to call without holding the SPI bus
 * lock — it grabs the lock internally.
 */
void furi_hal_display_sleep(void);

/** Set the UI foreground color (the tint that fills the "ink" of every
 * monochrome u8g2 frame on this color port). Stored as RGB565, byte-swapped
 * for the ST7789 SPI byte order.
 *
 * Takes effect on the next frame commit (no full redraw needed).
 *
 * @param      color  RGB565 (byte-swapped) color value
 */
void furi_hal_display_set_fg_color(uint16_t color);

/** Swap red and blue relative to the board default (MADCTL colour order). */
void furi_hal_display_set_rb_swap(bool swap);

/** Get the current UI foreground color (RGB565 byte-swapped). Useful for
 * spectrum/animation drivers that need to derive the next frame's color.
 */
uint16_t furi_hal_display_get_fg_color(void);

/** Set/get the UI background color — fills the "set" mono pixels (the drawn
 * UI elements). Default is BOARD_LCD_BG_COLOR (typically black). Pairs with
 * fg_color to give the user full control of the bichromatic UI palette. */
void furi_hal_display_set_bg_color(uint16_t color);
uint16_t furi_hal_display_get_bg_color(void);

/** Maximum gradient stops the UI Background can blend between. */
#define FURI_HAL_DISPLAY_GRADIENT_MAX_STOPS 4

/** How the gradient stops are mixed down the panel. */
typedef enum {
    FuriHalDisplayGradientLinear = 0, /**< even blend between stops */
    FuriHalDisplayGradientSmooth,     /**< eased blend, lingers near each stop */
    FuriHalDisplayGradientBands,      /**< hard steps, no blending */
    FuriHalDisplayGradientMirror,     /**< down to the middle and back */
    FuriHalDisplayGradientModeCount,
} FuriHalDisplayGradientMode;

/** Replace the flat UI Background with a vertical gradient.
 *
 * Builds a per-row lookup table spanning the whole panel height, so the
 * centering margins share the ramp and rendering stays one lookup per row.
 * Passing count < 2 (or a NULL array) turns the gradient off and returns the
 * display to the flat fg_color.
 *
 * @param      stops_rgb888  Array of 0xRRGGBB stops, top to bottom
 * @param      count         Number of stops, 2..FURI_HAL_DISPLAY_GRADIENT_MAX_STOPS
 * @param      mode          A FuriHalDisplayGradientMode value
 * @param      horizontal    true = ramp across the panel, false = down it
 */
void furi_hal_display_set_bg_gradient(
    const uint32_t* stops_rgb888,
    uint8_t count,
    uint8_t mode,
    bool horizontal);

/** Get native panel dimensions (post swap_xy). Intended for full-screen
 * takeover apps (e.g. game emulators) that bypass the 128x64 framebuffer.
 */
uint16_t furi_hal_display_get_h_res(void);
uint16_t furi_hal_display_get_v_res(void);

/** Get the underlying esp_lcd panel handle for direct full-screen drawing.
 *
 * The returned handle must only be used while the caller holds the SPI bus
 * lock (furi_hal_spi_bus_lock) and has acquired fullscreen access via the
 * GUI service (gui_direct_draw_acquire). The handle changes when the SPI
 * clock is switched, so fetch it after acquiring.
 */
esp_lcd_panel_handle_t furi_hal_display_get_panel_handle(void);

/** Blit a byte-swapped RGB565 image directly to the native color panel.
 *
 * This helper copies the source through the display HAL's small DMA stripe
 * buffers, so the source may live in PSRAM. Callers must first suspend normal
 * GUI rendering with gui_direct_draw_acquire(). Coordinates are in native
 * panel pixels and the source is tightly packed (width pixels per row).
 *
 * @param x      Destination X coordinate
 * @param y      Destination Y coordinate
 * @param width  Image width in pixels
 * @param height Image height in pixels
 * @param data   Byte-swapped RGB565 pixel data
 */
void furi_hal_display_blit_rgb565(
    uint16_t x,
    uint16_t y,
    uint16_t width,
    uint16_t height,
    const uint16_t* data);

#ifdef __cplusplus
}
#endif
