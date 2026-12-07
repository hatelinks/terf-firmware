// Display HAL as seen by the canvas, backed by plain memory on the host.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t x0;
    uint16_t x1;
} FuriHalDisplaySpan;

void furi_hal_display_commit(const uint8_t* data, uint32_t size);
uint16_t* furi_hal_display_native_begin(void);
void furi_hal_display_native_commit(const FuriHalDisplaySpan* spans);
uint16_t furi_hal_display_get_fg_color(void);
uint16_t furi_hal_display_get_bg_color(void);
void furi_hal_display_blit_rgb565(
    uint16_t x,
    uint16_t y,
    uint16_t width,
    uint16_t height,
    const uint16_t* data);
void furi_hal_display_invalidate(void);
