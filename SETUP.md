# OpenCNC 编译与测试环境配置

从 GitHub 克隆 OpenCNC 以后，照这份说明在自己的 Windows 机器上编译、运行，并用回放 CRC 和测试场景确认改动没有改变游戏逻辑。

同一个 `generalszh.exe` 有两种模式，按启动时的工作目录决定：

- **将军模式**：工作目录是零点行动的安装目录（有 `INIZH.big`）。见第四节。
- **红警 3 模式**：工作目录里没有 `INIZH.big`（用仓库里的 `GeneralsMD\RA3Base`），游戏数据从红警 3 的安装目录读。见第五节。

## 一、准备

| 需要 | 说明 |
|---|---|
| Windows 10 / 11（x64） | |
| Visual Studio 2022 或 Build Tools 2022 | 勾选"使用 C++ 的桌面开发"。ATL/MFC 不用在安装程序里另选，见第二节 |
| [xmake](https://xmake.io) | `winget install xmake`，装完重开终端 |
| Python 3 | 下载脚本、检查脚本、`tools/` 下的离线工具要用 |
| Git for Windows | 仓库里的 `.sh` 脚本都在它带的 Git Bash 里运行 |
| 显卡 | 支持 Vulkan 1.3，驱动要新（大致是 NVIDIA GTX 900、AMD RX 400、Intel 6 代核显及以上）。不用装 Vulkan SDK |
| 将军 + 零点行动 1.04 | 将军模式要用。两个都要装（零点行动启动时还要加载原版将军的 `.big`），Generals Gold、The First Decade、Ultimate Collection 都可以 |
| 红警 3 1.12 | 红警 3 模式要用。维护者的基线是英文版（`RA3_english_1.12.SkuDef`），见第五节 |

## 二、取代码和依赖

```bash
git clone https://github.com/RA3-Expedition/OpenCNC.git
cd OpenCNC
python scripts/win64/fetch-ffmpeg.py       # 必需：过场视频用的 FFmpeg
python scripts/win64/fetch-atlmfc-x64.py   # 必需：WorldBuilder 等 MFC 工具链接时要用
python scripts/win64/fetch-upscalers.py    # 可选：DLSS、FSR 的运行库，没有就不提供这两项
```

- 这三样都不进 git，每台机器下载一次。ATL/MFC 是微软的库，不能放进仓库；脚本从微软官方的 VS 安装包里取，包括 VS 2022 已经不带的 MBCS 版 `mfc140.lib`。
- 子模块 `GeneralsReplays` 是上游的原版录像，编译和下面的测试都用不到，克隆时不用加 `--recursive`。
- 红警 3 的着色器已经转换好、放在仓库里（`RA3EffectData.cpp` 等），编译不需要 DXC。

## 三、编译

```bash
./scripts/win64/build-all.sh      # 编译，再检查每个产物都是 x64；加 -r 全部重新编译
./scripts/win64/smoketest.sh      # Vulkan 后端冒烟测试：全部 [PASS]、退出码 0 才算通过
```

- 只用 xmake 也可以：`xmake`、`xmake -r`、`xmake build z_generals`。不需要开发者命令行，xmake 自己找 MSVC 和 Windows SDK。
- 产物在 `build/xmake/GeneralsMD/`（`generalszh.exe`、`WorldBuilderZH.exe`、`W3DViewZH.exe` 等）和 `build/xmake/Core/`。
- IDE：
  - **VS Code**：运行 `scripts\win64\install-vscode-config.bat`，装推荐的扩展（xmake、C/C++）；把环境变量 `GENERALS_ZH_DIR` 设成零点行动安装目录，重开 VS Code。`Ctrl+Shift+B` 编译，`F5` 在调试器里启动游戏（将军模式）。
  - **Visual Studio**：`xmake project -k vsxmake build/xmake/vs`，打开生成的解决方案。
  - **CLion、clangd**：`xmake project -k compile_commands build/xmake`。
- 更多编译细节见 `scripts/win64/README.md`、`xmake/README.md`。

## 四、将军模式

### 注册表

64 位的游戏和原版一样，从 **32 位注册表视图**（`WOW6432Node`）读将军和零点行动的安装路径。光盘版、EA App、Steam 的安装程序会写好；直接拷贝来的游戏目录没有，启动时会缺原版将军的数据。检查：

```bash
python scripts/win64/game-registry.py          # 显示现在的值，并检查两个目录里有没有游戏数据
```

缺的话，生成一个 `.reg` 双击导入（Windows 会要管理员确认）：

```bash
python scripts/win64/game-registry.py "C:\Games\Command & Conquer Generals" "C:\Games\Command & Conquer Generals Zero Hour"
# 生成 build/generals-zh-registry.reg
```

红警 3 模式不读这些。

### 运行

工作目录要是零点行动的安装目录。游戏默认会切换到 exe 所在的目录，那里没有 `.big`，所以要加 `-useCwd`（或者用 `-setCwd <目录>` 直接指定）：

```bat
cd /d "C:\Games\Command & Conquer Generals Zero Hour"
<仓库>\build\xmake\GeneralsMD\generalszh.exe -useCwd -win -xres 1280 -yres 720
```

WorldBuilder 一样在零点行动目录里启动，地图路径放在最后：`WorldBuilderZH.exe -useCwd "<地图路径>"`。

## 五、红警 3 模式

### 红警 3 的数据

- `-ra3game <目录>` 指向红警 3 的安装目录（有 `RA3_<语言>_<版本>.SkuDef` 的那个）。引擎在那里找最新的、补丁链完整的 `.SkuDef`；语言按 english、chinese_t、chinese_s……的顺序，`-ra3lang <语言>` 只找这一种。同一个目录里还有起义时刻（`RA3EP1_*`）也没关系，有红警 3 时先用红警 3。
- 要打满 1.12 补丁。维护者的基线录像是 english 1.12 录的；只装了别的语言或版本，录像可能对不上，这时照第六节"自己记基线"做。
- 不读注册表，不需要装将军。

### 运行

工作目录用 `-setCwd` 指向仓库里的 `GeneralsMD\RA3Base`。那里是 OpenCNC 自己写的基础数据（全局常量、音频设置等）和界面的 Lua 脚本，不含 EA 的文件：

```bat
set GAME=<仓库>\build\xmake\GeneralsMD\generalszh.exe
set BASE=<仓库>\GeneralsMD\RA3Base

rem 从主菜单开始
%GAME% -setCwd %BASE% -ra3game "C:\Games\Red Alert 3" -win -xres 1280 -yres 720

rem 跳过片头，直接开一局遭遇战
%GAME% -setCwd %BASE% -ra3game "C:\Games\Red Alert 3" -win -xres 1280 -yres 720 -quickstart -nologo -noshellmap -ra3skirmish map_mp_2_feasel1

rem 跑一个测试场景（不开窗口、全速）
%GAME% -setCwd %BASE% -ra3game "C:\Games\Red Alert 3" -quickstart -nologo -noshellmap -headless -noFPSLimit -ra3skirmish map_mp_2_feasel1 -ra3scenario <仓库>\tools\ra3\scenarios\crush.txt
```

常用参数：

| 参数 | 作用 |
|---|---|
| `-ra3game <目录>`、`-ra3lang <语言>` | 红警 3 的安装目录、语言 |
| `-ra3skirmish <地图>` | 直接开遭遇战。地图写名字（`map_mp_2_feasel1`），或写地图文件 |
| `-ra3scenario <文件>` | 按场景文件布置单位、下命令、检查结果（见下） |
| `-headless`、`-noFPSLimit` | 不开窗口、不限帧率（测试用） |
| `-ra3ui <脚本>` | 运行 `RA3Base\Data\Lua` 下的界面脚本，例如 `tests/window/smoke` |
| `-ra3luatest` | 界面 Lua 的自测，做完退出 |
| `-debugMode` | 调试模式：碰撞格和路径图层、调试窗口、暂停和单步；游戏里 Ctrl+Shift+D 开关 |
| `-perfReport <n>` | 每 n 帧写一行性能统计 |

### 用户数据和 12 人地图

- 红警 3 模式和将军模式共用用户数据目录 `文档\Command and Conquer Generals Zero Hour Data`（"文档"被 OneDrive 重定向时，在重定向后的位置）。录像在 `Replays\`。
- 自己加的红警 3 地图放在 `data\maps\<地图名>\`。原版只有到 6 人的地图，12 人图 `map_mp_12_feasel1` 是用 `tools/maps/add_start_positions.py --ra3` 加出生点改出来的（用法见 `tools/maps/README.md`），在数据包里。

### 测试场景

`tools/ra3/scenarios/*.txt` 是红警 3 的测试场景，大部分功能都靠它们验收：

- 开头几行是注释，写了要用的地图（`-ra3skirmish map_...`，没写就是 `map_mp_2_feasel1`）和要不要开窗口。
- 之后每行一条：`<帧>: <命令>`（帧号默认按每秒 30 帧数，引擎换算成红警 3 每秒 15 个的逻辑帧；场景里写 `timebase: <n>` 可以改），例如 `0: spawn h1 me SovietAntiVehicleVehicleTech1 near start -420 -140`、`70: expect c1 dead`、`75: quit`。
- 跑完在标准错误里写 `[ra3scn] expectations: N passed, M failed`；开 `GGC_CRC_LOG=1` 时标准输出每 100 帧一行 `logic crc frame <帧> <CRC>`。
- 命令的完整写法见 `GeneralsMD/Code/GameEngine/Source/Common/RA3Game.cpp`；电脑 AI、局域网、消息模式这些场景的说明见 `tools/ra3/README.md`。
- `cc3_*`、`kw_*`、`cc4_*` 是 CC3、凯恩之怒、CC4 的场景，要对应的游戏数据（`-cncgame <目录>`）。

## 六、测试

### 数据包

录像、测试图和将军的基线**不在仓库里**（测试图是用 EA 的地图加出生点改出来的，录像离不开它们：录像里记着地图的 CRC 和大小，地图要逐字节相同）。向维护者要一份 `opencnc-testdata` 数据包，照里面的 `README.txt` 放好：

| 文件 | 放到 |
|---|---|
| `test1.rep`、`ocn_6v6_base.rep`、`ocn_6v6_m2.rep`、`ocn_ra3_ai12_m2.rep`、`ocn_ra3_ai12_m3.rep`、`ocn_ra3_ai12_m4.rep` | `文档\Command and Conquer Generals Zero Hour Data\Replays\` |
| `Death Valley 12\`（将军的 12 人图） | `文档\Command and Conquer Generals Zero Hour Data\Maps\` |
| `map_mp_12_feasel1\`（红警 3 的 12 人图） | `文档\Command and Conquer Generals Zero Hour Data\data\maps\` |
| `crc_base_test1.txt`、`crc_base_6v6.txt` | 仓库的 `build\` |

数据包里还有维护者在同一个提交上跑的红警 3 快速场景结果，可以拿来核对自己的环境。

### 回放 CRC：`tools/crccheck_local.sh`

| 名字 | 录像 | 规则 | 检查点 | 和什么比 |
|---|---|---|---|---|
| `test1` | `test1.rep` | 原版规则 | 100 | 基线文件 `crc_base_test1.txt` |
| `6v6` | `ocn_6v6_base.rep` | OpenCNC 规则 1 | 180 | 基线文件 `crc_base_6v6.txt` |
| `6v6m2` | `ocn_6v6_m2.rep` | 规则 2（CORE-MATH） | 181 | 录像里记的 CRC |
| `ra3` | `ocn_ra3_ai12_m2.rep` | 红警 3，规则 2 | 271（每秒 15 个逻辑帧） | 录像里记的 CRC |
| `ra3m3` | `ocn_ra3_ai12_m3.rep` | 红警 3，规则 3（新寻路，2026-11-01 到落地 L 的新对局默认） | 271 | 录像里记的 CRC |
| `ra3m4` | `ocn_ra3_ai12_m4.rep` | 红警 3，规则 4（红警 3 自己的状态机、新物理；落地 L 起新对局默认） | 271 | 录像里记的 CRC |

两个将军的 6v6 录像是 12 个电脑在 Death Valley 12 上打 18000 个逻辑帧；红警 3 的是 12 个电脑在 `map_mp_12_feasel1` 上打 30 分钟。

在 Git Bash 里：

```bash
export GENERALS_ZH_DIR="C:\Games\Command & Conquer Generals Zero Hour"
export RA3_DIR="C:\Games\Red Alert 3"
tools/crccheck_local.sh            # test1、6v6、6v6m2
tools/crccheck_local.sh all        # 再加上 ra3
tools/crccheck_local.sh ra3        # 只放一个
```

每个基准一行结果，全部是"0 个……不同"、`exit 0` 才算通过（这时脚本返回 0）：

```
test1: 100 个检查点，0 个和 crc_base_test1.txt 不同，exit 0
ra3: 271 个检查点，0 个和录像里记的不同，exit 0
```

游戏的完整输出在 `build/crccheck_local/<名字>.txt`；超时、红警 3 语言、基线目录等选项见脚本开头。

### 红警 3 的测试：`tools/ra3/ra3test_local.sh`

用法同样在 Git Bash 里，要先设 `RA3_DIR`（语言不是英文时再设 `RA3_LANG`）：

```bash
tools/ra3/ra3test_local.sh quick before       # 13 个快速场景，结果记在 build/ra3test_local/before
# ……改代码、编译……
tools/ra3/ra3test_local.sh quick after
tools/ra3/ra3test_local.sh compare before after   # 哪些场景的期望或 CRC 变了

tools/ra3/ra3test_local.sh run mine guardian air   # 只跑指定的场景
tools/ra3/ra3test_local.sh twice crush        # 同一个场景跑两次，CRC 要相同（确定性）
tools/ra3/ra3test_local.sh lua                # 界面 Lua 的自测
tools/ra3/ra3test_local.sh record             # 重录红警 3 的基线录像（见下）
```

- 快速场景：`crush stances naval air sub production construction armor veterancy deaths wrecks c4 freeze`，覆盖碾压、姿态、海军、空军、潜艇、生产、建造、护甲、老兵、死亡、残骸、C4、冰冻。每个场景一行：期望通过数、最后的 CRC 和检查点数。现在 `construction` 本来就有 1 项不过，看的是改动前后有没有变。
- `record`：12 个电脑的 `ai6v6` 场景无界面跑两次，两次的 CRC 完全相同，才把第二次的录像换成用户数据里的 `ocn_ra3_ai12_m4.rep`（规则 4；旧的改名留着；`RA3TEST_RULES=2` / `3` 录规则 2 / 3 的 `ocn_ra3_ai12_m2.rep` / `_m3.rep`）。之后再跑一次 `tools/crccheck_local.sh ra3m4`（或 `ra3m3`、`ra3`）确认回放一致。想先试一试、不动现有的基线：设 `RA3TEST_RECORD_TO=<文件>`，新录像只存到那个文件。

### 怎样算通过

- **将军**：`test1`、`6v6`、`6v6m2` 永远不能变。会改变结果的新做法（例如新寻路）要放进 OpenCNC 的规则版本（`RV=`），老录像照旧按原来的规则走。
- **红警 3**：红警 3 的逻辑还在对照原版逐步修，有意改变结果的提交照下面做：
  1. 新做法加一个环境变量开关，回到以前的做法，名字照 `GGC_RA3_<名字>_OLD=1`；
  2. 设开关时 `ra3` 不变：`CRCCHECK_ENV="GGC_RA3_<名字>_OLD=1" tools/crccheck_local.sh ra3`；
  3. 不设开关时从某一帧起不同，这是预期的；用 `ra3test_local.sh record` 重录基线；
  4. 快速场景的期望通过数不比改动前少（`compare`）；
  5. 将军的三个基准照样不变。
- 不想改变结果的提交（重构、提速、画面）：五个基准、快速场景的 CRC 全都不变。
- 提交说明里写清楚跑了哪些、结果如何、为什么变。

### 自己记基线

- **将军**：`test1` 和 `6v6` 用的是 MSVC 运行库的数学函数，结果和 CPU 有关。没有 FMA3 指令的 CPU（一些老的或低端的赛扬、奔腾）从第 2001 帧（test1）、第 3701 帧（6v6）起就和维护者的基线不同，这不是你的改动造成的。先用**没改过的**提交（比如刚克隆的 `main`）编译，记下自己机器上的基线，改完再比：
  ```bash
  tools/crccheck_local.sh base test1 6v6   # 写到 build/crc_base_*.txt；文件已有时要设 CRCCHECK_FORCE=1 才覆盖
  ```
  `6v6m2` 用 CORE-MATH（确定性的数学库），换 CPU 结果也一样。
- **红警 3**：红警 3 的对局用规则 2（CORE-MATH），和 CPU 无关；但游戏数据（语言、版本）不同时 `ra3` 可能对不上。先用没改过的提交跑 `ra3test_local.sh record`，录一个自己的基线，再按上面的步骤比。快速场景也是先在没改过的提交上跑一次当作"before"。
- 录像和代码要对应：维护者有意改红警 3 逻辑时会重录 `ocn_ra3_ai12_m2.rep` / `ocn_ra3_ai12_m3.rep` / `ocn_ra3_ai12_m4.rep`（落地 L 起红警 3 新对局默认规则 4，规则 4 的改动看 `ra3m4`）。拿到的录像和你的代码不是同一个提交时，`ra3` 对不上不一定是你改坏的；向维护者要对应的录像，或者自己 `record`。

## 七、其他工具

维护者开发机上的一批脚本路径写死、经 `tools/runwin.sh` 排队到 Windows 执行，别的机器不能直接用：`tools/crccheck.sh`、`tools/switchmatrix.sh`、`tools/ra3/scnall.sh`、`ra3crc.sh`、`replaycheck.sh`、`lan.sh`、`bench.sh`、`shots.sh`、`maps.sh`、`matrix.py`、`sweep.py`。前三个的功能由 `crccheck_local.sh`、`ra3test_local.sh` 代替；其余的看脚本开头的说明，把里面的游戏命令照第五节改成自己的路径就能手动跑。

不需要游戏、只用 Python 的离线工具：

| 工具 | 作用 | 另外要的东西 |
|---|---|---|
| `tools/sage/` | 读 SAGE 引擎（红警 3、起义时刻、CC3、凯恩之怒、CC4）的资源流、模型、动画、界面文件，见 `tools/sage/README.md` | 对照时要 SDK 的源 XML 和 XSD |
| `tools/ra3/audit.py` | 红警 3 数据体检：引擎没读的字段、没建的模块 | 红警 3 数据、SDK |
| `tools/ra3/aicheck.py` | 遭遇战 AI 的数据和 SDK 逐项比较（见 `tools/ra3/README.md`） | SDK 的 `Schemas`，红警 3 MOD SDK（MODSDK-X）的 `SageXml/SkirmishAI` |
| `tools/ra3/ra3orig.py` | 把原版红警 3 录像（`.RA3Replay` 1.12）里玩家的命令转成我们引擎能放的命令文件，用来和原版对照 | 原版录像，`tools/ra3/ref/` 里的物体编号表 |
| `tools/ra3shaders/` | 把红警 3 的 D3D9 着色器转成 SPIR-V，只有改着色器时才要（见那里的 README） | SDK 的 `Shaders`、能输出 SPIR-V 的 DXC（Windows SDK 带的不行） |
| `tools/maps/` | 读写地图、给地图加出生点 | 游戏数据 |

SDK 指 EA 发布的 [CnC_Modding_Support](https://github.com/electronicarts/CnC_Modding_Support)（红警 3 的部分有 `Schemas`、`SageXml`、`Shaders`）。

## 八、常见问题

| 现象 | 处理 |
|---|---|
| `xmake not found` | `winget install xmake`，然后重开终端 |
| `FFmpeg not found ...` | `python scripts/win64/fetch-ffmpeg.py` |
| `cannot open file 'mfc140.lib'` | 没取 ATL/MFC 或取得不完整：`python scripts/win64/fetch-atlmfc-x64.py` |
| VS 升级后找不到编译器 | `xmake global --clean` |
| 将军模式启动就报错退出 | 工作目录不是零点行动的安装目录、没加 `-useCwd`，或者注册表里没有将军的安装路径（`python scripts/win64/game-registry.py`） |
| 想进红警 3 模式却进了将军模式 | 工作目录里有 `INIZH.big`：用 `-setCwd <仓库>\GeneralsMD\RA3Base`，不要在零点行动目录里启动 |
| 日志里有 `skudef: no complete RA3 ... installation` 或 `skudef: missing` | `-ra3game` 不是红警 3 的安装目录，或者补丁不全；只有别的语言时加 `-ra3lang <语言>` |
| 红警 3 模式没有声音、没有界面 | 工作目录不是 `GeneralsMD\RA3Base`（音频设置和界面脚本在那里） |
| 冒烟测试失败 | 显卡或驱动不支持 Vulkan 1.3；设 `VK8_TRACE_STDERR=1` 看后端日志 |
| CRC 检查、场景报"没有检查点"或"没有结果" | 录像、地图没放对，或者游戏没起来：看 `build/crccheck_local/<名字>.err`、`build/ra3test_local/<标签>/<场景>.err` |
| test1 从第 2001 帧、6v6 从第 3701 帧起不同 | CPU 没有 FMA3，见"自己记基线" |
| 游戏崩溃 | 崩溃信息在用户数据目录的 `ReleaseCrashInfo.txt`，转储在 `CrashDumps\`；没有转储时设 `GGC_CRASH_TRACE=1`（运行中）或 `GGC_EXIT_TRACE=1`（退出时），调用栈写到标准错误 |
| 更多诊断开关 | `docs/DEVLOG.md` 开头"运行方法"里的环境变量表 |
| `TESTING.md` 里的 CMake、VC6 命令 | 那是上游的说明，OpenCNC 不适用 |
