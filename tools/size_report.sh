#!/usr/bin/env bash
# Writes a Markdown size report for a finished build.
# Usage: tools/size_report.sh <build_dir> [partitions.csv]
# Needs the ESP-IDF Python environment (esp_idf_size); set PYTHON to override.
set -euo pipefail

BUILD_DIR="${1:?build dir}"
PARTS="${2:-partitions.csv}"

BIN="${BUILD_DIR}/furi_esp32.bin"
bin_size=$(stat -c %s "${BIN}")
app_size_hex=$(awk -F, '$1 ~ /^factory/ {gsub(/ /,"",$5); print $5}' "${PARTS}")
app_size=$((app_size_hex))
used_pct=$(awk -v a="${bin_size}" -v b="${app_size}" 'BEGIN {printf "%.1f", 100*a/b}')

echo "## Firmware size"
echo
echo "| Item | Bytes |"
echo "|---|---:|"
echo "| furi_esp32.bin | ${bin_size} |"
echo "| factory partition | ${app_size} |"
echo "| used | ${used_pct}% |"
echo "| free | $((app_size - bin_size)) |"
echo
MAP="${BUILD_DIR}/furi_esp32.map"
PY="${PYTHON:-python}"

echo "### Memory (esp_idf_size)"
echo
echo '```'
"${PY}" -m esp_idf_size "${MAP}"
echo '```'
echo
echo "### Largest archives (flash total, top 20)"
echo
echo '```'
# awk reads all input, so the pipe never breaks under pipefail.
"${PY}" -m esp_idf_size --archives "${MAP}" | awk '/Per-archive/ {f = 1} f && n++ < 22'
echo '```'
