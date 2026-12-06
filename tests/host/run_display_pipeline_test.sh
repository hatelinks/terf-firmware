#!/bin/sh
# Builds and runs the display pipeline tests on the host.
set -eu
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${TMPDIR:-/tmp}/display_pipeline_test"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined \
    -I"$REPO/components/furi_hal" \
    -I"$REPO/components/gui" \
    "$REPO/components/furi_hal/furi_hal_display_mono.c" \
    "$REPO/components/gui/canvas_surface.c" \
    "$REPO/tests/host/display_pipeline_test.c" \
    -o "$OUT"
"$OUT"
