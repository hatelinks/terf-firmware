#pragma once

#include <stdbool.h>

typedef struct {
    bool dark_mode;
    bool scroll_marquee;
    bool popup_overlay;
} MomentumSettings;

extern MomentumSettings momentum_settings;
