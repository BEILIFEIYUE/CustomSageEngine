#!/usr/bin/env bash
# Runs the Vulkan backend smoke test from the xmake output directory.
# Exits with the test's exit code; needs a Vulkan-capable GPU.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT/build/xmake/EngineCore" || { echo "[smoketest] build/xmake/EngineCore not found - build first" >&2; exit 1; }
./z_vk8_smoketest.exe
