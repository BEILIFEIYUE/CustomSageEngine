# Minimal Direct X 8 SDK (OpenCNC trim)

A minimal excerpt of the DirectX 8 SDK headers. In OpenCNC nothing here talks to
DirectX: these headers only declare the Direct3D 8 interface that the engine's
renderer (`WW3D2`) is written against. The implementation of that interface is
the Vulkan backend in `Core/Libraries/Source/WWVegas/WW3D2/vulkan/` (shipped as
the game's own `d3d8.dll`).

What is left is exactly what the engine and the backend include:

| Header | Used for |
|---|---|
| `d3d8.h`, `d3d8types.h`, `d3d8caps.h` | the Direct3D 8 interfaces, types and caps |
| `d3dx8.h`, `d3dx8core.h`, `d3dx8math.h(.inl)`, `d3dx8tex.h` | the D3DX helpers implemented in `vulkan/d3dx8_compat.cpp` |
| `dinput.h` | DirectInput (keyboard/mouse), not part of Direct3D |

Removed in OpenCNC as DirectX 8 leftovers: the 32-bit import libraries
(`d3d8.lib`, `d3dx8.lib`, `dinput8.lib`, `dxguid.lib`; x64 links the Windows
SDK's `dinput8`/`dxguid`), the unused D3DX mesh/shape/effect headers and
`dxfile.h`, and the `extra/` folder (DirectDraw, DirectSound, D3D7 and old D3DX
headers that the Windows SDK provides or nothing includes).

It is not endorsed or approved by Microsoft or EA, use at your own risk.
