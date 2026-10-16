# 64-bit (x64) MSVC build scripts

Build scripts for the **Windows x64 port** of GeneralsMD (Zero Hour).

Everything the build needs — the ATL/MFC x64 snapshot, every third-party
source drop, the D3D8 COM stub generator — lives inside the repository, so a
clean checkout builds with **no network access** and no manual toolchain
assembly. The only external prerequisites are Visual Studio Build Tools and
the Windows SDK.

---

## Prerequisites

| Component | Requirement | Notes |
|---|---|---|
| Visual Studio Build Tools | MSVC v143 x64 (`Hostx64\x64`) | C++ workload. The ATL/MFC component is **not** required — it is vendored. |
| Windows SDK | 10.0.x | Any recent 10.0 SDK with `ucrt`/`um`. |
| CMake | ≥ 3.28 | `pip install cmake` is fine. |
| Ninja | any | `pip install ninja`. |
| Python 3 | ≥ 3.8 | Only for the helper scripts (`verify-pe.py`, `gen_dx8stub.py`). |

Everything else is in the repository:

```
Dependencies/x64-toolchain/atlmfc/   ATL + MFC x64, incl. the MBCS (ANSI) import libs
Dependencies/x64-deps/               gamespy, min-dx8-sdk, stb, lzhl, zlib, gtest/gbench
Core/.../WW3D2/vulkan/               Vulkan backend + generated D3D8 stub + D3DX compat
scripts/win64/vulkan-abi/            probes + diff tool for the hand-written Vulkan ABI
```

---

## Quick start

From Git Bash (or any MSYS-style shell):

```bash
# configure + build + verify all binaries are x64
./scripts/win64/build-all.sh
```

That is the whole thing. Default build directory: `build/verify-win64`.

---

## Step by step

```bash
# 1. configure (Ninja, Release, Zero Hour + all tools)
./scripts/win64/configure.sh [build-dir]

# 2. build everything
./scripts/win64/build.sh [build-dir]

# 3. check every produced binary really is PE32+ / AMD64
python scripts/win64/verify-pe.py build/verify-win64/**/*.exe
```

Pass extra CMake arguments after the build dir, e.g. a faster or less
parallel build:

```bash
CMAKE_BUILD_PARALLEL_LEVEL=8 ./scripts/win64/build.sh build/verify-win64
```

---

## Scripts

| Script | Purpose |
|---|---|
| `env.sh` | Locates MSVC / Windows SDK / vendored ATL+MFC / CMake / Ninja and exports `PATH`, `INCLUDE`, `LIB` for an **x64** build. Source it from your own scripts. |
| `configure.sh` | `cmake -G Ninja` configure into a build directory. |
| `build.sh` | `cmake --build` an already-configured tree. |
| `build-all.sh` | configure → build → verify. The canonical "does the port still compile?" check. |
| `verify-pe.py` | Parses PE headers and fails if any file is not `PE32+` / `AMD64`. |
| `fetch-atlmfc-x64.py` | Re-downloads and merges the ATL/MFC x64 packages from the official VS channel (only needed if the vendored snapshot is lost). |
| `gen_dx8stub.py` | Regenerates `vulkan_d3d8_stub.{h,cpp}` from `d3d8.h`. Maintenance tool — the output is checked in. |
| `check-vulkan-abi.sh` | Verifies the hand-written Vulkan declarations in `vulkan_min.h` against the ABI, three independent ways. See "Vulkan backend" below. |

### Overriding toolchain locations

`env.sh` auto-detects `C:\BuildTools` and the standard VS install roots, but
every path can be pinned explicitly:

```bash
export GGC_MSVC_ROOT="C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Tools/MSVC/14.44.35207"
export GGC_SDK_ROOT="C:/Program Files (x86)/Windows Kits/10"
export GGC_SDK_VER="10.0.26100.0"
export GGC_CMAKE="C:/path/to/cmake.exe"
export GGC_PYTHON="C:/path/to/python.exe"
```

---

## Build outputs

All targets are produced inside the build directory and are true x64 images.
Sizes below are for the default `Release` configuration:

| Artifact | Target | Size | Notes |
|---|---|---|---|
| `GeneralsMD/generalszh.exe` | `z_generals` | 7.2 MB | The game |
| `GeneralsMD/WorldBuilderZH.exe` | `z_worldbuilder` | 7.2 MB | MFC map editor |
| `GeneralsMD/guiedit.exe` | `z_guiedit` | 4.1 MB | GUI editor |
| `GeneralsMD/W3DViewZH.exe` | `z_w3dview` | 1.9 MB | MFC model viewer |
| `GeneralsMD/mapcachebuilder.exe` | `z_mapcachebuilder` | 5.5 MB | Map cache builder |
| `GeneralsMD/wdump.exe` | `z_wdump` | 181 KB | MFC W3D dumper |
| `GeneralsMD/imagepacker.exe` | `z_imagepacker` | 120 KB | Texture atlas packer |
| `Core/ParticleEditor.dll` | `core_particleeditor` | 116 KB | MFC DLL |
| `Core/DebugWindow.dll` | `core_debugwindow` | 37 KB | MFC DLL |
| `GeneralsMD/d3d8.dll` | `z_d3d8_shim` | 42 KB | D3D8→Vulkan forwarder. **MSVC only.** |
| `GeneralsMD/z_vk8_smoketest.exe` | `z_vk8_smoketest` | 37 KB | Vulkan end-to-end smoke test. **MSVC only.** |

Building as `RelWithDebInfo` instead adds debug info and roughly 35% to each
binary (e.g. `generalszh.exe` becomes ~9.9 MB):

```bash
GGC_BUILD_TYPE=RelWithDebInfo ./scripts/win64/build-all.sh build/verify-win64-debug
```

---

## Vulkan backend

The renderer talks to Vulkan, not to Direct3D 8, but **without changing a line
of `ww3d2/`**. Three pieces make that work:

1. **`d3d8.dll` (`z_d3d8_shim`, output in `GeneralsMD/`)**
   `DX8Wrapper::Init()` does `LoadLibrary("D3D8.DLL")` +
   `GetProcAddress("Direct3DCreate8")`, and 64-bit Windows has **no x64
   `d3d8.dll`** (the one in SysWOW64 is 32-bit), so that call would fail before
   the backend is ever consulted. Windows searches the application directory
   first for non-KnownDLL names, so dropping this forwarder next to the exe makes
   the backend reachable without patching the engine. `Direct3DCreate8` is
   exported undecorated via `__pragma(comment(linker, "/export:..."))`, because
   `d3d8.h` declares the symbol without `dllexport`.

2. **`vk8_core.cpp`** — real Vulkan bring-up: loader → instance → Win32 surface
   → physical device (discrete GPU preferred) → logical device + queue →
   swapchain → render pass → framebuffers → command buffers → acquire/clear/
   submit/present, with resize and swapchain-recreate handling. Everything is
   resolved at runtime through `vkGetInstanceProcAddr` /
   `vkGetDeviceProcAddr`, so **no Vulkan SDK and no `vulkan-1.lib`** are needed
   to build.

3. **`vulkan_min.h`** — the API subset, declared by hand for the same reason.
   These structs are ABI-critical: the loader and the ICD write them straight
   into our memory.

### Verifying the hand-written declarations

```bash
./scripts/win64/check-vulkan-abi.sh              # all three checks
./scripts/win64/check-vulkan-abi.sh --no-icd     # skip the GPU-dependent one
```

| Check | What it proves | Needs |
|---|---|---|
| `vulkan-abi/layout_probe.cpp` | `sizeof`/`offsetof` match the documented x64 layout (same numbers are `static_assert`ed in `vulkan_min.h`) | nothing |
| `vulkan-abi/abidiff.py` | Member order, field widths and struct-vs-union for all 43 declarations match the authoritative Khronos `vulkan_core.h` | the header (downloaded to `build/vulkan-abi-cache/` on first run) |
| `vulkan-abi/icd_probe.cpp` | Against the **real driver**: how many bytes `vkGetPhysicalDeviceProperties` actually writes, and whether each field lands on a plausible value | a Vulkan-capable GPU |

**This matters more than it looks.** A missing 4-byte field in
`VkPhysicalDeviceLimits` made `VkPhysicalDeviceProperties` 8 bytes short of the
driver's 824, so the ICD wrote past the end of the struct, smashed the `/GS`
stack cookie, and killed startup with `STATUS_STACK_BUFFER_OVERRUN`
(`0xC0000409`). Every field we happened to read still looked correct, and
zero-filling the buffer could not reveal it — trailing fields are legitimately
zero. Only measuring the write extent with a sentinel-filled buffer exposed it.
`static_assert`s now pin the layout, and `ValidateLimits()` in `vk8_core.cpp`
re-checks the values at runtime (`limits layout: verified` in the diagnostics).

### Running the smoke test

```bash
cd build/verify-win64/GeneralsMD && ./z_vk8_smoketest.exe
```

Phase 0 checks the D3DX compatibility math headlessly (matrix inverse, FVF vertex
sizes). Phase 1 drives `vk8_core` directly for 60 frames; Phase 2 does exactly what the
game does (`LoadLibraryW(L"D3D8.DLL")` → `Direct3DCreate8` → `CreateDevice` →
60× `BeginScene`/`Clear`/`EndScene`/`Present`). All phases must print `[PASS]` and the
process must exit 0. Set `VK8_TRACE_STDERR=1` to stream the bring-up log live.

---

## How offline dependencies work

`cmake/offline-deps.cmake` runs right after `include(FetchContent)` and points
`FETCHCONTENT_SOURCE_DIR_<NAME>` at `Dependencies/x64-deps/<name>`, so
`FetchContent_MakeAvailable` consumes the vendored snapshot instead of cloning
from github.com.

`lzhl` and `zlib` need special handling: they call
`FetchContent_Populate(... SOURCE_DIR ...)`, which bypasses the
`FETCHCONTENT_SOURCE_DIR_*` override, so `cmake/lzhl.cmake` and
`cmake/zlib.cmake` probe for the vendored tree themselves before falling back
to a git clone.

To force a network fetch (e.g. to refresh a snapshot):

```bash
./scripts/win64/configure.sh build/fresh -DRTS_OFFLINE_DEPS=OFF
```

---

## Why is there a vendored ATL/MFC?

Two separate problems make the MFC tools (WorldBuilder, W3DView, wdump,
ParticleEditor, DebugWindow) un-linkable out of the box:

1. Build Tools does not install ATL/MFC unless explicitly selected.
2. Even with the ATL/MFC component installed, **vs2022 no longer ships the MBCS
   (ANSI) MFC import libraries**. `afx.h` links `mfc140.lib` when
   `_AFXDLL && !_UNICODE`, and that file is simply absent — only the Unicode
   `mfc140u.lib` is present.

Switching those targets to `_UNICODE` is **not** a valid workaround for this
codebase: `WWLib/wwstring.h`'s `StringClass` declares both `TCHAR*` and
`WCHAR*` overloads, which collapse into redefinitions when
`TCHAR == WCHAR`, and the class is linked by both the game (non-Unicode) and
the tools — compiling it under two different `TCHAR` meanings is an ODR/ABI
violation.

So the MBCS packages are vendored. See
`Dependencies/x64-toolchain/README.md`, and
`scripts/win64/fetch-atlmfc-x64.py` to rebuild the snapshot.

---

## Troubleshooting

**`MSVC x64 toolchain not found`** — install the C++ workload in VS Build
Tools, or set `GGC_MSVC_ROOT`.

**`cannot open file 'mfc140.lib'`** — the vendored ATL/MFC snapshot is
incomplete. Re-run `python scripts/win64/fetch-atlmfc-x64.py`.

**`cmake`/`ninja`/`cl` not found after sourcing `env.sh`** — do not pipe the
`source` command (`. scripts/win64/env.sh | head` runs it in a sub-shell, so
`PATH` never reaches your shell).

**Configure tries to clone from github** — `Dependencies/x64-deps/` is
missing or `RTS_OFFLINE_DEPS` was turned off.

**`check-vulkan-abi.sh` says the Khronos header is unavailable** — check 2 needs
`vulkan_core.h`, downloaded once into `build/vulkan-abi-cache/`. On a machine
with no network, either copy that file in from elsewhere or run with
`--no-icd`/accept the skip; checks 1 and 3 still run and are the ones that catch
a layout that the driver disagrees with.

**`check-vulkan-abi.sh` downloads fail with `schannel: server closed abruptly`**
— raw.githubusercontent.com is flaky here. The script retries and rejects
truncated downloads; if it gives up, fetch the file with any other tool and drop
it at `build/vulkan-abi-cache/vulkan_core.h`.
