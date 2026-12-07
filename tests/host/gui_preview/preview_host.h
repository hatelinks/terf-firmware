// Renders firmware screens on the host through the real canvas code.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <canvas.h>
#include <icon_animation.h>

// UI theme colors, 0xRRGGBB: background and drawing color.
void preview_set_theme(uint32_t paper_rgb, uint32_t ink_rgb);

// Start a frame: native 320x170 or compatibility 128x64.
void preview_begin(Canvas* canvas, bool native);

// Write what the panel shows as a PPM image.
void preview_save(const char* path);

// Pixels sent to the panel by the last commit.
size_t preview_last_sent_pixels(void);

// An IconAnimation that shows the first frame of an uncompressed icon.
IconAnimation* preview_icon_animation(const Icon* icon);
