#!/bin/sh
# Renders the native screens on the host through the real canvas and u8g2
# code. Images go to the directory given as the first argument.
set -eu
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
OUT_DIR="${1:-${TMPDIR:-/tmp}/gui_preview}"
BIN="${TMPDIR:-/tmp}/gui_preview_bin"
U8G2="$REPO/components/u8g2"
mkdir -p "$OUT_DIR"
${CC:-cc} -std=gnu11 -O1 -g -w -fsanitize=address,undefined -DPERF_OVERLAY_DISABLED \
    '-D_ATTRIBUTE(attrs)=__attribute__(attrs)' \
    -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -I"$REPO/tests/host/gui_preview/stubs" \
    -I"$REPO/tests/host/gui_preview" \
    -I"$REPO/components/gui" \
    -I"$REPO/components/furi" \
    -I"$REPO/components/input" \
    -I"$REPO/components/assets" \
    -I"$REPO/components" \
    -I"$REPO/lib" \
    -I"$REPO/components/u8g2" \
    -I"$REPO/components/mlib" \
    -I"$REPO/components/furi_hal" \
    -I"$REPO/applications/services/desktop" \
    "$REPO/components/gui/canvas.c" \
    "$REPO/components/gui/canvas_surface.c" \
    "$REPO/components/gui/boot_console.c" \
    "$REPO/components/furi_hal/furi_hal_display_mono.c" \
    "$U8G2/u8g2_bitmap.c" "$U8G2/u8g2_box.c" "$U8G2/u8g2_buffer.c" "$U8G2/u8g2_circle.c" \
    "$U8G2/u8g2_font.c" "$U8G2/u8g2_fonts.c" "$U8G2/u8g2_hvline.c" "$U8G2/u8g2_intersection.c" \
    "$U8G2/u8g2_line.c" "$U8G2/u8g2_ll_hvline.c" "$U8G2/u8g2_setup.c" "$U8G2/u8x8_8x8.c" \
    "$U8G2/u8x8_byte.c" "$U8G2/u8x8_cad.c" "$U8G2/u8x8_display.c" "$U8G2/u8x8_gpio.c" \
    "$U8G2/u8x8_setup.c" \
    "$REPO/applications/services/desktop/views/desktop_home_draw.c" \
    "$REPO/applications/services/desktop/views/desktop_quick_draw.c" \
    "$REPO/components/gui/modules/menu_native.c" \
    "$REPO/lib/momentum/theme.c" \
    "$REPO/components/gui/elements.c" \
    "$REPO/components/gui/modules/submenu.c" \
    "$REPO/components/gui/modules/variable_item_list.c" \
    "$REPO/components/gui/modules/dialog_ex.c" \
    "$REPO/components/gui/modules/popup.c" \
    "$REPO/components/gui/modules/text_input.c" \
    "$REPO/components/furi/core/furi_string.c" \
    "$REPO/components/assets/assets_icons.c" \
    "$REPO/tests/host/gui_preview/preview_host.c" \
    "$REPO/tests/host/gui_preview/preview_view.c" \
    "$REPO/tests/host/gui_preview/preview_main.c" \
    -o "$BIN" -lm
# The process exits right after rendering; nothing is freed on purpose.
ASAN_OPTIONS=detect_leaks=0 "$BIN" "$OUT_DIR"
