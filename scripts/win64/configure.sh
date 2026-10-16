#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Configure the 64-bit MSVC/Ninja build tree.
#
#   ./configure.sh [build-dir]
#
# Default build dir: build/verify-win64
# Dependencies are resolved from Dependencies/x64-deps (no network needed).
# ---------------------------------------------------------------------------
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=env.sh
. "$HERE/env.sh"

# CMake on Windows prefers drive-letter paths; Git Bash hands out /c/... ones.
win_path() { cygpath -m "$1" 2>/dev/null || printf '%s' "$1"; }

GGC_BUILD_DIR="${1:-$GGC_REPO_ROOT/build/verify-win64}"

# Release strips the most and is the default. Set GGC_BUILD_TYPE=RelWithDebInfo
# when you want PDBs for crash triage (roughly 35% larger binaries).
GGC_BUILD_TYPE="${GGC_BUILD_TYPE:-Release}"

echo "[configure] repo      : ${GGC_REPO_ROOT}"
echo "[configure] build dir : ${GGC_BUILD_DIR}"
echo "[configure] config    : ${GGC_BUILD_TYPE}"
echo "[configure] MSVC      : ${GGC_MSVC_ROOT}"
echo "[configure] SDK       : ${GGC_SDK_ROOT}/${GGC_SDK_VER}"
echo "[configure] ATL/MFC   : ${GGC_ATLMFC}"
echo "[configure] cmake     : ${GGC_CMAKE}"
echo

"$GGC_CMAKE" -G Ninja \
    -S "$(win_path "$GGC_REPO_ROOT")" \
    -B "$(win_path "$GGC_BUILD_DIR")" \
    -DCMAKE_BUILD_TYPE="${GGC_BUILD_TYPE}" \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    -DRTS_BUILD_ZEROHOUR=ON \
    -DRTS_BUILD_ZEROHOUR_TOOLS=ON \
    -DRTS_BUILD_CORE_TOOLS=ON \
    -DRTS_BUILD_OPTION_TESTS=OFF \
    -DRTS_BUILD_OPTION_BENCHMARKS=OFF \
    "$@"
