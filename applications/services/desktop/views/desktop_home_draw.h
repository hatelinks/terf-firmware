/**
 * @file desktop_home_draw.h
 * Desktop: home screen rendering (clock, date and status chips).
 *
 * Depends on the canvas only, so the host preview can render it.
 */

#pragma once

#include <gui/canvas.h>

#ifdef __cplusplus
extern "C" {
#endif

/** What the home screen shows. */
typedef struct {
    uint8_t hour;
    uint8_t minute;
    char date[24];
    uint8_t battery; /**< percent */
    bool charging;
    bool sd_ok;
    bool wifi_on;
    bool bt_on;
} DesktopMainStatus;

/** Draw the home screen. Uses the native canvas, and a plain clock on the
 * mono one. */
void desktop_home_draw(Canvas* canvas, const DesktopMainStatus* status);

#ifdef __cplusplus
}
#endif
