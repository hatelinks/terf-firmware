/**
 * @file canvas_surface.h
 * GUI: RGB565 drawing surface with change tracking for the native canvas.
 *
 * The canvas redraws every frame from scratch, so "what changed" is not known
 * from the draw calls alone. Instead of comparing two frame buffers (a full
 * PSRAM read per frame), every row keeps a running hash of the spans drawn
 * into it. A row whose hash equals the hash of the previous frame got the
 * same spans in the same order on the same background, so its pixels are
 * identical and it does not have to be sent to the panel.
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

#define CANVAS_SURFACE_WIDTH  320
#define CANVAS_SURFACE_HEIGHT 170

/** How a span combines with the pixels below it. */
typedef enum {
    CanvasSurfaceDrawPaper = 0, /**< background color */
    CanvasSurfaceDrawInk = 1, /**< foreground color */
    CanvasSurfaceDrawXor = 2, /**< swap ink and paper */
} CanvasSurfaceDraw;

/** Columns [x0, x1) of one row. x0 >= x1 is an empty span. */
typedef struct {
    uint16_t x0;
    uint16_t x1;
} CanvasSurfaceSpan;

/** Per frame buffer state: which pixels differ from its clear color. */
typedef struct {
    uint16_t* pixels;
    uint16_t clear_color;
    bool filled;
    CanvasSurfaceSpan painted[CANVAS_SURFACE_HEIGHT];
} CanvasSurfaceBuffer;

typedef struct CanvasSurface {
    CanvasSurfaceBuffer buffers[2];
    CanvasSurfaceBuffer* target;

    /** Colors for CanvasSurfaceDrawPaper and CanvasSurfaceDrawInk. */
    uint16_t color[2];

    uint32_t hash[CANVAS_SURFACE_HEIGHT];
    uint32_t prev_hash[CANVAS_SURFACE_HEIGHT];
    CanvasSurfaceSpan prev_painted[CANVAS_SURFACE_HEIGHT];
    uint16_t prev_clear_color;
    bool prev_valid;
} CanvasSurface;

/** Reset the surface: no buffers known, no previous frame. */
void canvas_surface_init(CanvasSurface* surface);

/** Start a frame in the given buffer.
 *
 * Up to two buffers are tracked by address, which matches the two alternating
 * frame buffers of the display HAL. The frame must be cleared with
 * canvas_surface_clear() before drawing.
 *
 * @param      surface  surface
 * @param      pixels   CANVAS_SURFACE_WIDTH * CANVAS_SURFACE_HEIGHT pixels
 */
void canvas_surface_begin(CanvasSurface* surface, uint16_t* pixels);

/** Fill the frame with one color and forget everything drawn so far.
 *
 * Only the pixels that were drawn since the buffer was last cleared are
 * rewritten when the color did not change.
 */
void canvas_surface_clear(CanvasSurface* surface, uint16_t color);

/** Draw a horizontal run. Coordinates must be inside the surface. */
void canvas_surface_hline(
    CanvasSurface* surface,
    uint16_t x,
    uint16_t y,
    uint16_t length,
    CanvasSurfaceDraw draw);

/** Draw a vertical run. Coordinates must be inside the surface. */
void canvas_surface_vline(
    CanvasSurface* surface,
    uint16_t x,
    uint16_t y,
    uint16_t length,
    CanvasSurfaceDraw draw);

/** Copy an image. Clipped to the surface.
 *
 * @param      data  width * height pixels in the surface pixel format
 */
void canvas_surface_blit(
    CanvasSurface* surface,
    int32_t x,
    int32_t y,
    uint16_t width,
    uint16_t height,
    const uint16_t* data);

/** Finish the frame and report what changed since the previous one.
 *
 * @param      surface  surface
 * @param      spans    CANVAS_SURFACE_HEIGHT entries, changed columns per row
 *
 * @return     false when the whole frame has to be sent (first frame, or the
 *             previous frame was dropped with canvas_surface_invalidate)
 */
bool canvas_surface_end(CanvasSurface* surface, CanvasSurfaceSpan* spans);

/** Forget the previous frame: the next canvas_surface_end reports everything
 * as changed. */
void canvas_surface_invalidate(CanvasSurface* surface);

#ifdef __cplusplus
}
#endif
