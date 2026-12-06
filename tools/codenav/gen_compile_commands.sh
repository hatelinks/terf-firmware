#!/usr/bin/env bash
# Generate compile_commands.json for clangd/Serena from a local ESP-IDF configure.
# Needs ESP-IDF 5.4.1 (export.sh). Configures only, does not compile.
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
EXPORT_SCRIPT="${ESP_IDF_EXPORT_SCRIPT:-${HOME}/esp/esp-idf/export.sh}"
BOARD="lilygo_t_embed_cc1101"
BUILD_DIR="build_t_embed"
TARGET="esp32s3"

[[ -f "${EXPORT_SCRIPT}" ]] || { echo "IDF export script missing: ${EXPORT_SCRIPT}" >&2; exit 1; }
# shellcheck source=/dev/null
source "${EXPORT_SCRIPT}"
export IDF_TARGET="${TARGET}"

cd "${ROOT}"
idf.py -B "${BUILD_DIR}" "-DFLIPPER_BOARD=${BOARD}" set-target "${TARGET}"
idf.py -B "${BUILD_DIR}" "-DFLIPPER_BOARD=${BOARD}" reconfigure

ln -sf "${BUILD_DIR}/compile_commands.json" compile_commands.json
echo "OK: ${ROOT}/compile_commands.json"
