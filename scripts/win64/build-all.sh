#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# One-shot 64-bit build: xmake build -> verify every produced binary is a true
# x64 (PE32+ / AMD64) image.
#
#   ./scripts/win64/build-all.sh          incremental build (memory-capped jobs)
#   ./scripts/win64/build-all.sh -r       rebuild everything
#   CSE_BUILD_JOBS=4 ./scripts/win64/build-all.sh   explicit job limit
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

calc_safe_jobs() {
    if [[ "${CSE_BUILD_JOBS:-}" =~ ^[1-9][0-9]*$ ]]; then
        printf '%s' "$CSE_BUILD_JOBS"
        return
    fi
    local cpus=4 cpu_jobs=4 mem_kb=0 mem_jobs=6 jobs=4
    if command -v nproc >/dev/null 2>&1; then
        cpus="$(nproc 2>/dev/null || echo 4)"
    fi
    cpu_jobs=$(( cpus / 2 ))
    (( cpu_jobs < 2 )) && cpu_jobs=2
    (( cpu_jobs > 6 )) && cpu_jobs=6
    if [[ -r /proc/meminfo ]]; then
        mem_kb="$(awk '/^MemAvailable:/ {print $2; found=1; exit} /^MemFree:/ {free=$2} END {if (!found && free) print free}' /proc/meminfo)"
        if [[ "${mem_kb:-0}" =~ ^[0-9]+$ ]] && (( mem_kb > 0 )); then
            # Reserve 4 GiB for Windows/IDE/desktop and budget 3 GiB per parallel MSVC cl/link job.
            if (( mem_kb > 4194304 )); then
                mem_jobs=$(( (mem_kb - 4194304) / 3145728 ))
            else
                mem_jobs=1
            fi
            (( mem_jobs < 1 )) && mem_jobs=1
        fi
    fi
    jobs=$cpu_jobs
    (( mem_jobs < jobs )) && jobs=$mem_jobs
    printf '%s' "$jobs"
}

HAS_USER_JOBS=0
for arg in "$@"; do
    case "$arg" in
        -j|-j[0-9]*|--jobs|--jobs=*) HAS_USER_JOBS=1; break ;;
    esac
done
JOBS="$(calc_safe_jobs)"

echo "=============================================================="
echo " CustomSageEngine (Zero Hour x64) - xmake build"
echo " xmake : $XMAKE"
if (( HAS_USER_JOBS == 0 )); then
    echo " jobs  : $JOBS (memory-safe cap; override with CSE_BUILD_JOBS=N or -j N)"
fi
echo "=============================================================="

"$XMAKE" f -y -p windows -a x64
if (( HAS_USER_JOBS == 0 )); then
    "$XMAKE" -y -j "$JOBS" "$@"
else
    "$XMAKE" -y "$@"
fi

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
