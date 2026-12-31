# Minimal DirectX 8 SDK excerpt (CustomSageEngine)

Nothing in CustomSageEngine includes Direct3D 8 any more: the renderer uses its own device
(`Core/Libraries/Source/WWVegas/WW3D2/gfx/`) on top of Vulkan.

| File | Used for |
|---|---|
| `dinput.h` | DirectInput (keyboard), used by the engine; not part of Direct3D |
| `d3d8-reference/d3d8.h`, `d3d8types.h`, `d3d8caps.h` | not on any include path. Reference input for `tools/gfx/gen_gfxtypes.py`, which writes the values and layouts the renderer's state model uses into `gfx/gfxtypes.h`, and for `tools/gfx/check_gfxtypes.py`, which verifies them |

Removed in CustomSageEngine: the 32-bit import libraries, the D3DX headers (the helpers the
engine uses are in `gfx/gfxx.*`), the D3DX mesh/shape/effect headers, `dxfile.h`
and the `extra/` folder.

It is not endorsed or approved by Microsoft or EA, use at your own risk.
