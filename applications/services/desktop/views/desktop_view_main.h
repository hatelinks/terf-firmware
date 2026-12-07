#pragma once

#include <gui/view.h>
#include "desktop_events.h"
#include "desktop_home_draw.h"

typedef struct DesktopMainView DesktopMainView;

typedef void (*DesktopMainViewCallback)(DesktopEvent event, void* context);

void desktop_main_set_callback(
    DesktopMainView* main_view,
    DesktopMainViewCallback callback,
    void* context);

/** Update the home screen. Redraws only if something changed. */
void desktop_main_set_status(DesktopMainView* main_view, const DesktopMainStatus* status);

View* desktop_main_get_view(DesktopMainView* main_view);
void desktop_main_set_dummy_mode_state(DesktopMainView* main_view, bool dummy_mode);
DesktopMainView* desktop_main_alloc(void);
void desktop_main_free(DesktopMainView* main_view);
