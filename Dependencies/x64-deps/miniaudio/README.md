# miniaudio (vendored)

Single-header audio playback library by David Reid, used by the x64 build as
the backend behind the Miles Sound System API subset in `Dependencies/Miles`
(`MilesEmulation.cpp`), because `mss32.dll` only exists as a 32-bit DLL.

- Version: 0.11.22 (2025-02-24)
- Source:  https://github.com/mackron/miniaudio/blob/0.11.22/miniaudio.h
- License: public domain (Unlicense) or MIT No Attribution, see `LICENSE`

Only `miniaudio.h` is vendored, unmodified. The implementation is compiled
once, in `Dependencies/Miles/miniaudio_impl.c`.
