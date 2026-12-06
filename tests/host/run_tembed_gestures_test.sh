#!/bin/sh
# Builds and runs the T-Embed gesture state machine tests on the host.
set -eu
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${TMPDIR:-/tmp}/tembed_gestures_test"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined \
    -I"$REPO/targets/lilygo_t_embed_cc1101" \
    "$REPO/targets/lilygo_t_embed_cc1101/tembed_gestures.c" \
    "$REPO/tests/host/tembed_gestures_test.c" \
    -o "$OUT"
"$OUT"
