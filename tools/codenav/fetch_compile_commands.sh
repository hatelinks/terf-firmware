#!/usr/bin/env bash
# Download compile_commands.json built by CI and rewrite its paths for this machine.
# Needs: gh (authenticated), ESP-IDF 5.4.1 installed (headers and toolchain).
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
IDF_DIR="${IDF_PATH:-${HOME}/esp/esp-idf}"
ESPRESSIF_DIR="${IDF_TOOLS_PATH:-${HOME}/.espressif}"
REPO="${REPO:-hatelinks/terf-firmware}"
BUILD_DIR="build_t_embed"
TMP="$(mktemp -d)"
trap 'rm -rf "${TMP}"' EXIT

RUN_ID="$(gh run list -R "${REPO}" --workflow compile-commands.yml --status success --limit 1 --json databaseId -q '.[0].databaseId')"
[[ -n "${RUN_ID}" ]] || { echo "No successful compile-commands run found." >&2; exit 1; }
gh run download "${RUN_ID}" -R "${REPO}" -n compile-commands -D "${TMP}"

mkdir -p "${ROOT}/${BUILD_DIR}"
# Portable in-place edit (GNU and BSD sed).
sed -e "s#__REPO__#${ROOT}#g" -e "s#__IDF__#${IDF_DIR}#g" -e "s#__ESPRESSIF__#${ESPRESSIF_DIR}#g" \
    "${TMP}/compile_commands.json" > "${ROOT}/${BUILD_DIR}/compile_commands.json"
rm -rf "${ROOT}/${BUILD_DIR}/config"
cp -R "${TMP}/config" "${ROOT}/${BUILD_DIR}/config"

cd "${ROOT}"
ln -sf "${BUILD_DIR}/compile_commands.json" compile_commands.json
echo "OK: ${ROOT}/compile_commands.json (CI run ${RUN_ID})"
