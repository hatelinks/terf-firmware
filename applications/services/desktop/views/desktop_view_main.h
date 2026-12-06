#pragma once

#include <gui/view.h>
#include "desktop_events.h"

typedef struct DesktopMainView DesktopMainView;

typedef void (*DesktopMainViewCallback)(DesktopEvent event, void* context);

void desktop_main_set_callback(
    DesktopMainView* main_view,
    DesktopMainViewCallback callback,
    void* context);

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

/** Update the home screen. Redraws only if something changed. */
void desktop_main_set_status(DesktopMainView* main_view, const DesktopMainStatus* status);

View* desktop_main_get_view(DesktopMainView* main_view);
void desktop_main_set_dummy_mode_state(DesktopMainView* main_view, bool dummy_mode);
DesktopMainView* desktop_main_alloc(void);
void desktop_main_free(DesktopMainView* main_view);
