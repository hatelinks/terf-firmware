#!/usr/bin/env bash
# Fails if a firmware image or SD package contains jammer code or data.
# Owning a jammer is illegal in Switzerland (since 2018), so none may ship.
#
# Usage: tools/check_no_jammer.sh <file> [<file> ...]
#   .bin/.elf/.fap: printable strings are scanned
#   .zip:           entry names, and the strings of every .fap/.js entry
#
# Matches are case-insensitive on "jam". Known harmless words (names, products)
# are listed in tools/jam_allowlist.txt, one fixed string per line.
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ALLOWLIST="${SCRIPT_DIR}/jam_allowlist.txt"

scan() {
    grep -a -i 'jam' | grep -a -i -v -F -f <(grep -v '^#' "${ALLOWLIST}" | sed '/^$/d') || true
}

status=0
for f in "$@"; do
    case "$f" in
        *.zip)
            hits="$( {
                unzip -Z1 "$f"
                unzip -Z1 "$f" | grep -E '\.(fap|js)$' | while read -r entry; do
                    unzip -p "$f" "$entry" | strings -a
                done
            } | scan)"
            ;;
        *)
            hits="$(strings -a "$f" | scan)"
            ;;
    esac
    if [[ -n "${hits}" ]]; then
        echo "FAIL: jammer strings found in $f:"
        echo "${hits}" | sort -u | head -50
        status=1
    else
        echo "OK: no jammer strings in $f"
    fi
done
exit "${status}"
