# Vendored ATL / MFC x64 toolchain

> **Not in git:** Microsoft's libraries cannot be redistributed, so `atlmfc/` is ignored.
> Create it once with `python scripts/win64/fetch-atlmfc-x64.py` (see also `SETUP.md`).

This directory holds the ATL/MFC **x64** headers and import libraries needed to
build the MFC-based targets of the 64-bit port (WorldBuilder, W3DView, wdump,
ParticleEditor, DebugWindow).

```
atlmfc/
  include/        ATL + MFC headers (afx.h, atlbase.h, afxres.h, ...)
  lib/x64/        x64 import libraries
```

## Why this is vendored

Two independent problems make MFC un-linkable on a stock VS 2022 install:

1. **Build Tools does not install ATL/MFC by default.** They are an optional
   individual component.
2. **VS 2022 no longer ships the MBCS (ANSI) MFC libraries.** The `mfc140.lib`
   that `afx.h` auto-links under `_AFXDLL && !_UNICODE` is absent; only the
   Unicode `mfc140u.lib` ships. This is the actual blocker for
   `cannot open file 'mfc140.lib'`.

Switching the affected targets to `_UNICODE` was tried and **rejected**:
`Core/Libraries/Source/WWVegas/WWLib/wwstring.h`'s `StringClass` declares
`TCHAR*` and `WCHAR*` overloads side by side, which become redefinitions when
`TCHAR == WCHAR == wchar_t`, and the same class is linked by both the game
(ANSI) and the tools — two different `TCHAR` meanings is an ODR/ABI violation.

## Contents

Taken from the official Visual Studio channel packages:

| Package | Provides |
|---|---|
| `Microsoft.VC.14.44.17.14.ATL.Headers.base` | ATL headers |
| `Microsoft.VC.14.44.17.14.MFC.Headers.base` | MFC headers |
| `Microsoft.VC.14.44.17.14.ATL.X64.base` | `atls.lib`, ATL static libs |
| `Microsoft.VC.14.44.17.14.MFC.X64.base` | Unicode MFC (`mfc140u.lib`, ...) |
| `Microsoft.VC.14.44.17.14.MFC.MBCS.X64.base` | **ANSI MFC** (`mfc140.lib`, `mfcs140.lib`, `MFCM140.lib`, `nafxcw.lib`) |

The snapshot only keeps what the `_AFXDLL` (dynamic, ANSI) configuration
actually links against, which is roughly 22 MB. The static MFC libraries
(`nafxcw.lib`, `uafxcw.lib`, ~180 MB combined) are intentionally omitted — they
are not used here.

Currently vendored libraries (`lib/x64/`):

```
mfc140.lib     MFC, ANSI, dynamic   <- the one VS 2022 no longer ships
mfcs140.lib    MFC static-override helpers
MFCM140.lib    MFC managed
atls.lib       ATL static
afxnmcd.lib    MFC non-MFC-dependent helpers
```

## Restoring / rebuilding the snapshot

The snapshot is not a hand-edited artifact. To rebuild it from the official
channel:

```bash
python scripts/win64/fetch-atlmfc-x64.py
```

The script resolves the current Visual Studio channel manifest, picks the
newest matching `ATL`/`MFC` x64 packages (including the MBCS one), unpacks the
`.vsix` payloads and merges them into `atlmfc/`. Add `--all` to also merge the
large static Unicode libraries.

It requires internet access; once the snapshot exists, the build itself is
fully offline.

## Version pinning

The libraries are built for the MSVC toolset **14.44.35207** (VS 2022 17.14).
Import libraries are largely toolset-version tolerant, but if the build ever
fails with unresolved `__imp_` MFC symbols after a toolset upgrade, re-run
`fetch-atlmfc-x64.py` to pull a matching version.
