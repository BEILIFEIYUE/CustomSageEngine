# 64 位（x64）编译与测试脚本

编译系统是 xmake（配置在仓库根目录的 `xmake.lua` 和 `xmake/targets.lua`，详见 `xmake/README.md`）。这里的脚本负责一键编译、产物检查和冒烟测试。

## 准备（每台机器一次）

| 需要 | 安装方法 |
|---|---|
| Visual Studio 2022 或 Build Tools | 勾选"使用 C++ 的桌面开发" |
| xmake | `winget install xmake` |
| Rust | 安装 rustup，默认目标 `x86_64-pc-windows-msvc` |
| Python 3 | 运行检查脚本和下载脚本 |
| FFmpeg（过场视频） | `python scripts/win64/fetch-ffmpeg.py` |

ATL/MFC 用仓库自带的 `Dependencies/x64-toolchain/atlmfc`（原因见文末）。不需要开发者命令行，xmake 会自己找到 MSVC 和 Windows SDK。

## 快速开始（Git Bash）

```bash
./scripts/win64/build-all.sh       # 编译 + 检查每个产物都是 x64
./scripts/win64/smoketest.sh       # Vulkan 后端冒烟测试（需要支持 Vulkan 的显卡）
```

`build-all.sh -r` 全部重新编译。只想用 xmake 本身：`xmake`、`xmake -r`、`xmake build z_generals`。

## 脚本

| 文件 | 作用 |
|---|---|
| `build-all.sh` | `xmake f` + `xmake`，然后用 `verify-pe.py` 检查 `build/xmake/GeneralsMD` 和 `build/xmake/Core` 下所有 exe/dll 都是 PE32+/AMD64，任何一个不是就返回非零 |
| `smoketest.sh` | 在 `build/xmake/GeneralsMD` 里运行 `z_vk8_smoketest.exe`，返回它的退出码 |
| `verify-pe.py` | 检查 PE 文件的位数和机器类型 |
| `fetch-ffmpeg.py` | 下载预编译的 LGPL FFmpeg 到 `Dependencies/x64-deps/ffmpeg`（不进 git） |
| `fetch-atlmfc-x64.py` | 重新生成仓库自带的 ATL/MFC 快照 |
| `gen_shaders.py` | 生成 Vulkan 后端内嵌的 SPIR-V 着色器 |
| `install-vscode-config.bat` | 把 `vscode/` 里的配置复制到 `.vscode/`（已有的文件不覆盖） |

## 在 IDE 里使用

- **VS Code**：运行 `scripts\win64\install-vscode-config.bat`，装推荐的扩展（xmake、C/C++）。`Ctrl+Shift+B` 编译并刷新 IntelliSense；`F5` 用调试器启动游戏（先设置环境变量 `GENERALS_ZH_DIR` 为 Zero Hour 安装目录）。
- **Visual Studio**：`xmake project -k vsxmake build/xmake/vs`，打开生成的解决方案。
- **其他（CLion、clangd）**：`xmake project -k compile_commands build/xmake`。

## 产物

| 目录 | 内容 |
|---|---|
| `build/xmake/GeneralsMD/` | `generalszh.exe`、`WorldBuilderZH.exe`、`W3DViewZH.exe`、`guiedit.exe`、`imagepacker.exe`、`mapcachebuilder.exe`、`wdump.exe`、`z_vk8_smoketest.exe`、FFmpeg DLL |
| `build/xmake/Core/` | `DebugWindow.dll`、`ParticleEditor.dll` |

运行游戏：在 Zero Hour 安装目录里启动 `generalszh.exe -useCwd -win`（游戏默认会切换到 exe 所在目录，那里没有 .big 文件）。

## Vulkan 后端

引擎的渲染代码（`WW3D2/`）沿用 Direct3D 8 的状态模型（渲染状态、纹理阶段、可锁定的资源），但不再依赖 DirectX：

1. **`WW3D2/gfx/`**：引擎自己的渲染设备（`GfxDevice`、`GfxTexture`、`GfxSurface` 等）和类型（`gfxtypes.h`，由 `tools/gfx/gen_gfxtypes.py` 生成），见 `tools/gfx/README.md`。`GfxWrapper::Init()` 直接调用 `GfxCreateAdapter()`。
2. **`gfx/gfx_draw.cpp`、`gfx/gfx_texture.cpp`、`gfx/gfx_support.cpp`**：设备、纹理、绘制状态的实现，把每次 `Draw*Primitive*` 转成 Vulkan 绘制。
3. **`vulkan/vk8_core.cpp` / `vk8_draw.cpp` / `vk8_texture.cpp` / `vk8_program.cpp`**：Vulkan 1.3 设备、交换链、动态渲染、管线、描述符和显存管理。所有 Vulkan 函数在运行时取得，编译不需要 Vulkan SDK。
4. **`vulkan/shaders/`**：模拟固定管线（矩阵约定、纹理阶段混合、雾、光照、纹理坐标生成）。

### 冒烟测试

`z_vk8_smoketest.exe` 依次检查：矩阵和向量函数（`gfx/gfxx.cpp`）；直接驱动 Vulkan 60 帧；按游戏的方式创建 Gfx 设备并呈现 60 帧；通过 Gfx 设备绘制并逐像素检查颜色、朝向、剔除和像素中心规则；纹理格式、阶段混合、混合、alpha 测试、深度、模板。全部 `[PASS]` 且退出码 0 才算通过。设置 `VK8_TRACE_STDERR=1` 可以实时看到后端日志。

## 为什么仓库里带了 ATL/MFC

MFC 工具（WorldBuilder、W3DView、wdump、ParticleEditor、DebugWindow）开箱即用会链接失败：

1. Build Tools 默认不装 ATL/MFC。
2. 即使装了，VS 2022 也不再附带 MBCS（ANSI）版 MFC 导入库 `mfc140.lib`，只有 Unicode 版 `mfc140u.lib`。

改成 `_UNICODE` 不可行：`WWLib/wwstring.h` 的 `StringClass` 同时声明了 `TCHAR*` 和 `WCHAR*` 重载，`TCHAR == WCHAR` 时会重复定义，而且这个类同时被游戏（非 Unicode）和工具链接。所以仓库里带了 MBCS 版的快照，见 `Dependencies/x64-toolchain/README.md`，用 `fetch-atlmfc-x64.py` 可以重新生成。

## 常见问题

- **`xmake not found`**：`winget install xmake`，然后重开终端。
- **`FFmpeg not found ... run: python scripts/win64/fetch-ffmpeg.py`**：照提示运行下载脚本。
- **`cannot open file 'mfc140.lib'`**：ATL/MFC 快照不完整，运行 `python scripts/win64/fetch-atlmfc-x64.py`。
- **找不到 cargo**：安装 rustup；脚本会自动使用 `%USERPROFILE%\.cargo\bin`。
- **VS 升级后编译器找不到**：`xmake global --clean` 清掉缓存的 VS 环境。
