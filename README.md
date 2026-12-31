# CustomSageEngine

CustomSageEngine is a SAGE-engine workbench focused on **Red Alert 3 (and its
Uprising expansion) only**: a 64-bit (x64) engine built on the GPL source release
of *Command & Conquer: Generals — Zero Hour*, with a rebuilt SAGE 2.0 gameplay
layer that runs Red Alert 3 natively.

It is a continuation of [RA3-Expedition/CustomSageEngine](https://github.com/RA3-Expedition/CustomSageEngine),
which in turn forks the community continuation
[TheSuperHackers/GeneralsGameCode](https://github.com/TheSuperHackers/GeneralsGameCode),
built on the source code that Electronic Arts released under the GNU GPL v3. All
upstream license obligations are preserved; this repository remains GPL-3.0-only.

## Scope: Red Alert 3 only

CustomSageEngine keeps only the RA3 direction of the CustomSageEngine work:

- **Supported:** Red Alert 3 and Uprising data (skirmish, campaigns, saves,
  replays, the Lua UI, the RA3Base base data).
- **Not supported:** Generals / Zero Hour gameplay (the ZH-derived base classes
  remain as the engine skeleton, but ZH game data is no longer a supported
  mode), and the C&C 3 / Kane's Wrath / C&C 4 layers, which have been removed.

## Architecture

- `EngineCore/` — the engine tree, the former `Core` and `GeneralsMD` merged:
  - `GameEngine/`, `GameEngineDevice/` — the shared engine plus the ZH-derived
    game-side classes the RA3 layer extends, the parallel `RA3*` gameplay
    classes selected at runtime (`GlobalData::m_ra3Only`), and the Vulkan render
    device behind the engine's Direct3D 8 interface;
  - `Libraries/` — WWVegas libraries and the other internal libraries;
  - `Tools/` — development tools (W3DView, WorldBuilder, GUIEdit, etc.);
  - `Main/` — the game entry point (`WinMain.cpp`, resources);
  - `RA3Base/` — the engine's own RA3 base data (INI/Lua, written from scratch,
    no EA files).
- `Dependencies/` — third-party code: FFmpeg (cutscenes), miniaudio (Miles
  emulation), Lua, Recast/RVO2, GameSpy, Vulkan headers, ATL/MFC toolchain, etc.

Other notable choices carried over from CustomSageEngine: DirectX 8/9 replaced by a
Vulkan backend; C++ memory pools (`GgcMemory.cpp` behind `Common/cse_memory.h`); xmake
instead of CMake; all in-line x86 assembly replaced with portable C++.

**Current status:** Red Alert 3 runs as a 64-bit Vulkan build: menus, skirmish,
the 27-mission campaign, tutorials and saves work, with sound (Miles API
emulated on miniaudio) and cutscenes (Bink played through FFmpeg). Uprising's
campaign and Commander's Challenge run in dual-load mode (`-raugame`).

## Building

Step-by-step setup (in Chinese): [`SETUP.md`](SETUP.md).

Windows, Visual Studio 2022 (C++ workload), [xmake](https://xmake.io),
and Python 3. Everything else is in the repository except FFmpeg and ATL/MFC, which
are downloaded once:

```bash
python scripts/win64/fetch-ffmpeg.py   # once: prebuilt FFmpeg for cutscenes
python scripts/win64/fetch-atlmfc-x64.py  # once: ATL/MFC for the MFC tools
./scripts/win64/build-all.sh           # build + verify every artifact is x64
./scripts/win64/smoketest.sh           # Vulkan backend smoke test (needs a GPU)
```

Or simply `xmake` in the repository root. Outputs go to `build/xmake/EngineCore`.
Details: [`xmake/README.md`](xmake/README.md) and
[`scripts/win64/README.md`](scripts/win64/README.md).

## Repository docs

- [`SETUP.md`](SETUP.md) — build and test setup (in Chinese)
- [`docs/HANDOFF-2026-12-31.md`](docs/HANDOFF-2026-12-31.md) — handover: current state,
  how to run, recent work, open items (in Chinese)
- [`docs/ra3/`](docs/ra3/) — RA3-direction engineering docs: the master
  [next-steps tracker](docs/ra3/RA3-NEXT-STEPS.md), the stage 9–14 split plans,
  the [skirmish AI split](docs/ra3/RA3-SKIRMISH-AI-SPLIT.md), map-script notes
- [`DEVLOG.md`](docs/DEVLOG.md) — development log (historical record, kept verbatim)
- [`docs/plan/64-bit-port-plan.md`](docs/plan/64-bit-port-plan.md) — the x64 port plan
- `docs/changes/` — change logs ([2026-10-16](docs/changes/CHANGES-2026-10-16.md), [2026-10-17](docs/changes/CHANGES-2026-10-17.md), [xmake](docs/changes/CHANGES-2026-10-17-xmake.md), [cleanup](docs/changes/CHANGES-2026-10-17-cleanup.md), [pointer](docs/changes/CHANGES-2026-10-17-ptr.md))
- `docs/audits/` — [memory-management audit](docs/audits/MEMORY-AUDIT-2026-10-17.md), [RA3 data-driven / Vulkan / options audit](docs/audits/RA3-DRIVEN-VULKAN-OPTIONS-2026-12-31.md)
- `docs/navigation/` — [pathfinding redesign](docs/navigation/NAVIGATION-REDESIGN.md), [handoff](docs/navigation/NAVIGATION-HANDOFF.md), [collision audit](docs/navigation/PATHFINDING-COLLISION-AUDIT.md)
- `docs/gltf/` — [glTF model support](docs/gltf/GLTF.md), [validation](docs/gltf/GLTF_VALIDATION.md)
- `docs/archive/` — retired material ([upstream testing notes](docs/archive/TESTING-upstream.md), [CC3 handoff](docs/archive/CC3-HANDOFF.md))
- [`CONTRIBUTING.md`](CONTRIBUTING.md) — contribution guidelines

## License & Legal Disclaimer

EA has not endorsed and does not support this product. All trademarks are the
property of their respective owners.

This project is licensed under the
[GPL-3.0 License](https://www.gnu.org/licenses/gpl-3.0.html), which allows you
to freely modify and distribute the source code under the terms of this license.
Please see [LICENSE.md](LICENSE.md) for details.
