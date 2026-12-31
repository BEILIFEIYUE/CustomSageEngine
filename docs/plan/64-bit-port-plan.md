# GeneralsMD (Zero Hour) 64-Bit Port Plan

> **Scope:** this workspace (the `Generals/` tree has been removed — pure Zero Hour).
> **Goal:** take the current **32-bit (x86)** source and make it **compile and run** as a
> 64-bit (x64) Windows program.
> **Important premise:** this repository is a **reverse-engineered reconstruction of the
> 32-bit retail build**. Struct layouts, `sizeof` values, and pointer-as-integer idioms were
> all derived from the 32-bit binary. The 64-bit version **will not be binary-compatible with
> the retail exe, its save games, or its network data** — it is a behaviour-aligned
> **reimplementation**, not a recompilation of the original.

---

## 0. Executive summary (conclusions first)

- **32-bit does not mean "cannot run".** A 32-bit program runs natively on 64-bit Windows
  through WOW64. The earlier build failures were caused by a minimal VS install missing
  ATL/MFC plus network policy — **nothing to do with being 32-bit**. The 32-bit build already
  produces `customsageengine.exe`; only the MFC import libraries were missing.
- **Moving to 64-bit is a large port, not a configuration flip.** Measured hard thresholds
  (all real data from this repository):
  - Inline x86 assembly: **96 sites / 21 files** (MSVC x64 does not support `__asm` at all).
  - Pointer truncation via `(DWORD)` / `(int)` casts on pointers: static scan **83 sites /
    33 files**; a real x64 build measured **`C4311` (pointer → narrower type) 335 sites / 84
    files + `C4312` (narrower type → pointer) 360 sites / 81 files — 695 total** (the compiler
    is the more complete source of truth and includes legal-but-suspicious conversions; the
    ones that genuinely truncate will corrupt pointers under 64-bit).
  - **DirectX 8/9 have been removed entirely.** Per the final decision, there is no DX9
    translation layer. Instead we **keep the D3D8 type headers and replace the d3d8 runtime
    with generated D3D8 COM interface stubs backed by a real Vulkan backend**. The renderer
    (`ww3d2/*`) compiles and links **without a single line changed**; `Direct3DCreate8` is
    exported by our own `d3d8.dll` forwarder and returns a stub object, and Vulkan is loaded
    dynamically through `vulkan-1.dll` (no Vulkan SDK needed at build time). **This path
    already produces real frames** (60-frame end-to-end smoke test passes — see Phase 5).
    Original DX8 footprint: **163 files** reference DX8, **78** of them inside WW3D2.
  - 3 DLLs cannot be loaded by a 64-bit process: `BrowserEngine.dll`, `wolapi.dll`,
    `woldbg.dll`.
  - Miles and Bink are runtime `LoadLibrary` middleware and need 64-bit builds.
- **Realistic effort:** for one person who knows this codebase, Phases 2–6 together are counted
  in **months**. The DX8 replacement and `BrowserEngine.dll` are the two largest unknowns.

---

## 0.5 Current status (updated 2026-10-16)

> **Update — M2 rendering features (2026-10-16, evening).** Textures (A8R8G8B8,
> X8R8G8B8, R8G8B8, the 16-bit formats, L8/A8/A8L8/A4L4, DXT1-5) with
> `LockRect`, surfaces, `UpdateTexture`, `CopyRects`, `D3DXLoadSurfaceFromSurface`
> and `D3DXFilterTexture`; the D3D8 texture-stage combiner in a fixed-function
> uber-shader; texture factor; alpha blending; alpha test; a depth/stencil
> buffer with depth test, stencil and depth bias; rectangle clears. The Vulkan
> code is split into `vk8_core.cpp` / `vk8_draw.cpp` / `vk8_texture.cpp`. Caps
> now report what is really implemented (fixed function only, 4 texture stages,
> no cube/volume textures, no render-target textures), so the engine picks its
> fallbacks. The stub generator reports 105 of 250 methods with real behaviour.
> Smoke-test Phase 4 checks all of it pixel by pixel. Next: run `customsageengine.exe`
> against the game data, then lighting, fog and render-to-texture.

> **Update — M1 "first triangle" done (2026-10-16, afternoon).** The backend now
> draws. `vulkan_d3d8_draw.cpp` implements real vertex/index buffers (`Lock`/
> `Unlock`, `GetDesc`), the device state the draw path needs (stream source,
> indices, FVF, transforms, render states, viewport) and all four draw calls
> (`DrawPrimitive`, `DrawIndexedPrimitive` and both `UP` variants). `vk8_core`
> records them: lazily opened frames, a per-frame upload ring, a pipeline cache
> keyed by vertex layout / topology / cull mode, and SPIR-V shaders (GLSL under
> `vulkan/shaders/`, compiled by `scripts/win64/gen_shaders.py` into the
> checked-in `vk8_shaders_spv.h`). Supported so far: position (XYZ, XYZRHW,
> XYZBn) and diffuse colour, all primitive types, cull mode, viewport.
> Textures, lighting, blending, depth and render-target switching are next (M2).
>
> **Vulkan declarations changed.** `vulkan_min.h` (hand-written) is replaced by
> the official Khronos headers, vendored in `Dependencies/x64-deps/vulkan-headers/`
> and included through `vk8_vulkan.h` with `VK_NO_PROTOTYPES` — still no SDK
> needed to build. The draw path needs dozens of additional structs, and the
> hand-written approach is what caused the `maxViewports` stack-overflow crash
> described below; `check-vulkan-abi.sh` and `scripts/win64/vulkan-abi/` were
> removed with it. Switching immediately exposed a latent bug: the swapchain's
> `compositeAlpha` could be given a whole bitmask instead of a single bit.
>
> **Verification.** `z_vk8_smoketest` gained Phase 3: it draws through the D3D8
> interface, captures the presented frame, checks colour, orientation, culling
> and D3D8's integer pixel-centre rule pixel by pixel, and saves the frame as
> `vk8_smoketest_phase3.bmp`. The stub generator now reports 80 of 250 methods
> with real behaviour (was 55). The sections below describe the state before
> this update.

**All 9 original build targets now compile and link under x64, and every artifact is genuine
x64 `PE32+` (Machine `0x8664`), reproduced from an empty directory (see §9). Adding the Vulkan
forwarder and smoke test brings the total to 11 artifacts:**

| Artifact | Size¹ | Notes |
|---|---|---|
| `GeneralsMD/customsageengine.exe` | 9.9 MB | Main game |
| `GeneralsMD/WorldBuilder.exe` | 11.0 MB | Map editor (MFC) |
| `GeneralsMD/guiedit.exe` | 9.9 MB | GUI editor |
| `GeneralsMD/W3DView.exe` | 2.7 MB | Model viewer (MFC) |
| `GeneralsMD/mapcachebuilder.exe` | 9.7 MB | Map cache builder |
| `GeneralsMD/wdump.exe` | 212 KB | W3D dumper (MFC) |
| `GeneralsMD/imagepacker.exe` | 307 KB | Texture atlas packer |
| `Core/ParticleEditor.dll` | 182 KB | Particle editor (MFC, DLL) |
| `Core/DebugWindow.dll` | 86 KB | Debug window (MFC, DLL) |
| `GeneralsMD/d3d8.dll` | 42 KB | **D3D8 → Vulkan forwarder** (exports `Direct3DCreate8`; placed next to the exe to make the backend reachable at runtime) |
| `GeneralsMD/z_vk8_smoketest.exe` | 37 KB | **Vulkan end-to-end smoke test** (Phase 0 D3DX-math checks + two 60-frame phases, exit code 0) |

¹ `RelWithDebInfo` figures. The default script builds `Release`, which gives
`customsageengine.exe` = 7.2 MB (the import table is byte-identical to the `RelWithDebInfo` build;
only debug info differs).

### Key conclusion: the Vulkan backend produces real frames; it is no longer a no-op stub

`z_vk8_smoketest.exe` passes every phase (exit code 0), measured on this machine with an Intel
UHD + NVIDIA RTX 3060 Laptop (Vulkan 1.4.341):

- **Phase 0** (added by the same-day post-deployment review) runs 27 headless D3DX-math checks:
  matrix-inverse round-trips (including the column-pivot regression cases), determinants,
  singular/NULL contracts, and FVF vertex sizes for the FVFs the engine creates.
- **Phase 1** drives `vk8_core` directly: 60 frames of acquire → clear → submit → present,
  with **0 acquire failures and 0 swapchain recreations**.
- **Phase 2** follows the game's exact path: `LoadLibraryW(L"D3D8.DLL")` →
  `GetProcAddress("Direct3DCreate8")` → `CreateDevice` → 60 ×
  (`BeginScene` / `Clear` / `EndScene` / `Present`), where every frame genuinely reaches Vulkan.

`scripts/win64/check-vulkan-abi.sh` is fully green on all three checks: compile-time layout
assertions, field-by-field diff against the authoritative Khronos `vulkan_core.h`
(43 hand-written structs/unions, **0 mismatches**), and a measurement of how many bytes
`vkGetPhysicalDeviceProperties` actually writes against the real driver (**824 == 824**,
exact match).

A same-day **post-deployment review** then found and fixed three latent defects (see
`docs/changes/CHANGES-2026-10-16.md` §D5): `D3DXMatrixInverse` never replayed the column swaps of its
full-pivot elimination — a wrong inverse for any view matrix whose pivot needs a column swap,
with **20 engine call sites** (`TerrainTex.cpp`, `W3DShaderManager.cpp`, `W3DWater.cpp`);
`D3DXGetFVFVertexSize` under-counted XYZBn blend weights by one (latent — no engine FVF uses
blends); and the two default-level `C4311` truncations in `wbview3d.cpp`. The smoke test gained
**Phase 0** (27 regression checks) and re-verification is green: incremental build 14/14 exit 0
with zero warnings, 11/11 artifacts `PE32+ / AMD64`, smoke test ALL CHECKS PASSED.

Three further robustness items from the same review were then closed in a second small batch
(§D5.5): `VK8_Init` now runs `VK8_Shutdown()` on **any** failed bring-up (normal error return or
caught fault), `VK8_Shutdown` null-guards every destroy call so it is always safe to invoke, and
the adapter display mode reports the **real** desktop refresh rate via `EnumDisplaySettings`
(`1920x1080 @165Hz` on this host, previously a constant 60). Re-verified: 13/13-step rebuild
exit 0 zero warnings, 11/11 `PE32+`, smoke test ALL CHECKS PASSED.

A third same-day pass (§D6 of the change log) swept the tree for hard-wired 32-bit code on
request. **25 pointer-truncation sites in the three actively built tools were fixed** (W3DView
`AssetInfo.h` / `DataTreeView.cpp` / `ColorBar.{h,cpp}` / `SphereColorPropPage.cpp` /
`TextureMgrDialog.cpp`; wdump `wdtview.cpp`; GUIEdit `Properties.cpp`) — each was a heap pointer
round-tripped through `(DWORD)` / `(ULONG)` / `(long)` storage, latent under ASLR; all widened to
`DWORD_PTR` / `LPARAM`, plus 4 explicit-cast C4311/C4312 cleanups. The deliberately-32-bit files
(VC6 docker pipeline, `CMakePresets.json`, i686 toolchain, dead `__asm` guards, comment-dead code)
were verified correct as-is and should not be changed. Re-verified: 27/27 + 4/4 incremental
rebuild exit 0, 11/11 `PE32+ / AMD64`, smoke test ALL CHECKS PASSED.

Still outstanding: real geometry submission and `ID3DXFont::DrawText` rasterisation
(currently each frame only clears + presents), plus 195 D3D8 methods that remain no-op.
See Phase 5; the recommended next step (E8 in the change log) is unchanged — a "draw one
triangle" smoke phase that exercises state → buffer → SPIR-V → `vkCmdDraw` end to end.

### Key conclusion: the MFC tools must be built ANSI, not Unicode

Three MFC tools (WorldBuilder / W3DView / wdump) and two MFC DLLs previously failed to link.
Root cause: **VS2022 no longer ships the MFC MBCS (ANSI) libraries with its main workload**, so
the `mfc140.lib` that `afx.h` auto-links is missing.

A `_UNICODE` workaround was attempted (switching to `mfc140u.lib`) and **was rejected**, because
it conflicts with the shared engine library: `WWLib/wwstring.h`'s `StringClass` declares both
`TCHAR*` and `WCHAR*` overloads, and under `_UNICODE` (`TCHAR == WCHAR == wchar_t`) that is a
redefinition. Worse, the class is linked by both the main game (no `_UNICODE`) and the tools, so
compiling it under different `TCHAR` semantics is an **ODR / ABI violation** — a hidden crash
source. **Not an acceptable approach.**

**Correct solution:** take the MBCS add-on package from the official VS channel manifest and
merge it into the toolchain (see Phase 1), keeping these targets ANSI so behaviour matches the
original project exactly.

> **Resolved (2026-10-16):** the MBCS libraries, environment scripts and third-party dependency
> sources were previously scattered under `%LOCALAPPDATA%\Temp\`, so clearing Temp broke the
> build. All of them are now vendored into the repository and a one-shot build script is
> provided — see §9 "Reproducible build".

---

## 1. Toolchain decision (settle the foundation first, avoid rework)

| Dimension | MSVC x64 (**recommended**) | MinGW-w64 x86_64 |
|---|---|---|
| `__stdcall` / `__cdecl` / `__fastcall` / `__thiscall` | All ignored (no error) | `__fastcall` / `__thiscall` error out directly |
| Inline `__asm` | Not supported (must rewrite — same as MinGW) | Not supported (must rewrite) |
| ATL/MFC | Needs the 64-bit component (vsix can be downloaded offline) | Needs ReactOS ATL, and `__MINGW_ATTRIB_UNUSED` and friends break |
| Windows SDK / DX headers | Complete | Relies on Wine widl + headers; many pitfalls |
| IDL compilation | `midl.exe` (matches target width automatically) | `widl --win32` must become `--win64` |

**Decision: target MSVC x64 for the 64-bit port**, and leave the existing MinGW i686 as the
official 32-bit path untouched. The inline-assembly rewrite and the DX8 replacement are
unavoidable under either toolchain, so MSVC saves us the extra friction around calling
conventions and ATL/MFC.

---

## 2. Phased task list

### Phase 1 — Unblocking the build system (configuration layer, low risk)

**Deliverable:** `cmake --configure` succeeds under x64.

- Root `CMakeLists.txt:56`: change the `dx8.cmake` include condition from
  `CMAKE_SIZEOF_VOID_P EQUAL 4` to a branch on "32-bit, or a DX9 replacement layer enabled";
  64-bit takes the new path.
- `cmake/mingw.cmake:11`: remove the `FATAL_ERROR` for x86_64 (if the MinGW x64 route is kept);
  otherwise only the MSVC path is affected.
- Add `cmake/toolchains/msvc-x64.cmake`, or set `CMAKE_GENERATOR_PLATFORM=x64` explicitly in the
  existing MSVC branch.
- `cmake/widl.cmake`: use `--win64` under x86_64 (MinGW path only; MSVC uses `midl`, which
  matches automatically).
- Prepare 64-bit ATL/MFC: download `Microsoft.VC.14.44.*.ATL.X64.base` /
  `MFC.X64.base` vsix packages from the VS channel manifest and merge them into the toolchain
  include/lib (same offline approach used earlier for 32-bit).
- **MFC MBCS (ANSI) add-on package** (the key to linking the MFC tools — `MFC.X64.base`
  contains only the Unicode build): from the same channel manifest
  `vsman_VisualStudio.vsman`, take the
  `Microsoft.VC.14.44.17.14.MFC.MBCS.X64.base` vsix (~30 MB), unpack it, and merge
  `mfc140.lib`, `mfcs140.lib`, `MFCM140.lib`, `nafxcw.lib` from
  `Contents/VC/Tools/MSVC/14.44.35207/atlmfc/lib/x64/` into the toolchain's `atlmfc/lib/x64`.
  **This step is scripted:** `python scripts/win64/fetch-atlmfc-x64.py` parses the official
  manifest, fetches and merges the required packages automatically; the result lands in
  `Dependencies/x64-toolchain/atlmfc/`.

### Phase 2 — Eliminating inline assembly (largest mechanical block, hard compile blocker)

**Deliverable:** all 96 `__asm` sites rewritten to intrinsics / system APIs; x64 compiles.

Hotspot files and their strategy:

- `Core/.../WWLib/cpudetect.cpp` (19) → `__cpuid` / `__cpuidex`.
- `Core/.../WWMath/vp.cpp` (15), `wwmath.h` (6),
  `Core/Tools/WW3D/pluglib/wwmath.h` (4) → rewrite MMX/SSE inline assembly with
  `<emmintrin.h>` and friends, or an equivalent scalar implementation.
- `Core/.../WWLib/mutex.h` (12) → `InterlockedIncrement` / `InterlockedCompareExchange`, etc.
- `Core/.../WWDebug/wwmemlog.cpp` (8) → if used for memory tagging, switch to a compiler
  barrier / `MemoryBarrier()`.
- `Core/.../debug/debug_debug.cpp` (4), `debug_stack.cpp` (2) → `CaptureStackBackTrace` /
  `RtlCaptureContext`.
- `GeneralsMD/.../StackDump.cpp` (4), `Core/.../profile/*` (7) → same backtrace APIs.
- `Core/.../WWLib/Except.cpp` (2), `mpu.cpp` (2), `dx8wrapper.h` (2), etc. → replace case by case.

> **Advice:** start with the "clearly defined purpose" ones (`cpudetect` / `mutex` /
> `stackdump`), then chew on the SIMD in `vp.cpp`. Incrementally build the affected target after
> each file, rather than changing all 96 at once and losing track of which one broke.

### Phase 3 — Pointer truncation and type-size audit (correctness, not compilation)

**Deliverable:** 83 pointer casts changed to `uintptr_t` / `void*`; serialisation paths verified
not to corrupt data.

**Current measured scale (full x64 Release build, 2026-10-16):**
`C4311` 335 sites / 84 files, `C4312` 360 sites / 81 files — **695 total**. Hotspots:

| File | Sites |
|---|---|
| `GadgetTextEntry.h` | 51 |
| `GadgetListBox.cpp` | 50 |
| `SoundSceneObj.h` | 30 |
| `WOLQuickMatchMenu.cpp` | 23 |
| `soundstreamhandle.cpp` | 22 |
| `sound2dhandle.cpp` | 21 |
| `KeyboardOptionsMenu.cpp` | 21 |
| `GadgetComboBox.cpp` | 21 |

Other warnings are negligible: `C5055` 97 (covariant delegate — intentional and harmless),
`C4930` 3, `C4819` 1, `C4722` 1.

- Globally replace `(DWORD)` / `(int)` / `(unsigned int)` when applied to pointers with
  `uintptr_t` / `reinterpret_cast<void*>`.
- Hotspots: `GeneralsMD/.../WW3D2/ddsfile.cpp` (13),
  `Core/Tools/W3DView/DataTreeView.cpp` (8), `mpu.cpp` (7), `W3DTreeBuffer.cpp` (4),
  `Wnd_file.cpp` (4), `dx8fvf.cpp` (3), etc.
- **Serialisation sub-task:** the "pointer-as-integer" persistence logic in
  `Core/.../WWSaveLoad/pointerremap.*` and in `definitionmgr` / `parameter` must be checked for
  64-bit save-game / network-packet layout. Recommended: keep the **on-disk format at 32-bit
  width** and widen only in memory, so old save games still load (or explicitly declare
  incompatibility).
- Note: Windows is LLP64, so `long` is 32-bit on both x86 and x64 and most struct sizes are
  unchanged. What actually changes is anywhere a `void*` or a handle is stuffed into an
  `int` / `DWORD`.

### Phase 4 — Calling-convention cleanup (very small)

**Deliverable:** the 4 `__fastcall` / `__thiscall` occurrences in `ZoneBlock.h` / `ZoneBlock.cpp`
set to default or annotated explicitly. Under MSVC x64 this is effectively a no-op, but explicit
handling is recommended for portability and readability.

### Phase 5 — Removing DX8 from the graphics layer + Vulkan backend (real render path works; draw pipeline still to be completed)

**Deliverable:** `cmake/vulkan.cmake` defines the `core_vulkanbackend` static library
(`vk8_core.*` + `vulkan_d3d8_support.*` + `vulkan_d3d8_stub.*` + `vulkanbackend.cpp` under
`Core/Libraries/Source/WWVegas/WW3D2/vulkan/`), and additionally produces two x64 targets:
`z_d3d8_shim` (emits `d3d8.dll`) and `z_vk8_smoketest`. Vulkan is loaded dynamically via
`vulkan-1.dll` (no Vulkan SDK needed at build time), and `ww3d2` renderer code compiles and
links without a single line changed.

- **Type headers retained:** `min-dx8-sdk`'s `d3d8.h` / `d3d8types.h` still supply the types and
  COM interface declarations. The stub classes are generated by parsing `d3d8.h`
  (see `scripts/win64/gen_dx8stub.py`), covering all **12 interfaces / 250 methods**, of which
  **55 now carry real behaviour** (device / swapchain / clear / caps / display modes, …) while
  the remaining **195 remain no-op** (draw, texture, shader, … — future incremental work).
- **Why a `d3d8.dll` forwarder is mandatory:** WW3D2 does `LoadLibrary("D3D8.DLL")` +
  `GetProcAddress("Direct3DCreate8")`, but 64-bit Windows has **no x64 `d3d8.dll`** (the one in
  `SysWOW64` is 32-bit), so `DX8Wrapper::Init()` fails *before* the backend is ever consulted.
  Because a non-KnownDLL module name is looked up in the **application directory first**, placing
  our own same-named forwarder next to the exe makes the backend genuinely reachable at runtime,
  **with no engine code changes**. `Direct3DCreate8` is exported under its **unmangled** name via
  `__pragma(comment(linker, "/export:..."))` (`d3d8.h` already declares the symbol but without
  `dllexport`).
- **The real Vulkan path** (`vk8_core.cpp`): loader → instance extensions
  (`VK_KHR_surface` / `VK_KHR_win32_surface`) → instance → Win32 surface → physical-device
  selection (discrete GPU preferred) → logical device + graphics/present queue → swapchain →
  render pass → framebuffers → command buffers → semaphores/fence →
  acquire / clear / submit / present, including resize and swapchain recreation. `VK8_Init` wraps
  driver calls in `__try/__except` (**the wrapper must be a leaf function**, otherwise `C2712`).
- **Hand-written Vulkan declarations (`vulkan_min.h`) and their ABI verification:** to support
  machines without a Vulkan SDK, only the used subset is declared. These structs are on the
  ABI-critical path, so a three-way verification script is provided,
  `scripts/win64/check-vulkan-abi.sh`:
  1. `vulkan-abi/layout_probe.cpp` — compile-time `sizeof` / `offsetof` assertions (the same
     numbers are also pinned in `vulkan_min.h` as `static_assert`s);
  2. `vulkan-abi/abidiff.py` — fetches the authoritative Khronos `vulkan_core.h` and compares,
     field by field, the member order, type width, and struct-vs-union kind of all 43
     hand-written structs/unions (currently **0 mismatches**);
  3. `vulkan-abi/icd_probe.cpp` — measures against the **real driver**: fills a buffer with a
     sentinel byte to determine how many bytes `vkGetPhysicalDeviceProperties` actually writes,
     then checks each field value against a plausible range by `offsetof`.
- **One class of fatal bug already eliminated (for future reference):** `VkPhysicalDeviceLimits`
  was missing **`uint32_t maxViewports`** (between `maxSamplerAnisotropy` and
  `maxViewportDimensions`). The consequence was `sizeof(VkPhysicalDeviceLimits)` = 500 instead of
  504 and `sizeof(VkPhysicalDeviceProperties)` = 816 instead of 824, so the driver wrote 8 bytes
  too many and smashed the `/GS` cookie, crashing `VK8_Init` with
  `STATUS_STACK_BUFFER_OVERRUN` (0xC0000409). **The point is that no other method could see this
  error:** every field we actually read was still correct, and the zero-fill technique could not
  detect it (the trailing fields are legitimately zero). Only "sentinel fill + measure the true
  write extent" exposed it. A second instance of the same class: `VkClearColorValue` /
  `VkClearValue` are **unions, not structs** (48 vs 16 bytes). Both are now pinned at compile
  time and runtime.
- **Capability query ordering (easy trap):** `DX8Wrapper::Create_Device()` calls
  `IDirect3D8::GetDeviceCaps` **before** `CreateDevice`, and `CreateDevice` is what triggers
  `VK8_Init`. If limits are reported only after a device exists, `MaxAnisotropy`,
  `MaxTextureWidth` and the texture-level count all silently fall back to conservative defaults —
  **exactly why anisotropic filtering was switched off**. Hence the new `VK8_ProbeDeviceInfo()`:
  with no surface and no logical device it uses a one-shot instance to enumerate physical devices,
  read their properties and cache them, so pre-device caps queries return real values.
- **D3DX compatibility layer** (`WW3D2/vulkan/d3dx8_compat.cpp`): `d3dx8.lib` is likewise 32-bit
  only and cannot be linked into x64, so the D3DX entry points the codebase actually uses are
  implemented here: matrix/vector math is a pure CPU implementation (row-major, row-vector
  convention, `v' = v * M`), texture-class entry points forward to the Vulkan D3D8 stub device,
  and `D3DXAssembleShader` / `ID3DXBuffer` / `ID3DXFont` are minimal implementations that satisfy
  linking and lifetime semantics.
  - `ID3DXFont::DrawText` does not rasterise glyphs yet (the backend has no text pipeline); the
    object itself fully implements `GetDevice` / `GetLogFont` / `OnLostDevice` / `OnResetDevice`,
    leaving the seam for real text rendering later.
  - This layer is linked by consumers together with `core_vulkanbackend`, so
    `WorldBuilder.exe` no longer depends on `d3dx8.lib`.
- **Current status:** the backend is reachable and produces real frames. `z_vk8_smoketest` passes
  both phases with exit code 0 — Phase 1 drives `vk8_core` directly for 60 presented frames;
  Phase 2 follows the game's exact path `LoadLibrary("D3D8.DLL")` → `Direct3DCreate8` →
  `CreateDevice` → 60 × (BeginScene/Clear/EndScene/Present), with every frame genuinely reaching
  Vulkan. Measured on this machine's RTX 3060 Laptop (Vulkan 1.4.341), `limits layout: verified`.
- **Still to be completed:** ① real geometry submission (vertex/index buffers, shaders, pipeline
  creation) and `ID3DXFont::DrawText` glyph rasterisation — currently each frame only clears +
  presents; ② the 195 D3D8 methods that remain no-op; ③ runtime validation of `customsageengine.exe`
  itself.
- Because the d3d8 runtime is now taken over by our own forwarder, the original "DX9 translation
  layer" risk is eliminated; the remaining risk is concentrated in **Vulkan draw-pipeline
  completeness**.

### Phase 6 — 32-bit middleware / DLL replacement (runtime blocker)

- `GeneralsMD/Run/BrowserEngine.dll` (in-game browser UI, loaded at runtime): only a precompiled
  32-bit copy exists in the repo, no source → needs **source or a 64-bit rebuild**; otherwise use
  a shell / WebView2 stand-in to bypass online UI and keep offline play working.
- `Core/Tools/wolSetup/WOLAPI/{wolapi,woldbg}.dll` (legacy WOL online installer): can be
  **removed entirely** if legacy online setup is dropped.
- Miles `mss32.dll` / Bink `binkw32.dll`: `MilesLoader` / `BinkLoader` are dynamic-load wrappers;
  obtain **64-bit** Miles/Bink from RAD and verify the loader API version, or replace the
  audio/video backend.
- `DebugWindow.dll` / `ParticleEditor.dll`: built by this repository's `core_debugwindow` /
  `core_particleeditor`, so they become 64-bit automatically — **no action needed**.
- `inetmib1.dll` / `snmpapi.dll` / `ICMP.DLL`: the OS provides 64-bit versions — **no action
  needed**.

### Phase 7 — Runtime validation

- Staged smoke test: starts → main menu → enter skirmish → render units/terrain → save/load →
  audio and video.
- Compare against the 32-bit build's behaviour to locate crashes introduced by layout or
  truncation changes.

### Phase 8 — CI / documentation

- Update `.github/workflows/*`, README / CONTRIBUTING, and add an x64 matrix; keep i686 as the
  default 32-bit path.

---

## 3. Risk register

| Risk | Impact | Mitigation |
|---|---|---|
| Vulkan draw pipeline not implemented (each frame only clears + presents) | Screen shows a clear colour but no content | Backend is reachable and produces real frames (60-frame smoke passes); advance as "geometry submission → shader/pipeline → text rasterisation", landing the 195 no-op methods in batches |
| ABI drift in the hand-written Vulkan declarations | Driver writes out of bounds → crash at startup (has happened) | `scripts/win64/check-vulkan-abi.sh` three-way check: compile-time `static_assert` + field-by-field diff against Khronos `vulkan_core.h` + write-extent measurement against the real driver |
| `BrowserEngine.dll` has no 64-bit source | Online UI unavailable | Offline shell stand-in to keep single-player working |
| Missed pointer truncation | Sporadic crashes / data corruption | Phase 3 full scan + runtime ASan (`RTS_BUILD_OPTION_ASAN` is already supported) |
| Save-game / network format incompatibility | Old saves cannot be loaded | Keep the on-disk format at 32-bit width |
| No binary compatibility with retail | Cannot play online against the original | Explicitly a "reimplementation"; compatibility is not promised |

---

## 4. Recommended execution order (smallest runnable thing first)

1. Phase 1 + 4 (unblocking; `configure` should pass within days)
2. Phase 2 (inline assembly — mechanical but voluminous)
3. At this point x64 **should be able to build most .libs / non-rendering exes**
4. Phase 5 (Vulkan backend; **reachable and producing real frames**, draw pipeline incremental) —
   unblocks linking `customsageengine.exe`
5. Phase 3 (pointer audit — can be interleaved in parallel)
6. Phase 6 (middleware)
7. Phase 7 / 8 validation and wrap-up

> If the goal is "see something run as fast as possible", **finish the 32-bit build first**
> (only the MFC libraries are missing) — that is orders of magnitude faster than the 64-bit port.
> Treat 64-bit as the long-term refactoring effort.

---

## 9. Reproducible build (delivered 2026-10-16)

This 64-bit build previously depended on 5 groups of assets scattered under
`%LOCALAPPDATA%\Temp\`; clearing Temp made the build fail completely, and third-party
dependencies needed access to github.com. All of that is now vendored into the repository.

### 9.1 One-shot build

```bash
./scripts/win64/build-all.sh          # configure + build + verify artifact architecture
```

Default build directory is `build/verify-win64`. Step-by-step usage and troubleshooting are in
`scripts/win64/README.md`.

`scripts/win64/env.sh` auto-detects MSVC / Windows SDK / CMake / Ninja and switches `PATH` /
`INCLUDE` / `LIB` to x64; override with `CSE_MSVC_ROOT`, `CSE_SDK_ROOT`, `CSE_SDK_VER`,
`CSE_CMAKE`, `CSE_PYTHON`.

### 9.2 Dependency vendoring matrix

| Old location (volatile) | New location (in-repo) | Notes |
|---|---|---|
| `%TEMP%\cse_atlmfc_x64\merged\...\atlmfc` | `Dependencies/x64-toolchain/atlmfc/` | ATL/MFC x64 + **MBCS (ANSI)** libs, 22 MB (178 MB of static Unicode libs removed) |
| `%TEMP%\ggcdeps-src\*` | `Dependencies/x64-deps/` | gamespy / min-dx8-sdk / stb / lzhl / zlib / googletest / googlebenchmark, 28 MB |
| `%TEMP%\cse_gen_dx8stub.py` | `scripts/win64/gen_dx8stub.py` | D3D8 stub generator (parameterised; its output is checked in) |
| `%TEMP%\cse_x64_env.sh`, `cse_cfg_x64.bat`, `cse_build_x64.bat` | `scripts/win64/*.sh` | Environment + configure + build + verify |
| `%TEMP%\cse_getatl_x64.py` | `scripts/win64/fetch-atlmfc-x64.py` | Recovers the ATL/MFC snapshot from the official VS channel manifest |
| (one-off throwaway probes) | `scripts/win64/vulkan-abi/` + `check-vulkan-abi.sh` | Three-way verification of the hand-written Vulkan declarations: compile-time layout / field-by-field diff against the authoritative Khronos header / write-extent measurement against the real driver |

### 9.3 Offline dependency mechanism

- New `cmake/offline-deps.cmake`, executed immediately after `include(FetchContent)`, maps the 7
  dependency directories onto `FETCHCONTENT_SOURCE_DIR_<NAME>` so `FetchContent_MakeAvailable`
  consumes local snapshots **without touching the network**. Force network mode with
  `-DRTS_OFFLINE_DEPS=OFF`.
- `lzhl` / `zlib` use `FetchContent_Populate(... SOURCE_DIR ...)`, which **bypasses** the
  `FETCHCONTENT_SOURCE_DIR_*` override (CMake returns early when `SOURCE_DIR` is given
  explicitly), so `cmake/lzhl.cmake` / `cmake/zlib.cmake` were changed to **probe the in-repo
  snapshot first and only fall back to `git clone`**. This also removes the git-grafting trick
  (`git update-ref refs/replace`) previously used to work around github being unreachable.
- **Layout trap (hit in practice):** `Core/.../LZHCompress/NoxCompress.cpp` contains
  `#include "CompLibHeader/lzhl.h"`, which depends on the `CompLibHeader/` subdirectory **at the
  root of the lzhl repo**. The snapshot must preserve the
  `Dependencies/x64-deps/lzhl/CompLibHeader/*` level, otherwise
  `fatal error C1083: cannot open include file: "CompLibHeader/lzhl.h"`.
- **Path-form trap (hit in practice):** `pwd` in Git Bash yields a POSIX path (`/c/...`) while
  `cl.exe` only accepts Windows paths. Pushing the `$PWD`-derived ATL/MFC directory straight into
  `INCLUDE` / `LIB` produces
  `fatal error C1083: cannot open include file: "atlbase.h"`.
  `env.sh` therefore splits into two conversion paths: `cygpath -u` (POSIX) for `PATH`, and
  `cygpath -m` (`C:/...`) for `INCLUDE` / `LIB`.

### 9.4 Artifact architecture verification

`scripts/win64/verify-pe.py` parses the PE header directly and confirms, file by file, that
`Machine == 0x8664` and `OptionalHeader.Magic == 0x20B` (PE32+). Any non-x64 artifact makes
`build-all.sh` exit non-zero.

The Vulkan side has an additional standalone verification script (two of its three checks need
neither network nor GPU):

```bash
./scripts/win64/check-vulkan-abi.sh            # three-way check, see Phase 5
./scripts/win64/check-vulkan-abi.sh --no-icd   # skip the real-driver measurement that needs a GPU
```

### 9.5 Verification method and actual results

Verification must run `build-all.sh` from a **brand-new empty directory** (not an incremental
build): incremental builds hide path-class errors — this round's from-scratch build is exactly
what exposed the `CompLibHeader` layout and POSIX path problems.

**Measured (2026-10-16):**
`rm -rf build/verify-win64-full && ./scripts/win64/build-all.sh build/verify-win64-full`

- **configure:** all 7 dependencies hit `Dependencies/x64-deps/`, **0 network accesses**
  (`-- offline-deps: GAMESPY/DX8/STB/LZHL/ZLIB/GOOGLETEST/GOOGLEBENCHMARK -> ...`)
- **build:** **1387 / 1387 steps, exit code 0** (the 6 extra steps over the previous 1381 are the
  two new targets `z_d3d8_shim` → `d3d8.dll` and `z_vk8_smoketest.exe`)
- **verify:** all **11 artifacts** are `PE32+ / AMD64` (the original 9 plus `d3d8.dll` and
  `z_vk8_smoketest.exe`), and `d3d8.dll` exports the **unmangled** `Direct3DCreate8`
- **tool self-consistency:** re-running `scripts/win64/gen_dx8stub.py` produces output
  **byte-for-byte identical** to the checked-in `vulkan_d3d8_stub.*`
  (12 interfaces / 250 methods / 55 with real behaviour)
- **Vulkan ABI:** all three `check-vulkan-abi.sh` checks green — compile-time layout assertions
  39/39, field-by-field diff against Khronos `vulkan_core.h` for 43 structs/unions with
  **0 mismatches**, and write-extent measurement against the real driver **824 == 824**
  (exact match on both the Intel UHD and the NVIDIA RTX 3060)
- **Vulkan frames:** `z_vk8_smoketest.exe` passes both phases (60 frames each), exit code 0

**Artifact-size note:** under `Release`, `customsageengine.exe` is 7.2 MB; the earlier
`build/verify-win64` directory used `RelWithDebInfo`, where the same artifact is 9.9 MB. Their
**import tables are identical** (28 DLLs, same names, same order); the difference comes only from
debug info and optimisation settings, and says nothing about port completeness. `Release` is the
default; override with `CSE_BUILD_TYPE=RelWithDebInfo` (keeps PDBs, useful for locating runtime
crashes).
