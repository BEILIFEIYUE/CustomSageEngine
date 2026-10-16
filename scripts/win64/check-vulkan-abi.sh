#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Vulkan ABI verification for the hand-written declarations
# ---------------------------------------------------------------------------
# GeneralsMD's Vulkan backend does not depend on the Vulkan SDK: the build box
# only has the runtime loader `vulkan-1.dll`.  `vulkan_min.h` therefore declares
# the small API subset the backend uses by hand, and every one of those structs
# is ABI-critical, because the loader and the ICD write them straight into our
# memory.
#
# This script runs three independent checks:
#
#   1. layout_probe  - compile-time measurement of every struct we declare, vs
#                      the documented x64 layout.  Fast, no GPU needed, catches
#                      a field being added/removed/reordered.
#   2. abidiff.py    - parses the authoritative Khronos `vulkan_core.h` and diffs
#                      the member list and field widths of all 40+ structs and
#                      unions against vulkan_min.h.  This is what actually proves
#                      the declarations match the spec; needs the header, which
#                      is downloaded to a cache dir on first run.
#   3. icd_probe     - runs against the real driver: measures the exact number of
#                      bytes vkGetPhysicalDeviceProperties writes (sentinel-fill
#                      technique) and sanity-checks the value at every field
#                      offset.  Catches layout errors the other two cannot see,
#                      e.g. a struct that matches the spec but is read by an ICD
#                      built against a different one.
#
# Usage:  scripts/win64/check-vulkan-abi.sh [--no-icd] [--no-network]
# ---------------------------------------------------------------------------
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"

RUN_ICD=1
ALLOW_NETWORK=1
for arg in "$@"; do
    case "$arg" in
        --no-icd)     RUN_ICD=0 ;;
        --no-network) ALLOW_NETWORK=0 ;;
        -h|--help)    sed -n '2,30p' "$0"; exit 0 ;;
        *) echo "unknown option: $arg" >&2; exit 2 ;;
    esac
done

VULKAN_DIR="$REPO/Core/Libraries/Source/WWVegas/WW3D2/vulkan"
WORK="$REPO/build/vulkan-abi"
# The header cache deliberately lives OUTSIDE $WORK so that wiping the scratch
# dir between runs does not force a re-download.
CACHE="$REPO/build/vulkan-abi-cache"
KHDR="$CACHE/vulkan_core.h"
KHDR_URL="https://raw.githubusercontent.com/KhronosGroup/Vulkan-Headers/main/include/vulkan/vulkan_core.h"

rm -rf "$WORK"
mkdir -p "$WORK" "$CACHE"

FAIL=0
step() { printf '\n\033[1m=== %s ===\033[0m\n' "$1"; }

# ---------------------------------------------------------------------------
# 1. compile-time layout
# ---------------------------------------------------------------------------
step "1/3  compile-time layout probe"

if [ -f "$REPO/scripts/win64/env.sh" ]; then
    # shellcheck disable=SC1091
    . "$REPO/scripts/win64/env.sh"
fi
export MSYS2_ARG_CONV_EXCL="*"

VKDIR_W="$(cygpath -m "$VULKAN_DIR" 2>/dev/null || echo "$VULKAN_DIR")"
WORK_W="$(cygpath -m "$WORK" 2>/dev/null || echo "$WORK")"

cl.exe -nologo -std:c++17 -EHsc -W3 \
    -I "$VKDIR_W" \
    "$(cygpath -m "$HERE/vulkan-abi/layout_probe.cpp" 2>/dev/null || echo "$HERE/vulkan-abi/layout_probe.cpp")" \
    -Fo:"$WORK_W/" -Fe:"$WORK_W/layout_probe.exe" -link -subsystem:console
"$WORK/layout_probe.exe" || FAIL=1

# ---------------------------------------------------------------------------
# 2. field-list diff against the authoritative Khronos header
# ---------------------------------------------------------------------------
step "2/3  field-list diff vs the authoritative Khronos header"

if [ ! -f "$KHDR" ] && [ "$ALLOW_NETWORK" = 1 ]; then
    echo "[abi] downloading vulkan_core.h ..."
    # schannel sometimes drops the connection on this ~1.3 MB file; retry.
    for attempt in 1 2 3 4; do
        if curl -sSL --max-time 120 --retry 2 --retry-delay 2 -o "$KHDR.part" "$KHDR_URL"; then
            # a truncated download would silently weaken the check
            if [ "$(wc -c < "$KHDR.part")" -gt 1000000 ]; then
                mv "$KHDR.part" "$KHDR"; break
            fi
            echo "[abi] download truncated ($(wc -c < "$KHDR.part") bytes), retrying ($attempt)"
        fi
        rm -f "$KHDR.part"
        sleep 2
    done
fi

PY=""
for cand in \
    "$HOME/.workbuddy/binaries/python/versions/"*/python.exe \
    "$(command -v python3 2>/dev/null || true)" \
    "$(command -v python 2>/dev/null || true)"; do
    [ -n "$cand" ] && [ -x "$cand" ] && { PY="$cand"; break; }
done

if [ -z "$PY" ]; then
    echo "[abi] SKIP: no python interpreter found"
elif [ ! -f "$KHDR" ]; then
    echo "[abi] SKIP: $KHDR not available (run without --no-network once to fetch it)"
else
    # python.exe is a native Windows binary: hand it Windows-style paths.
    "$PY" "$(cygpath -m "$HERE/vulkan-abi/abidiff.py")" \
          "$(cygpath -m "$VULKAN_DIR/vulkan_min.h")" \
          "$(cygpath -m "$KHDR")" || FAIL=1
fi

# ---------------------------------------------------------------------------
# 3. runtime check against the real ICD
# ---------------------------------------------------------------------------
if [ "$RUN_ICD" = 1 ]; then
    step "3/3  runtime probe against the real ICD"
    cl.exe -nologo -std:c++17 -EHsc -W3 \
        -I "$VKDIR_W" \
        "$(cygpath -m "$HERE/vulkan-abi/icd_probe.cpp" 2>/dev/null || echo "$HERE/vulkan-abi/icd_probe.cpp")" \
        -Fo:"$WORK_W/" -Fe:"$WORK_W/icd_probe.exe" -link -subsystem:console user32.lib gdi32.lib
    "$WORK/icd_probe.exe" || FAIL=1
else
    step "3/3  runtime probe skipped (--no-icd)"
fi

printf '\n'
if [ "$FAIL" = 0 ]; then
    printf '\033[1;32mVULKAN ABI CHECKS PASSED\033[0m\n'
else
    printf '\033[1;31mVULKAN ABI CHECKS FAILED\033[0m\n'
fi
exit "$FAIL"
