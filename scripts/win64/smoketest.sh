#!/usr/bin/env bash
# Runs the Vulkan backend smoke test from the xmake output directory (it must sit
# beside d3d8.dll). Exits with the test's exit code; needs a Vulkan-capable GPU.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT/build/xmake/GeneralsMD" || { echo "[smoketest] build/xmake/GeneralsMD not found - build first" >&2; exit 1; }
./z_vk8_smoketest.exe
