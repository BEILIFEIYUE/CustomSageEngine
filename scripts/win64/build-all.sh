#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# One-shot 64-bit build:  configure -> build -> verify every produced binary
# is a true x64 (PE32+ / AMD64) image.
#
#   ./build-all.sh [build-dir]
#
# Default build dir: build/verify-win64
#
# This is the canonical "does the 64-bit port still compile?" check.
# ---------------------------------------------------------------------------
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

GGC_BUILD_DIR="${1:-$(cd "$HERE/../.." && pwd)/build/verify-win64}"

echo "=============================================================="
echo " GeneralsMD (Zero Hour) - 64-bit build"
echo " build dir: ${GGC_BUILD_DIR}"
echo "=============================================================="
echo

"$HERE/configure.sh" "$GGC_BUILD_DIR"
echo
"$HERE/build.sh" "$GGC_BUILD_DIR"

# --- verify every binary that came out of the build ------------------------
echo
echo "=== Verifying produced binaries are x64 ==="

mapfile -t GGC_BINARIES < <(
    find "$GGC_BUILD_DIR" \
        -path '*_deps*' -prune -o \
        -path '*CMakeFiles*' -prune -o \
        -type f \( -name '*.exe' -o -name '*.dll' \) -print \
    | sort
)

if [ "${#GGC_BINARIES[@]}" -eq 0 ]; then
    echo "[verify] ERROR: the build produced no .exe/.dll artifacts." >&2
    exit 1
fi

# shellcheck source=env.sh
. "$HERE/env.sh"

"$GGC_PYTHON" "$HERE/verify-pe.py" "${GGC_BINARIES[@]}"

echo
echo "=== 64-bit build finished successfully ==="
printf '  %s\n' "${GGC_BINARIES[@]}"
