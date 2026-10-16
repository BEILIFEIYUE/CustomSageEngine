#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Build the 64-bit target tree produced by configure.sh.
#
#   ./build.sh [build-dir] [-- <extra cmake --build args>]
#
# Default build dir: build/verify-win64
# ---------------------------------------------------------------------------
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=env.sh
. "$HERE/env.sh"

win_path() { cygpath -m "$1" 2>/dev/null || printf '%s' "$1"; }

GGC_BUILD_DIR="${1:-$GGC_REPO_ROOT/build/verify-win64}"
shift || true
[ "${1:-}" = "--" ] && shift || true

if [ ! -f "$GGC_BUILD_DIR/build.ninja" ] && [ ! -f "$GGC_BUILD_DIR/CMakeCache.txt" ]; then
    echo "[build] ERROR: '$GGC_BUILD_DIR' is not configured. Run configure.sh first." >&2
    exit 1
fi

echo "[build] build dir : ${GGC_BUILD_DIR}"
echo "[build] jobs      : ${CMAKE_BUILD_PARALLEL_LEVEL}"
echo

"$GGC_CMAKE" --build "$(win_path "$GGC_BUILD_DIR")" --parallel "$@"
