/**
 * @file menu_native.h
 * GUI: main menu list drawn on the native 320x170 canvas
 */
#pragma once

#include <stddef.h>

#include "../canvas.h"
#include "../icon_animation.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Rows that fit under the header. */
#define MENU_NATIVE_VISIBLE 4

typedef struct {
    const char* label;
    IconAnimation* icon;
} MenuNativeRow;

/** Keep the selected row inside the visible window.
 *
 * @param      top       first visible row now
 * @param      selected  selected row
 * @param      count     number of rows
 *
 * @return     first visible row for the next frame
 */
size_t menu_native_top(size_t top, size_t selected, size_t count);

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
 */
void menu_native_draw(
    Canvas* canvas,
    const char* title,
    const Icon* mark,
    const MenuNativeRow* rows,
    size_t visible,
    size_t top,
    size_t selected,
    size_t count);

#ifdef __cplusplus
}
#endif
