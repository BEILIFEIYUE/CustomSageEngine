# 变更记录 — 2026-10-17：删除 CMake、清理 DX8 残留、改用 xmake 自动编译

三件事：
1. 删除 CMake，编译和测试流程全部改用 xmake；
2. 删除 DirectX 8 残留；
3. 把 GitHub 上一直失败的自动编译换成 xmake 版本。

| 项目 | 状态 |
|---|---|
| 删除文件 | 144 个：CMake 126 个，DX8 残留 18 个。均可从 git 历史找回，最后包含它们的提交是 `a84cfc916` |
| 从零完整编译（`build-all.sh -r`） | 98 秒，`build ok` |
| 产物检查 | 16 个文件（11 个程序 + 5 个 FFmpeg DLL）全部 PE32+/AMD64 |
| 冒烟测试（`smoketest.sh`） | ALL CHECKS PASSED，exit 0 |
| 游戏 | 回放 `test1.rep` 60 秒，画面、音乐、音效正常 |
| GitHub Actions | 新的 `ci.yml` 已写好、语法检查通过；要推送后才能在 GitHub 上第一次真正运行 |

---

## 一、删除 CMake，改用 xmake

### 删除的文件（126 个）

| 类别 | 文件 |
|---|---|
| 各目录的 `CMakeLists.txt` | 84 个：Core、GeneralsMD、Dependencies（Bink、DbgHelp、MaxSDK、Miles、Precompiled、Usp10、Utility）、resources、Tests、Benchmarks，以及 `min-dx8-sdk` 里的 1 个 |
| `cmake/` 整个目录 | 27 个 `.cmake` 文件（编译选项、FetchContent、Vulkan、Rust、FFmpeg、MinGW 工具链等） |
| 根目录 | `CMakePresets.json`、`vcpkg.json` |
| `resources/gitinfo/git_watcher.cmake` | gitinfo 改由 xmake 规则 `cse.gitinfo` 生成 |
| `scripts/win64/` | `configure.sh`、`build.sh`、`env.sh`（xmake 自己找编译器，不再需要拼环境变量） |
| `scripts/` | `docker-build.sh`、`docker-install.sh`、`dockerbuild.sh`（上游用 Docker + Wine 编译 32 位版的脚本） |
| `.github/workflows/` | 6 个上游工作流，见第三部分 |

**保留的 CMake 文件**：`Dependencies/x64-deps/` 下 gamespy、googletest、googlebenchmark、stb 自带的 CMake 文件。这些是第三方库的原样快照，不参与我们的编译，删了反而和上游对不上。另外 `scripts/clang-tidy-plugin/` 是独立的 clang-tidy 插件，需要对着 LLVM 单独编译，和游戏编译无关，也原样保留。

### 新的编译和测试流程

| 文件 | 内容 |
|---|---|
| `scripts/win64/build-all.sh` | 重写：`xmake f` + `xmake`，然后用 `verify-pe.py` 检查 `build/xmake/GeneralsMD` 和 `build/xmake/Core` 下所有 exe/dll 都是 x64。`-r` 全部重编 |
| `scripts/win64/smoketest.sh` | 新增：在 `build/xmake/GeneralsMD` 里运行 `z_vk8_smoketest.exe` |
| `scripts/win64/vscode/` | 改为 xmake 扩展（`tboox.xmake-vscode`）：IntelliSense 读 `build/xmake/compile_commands.json`；新增 `tasks.json`（`Ctrl+Shift+B` 编译）；`launch.json` 直接启动 `build/xmake/GeneralsMD/customsageengine.exe`，启动前先编译 |
| `scripts/win64/install-vscode-config.bat` | 多复制一个 `tasks.json` |
| `scripts/win64/README.md` | 重写，改为中文，按 xmake 流程说明 |
| `scripts/win64/fetch-ffmpeg.py` | 说明文字改为 xmake |
| `README.md` | "Building" 一节改为 xmake 流程；更新当前状态说明；删掉只适用于 CMake 预设的 Tracy 说明 |
| `TESTING.md` | 开头加说明：上游的单元测试和基准测试原来靠 CMake 编译，目前还没有 xmake 目标 |
| `.github/copilot-instructions.md` | 编译说明改为 xmake |

本机的自动测试流程（`build/claude-build.sh`、`claude-rungame.sh`、`run-zh-x64.bat`）也改成用 `build/xmake` 下的产物。这些文件在 `build/` 里，不进 git。

**少了的功能**：
- `Tests/`、`Benchmarks/` 下的单元测试和基准测试。之前在 x64 移植中本来就是关闭的，现在没有编译入口；需要时可以在 `xmake/targets.lua` 里加目标。
- 上游的 32 位（VC6/win32）预设和 MinGW 交叉编译。

## 二、DX8 残留清理

先说明一点：引擎的渲染代码（`WW3D2/` 里的 `dx8wrapper`、`dx8renderer`、`dx8caps` 等）是按 Direct3D 8 接口写的，这套接口现在由我们的 Vulkan 后端实现（`WW3D2/vulkan/`，以游戏自带的 `d3d8.dll` 形式提供）。这部分不是残留，而是引擎和 Vulkan 后端之间的接口，所有 `dx8*.cpp` 都在编译、都在使用。要彻底去掉 D3D8 这一层，需要重写整个 WW3D2 渲染层，不在这次范围内。

这次删掉的是**不再被使用**的 DirectX 8 遗留物（18 个文件）：

| 文件 | 为什么删 |
|---|---|
| `min-dx8-sdk/d3d8.lib`、`d3dx8.lib`、`dinput8.lib`、`dxguid.lib` | 32 位导入库，x64 链接不了；x64 用的是 Windows SDK 自带的 `dinput8`、`dxguid` |
| `min-dx8-sdk/d3dx8mesh.h`、`d3dx8shape.h`、`d3dx8effect.h`、`dxfile.h` | D3DX 网格、几何体、特效接口，引擎一个都没用。唯一用到的 `D3DXGetFVFVertexSize` 声明已移到 `d3dx8.h` |
| `min-dx8-sdk/extra/`（7 个） | DirectDraw、DirectSound、D3D7 和旧版 D3DX 头文件，不在任何头文件搜索路径里；`ddraw.h`、`dsound.h` 实际用的是 Windows SDK 的版本 |
| `WW3D2/DX8 Rationalizations.txt`、`DX8 Status.txt`、`DX8ToolModifications.txt` | 2001 年 EA 内部关于 DX8 移植的笔记 |
| `cmake/dx8.cmake`（计入第一部分） | 从网上拉取 DX8 SDK 的 CMake 脚本 |

`min-dx8-sdk/README.md` 改写，说明剩下的每个头文件分别用在哪里。

保留的相关内容：三个 MFC 工具 `StdAfx.h` 里的 `#define _d3d9TYPES_H_`。它防止 MFC 头文件拉进 Windows SDK 的 `d3d9types.h`，否则会和 D3D8 类型重复定义，仍然需要。

## 三、GitHub 自动编译

原来的红叉来自上游的工作流：它们用 CMake 编译 32 位版（VC6 和 win32 预设），还会跑回放兼容性检查和周发布，在我们的 64 位 xmake 仓库上必然失败。

| 处理 | 文件 |
|---|---|
| 删除 | `build-historical.yml`、`reusable-build-toolchain.yml`、`reusable-check-replays.yml`、`weekly-release.yml`、`validate-pull-request.yml`、`valid-tags.txt`（最后两个是上游的 PR 标题格式检查） |
| 重写 | `ci.yml` |

新的 `ci.yml`：推送到 `main`、对 `main` 的 PR、手动触发时运行，在 `windows-2022` 上依次：
1. 安装 xmake、Rust；
2. 下载 FFmpeg（带缓存）；
3. 跑 Rust 内存库的单元测试；
4. `scripts/win64/build-all.sh` 编译并检查全部产物都是 x64；
5. 上传编译出的 exe/dll/pdb，保留 14 天，可在 Actions 页面下载。

GitHub 的托管机器没有显卡，所以不跑 Vulkan 冒烟测试，这一项仍在本机执行。

**注意**：这个工作流只在本地做了语法检查，第一次真正运行要等推送之后。如果失败，把 Actions 页面的报错发给我。

## 四、验证记录

| 检查 | 结果 |
|---|---|
| `scripts/win64/build-all.sh -r`（全部重编） | 98 秒，`build ok`，exit 0 |
| `verify-pe.py` | All 16 file(s) are valid 64-bit (PE32+ / AMD64) images |
| `scripts/win64/smoketest.sh` | ALL CHECKS PASSED，exit 0 |
| 回放 `test1.rep` | 60 秒，对局画面正常，声卡和音乐正常 |
| `ci.yml` | YAML 语法检查通过 |
| 第一次编译失败 | `vk8_smoketest.cpp` 找不到 `D3DXGetFVFVertexSize`（声明原在被删的 `d3dx8mesh.h`），已把声明移到 `d3dx8.h` 后通过 |
