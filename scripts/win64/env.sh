#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# GeneralsMD (Zero Hour) 64-bit MSVC build environment
# ---------------------------------------------------------------------------
# Source this file from the other scripts in this directory:
#
#     . "$(dirname "$0")/env.sh"
#
# It locates the MSVC x64 toolchain, the Windows SDK and the vendored ATL/MFC
# x64 snapshot, then exports PATH / INCLUDE / LIB so that `cl`, `link`, `rc`
# and `cmake` all target x64.
#
# Everything the build needs lives inside the repository except the MSVC
# compiler and the Windows SDK themselves, so a clean checkout is buildable
# with nothing more than Visual Studio Build Tools installed.
#
# Overridable inputs:
#   GGC_MSVC_ROOT   e.g. C:/BuildTools/VC/Tools/MSVC/14.44.35207
#   GGC_SDK_ROOT    e.g. C:/Program Files (x86)/Windows Kits/10
#   GGC_SDK_VER     e.g. 10.0.26100.0
#   GGC_CMAKE       path to cmake.exe (defaults to `cmake` on PATH)
# ---------------------------------------------------------------------------

# --- repository layout -----------------------------------------------------
GGC_REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
export GGC_REPO_ROOT

GGC_ATLMFC="${GGC_REPO_ROOT}/Dependencies/x64-toolchain/atlmfc"
export GGC_ATLMFC

# --- helper: pick the highest version-looking directory --------------------
_ggc_pick_latest() {
    # $@ = candidate directories (globs already expanded)
    local best="" best_key=""
    local d key
    for d in "$@"; do
        [ -d "$d" ] || continue
        key="$(basename "$d")"
        # sort -V style comparison via printf + sort, keeps it dependency-free
        if [ -z "$best_key" ]; then
            best="$d"; best_key="$key"
        else
            local winner
            winner="$(printf '%s\n%s\n' "$best_key" "$key" | sort -V | tail -1)"
            if [ "$winner" = "$key" ]; then best="$d"; best_key="$key"; fi
        fi
    done
    [ -n "$best" ] && printf '%s' "$best"
}

# --- locate the MSVC x64 toolchain ----------------------------------------
if [ -z "${GGC_MSVC_ROOT:-}" ]; then
    GGC_MSVC_ROOT="$(_ggc_pick_latest \
        "C:/BuildTools/VC/Tools/MSVC"/* \
        "C:/Program Files/Microsoft Visual Studio"/*/*/VC/Tools/MSVC/* \
        "C:/Program Files (x86)/Microsoft Visual Studio"/*/*/VC/Tools/MSVC/*)"
fi

if [ -z "${GGC_MSVC_ROOT:-}" ] || [ ! -d "${GGC_MSVC_ROOT}/bin/Hostx64/x64" ]; then
    echo "[env] ERROR: MSVC x64 toolchain not found." >&2
    echo "      Install 'Visual Studio Build Tools' with the C++ workload, or set GGC_MSVC_ROOT." >&2
    return 1 2>/dev/null || exit 1
fi
export GGC_MSVC_ROOT

# --- locate the Windows SDK ------------------------------------------------
if [ -z "${GGC_SDK_ROOT:-}" ]; then
    GGC_SDK_ROOT="$(_ggc_pick_latest "C:/Program Files (x86)/Windows Kits/10")"
fi
if [ -z "${GGC_SDK_ROOT:-}" ] || [ ! -d "${GGC_SDK_ROOT}/Include" ]; then
    echo "[env] ERROR: Windows 10/11 SDK not found." >&2
    echo "      Install the Windows SDK, or set GGC_SDK_ROOT." >&2
    return 1 2>/dev/null || exit 1
fi
export GGC_SDK_ROOT

if [ -z "${GGC_SDK_VER:-}" ]; then
    GGC_SDK_VER="$(_ggc_pick_latest "${GGC_SDK_ROOT}/Include/10.0."*)"
    GGC_SDK_VER="$(basename "${GGC_SDK_VER:-}")"
fi
if [ -z "${GGC_SDK_VER:-}" ] || [ ! -d "${GGC_SDK_ROOT}/Include/${GGC_SDK_VER}/um" ]; then
    echo "[env] ERROR: no usable Windows SDK version under ${GGC_SDK_ROOT}/Include." >&2
    return 1 2>/dev/null || exit 1
fi
export GGC_SDK_VER

# --- verify the vendored ATL/MFC x64 snapshot ------------------------------
if [ ! -f "${GGC_ATLMFC}/include/afx.h" ] || [ ! -f "${GGC_ATLMFC}/lib/x64/mfc140.lib" ]; then
    echo "[env] ERROR: vendored ATL/MFC x64 snapshot is incomplete:" >&2
    echo "      ${GGC_ATLMFC}" >&2
    echo "      See Dependencies/x64-toolchain/README.md for how to restore it." >&2
    return 1 2>/dev/null || exit 1
fi

# --- cmake -----------------------------------------------------------------
# Prefer an explicit override, then PATH, then the WorkBuddy managed venv.
_ggc_cmake_env="C:/Users/$USERNAME/.workbuddy/binaries/python/envs/default/Scripts"
if [ -n "${GGC_CMAKE:-}" ]; then
    export GGC_CMAKE
elif command -v cmake >/dev/null 2>&1; then
    GGC_CMAKE="$(command -v cmake)"
    export GGC_CMAKE
elif [ -x "${_ggc_cmake_env}/cmake.exe" ]; then
    GGC_CMAKE="${_ggc_cmake_env}/cmake.exe"
    export GGC_CMAKE
else
    echo "[env] ERROR: cmake not found. Install it (pip install cmake) or set GGC_CMAKE." >&2
    return 1 2>/dev/null || exit 1
fi

if ! command -v ninja >/dev/null 2>&1 && [ ! -x "${_ggc_cmake_env}/ninja.exe" ]; then
    echo "[env] ERROR: ninja not found. Install it (pip install ninja)." >&2
    return 1 2>/dev/null || exit 1
fi

# --- python (for the helper scripts) ---------------------------------------
if [ -n "${GGC_PYTHON:-}" ]; then
    export GGC_PYTHON
elif command -v python >/dev/null 2>&1; then
    GGC_PYTHON="$(command -v python)"
    export GGC_PYTHON
elif [ -x "/c/Users/$USERNAME/.workbuddy/binaries/python/versions/3.13.12/python.exe" ]; then
    GGC_PYTHON="/c/Users/$USERNAME/.workbuddy/binaries/python/versions/3.13.12/python.exe"
    export GGC_PYTHON
elif command -v python3 >/dev/null 2>&1; then
    GGC_PYTHON="$(command -v python3)"
    export GGC_PYTHON
else
    echo "[env] WARNING: no python found; verify-pe.py will not run." >&2
    GGC_PYTHON=""
    export GGC_PYTHON
fi

# --- x64 environment -------------------------------------------------------
# PATH must hold MSYS/POSIX paths (/c/...) or Git Bash will not find the tools;
# INCLUDE/LIB must hold Windows paths (C:/...) because cl.exe consumes them.
# GGC_REPO_ROOT comes from `pwd` and is therefore POSIX-shaped, so anything
# derived from it has to be converted before it goes into INCLUDE/LIB.
_ggc_to_posix() { cygpath -u "$1" 2>/dev/null || printf '%s' "$1"; }
_ggc_to_win()   { cygpath -m "$1" 2>/dev/null || printf '%s' "$1"; }

export PATH="$(_ggc_to_posix "$_ggc_cmake_env"):$(_ggc_to_posix "/c/Users/$USERNAME/.workbuddy/binaries/python/versions/3.13.12"):$(_ggc_to_posix "$GGC_MSVC_ROOT")/bin/Hostx64/x64:$(_ggc_to_posix "$GGC_SDK_ROOT")/bin/${GGC_SDK_VER}/x64:${PATH}"

export INCLUDE="${GGC_MSVC_ROOT}/include;$(_ggc_to_win "$GGC_ATLMFC")/include;${GGC_SDK_ROOT}/Include/${GGC_SDK_VER}/ucrt;${GGC_SDK_ROOT}/Include/${GGC_SDK_VER}/um;${GGC_SDK_ROOT}/Include/${GGC_SDK_VER}/shared;${GGC_SDK_ROOT}/Include/${GGC_SDK_VER}/winrt"
export LIB="${GGC_MSVC_ROOT}/lib/x64;$(_ggc_to_win "$GGC_ATLMFC")/lib/x64;${GGC_SDK_ROOT}/Lib/${GGC_SDK_VER}/ucrt/x64;${GGC_SDK_ROOT}/Lib/${GGC_SDK_VER}/um/x64"
export CC=cl
export CXX=cl

# Keep parallel jobs sane unless the caller asks for more.
export CMAKE_BUILD_PARALLEL_LEVEL="${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
