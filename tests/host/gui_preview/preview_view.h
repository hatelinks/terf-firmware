// Draws a module view on the host and feeds it keys.
#pragma once

#include <view.h>

#include "preview_host.h"

// Draw the view on the layer it asks for and present the frame.
void preview_view_draw(Canvas* canvas, View* view);

// Press and release a key.
void preview_view_key(View* view, InputKey key);
