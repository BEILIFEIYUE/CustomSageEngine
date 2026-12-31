# tools/gfx — 渲染设备的名字与类型

引擎的渲染设备在 `EngineCore/Libraries/Source/WWVegas/WW3D2/gfx/`（`gfx.h`、`gfxx.h`、`gfxtypes.h`）。
它沿用 Direct3D 8 的状态模型，但不再依赖任何 D3D8 头文件、COM 接口或 d3d8.dll。

| 脚本 | 作用 |
| --- | --- |
| `rename_d3d.py` | 把源码里的 D3D8 名字改成引擎名字（`IDirect3DTexture8` → `GfxTexture`，`D3DRS_ZENABLE` → `GFXRS_ZENABLE`，`D3DXMATRIX` → `GfxMatrix4`……）。已经对全部源码执行过；以后合并上游代码时再对新文件执行一次即可。 |
| `gen_gfxtypes.py` | 扫描源码里用到的 `GFX*` 名字，从 `Dependencies/x64-deps/min-dx8-sdk/d3d8-reference` 查出它们在 D3D8 中的数值和结构布局，生成 `gfx/gfxtypes.h`（只生成用到的名字，数值写成计算后的数字）。需要带 Windows 头文件的编译器做预处理，默认 `x86_64-w64-mingw32-g++`。 |
| `check_gfxtypes.py` | 生成一个 C++ 文件，用 `static_assert` 逐项核对 `gfxtypes.h` 与 D3D8 头文件的数值、结构大小和字段偏移；用 MinGW 编译通过即为一致。 |

代码开始使用一个还没声明的 `GFX*` 名字时：

```
python3 tools/gfx/gen_gfxtypes.py --sdk Dependencies/x64-deps/min-dx8-sdk/d3d8-reference \
        --out EngineCore/Libraries/Source/WWVegas/WW3D2/gfx/gfxtypes.h EngineCore
python3 tools/gfx/check_gfxtypes.py
x86_64-w64-mingw32-g++ -std=c++20 -fsyntax-only -Wno-invalid-offsetof \
        -I Dependencies/x64-deps/min-dx8-sdk/d3d8-reference -I EngineCore/Libraries/Source/WWVegas/WW3D2/gfx /tmp/gfxcheck.cpp
```
