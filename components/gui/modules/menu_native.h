/**
 * @file menu_native.h
 * GUI: main menu list drawn on the native 320x170 canvas
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../canvas.h"
#include "../icon_animation.h"

#include <momentum/theme.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Rows that fit under the header. */
#define MENU_NATIVE_VISIBLE 4

/** Tick of the label scroll. Each tick moves a long selected label by
 * MENU_NATIVE_SCROLL_STEP pixels after a pause at its start. */
#define MENU_NATIVE_SCROLL_TICK_MS 40
#define MENU_NATIVE_SCROLL_STEP    2
#define MENU_NATIVE_SCROLL_PAUSE   25

typedef struct {
    const char* label;
    IconAnimation* icon;
} MenuNativeRow;

/** Colors for the next draws. Until this is called the Bruce default is used.
 *
 * @param      theme     base colors, RGB565
 */
void menu_native_set_theme(const TerfTheme* theme);

/** Keep the selected row inside the visible window.
 *
 * @param      top       first visible row now
 * @param      selected  selected row
 * @param      count     number of rows
 *
 * @return     first visible row for the next frame
 */
size_t menu_native_top(size_t top, size_t selected, size_t count);

/** Pixels a long label is moved left after a number of scroll ticks.
 *
 * The label stands still for MENU_NATIVE_SCROLL_PAUSE ticks, moves until its
 * end is visible, stands still again and starts over.
 *
 * @param      ticks     ticks since the row was selected
 * @param      overflow  pixels the label is wider than its box
 *
 * @return     offset in pixels, 0..overflow
 */
size_t menu_native_scroll_offset(uint32_t ticks, size_t overflow);

/** Draw the header and the visible rows.
 *
 * @param      canvas    native canvas
 * @param      title     header text
 * @param      mark      icon left of the title, or NULL
 * @param      rows      visible rows, rows[0] is row number top
 * @param      visible   number of entries in rows
 * @param      top       number of the first visible row
 * @param      selected  number of the selected row
 * @param      count     number of rows in the menu
 * @param      ticks     scroll ticks since the selection moved
 *
 * @return     pixels the selected label is wider than its box, 0 if it fits
 */
size_t menu_native_draw(
    Canvas* canvas,
    const char* title,
    const Icon* mark,
    const MenuNativeRow* rows,
    size_t visible,
    size_t top,
    size_t selected,
    size_t count,
    uint32_t ticks);

#ifdef __cplusplus
}
#endif
