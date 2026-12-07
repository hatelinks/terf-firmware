#!/bin/sh
# Host tests for the Bruce JS runtime: the real engine and bindings on a PC
# with fake hardware (port_host.c).
#
#   sh tests/host/bruce_js/run_tests.sh [scripts_dir]
#
# Runs the API test in a normal and a GC stress build (every allocation
# moves objects), checks that a 10 KB script starts within the budget, and,
# with scripts_dir, runs every .js file there with a time limit.
set -eu

ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
APP=$ROOT/applications/system/bruce_js_app
ENGINE=$ROOT/lib/mquickjs
TEST=$ROOT/tests/host/bruce_js
WORK=${WORK:-/tmp/bruce_js_host}
START_BUDGET_MS=${START_BUDGET_MS:-300}

rm -rf "$WORK"
mkdir -p "$WORK"

python3 "$ROOT/tools/bruce_js/gen_stdlib.py" --check
python3 "$ROOT/tools/bruce_js/gen_stdlib.py" --host "$WORK/gen" >/dev/null

ENGINE_DEFS="-Djs_math_sign=mquickjs_js_math_sign -Djs_math_clz32=mquickjs_js_math_clz32 \
-Djs_math_atan2=mquickjs_js_math_atan2 -Djs_math_pow=mquickjs_js_math_pow \
-Djs_math_random=mquickjs_js_math_random"

build() {
    out=$1
    shift
    mkdir -p "$out"
    (
        cd "$out"
        cc -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-unused-parameter "$@" \
            -I"$WORK/gen" -I"$APP/gen" -I"$APP/bjs" -I"$ENGINE" -I"$TEST" \
            -c $(ls "$APP"/bjs/*.c | grep -v _furi) "$TEST"/*.c
        # shellcheck disable=SC2086
        cc -std=gnu11 -O2 -w "$@" $ENGINE_DEFS -I"$WORK/gen" -I"$ENGINE" \
            -c "$ENGINE/mquickjs.c" "$ENGINE/cutils.c" "$ENGINE/dtoa.c" "$ENGINE/libm.c"
        cc "$@" ./*.o -lm -o bjs_host
    )
}

fresh_root() {
    rm -rf "$WORK/root"
    mkdir -p "$WORK/root/ext/scripts" "$WORK/root/int"
}

run_api() {
    fresh_root
    cp "$TEST/api_test.js" "$WORK/root/ext/scripts/"
    "$1" --root "$WORK/root" --limit 20000 /ext/scripts/api_test.js >"$WORK/api.out" 2>&1 || true
    if ! grep -q "API OK" "$WORK/api.out"; then
        cat "$WORK/api.out"
        echo "FAIL: API test ($2)"
        exit 1
    fi
    echo "PASS: API test ($2)"
}

build "$WORK/fast"
build "$WORK/gc" -DDEBUG_GC
run_api "$WORK/fast/bjs_host" "normal"
run_api "$WORK/gc/bjs_host" "GC stress"

# Start time of a 10 KB script.
fresh_root
python3 - "$WORK/root/ext/scripts/big.js" <<'EOF'
import sys
parts = ["var display = require('display');"]
i = 0
while sum(len(p) + 1 for p in parts) < 10 * 1024:
    parts.append("function f%d(a, b) { var s = 0; for (var i = 0; i < a; i++) { s += i * b; } return s + %d; }" % (i, i))
    i += 1
parts.append("var total = f0(3, 4) + f%d(2, 2); println('total ' + total);" % (i - 1))
open(sys.argv[1], "w").write("\n".join(parts) + "\n")
EOF
"$WORK/fast/bjs_host" --root "$WORK/root" /ext/scripts/big.js >"$WORK/big.out" 2>&1
start=$(sed -n 's/.*start_ms=\([0-9]*\).*/\1/p' "$WORK/big.out")
if [ -z "$start" ] || [ "$start" -gt "$START_BUDGET_MS" ]; then
    cat "$WORK/big.out"
    echo "FAIL: 10 KB script start ${start:-?} ms (budget $START_BUDGET_MS ms)"
    exit 1
fi
echo "PASS: 10 KB script starts in $start ms on the host"

# Optional: real scripts, each limited to 20 s of virtual time.
if [ $# -ge 1 ]; then
    fresh_root
    cp "$1"/*.js "$WORK/root/ext/scripts/"
    failed=0
    for f in "$WORK"/root/ext/scripts/*.js; do
        name=$(basename "$f")
        if "$WORK/fast/bjs_host" --root "$WORK/root" --wifi --limit 20000 "/ext/scripts/$name" \
            >"$WORK/$name.out" 2>&1; then
            echo "PASS: $name"
        else
            echo "FAIL: $name: $(grep RESULT "$WORK/$name.out" | sed 's/.*message=//')"
            failed=1
        fi
    done
    [ "$failed" -eq 0 ] || exit 1
fi
