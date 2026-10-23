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
- DirectX 8/9 replaced by a Vulkan backend behind the engine's Direct3D 8 interface.
- Memory pools are C++ (`GgcMemory.cpp`), one lock and one free list per pool. The earlier Rust sources are archived in `rust/memory/archive` and are not built.
- Build system: xmake instead of CMake.
- All in-line x86 assembly replaced with portable C++.
- A vendored ATL/MFC x64 snapshot (including the MBCS libraries that VS 2022 no
  longer ships), so the build works fully offline — all build inputs live inside
  the repository.

**Current status:** the game runs as a 64-bit Vulkan build: menus, skirmish and
replays render, with sound (Miles API emulated on miniaudio) and cutscenes (Bink
played through FFmpeg). See the repository docs below for progress notes.

## Building

Windows, Visual Studio 2022 (C++ workload), [xmake](https://xmake.io),
and Python 3. Everything else is vendored in the repository except FFmpeg, which is
downloaded once:

```bash
python scripts/win64/fetch-ffmpeg.py   # once: prebuilt FFmpeg for cutscenes
./scripts/win64/build-all.sh           # build + verify every artifact is x64
./scripts/win64/smoketest.sh           # Vulkan backend smoke test (needs a GPU)
```

Or simply `xmake` in the repository root. Outputs go to `build/xmake/GeneralsMD`.
Details: [`xmake/README.md`](xmake/README.md) and
[`scripts/win64/README.md`](scripts/win64/README.md). The upstream CMake build was
removed in favour of xmake.

## Repository docs

- [`64-bit-port-plan.md`](64-bit-port-plan.md) — the x64 port plan
- [`CHANGES-2026-10-16.md`](CHANGES-2026-10-16.md) / [`CHANGES-2026-10-17.md`](CHANGES-2026-10-17.md) / [`CHANGES-2026-10-17-xmake.md`](CHANGES-2026-10-17-xmake.md) / [`CHANGES-2026-10-17-cleanup.md`](CHANGES-2026-10-17-cleanup.md) — change logs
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
