# 交接：CC3 / 凯恩之怒界面（C 系列）

写于 2026-10-23。这份只交接**界面会话**做的 CC3 / 凯恩之怒界面工作（C1–C5）。红警 3 主线（R0–R10）由另一个会话负责，进度看 `../DEVLOG.md`。

详细记录在项目文档 `claude/CC3界面检查与转码预估.md`；后续的单位接入大纲 `claude/CC3凯恩之怒CC4单位接入大纲.md` 把界面列为 1.7（CC3）、2.3（凯恩之怒）、3.4（CC4）。

> 提交信息里写的「R7.8 C1 / C2 / C2b」是界面会话自己的编号，和 `../DEVLOG.md` 里主线的「R7.8 验收」不是一回事。以后建议直接叫「C1」「C2」，不挂在 R7.8 下面。

## 一、当前进度

| 部分 | 内容 | 状态 |
|---|---|---|
| C1 | 读取器补齐：CC3 的指令、按钮键码；凯恩之怒的第 5 版资源流清单（Python） | 完成 |
| C2 | 引擎读 CC3 的散文件界面（EA 构建输出：`.apt/.const/.dat/.ru` + TGA 图集） | 读取完成；**游戏窗口里没测过** |
| C2b | 引擎读凯恩之怒 `Apt.big`（第 5 版清单）；几何样式 `tw` | 读取完成；**`tw` 没有按平铺画；游戏窗口里没测过** |
| 接口对照 | 三个游戏界面怎么和游戏通信、红警 3 的 Lua 模块能沿用多少 | 完成（结果在项目文档） |
| C3 | Lua 脚本按游戏分开（`Lua/ra3/`、`Lua/cnc3/`），`game.*` 里红警 3 专用的部分分出 | 未开始 |
| C4 | CC3 / 凯恩之怒游戏内界面（两个游戏共用一套），4–5 步 | 未开始，要先有 CC3 / 凯恩之怒的规则 |
| C5 | 前端（主菜单、遭遇战设置、载入、战绩）；凯恩之怒的全局征服另算 | 未开始 |

验证结果：
- **CC3**（用户提供的 71 个界面）：全部读出；1531 个几何全部找到；70 个有 `.tac` 的界面，1963 帧动作代码和 EA 的反汇编清单逐条一致；引擎读到的和 `apt.py check` 逐行相同。
- **凯恩之怒**（`Core\1.0\Apt.big`，154 个界面）：全部读出；319 个导入、3847 个几何全部找到；引擎和 `apt.py check` 逐行相同。6721 段动作代码里只有一条指令 `0x58` 不认识。
- **红警 3**（187 个界面）：每一步之后都回归过，`apt.py check` 0 处不同，导入和图集统计与 R7.2 一样。
- **MSVC 全量编译**：通过（C2 的代码随主线的构建一起编过）。

## 二、提交和改过的文件

| 提交 | 内容 | 文件 |
|---|---|---|
| `a2bc28ac7` | C1（CC3）。这次改动被主线会话随「R7.6（五）：雷达」一起提交了，提交信息里没写 | `tools/sage/apt.py`（指令 `0x96 push`、`0xA7 pushssm`；`.tac` 的 `keyPress` 键码；新命令 `apt.py loose`）、`Core/GameEngine/Source/Common/System/SageApt.cpp`（`g_arguments`）、`tools/sage/README.md` |
| `6bd690d2e` | C2 | `Core/GameEngine/Include/Common/SageApt.h`、`Core/GameEngine/Source/Common/System/SageApt.cpp`（`Screen::loadFolder`、`Screen::readDat`、`tgaToDDS`、`Library::addFolder`、`Library::folderScreens`）、`GeneralsMD/Code/GameEngine/Source/GameClient/RA3Apt.cpp`（环境变量 `OPENCNC_APT_FOLDER`）、`tools/sage/stream_test.cpp`（`APTDIR=`）、`tools/sage/README.md` |
| `fbff71f84` | C1（凯恩之怒） | `tools/sage/sagefiles.py`（第 5 版清单）、`tools/sage/apt.py`、`SageApt.cpp`（指令 `0x58`）、`tools/sage/README.md` |
| `34a700494` | C2b | `Core/GameEngine/Source/Common/System/SageAssetStream.cpp`（第 5 版清单：条目 44 字节）、`SageApt.h` / `SageApt.cpp`（`GeometryPart::wrap`，解析 `s tw:`）、`tools/sage/apt.py`（`tw`；`check` 遇到文字里的换行按引擎文件分行比较）、`tools/sage/aptplay.py`、`tools/sage/stream_test.cpp`（`--big <归档>`）、`tools/sage/README.md` |

不在仓库里的东西：
- `build/cc3ui/`：用户 CC3 界面文件（`C:\personal\mod相关\UI_and_Texture`）的副本。路径里不能有中文，所以复制了一份。`build/` 被 .gitignore 忽略。EA 的数据，不能提交。
- `build/cc3ui/tools/`：统计用的临时脚本。`apisurvey.py`、`apimap.py` 用于接口对照，`cc3survey.py`、`kwscan.py` 用于读取检查。它们读虚拟机里 `stream_test APTOUT=` 写出的目录，路径是写死的，用之前要改。

## 三、做过的决定

1. **CC3 / 凯恩之怒照用红警 3 的 Lua 方案**：不执行 ActionScript，Lua 照原版逻辑操作剪辑，`game.*` 提供数据。CC3 和凯恩之怒的游戏内界面结构几乎一样（共有的 70 个界面里 53 个结构相同），**两个游戏共用一套 Lua**。
2. **原版的通信协议不用实现**：CC3 / 凯恩之怒的界面发 `FSCommand:<剪辑路径>:<事件名>`，游戏调用剪辑上的函数；红警 3 用的是 `CallGameFunction` 和 `QueryGameEngine`。Lua 方案两种都不需要。
3. **散文件界面按名字优先于资源流**：`Library::addFolder` 之后，同名的界面先用文件夹里的。图集 TGA 转成 32 位 DDS，包成界面自己的 `Texture` 资源，所以绘制代码一行没改。
4. **`0x58` 当作无参数指令**：只在凯恩之怒的 `PhaseBar` 出现一次，当作无参数后整段代码能读到结尾。具体含义还没查清，从上下文看是压入一个值再比较。
5. **`tw` 只解析不绘制**：要画平铺得改 `RA3AptRender` 和 `RA3Apt.h` 的画布接口。当时主线正在改这两个文件，所以没动。
6. **凯恩之怒用的是 `Core\1.0\Apt.big`**，补丁 1.1、1.2 里的界面流还没看。
7. **不占主线的编译窗口**：主线优先级高。界面会话的验证都在虚拟机里，用 g++ 编 `stream_test` 来跑引擎的读取代码。MSVC 编译借主线的构建。C3 要搬动 `hud/*.lua`，所以推迟到主线不改这些文件的时候。

## 四、还没做的

按建议的顺序：

1. **在游戏窗口里看 CC3 界面**：
   - 命令：`OPENCNC_APT_FOLDER=C:/personal/GeneralsGameCode/build/cc3ui`，加 `-ra3game C:/personal/56134 -ra3apt MainMenu`（或 `TacticalHUDMainCommandBar` 等）；
   - 加上 `RA3_APT_DUMP=30 RA3_APT_STEP=1` 后，用 `apt.py layout <APTOUT 目录> <界面> 30 1024 768 <stderr>` 逐项对照；
   - 要用编译窗口，先和主线约好时间。
2. **在游戏窗口里看凯恩之怒界面**：游戏运行时还**没有入口**挂载凯恩之怒的 `Apt.big`。`RA3AptPlayer` 只用红警 3 的文件（`TheSageAssetManager->files()`），要先加一个开关，比如额外挂载一个归档。
3. **`tw` 平铺绘制**：给画布的 `triangles` 带上 wrap，`RA3AptRender` 里用 `GFXTADDRESS_WRAP`。影响 9 个界面：全局征服的 `MetaGame*` 和 `PhaseBar`。
4. **C3**：主线的 R7 已经结束（现在在做 R10）。开工前先看主线还在不在改 `RA3Base/Data/Lua/`，按 `Lua/ra3/`、`Lua/cnc3/` 分开，同时把 `game.*` 里红警 3 专用的部分（协议、建造场队列、帝国核心）分出来。
5. **C4 / C5**：等单位接入大纲的 CC3 1.1–1.4 有了规则再开工。要沿用、要重写哪些模块，见项目文档的「界面接口对照」：
   - 建造栏、技能栏、计时、暂停菜单、按钮照搬红警 3 的 Lua；
   - 框架、选择信息、电力条、雷达要重写；
   - `game.*` 要补：侧栏多条队列、泰矿和资金、发电和用电、支援技能、升级列表、子阵营、雷达的泰矿污染层；
   - 阵营标签：CC3 是 `GDI` / `NOD` / `Alien`，凯恩之怒另有 6 个子阵营，要从数据取。
6. **缺的数据**：
   - CC3 缺 `MenuFrameAndBg` 界面，5 处导入引用它；
   - `LoadScreen` 缺 4 张图集；
   - `TacticalHUDCommonCommandBar` 的 97 号图是 `.jpg`，还不读；
   - CC3 引用的 `libHUD`、`MPGameSetup`、`TOWContentLoader` 在凯恩之怒的包里有，但版本可能不同，不要混用；
   - 用户已经给了 CC3 游戏目录（`C:\personal\Command.&.Conquer.3.Tiberium.Wars.CHS.HD-Gamersky`），可以查它的 `Apt.big` 是否齐全。
7. **CC4 的界面**（`Apt.big`，约 200 MB，第 7 版清单，和起义时刻同一版）：没看过。引擎的 `SageAssetStream` 只认第 5、6 版。
8. **`0x58` 的含义**：可以拿凯恩之怒以外有 `.tac` 或 `.swf` 的同类代码对照着查。

## 五、怎么复现验证

都在设备的虚拟机里跑（`device_bash`）。需要连接的文件夹：仓库、`C:\personal\56134`（红警 3）、`C:\personal\mod相关\UI_and_Texture`（CC3）、`C:\personal\CNCGAME`（凯恩之怒）。

```bash
# 编 stream_test（只用标准库）
S=Core/GameEngine/Source/Common/System; I=Core/GameEngine/Include
g++ -std=c++17 -O1 -w -I $I tools/sage/stream_test.cpp $S/SageApt.cpp $S/SageAssetDatabase.cpp \
    $S/SageAssetStream.cpp $S/SageAudio.cpp $S/SageGameData.cpp $S/SageObjectImport.cpp \
    $S/SageTokenized.cpp $S/SageW3D.cpp -o stream_test
# 改了头文件要全部重编，只重编一个 .o 会因为结构布局不一致段错误

# 红警 3 回归：187 个界面，0 处不同
APT=all APTOUT=out_ra3 ./stream_test --game ~/mnt/56134 --lang english
python3 tools/sage/apt.py check out_ra3

# CC3 散文件：71 个界面
APTDIR=~/mnt/UI_and_Texture APT=all APTOUT=out_cc3 ./stream_test --game ~/mnt/56134 --lang english
python3 tools/sage/apt.py check out_cc3
python3 tools/sage/apt.py loose ~/mnt/UI_and_Texture        # 和 .tac 逐帧对照

# 凯恩之怒：154 个界面
START='data\aptui\aptlevel0.manifest' APT=all APTOUT=out_kw ./stream_test --big ~/mnt/CNCGAME/kw102+/Core/1.0/Apt.big
python3 tools/sage/apt.py check out_kw
```

- `apt.py` 要从仓库外的目录运行，不加 `-I`，否则找不到同目录的 `sagefiles.py`。
- `apt.py survey <解开的 Apt.big 目录>` 只用 Python 读资源流（不经过引擎）。

## 六、注意事项

- **编译窗口**：`build/claude-build-watch.bat` 在 Windows 上等 `build/claude-request.txt`。两个会话同时提交会互相覆盖：10-22 发生过一次，界面会话的任务被主线覆盖，没造成损失。用之前确认 `build/claude-build.done` 存在、没有 `claude-request.txt`，而且主线没在跑。
- **删除权限**：设备上的删除权限每个会话要重新申请。没有删除权限时不要在虚拟机里跑 `git commit`，删不掉的 `.git/index.lock` 会卡住主线。`.git/stale-*.lock` 是主线会话改名留下的，不影响 git。
- **主线会顺带提交**：主线会把工作区里别人的改动一起提交（`a2bc28ac7` 就是这样）。界面会话的改动要尽快自己提交，只 `git add` 自己的文件。
- **换行**：仓库里有的文件存的是 CRLF（如 `../DEVLOG.md`、`SageApt.cpp`），有的是 LF（如 `tools/sage/*.py`）。改之前先看原来是哪种，保持不变。
