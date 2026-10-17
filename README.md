# OpenCNC

OpenCNC is the main codebase of the **RA3-Expedition** organization: a 64-bit (x64)
port of *Command & Conquer: Generals — Zero Hour*, built on the GPL source release
of the game.

It is a fork of the community continuation
[TheSuperHackers/GeneralsGameCode](https://github.com/TheSuperHackers/GeneralsGameCode),
which in turn builds on the source code that Electronic Arts released under the
GNU GPL v3. All upstream license obligations are preserved; this repository
remains GPL-3.0-only.

## What this port changes

The upstream project targets Win32 (32-bit) builds. OpenCNC is a long-term effort
to bring the game to 64-bit Windows:

- 64-bit build of the Zero Hour engine (`GeneralsMD`) and its libraries (`Core`),
  with every build artifact verified to be x64.
- DirectX 8/9 replaced by a Vulkan-backed D3D8 stub.
- All in-line x86 assembly replaced with portable C++.
- A vendored ATL/MFC x64 snapshot (including the MBCS libraries that VS 2022 no
  longer ships), so the build works fully offline — all build inputs live inside
  the repository.

**Current status:** the port targets compile/link completeness. Rendering is
still stubbed at runtime; gameplay is not yet the goal. See the repository docs
below for the roadmap and progress notes.

## Building

Windows, Visual Studio 2022 toolchain. All build inputs are vendored in the
repository; no network access is required during the build.

```bash
./scripts/win64/build-all.sh     # configure + build + verify every artifact is x64
```

Prerequisites and per-target build steps: [`scripts/win64/README.md`](scripts/win64/README.md).
The upstream Win32 CMake preset (`cmake --preset win32`) is still available.

### Profiling

Tracy profiling is supported in the CMake preset `win32-profile`. Use
`tracy-profiler.exe` from
[Tracy v0.13.1](https://github.com/wolfpld/tracy/releases/tag/v0.13.1).
If you get an error when using Tracy, try removing `dbghelp.dll` from the game
binary directory.

## Repository docs

- [`64-bit-port-plan.md`](64-bit-port-plan.md) — the x64 port plan
- [`CHANGES-2026-10-16.md`](CHANGES-2026-10-16.md) / [`CHANGES-2026-10-17.md`](CHANGES-2026-10-17.md) — change logs
- [`DEVLOG.md`](DEVLOG.md) — development log
- [`MEMORY-AUDIT-2026-10-17.md`](MEMORY-AUDIT-2026-10-17.md) — memory-management audit
- [`TESTING.md`](TESTING.md) — testing notes
- [`CONTRIBUTING.md`](CONTRIBUTING.md) — contribution guidelines

## License & Legal Disclaimer

EA has not endorsed and does not support this product. All trademarks are the
property of their respective owners.

This project is licensed under the
[GPL-3.0 License](https://www.gnu.org/licenses/gpl-3.0.html), which allows you
to freely modify and distribute the source code under the terms of this license.
Please see [LICENSE.md](LICENSE.md) for details.
