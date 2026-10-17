# 用 xmake 编译

## 准备（每台机器一次）

1. Visual Studio 2022，勾选"使用 C++ 的桌面开发"。
2. Rust：安装 rustup，默认目标 `x86_64-pc-windows-msvc`。
3. xmake：`winget install xmake`。
4. FFmpeg（过场视频）：`python scripts/win64/fetch-ffmpeg.py`。

ATL/MFC 用仓库自带的 `Dependencies/x64-toolchain/atlmfc`，不需要另外安装。
不需要打开"开发者命令行"，xmake 会自己找到 MSVC 和 Windows SDK。

## 日常使用

在仓库根目录：

| 命令 | 作用 |
|---|---|
| `xmake` | 增量编译全部目标（Release x64） |
| `xmake -r` | 全部重新编译 |
| `xmake build z_generals` | 只编译游戏本体（目标名见 `xmake/targets.lua`） |
| `xmake project -k vsxmake build/xmake/vs` | 生成 Visual Studio 解决方案 |
| `xmake project -k compile_commands build/xmake` | 生成 VS Code / clangd 用的 `compile_commands.json` |

## 产物

- `build/xmake/GeneralsMD/`：`generalszh.exe`、`d3d8.dll`、各工具 exe、`z_vk8_smoketest.exe`、FFmpeg DLL
- `build/xmake/Core/`：`DebugWindow.dll`、`ParticleEditor.dll`

## 文件说明

| 文件 | 内容 |
|---|---|
| `xmake.lua`（仓库根目录） | 公共设置：编译选项、运行库、ATL/MFC、Rust 内存库、FFmpeg、gitinfo 生成规则 |
| `xmake/targets.lua` | 每个编译目标的源文件、宏、头文件目录、链接库 |
| `xmake/pch/*.h` | 各目标的预编译头 |
| `xmake/generated/` | 原来由 CMake 在编译时生成、内容固定的文件（MIDL 生成的浏览器接口、版本号头文件） |

`xmake/targets.lua` 是从 CMake 的完整编译图（每个文件实际用到的宏、头文件目录、链接库）自动转换出来的，之后手工维护。加新源文件时，在对应目标里加一行 `add_files(...)`。
