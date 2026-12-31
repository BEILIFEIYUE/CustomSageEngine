# AI Coding Agent Instructions

## Project Overview

This is **CustomSageEngine** - a SAGE-engine workbench focused on **Red Alert 3 (and Uprising) only**, built on the GPL release of *Command & Conquer: Generals — Zero Hour* with a rebuilt SAGE 2.0 gameplay layer. The ZH-derived base classes remain as the engine skeleton, but Zero Hour game data is not a supported mode (startup refuses `INIZH.big`), and the C&C 3 / Kane's Wrath / C&C 4 layers have been removed.

## Architecture

### Layer Structure
- **GeneralsMD/**: the game-side tree - the ZH-derived base classes, the parallel `RA3*` gameplay layer (selected at runtime by `GlobalData::m_ra3Only`), and `RA3Base/` (the engine's own RA3 base data)
- **Core/**: the engine base - shared game engine, the SAGE 2.0 asset/services layer (`Sage*`), and the Vulkan render device behind the Direct3D 8 interface

### Key Components
- **Core/GameEngine/**: Base game engine with GameClient/GameLogic separation
- **Core/Libraries/**: Internal libraries including WWVegas graphics framework
- **Core/GameEngineDevice/**: Platform-specific rendering (Direct3D 8 interface, Vulkan backend)
- **Core/Tools/**: Development tools (W3DView, texture compression, etc.)
- **Dependencies/**: External dependencies (MaxSDK for VC6, utilities)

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
`Core/Libraries/Source/WWVegas/WW3D2/vulkan/`.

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

### Replay Compatibility Testing
Located in `GeneralsReplays/` - critical for ensuring retail compatibility:
```bash
customsageengine.exe -jobs 4 -headless -replay subfolder/*.rep
```
- Requires VC6 optimized build with RTS_BUILD_OPTION_DEBUG=OFF
- Copies replays to `%USERPROFILE%/Documents/Command and Conquer Generals Zero Hour Data/Replays`
- CI automatically tests GeneralsMD builds against known replays

### Build Validation
- CI tests multiple presets: vc6, vc6-profile, vc6-debug, win32 variants
- Path-based change detection triggers relevant builds
- Tools and extras are built with `+t+e` flags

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
Core/
├── GameEngine/Include/Common/     # Shared interfaces
├── GameEngine/Include/GameLogic/  # Game simulation
├── GameEngine/Include/GameClient/ # Rendering/UI
└── Libraries/Source/WWVegas/      # Graphics framework
```

## External Dependencies

### Required for Building
- **VC6 builds**: Requires MSVC 6.0 toolchain (automated in CI via itsmattkc/MSVC600)
- **Modern builds**: Visual Studio 2022, Ninja generator
- **vcpkg** (optional): zlib, ffmpeg for enhanced builds

### Platform-Specific
- **Windows**: DirectX 8, Miles Sound System, Bink Video
- **Registry detection**: Automatic game install path detection from EA registry keys

## Tools and Utilities

### Development Scripts (`scripts/cpp/`)
- `fixInludesCase.sh`: Fix include case sensitivity
- `refactor_*.py`: Code refactoring utilities
- `remove_trailing_whitespace.py`: Code cleanup

### Build Tools
- W3DView: 3D model viewer
- TextureCompress: Asset optimization
- MapCacheBuilder: Map preprocessing

## Key Files to Understand
- `CMakePresets.json`: All build configurations
- `cmake/config-build.cmake`: Build options and feature flags
- `Core/GameEngine/Include/`: Core engine interfaces
- `**/Code/Main/WinMain.cpp`: Application entry points
- `GeneralsReplays/`: Compatibility test data
