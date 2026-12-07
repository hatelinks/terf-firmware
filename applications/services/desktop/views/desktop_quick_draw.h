#pragma once

#include <gui/canvas.h>

/** Rows of the quick settings list that fit on the panel. */
#define DESKTOP_QUICK_VISIBLE 4

typedef enum {
    DesktopQuickRowAction,
    DesktopQuickRowToggle,
    DesktopQuickRowSlider,
} DesktopQuickRowKind;

typedef struct {
    const char* label;
    DesktopQuickRowKind kind;
    uint8_t value; /**< slider position, 0..100 */
    bool on; /**< toggle state */
} DesktopQuickRow;

/** Draw the quick settings list on the color canvas.
 *
 * @param      canvas     native canvas
 * @param      rows       all rows of the list
 * @param      count      number of rows
 * @param      top        index of the first visible row
 * @param      selected   index of the selected row
 * @param      adjusting  the wheel changes the selected slider
 */
void desktop_quick_draw(
    Canvas* canvas,
    const DesktopQuickRow* rows,
    uint8_t count,
    uint8_t top,
    uint8_t selected,
    bool adjusting);

/** Draw the picture used to judge the panel at the fast SPI clock.
 *
 * Fine patterns and saturated bars show corrupted transfers at a glance.
 *
 * @param      canvas        native canvas
 * @param      seconds_left  time until the clock falls back on its own
 */
void desktop_quick_draw_spi_test(Canvas* canvas, uint8_t seconds_left);
