# AI Coding Agent Instructions

## Project Overview

This is **CustomSageEngine** - a SAGE-engine workbench focused on **Red Alert 3 (and Uprising) only**, built on the GPL release of *Command & Conquer: Generals — Zero Hour* with a rebuilt SAGE 2.0 gameplay layer. The ZH-derived base classes remain as the engine skeleton, but Zero Hour game data is not a supported mode (startup refuses `INIZH.big`), and the C&C 3 / Kane's Wrath / C&C 4 layers have been removed.

## Architecture

- **EngineCore/**: the engine tree (the former `Core` and `GeneralsMD` merged):
  - `GameEngine/`: shared game engine, the ZH-derived base classes, the parallel `RA3*` gameplay layer (selected at runtime by `GlobalData::m_ra3Only`), and the SAGE 2.0 asset/services layer (`Sage*`)
  - `GameEngineDevice/`: platform-specific rendering (Direct3D 8 interface, Vulkan backend)
  - `Libraries/`: internal libraries including the WWVegas framework
  - `Tools/`: development tools (W3DView, WorldBuilder, GUIEdit, texture compression, etc.)
  - `Main/`: the game entry point (`WinMain.cpp`, resources)
  - `RA3Base/`: the engine's own RA3 base data (INI/Lua, written from scratch, no EA files)
- **Dependencies/**: third-party code (FFmpeg, miniaudio, Lua, Recast/RVO2, GameSpy, Vulkan headers, ATL/MFC toolchain, etc.)

## Build System

CustomSageEngine builds 64-bit Windows only, with xmake (the upstream CMake presets, VC6 and
win32 builds were removed):

```bash
python scripts/win64/fetch-ffmpeg.py   # once
./scripts/win64/build-all.sh           # xmake build + verify every binary is x64
./scripts/win64/smoketest.sh           # Vulkan backend smoke test
```

Targets live in `xmake/targets.lua`, shared settings in `xmake.lua`. Add new source
files with `add_files(...)` in the matching target. The renderer talks to the
Direct3D 8 interface, implemented by the Vulkan backend in
`EngineCore/Libraries/Source/WWVegas/WW3D2/vulkan/`. Outputs go to `build/xmake/EngineCore`.

## Development Workflow

### Code Change Documentation
**Every user-facing change requires TheSuperHackers comment format:**
```cpp
// TheSuperHackers @keyword author DD/MM/YYYY Description
```

Common keywords: `@bugfix`, `@feature`, `@performance`, `@refactor`, `@tweak`, `@build`

### Pull Request Guidelines
- Title format: `type: Description starting with action verb`
- Types: `bugfix:`, `feat:`, `fix:`, `refactor:`, `perf:`, `build:`

### Code Style
- Maintain consistency with surrounding legacy code
- Prefer C++98 style unless modern features add significant value
- No big refactors mixed with logical changes
- Use present tense in documentation ("Fixes" not "Fixed")

## Testing

### Red Alert 3 compatibility
The acceptance tests are the RA3 replay CRC checks and scenario tests (see `SETUP.md`):
```bash
tools/crccheck_local.sh ra3
tools/ra3/ra3test_local.sh quick before
```
- The unit tests are `build/xmake/EngineCore/cse_memory_test.exe`, `ra3ballistic_test`,
  `ra3mover_test`, `ra3push_test`, `wwmath_test` and `detmath_check`; the Vulkan smoke
  test is `z_vk8_smoketest.exe`.

### Build Validation
- CI builds on every push to `main` and `CustomSageEngine-dev` (`.github/workflows/ci.yml`)
- Every produced binary is verified to be PE32+/AMD64

## Common Patterns

### Memory Management
- Manual memory management (delete/delete[]) - this is legacy C++98 code
- Memory pools behind `Common/cse_memory.h`, implemented in `GgcMemory.cpp`

### Game Engine Separation
- **GameLogic**: Game state, rules, simulation
- **GameClient**: Rendering, UI, platform-specific code
- Clean separation maintained for potential future networking

### Module Structure
```
EngineCore/
├── GameEngine/Include/Common/     # Shared interfaces
├── GameEngine/Include/GameLogic/  # Game simulation
├── GameEngine/Include/GameClient/ # Rendering/UI
├── GameEngineDevice/              # Render/audio/video devices
└── Libraries/Source/WWVegas/      # Graphics framework
```

## External Dependencies

### Required for Building
- **Modern builds**: Visual Studio 2022 (C++ workload), xmake, Python 3
- FFmpeg and ATL/MFC are fetched once by `scripts/win64/fetch-*.py`

### Platform-Specific
- **Windows**: DirectX 8 compatibility layer on Vulkan, Miles Sound System (miniaudio emulation), Bink Video (FFmpeg)

## Key Files to Understand
- `xmake.lua`, `xmake/targets.lua`, `xmake/gltf.lua`: all build targets
- `EngineCore/GameEngine/Include/`: engine interfaces
- `EngineCore/Main/WinMain.cpp`: application entry point
- `EngineCore/RA3Base/`: the engine's RA3 base data and Lua UI scripts
- `SETUP.md`: build, run and test instructions
