#!/usr/bin/env bash
# Lightweight fallback: Universal Ctags + cscope over the firmware sources.
# Output (tags, cscope.out) is written to the repository root and is git-ignored.
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "${ROOT}"

git ls-files -- '*.c' '*.h' '*.cc' '*.cpp' '*.hpp' > cscope.files

if command -v ctags >/dev/null 2>&1 && ctags --version 2>/dev/null | grep -q "Universal"; then
    ctags --languages=C,C++ --c-kinds=+px --c++-kinds=+px --fields=+iaS --extras=+q -L cscope.files -f tags
    echo "ctags: tags"
else
    echo "Universal Ctags not found (brew install universal-ctags / apt install universal-ctags)." >&2
fi

if command -v cscope >/dev/null 2>&1; then
    cscope -b -q -k -i cscope.files
    echo "cscope: cscope.out"
else
    echo "cscope not found (brew install cscope / apt install cscope)." >&2
fi
