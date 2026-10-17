#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# One-shot 64-bit build: xmake build -> verify every produced binary is a true
# x64 (PE32+ / AMD64) image.
#
#   ./scripts/win64/build-all.sh          incremental build
#   ./scripts/win64/build-all.sh -r       rebuild everything
#
# Outputs: build/xmake/GeneralsMD and build/xmake/Core. Exits non-zero if the
# build fails or any binary is not x64. Run scripts/win64/smoketest.sh after it
# to exercise the Vulkan backend.
# ---------------------------------------------------------------------------
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
cd "$ROOT"

find_tool() {
    local name="$1"; shift
    if command -v "$name" >/dev/null 2>&1; then command -v "$name"; return; fi
    local c
    for c in "$@"; do [ -x "$c" ] && { printf '%s' "$c"; return; }; done
    return 1
}

XMAKE="$(find_tool xmake "/c/Program Files/xmake/xmake.exe" "${LOCALAPPDATA:-}/xmake/xmake.exe")" || {
    echo "[build] ERROR: xmake not found. Install it with: winget install xmake" >&2; exit 1; }
PYTHON="$(find_tool python "${LOCALAPPDATA:-}/Programs/Python/Python315/python.exe" || find_tool python3 || find_tool py)" || {
    echo "[build] ERROR: python not found (needed by verify-pe.py)." >&2; exit 1; }
# cargo (Rust memory library) from the default rustup location.
[ -d "${USERPROFILE:-}/.cargo/bin" ] && export PATH="$(cygpath -u "$USERPROFILE" 2>/dev/null || echo "$USERPROFILE")/.cargo/bin:$PATH"

echo "=============================================================="
echo " OpenCNC (Zero Hour x64) - xmake build"
echo " xmake : $XMAKE"
echo "=============================================================="

"$XMAKE" f -y -p windows -a x64
"$XMAKE" -y "$@"

echo
echo "=== Verifying produced binaries are x64 ==="
mapfile -t BINARIES < <(find build/xmake/GeneralsMD build/xmake/Core -maxdepth 1 -type f \( -name '*.exe' -o -name '*.dll' \) | sort)
if [ "${#BINARIES[@]}" -eq 0 ]; then
    echo "[verify] ERROR: the build produced no .exe/.dll artifacts." >&2
    exit 1
fi
"$PYTHON" "$HERE/verify-pe.py" "${BINARIES[@]}"

echo
echo "=== 64-bit build finished successfully ==="
printf '  %s\n' "${BINARIES[@]}"
