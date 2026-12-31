# 变更记录 — 2026-10-17：编译系统迁移到 xmake

新增一套 xmake 编译配置，与现有 CMake 并行。两边编出的程序一致，CMake 暂时保留做对照，确认后再删除。

| 项目 | 状态 |
|---|---|
| 提交 | `7ba0d3054`（本地，尚未推送） |
| 工具版本 | xmake 3.1.2，MSVC（VS 2022），Rust 1.99.1 |
| 从零完整编译 | 101 秒，无报错 |
| 产物 | 11 个程序 + 5 个 FFmpeg DLL，全部 PE32+/AMD64 |
| 冒烟测试 | `z_vk8_smoketest.exe` → ALL CHECKS PASSED |
| 游戏 | xmake 编出的 `customsageengine.exe` 回放 75 秒，画面和声音正常 |
| 与 CMake 对比 | 产物大小相差不到 0.1%，编译警告无新增 |
| CMake | 保留，未改动 |

---

## 一、为什么换

- CMake 配置分散在几十个 `CMakeLists.txt` 和 `cmake/*.cmake` 里，改一个编译选项要跨好几个文件找。
- 现有流程要先用 `scripts/win64/env.sh` 拼出 MSVC、Windows SDK、ATL/MFC 的路径才能编译。
- xmake 一个配置文件就能描述全部目标，会自己找到 MSVC 和 Windows SDK，并且能直接生成 Visual Studio 工程和 VS Code 索引。

## 二、怎么迁移的

没有手工照抄 CMake 配置，而是从 CMake 实际生成的编译图（`build.ninja`）自动转换：

1. 读取每个源文件实际使用的编译选项、宏定义和头文件目录。
2. 读取每个程序、DLL、静态库实际链接的库和链接选项。
3. 按目标逐个生成 xmake 配置，再对照检查同一目标内各文件的选项是否一致（全部一致，没有特例）。

这样每个文件的编译方式、每个产物的链接方式都和 CMake 相同，不会因为漏抄一个宏或一个库导致行为差异。

几处需要特别处理的地方：

| CMake 原来的做法 | xmake 的做法 |
|---|---|
| 17 个 GameSpy 对象库合成一个 `gamespy.lib` | 合并为一个静态库目标 `gamespy` |
| 每个目标自动生成预编译头 `cmake_pch.hxx` | 内容一致的头文件放在 `xmake/pch/`，用 `set_pcxxheader` 指定 |
| 编译时用 `midl.exe` 生成浏览器 COM 接口文件 | 生成内容固定，直接放进 `xmake/generated/`，不再需要 midl |
| 配置时写出 `BuildVersion.h`、`GeneratedVersion.h` | 内容固定，放进 `xmake/generated/` |
| `git_watcher.cmake` 生成 `gitinfo.cpp` | xmake 规则 `cse.gitinfo` 加载时调用 git 生成，内容不变就不重写 |
| `cmake/ggc-memory.cmake` 调用 cargo | 目标 `cse_memory` 调用 cargo，链接库自动传给依赖它的程序 |
| `cmake/ffmpeg-x64.cmake` 配置时复制 DLL | 目标 `ffmpeg` 编译时复制 DLL；找不到 FFmpeg 时直接报错，并提示运行下载脚本 |
| `liblzhl` 和 `resources` 没有加 `/std:c++20`（MSVC 默认 C++14） | 这两个目标单独设为 C++14，与原来一致 |
| CMake 列出但实际不存在的头文件目录 | 省略 |

## 三、新增的文件

| 文件 | 内容 |
|---|---|
| `xmake.lua`（仓库根目录） | 公共设置：Release 编译选项（`/O2 /Ob2 /EHsc /Zc:__cplusplus`）、`/MD` 运行库、链接选项（`/DEBUG /OPT:REF /OPT:ICF`）、仓库自带的 ATL/MFC、`cse_memory`（Rust）、`ffmpeg`、`cse.gitinfo` 规则 |
| `xmake/targets.lua` | 37 个编译目标，每个目标的源文件、宏、头文件目录、依赖、系统库、链接选项 |
| `xmake/pch/*.h` | 8 个目标的预编译头（core_debug、core_profile_legacy、core_wwlib、z_gameengine、z_gameenginedevice、z_ww3d2、z_w3dview、z_worldbuilder） |
| `xmake/generated/` | `BuildVersion.h`、`GeneratedVersion.h`、`EABrowserDispatch/`、`EABrowserEngine/` |
| `xmake/README.md` | 使用说明 |

修改的文件：`docs/DEVLOG.md`（增加本次记录）。没有改动任何源代码和 CMake 文件。

## 四、怎么用

**准备（每台机器一次）**

1. Visual Studio 2022，勾选"使用 C++ 的桌面开发"。
2. Rust：安装 rustup，默认目标 `x86_64-pc-windows-msvc`。
3. xmake：`winget install xmake`。
4. FFmpeg：`python scripts/win64/fetch-ffmpeg.py`。

不需要打开开发者命令行，也不需要 `env.sh`。

**常用命令（在仓库根目录）**

| 命令 | 作用 |
|---|---|
| `xmake` | 编译（只重编改过的部分） |
| `xmake -r` | 全部重新编译 |
| `xmake build z_customsageengine` | 只编游戏本体 |
| `xmake project -k vsxmake build/xmake/vs` | 生成 Visual Studio 工程 |
| `xmake project -k compile_commands build/xmake` | 生成 VS Code / clangd 用的 `compile_commands.json` |

**产物位置**

- `build/xmake/GeneralsMD/`：`customsageengine.exe`、`d3d8.dll`、`WorldBuilder.exe`、`W3DView.exe`、`guiedit.exe`、`imagepacker.exe`、`mapcachebuilder.exe`、`wdump.exe`、`z_vk8_smoketest.exe`、FFmpeg DLL
- `build/xmake/Core/`：`DebugWindow.dll`、`ParticleEditor.dll`

**加新源文件**：在 `xmake/targets.lua` 对应目标里加一行 `add_files(path.join(CSE_ROOT, "路径/文件.cpp"))`。

## 五、验证记录

| 检查 | 结果 |
|---|---|
| 从零完整编译（删除全部 xmake 输出后） | 101 秒，`build ok` |
| 无改动时再编译 | 约 2 秒 |
| `verify-pe.py` 检查全部产物 | 16 个文件全部 PE32+/AMD64 |
| `z_vk8_smoketest.exe` | ALL CHECKS PASSED，exit 0 |
| 用 xmake 产物跑回放 `test1.rep` | 75 秒，对局画面正常，声卡和音乐正常 |
| 产物大小对比（CMake / xmake） | customsageengine.exe 7,894,016 / 7,891,456；d3d8.dll 167,424 / 166,912；WorldBuilder.exe 7,867,392 / 7,864,832；guiedit.exe 4,274,688 / 4,273,664 |
| 生成 VS 工程和 `compile_commands.json` | 均成功 |
| 编译警告 | 与 CMake 相同（W3DView、WWAudio、WorldBuilder 里原有的指针截断等警告），无新增 |

链接 MFC 工具时会出现 `LNK4099`（仓库自带的 `atls.lib` 没有附带 PDB），只影响调试信息，与 CMake 下相同。

## 六、下一步（等待确认）

1. 删除 CMake：所有 `CMakeLists.txt`、`cmake/` 目录、`CMakePresets.json`，以及 `scripts/win64` 中基于 CMake 的脚本。删除前列出完整清单确认；删掉的文件都能从 git 历史找回。
2. 把编译测试流程（`build-all.sh`、冒烟测试、验证脚本）和 VS Code 配置改成调用 xmake。
