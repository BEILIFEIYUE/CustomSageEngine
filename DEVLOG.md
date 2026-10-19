# 开发日志：Zero Hour 64 位 + Vulkan 移植

这里按时间记录每次修改，写清问题、原因、改法和对应提交。计划和里程碑见 `64-bit-port-plan.md`，单个提交的完整说明用 `git log` 查看。

新条目追加在最上面。每条的格式：

- **现象**：看到了什么
- **原因**：查出来是什么
- **修改**：改了哪里
- **提交**：提交号
- **验证**：怎么确认修好了

---

## 当前状态（2026-10-16 晚）

- 64 位 `generalszh.exe` 用 Vulkan 后端（我们自己构建的 `d3d8.dll`）可以进入主菜单，也可以进行遭遇战和回放录像。
- 对局画面基本正常：地形、建筑、单位、烟雾、UI、雷达都能显示。
- 将军指令界面正常；右键拖动摄像机正常；步兵正常显示（带阵营色）。
- 待确认：方向键滚动（第一次测试的日志里只收到了方向键"松开"，从未收到"按下"）。
- 环境：MSVC + RTX 4070 Laptop。游戏数据是 BTpig 中文版 Generals Gold。
- 已知问题和待办见文末「待办」。

## 运行方法（每次测试都要满足）

1. **注册表**：x64 程序读取的是 32 位视图（`WOW6432Node`），里面必须有 Generals 和 Zero Hour 的 `InstallPath`。如果没有，双击导入 `build\generals-zh-registry.reg`。
2. **工作目录**：游戏默认会切换到 exe 所在的目录，那里没有 ZH 的 .big 文件。所以必须二选一：
   - 在 ZH 游戏目录里启动，并加上 `-useCwd`；
   - 或者用 `-setCwd "C:\personal\Command & Conquer Generals Gold\Command & Conquer Generals Zero Hour"` 直接指定目录。
3. 示例命令：
   `generalszh.exe -useCwd -win -xres 1024 -yres 768`
4. 诊断用的环境变量：

   | 变量 | 作用 |
   |---|---|
   | `VK8_TRACE_STDERR=1` | 把后端日志输出到 stderr |
   | `VK8_DUMP_FRAMES=30,120,300` | 把指定的帧存成 BMP |
   | `VK8_DUMP_TEXTURES=26` | 把指定格式（26 = A4R4G4B4）的纹理上传存成 raw 文件 |
   | `VK8_TRACE_DRAWS=1500` | 把第 1500 帧的每次 draw（状态、纹理阶段、第一个顶点）写进日志 |
   | `VK8_DUMP_DIR=<目录>` | 上面几种转储文件的输出目录 |
5. 自动测试：`-loadreplay test1.rep` 回放用户数据目录 `Replays\` 里的录像（发布构建不支持 `-file` 直接载入地图）。
6. WorldBuilder（`WorldBuilderZH.exe`）同样要在游戏目录里启动并加 `-useCwd`，地图路径放在最后：`WorldBuilderZH.exe -useCwd "<地图路径>"`。

## 崩溃排查方法

- 崩溃信息写在 `文档\Command and Conquer Generals Zero Hour Data\ReleaseCrashInfo.txt`。
- 转储文件在同一目录的 `CrashDumps\` 下：小的是 `CrashMZ-*.dmp`，完整的是 `CrashFZ-*.dmp`。
- 可以用 Visual Studio 打开转储，符号路径设为 `build\verify-win64\GeneralsMD`（里面有 .pdb）。
- 也可以读小转储里的栈内存，用 `llvm-symbolizer` 配合 `generalszh.exe` 和 `.pdb` 解析出函数名。下面 2026-10-16 的两次崩溃都是这样定位的。

---

## 2026-10-19

### 阶段 3.6（二）：WorldBuilder 支持 16 个出生点
- **问题**：WorldBuilder 路点选项的"路点名"下拉列表只有 `InitialCameraPosition` 和 `Player_1_Start`…`Player_8_Start`。
  - 游戏读 `Player_1_Start`…`Player_16_Start`（`INIMapCache.cpp` 按这些路点算地图的玩家数）。
  - 在编辑器里给 9 人以上的地图放出生点时选不到第 9 个以后的名字，只能手动输入。
- **修改**：`WaypointOptions.cpp` 的下拉列表改成循环生成，列到 `MAX_SLOTS`（16）。
  - 编辑器里没有其他按 8 人限制的地方：玩家（Side）数上限、脚本对话框都按 `MAX_PLAYER_COUNT`。
  - 地图的玩家数由游戏按出生点路点算，编辑器保存时不写这个数。
- **运行 WorldBuilder**：
  - 必须加 `-useCwd`，并以游戏目录为当前目录。
  - 不加时它到 exe 所在目录（`build\xmake\GeneralsMD`）找游戏数据，找不到就在初始化时抛 C++ 异常（0xE06D7363）退出。
  - 它用到的 `mfc140.dll` 系统里已有。
  - 例：在游戏目录下运行 `"<仓库>\build\xmake\GeneralsMD\WorldBuilderZH.exe" -useCwd "<地图路径>"`。
- **验证**：
  - `z_worldbuilder` 构建通过。
  - 用 `-useCwd` 打开 Death Valley 12（12 个出生点），地形、物体、路点都正常显示（窗口标题 "Death Valley 12.map - Generals World Builder"）。
  - 下拉列表要选中路点后才填，这次没有手动点开看（改动只是把逐个添加的 8 项换成 1–16 的循环）。
- **提交**：见本条所在提交。

### 阶段 3.4：联机协议 16 个槽位（局域网 / 直连 12 人联机）
- **问题**：联机部分仍按原版 8 人设计。
  - 命令转发掩码和地图传输掩码都只有 1 字节，第 9 个以后的槽位收不到命令。
  - 局域网消息固定 476 字节，选项串最多 400 字符，只装得下 8–9 个真人。
  - 加入、解析代码里明确限制在前 8 个槽位。
  - 协议没有版本标识。
- **协议**（不再与原版 1.04 联机，见 6v6 施工计划的决策 2）：
  - `NetworkDefs.h` 新增 `SlotMask`（16 位）、`SlotMaskOf()`、`SlotMaskAllBut()`。
    - 转发掩码（`NetPacketRelayField`、`NetCommandRef`、`Connection`、`ConnectionManager`）改用它。
    - 地图传输掩码（`NetFileAnnounceCommandMsg`、`FileTransfer`）也改用它。
    - 所有 `0xff`、`1 << slot` 写法都换掉了。
  - 传输层的包标识从 `0xF00D` 改为 `OPENCNC_MAGIC_NUMBER = 0x0CC1`，相当于协议版本号。原版和 OpenCNC 互相丢弃对方的包，局域网大厅里也看不到对方的房间。防火墙助手发给 NAT 服务器的包仍用原值。
  - 关闭 `RETAIL_COMPATIBLE_NETWORKING`（TheSuperHackers 的开关）：游戏包和局域网消息都用 1100 字节的大包，局域网选项串上限从 400 提到约 1018 字符。玩家名太长时，按原有逻辑截短。
- **局域网**：
  - 加入可以进入任意槽位；去掉"只用前 8 个槽位"的检查（GameSpy 仍保留 8 个）。
  - 局域网房间的槽位串也列出第 8 个以后的空位，别人才能加入。随机颜色、规则版本等逻辑仍按"有人的槽位"计算，与之前一致。
  - 局域网设置界面 16 行，和遭遇战一样一页 8 行、"9-16 / 1-8"翻页（`LAN_SETUP_SLOT_COUNT`）。两个界面的翻页共用 `ShowSlotPage`（GUIUtil）。
  - 顺带修正 3.5（一）的遗漏：打开地图列表时，第 9–16 行不会再露在地图列表上面。
  - 地图有 12 个出生点时，局域网房间开 12 个槽位（`adjustSlotsForMap` 加上限参数）。
- **断线界面**：从 7 行扩到 15 行（其他玩家）。
  - `WindowSlotRows` 支持名字中间带编号的窗口（如 `StaticPlayer%dName`）和从 1 开始的编号。
  - 投票按钮改成数组。
  - 超过 7 行时，各行排进原来的空间。
- **地图传输界面**：按同样方式扩到 16 行。
- **测试工具**（`TestSkirmish.h`）：
  - `-multiInstance`：一台机器多开，每个实例用自己的本机地址 127.0.0.n（用的是 TheSuperHackers 已有的多开支持）。
  - `-lanTest host <人数> <地图>` / `-lanTest join`：自动打开局域网大厅、建房或加入、接受选项、人齐后开局。
  - `-lanTestAI <n>`：房主把前 n 个空位设为困难 AI，这样加入的人会排到后面的槽位。
  - `-testHangAtFrame <n>`：在第 n 帧卡死，用来测断线。
  - 设备上的多开脚本：`~/tools/multi.sh`、`mrun.sh`、`mreport.sh`。
- **验证**（一台机器多开，每个实例 800×600）：
  - 12 个真人（槽位 1–12）联机，跑到第 1800 帧：12 份逻辑 CRC 完全一致。
  - 4 个真人 + 8 个 AI，加入者在第 10–12 号槽位：CRC 一致。
  - 第 11 号槽位的玩家在第 450 帧卡死：其他人弹出断线界面，界面上列出第 10–11 号槽位的玩家并有投票按钮；超时后该玩家被移出，其余三人继续，CRC 一致。
  - 12 人联机的录像（房主的）无界面回放：17 个检查点与录制时的 CRC、与联机时房主算出的 CRC 都一致。
  - 局域网设置界面翻到第 2 页：第 9 号槽位是 AI，第 10–12 号是加入的玩家，带"已接受"标记。
  - 从遭遇战界面开 2 人对局正常；test1.rep CRC 与基线一致。
  - **没测到**：地图传输。多开时各实例共用同一个用户数据目录，地图都有，不会触发传输；需要两台机器才能测。
- **其他**：
  - 新编译的 `generalszh.exe` 第一次联网时，Windows 防火墙会弹窗询问。本机多开测试不受影响；跨机器联机需要允许。
  - 测试期间设备连接断过一次，虚拟机重启后 `/tmp` 被清空。测试脚本和 test1.rep 的 CRC 基线改放在设备的 `~/tools`（备份在 `build/claude-tools-backup`、`build/crc_base_test1.txt`）。

## 2026-10-18

### 阶段 3.5（二）：游戏内界面显示 12–16 个玩家（加载界面、战绩界面、外交界面、观战栏）
- **问题**：这四个界面也是每个玩家一行，只有 8 行。12 人对局时，第 9 个以后的玩家不显示。
- **做法**：
  - 读这些界面文件时，同样补出第 9–16 行（`WindowSlotRows`，见 3.5（一））。
  - 新函数 `FitSlotRows`：人数超过 8 时，把要显示的行均匀排进原来 8 行占的空间。
    - 行距变小。文字窗口保持文字的高度；文字比一行还高时，换小一号的字体。
    - 图标（静音按钮、阵营图标）按比例缩小。进度条只变矮。
  - 观战栏的玩家列表原来是两列、每列 4 行。程序会自动识别列数（同一列的行 x 坐标相同）。12 人时变成两列、每列 6 行。
  - 观战栏在两局之间不会重建。所以界面读进来时，每个原始行再多复制一份隐藏的"原位"副本（如 `StaticTextPlayerHome0`），记下原来的位置、大小和字体。下一局只有 8 人或更少时，各行按副本放回原位。
  - 外交界面、加载界面里，用到的第 9 行以后要显式显示（补出的行默认隐藏）。
  - 地图预览上第 10 号以后的出生点编号：字符串表里没有 `NUMBER:10` 等条目时，直接显示数字。
- **颜色**：
  - 新加的 4 种颜色在中文版里显示中文名：白色、棕色、橄榄绿、灰色（游戏是繁体数据，代码里用 `\u` 转义写繁体字）。
  - 炭灰色（`373741`）作为文字时在深色界面上几乎看不清，改为石板灰（`8A8A96`）。
- **测试钩子**：`-testAction diplomacy|endgame <帧>`，在指定逻辑帧打开外交界面，或结束游戏进入战绩界面。
- **验证**：
  - Death Valley 12，6v6。
    - 外交界面 12 行。
    - 加载界面 13 行（观战者 + 12 人），地图预览上显示第 10–13 号出生点。
    - 观战栏两列各 6 行。
    - 战绩界面 13 行，都在"战术分析"框上方。
  - 4 人对局的外交界面行距和原版一样。
  - 布局计算另外用一个小测试程序核对过：读入真实 .wnd，算出 12 行、16 行和恢复到 2 行、8 行时各窗口的位置。遭遇战设置界面扩展后的文本与 3.5（一）逐字节相同。
  - test1.rep CRC 与基线一致。

### 阶段 3.5（一）：遭遇战设置界面显示 16 个槽位（分页）
- **问题**：遭遇战设置界面（`SkirmishGameOptionsMenu.wnd`）是 EA 的界面数据，只有 8 行。我们不改、也不发布这些文件，但 12 人对局需要在界面上设置第 9–16 个槽位。
- **做法：读界面文件时补出第 9–16 行**（新文件 `WindowSlotRows.h/.cpp`）：
  - 读 .wnd 时（`GameWindowManager::winCreateFromScript`），如果是有"每个槽位一行"的界面，就在内存里改写文本再解析。
  - 把第 1–8 行的窗口（`ComboBoxPlayer`、`ComboBoxColor`、`ComboBoxPlayerTemplate`、`ComboBoxTeam`、`ButtonMapStartPosition`）复制一份，名字改成第 9–16 个槽位的编号（如 `ComboBoxPlayer8`），位置相同，默认隐藏。
  - 第 1 行没有玩家下拉框（本地玩家用的是名字输入框），这一行按相邻两行的间距推算位置。
  - 加一个"翻页"按钮 `ButtonSlotPage`（复制"重置"按钮的样式，放在表头旁边），默认隐藏。
  - 内存里的文件用新加的 `RAMFile::openFromMemory`。界面文本超过 64 KB，所以用 `std::string` 而不是 `AsciiString`。
  - 地图选择界面（`SkirmishMapSelectMenu.wnd`）也补出第 9–16 个出生点按钮（地图预览上的出生点标记），12 人地图的每个出生点都有对应的按钮。
- **界面逻辑**（`SkirmishGameOptionsMenu.cpp`）：
  - 遭遇战界面的槽位数从 8 改为 16（`SKIRMISH_SETUP_SLOT_COUNT`）；局域网、GameSpy 界面仍是 8 个，等 3.4 的新联机协议。
  - 地图有 8 个以上出生点，或者第 9 个以后的槽位有人时，显示翻页按钮。按钮上写"9-16"或"1-8"，按一下在两页之间切换。
  - 8 人及以下的地图上，翻页按钮不出现，界面和原版一样。
- **槽位数的判断改为"有人"**（`GetGameInfoSlotEntryCount`）：
  - 以前只要第 9 个以后的槽位不是"关闭"就算 16 个槽位。现在界面上第 9–16 个槽位可能是"空"（开放但没人），这样的对局仍按 8 个槽位记录。
  - 所以只有真正用到第 9 个以后槽位的对局才写 16 项的槽位串和 `RV=`，原版范围内的对局字节不变。
- **测试钩子**（`TestSkirmish.h`）：
  - `-testScreen <Menus\x.wnd>`：启动后直接打开某个界面。
  - `-testClick <x.wnd:按钮名> <帧>`：在指定的客户端帧按下某个按钮。
- **验证**：
  - 打开遭遇战界面、选 Death Valley 12：第一页是 1–8，按翻页后显示 9–16（9–12 为 AI，13–16 关闭）。
  - 从界面按"开始"进入 12 人对局：录像的槽位串带 `RV=1`；加载界面和游戏内都正常。
  - 从界面开始 2 人对局（Fortress Avalanche）：槽位串是原版的 8 项、没有 `RV`，与改动前一样。
  - test1.rep CRC 与基线一致。
  - 测试时改过你的 `Skirmish.ini`，已恢复（备份在同一目录 `Skirmish.ini.bak-claude-3.5`）。
- **还没做**：加载界面、战绩界面、外交界面、观战栏仍只有 8 行（加载界面现在只列出前 8 个玩家）；新颜色的中文名。下一步做这些。

### 阶段 3.6（一）：加出生点的工具、12 人测试图；修正 12 人对局回放不同步
- **地图工具**（`tools/maps/`，Python）：
  - `mapfile.py`：读写 .map 文件（数据块格式；.big 里的地图用 RefPack "EAR" 或 zlib "ZLn" 压缩）。解析物体（路点也是物体），其余数据块原样写回。原版地图读进来再写出，各数据块逐字节相同。
  - `add_start_positions.py`：给多人地图加 `Player_N_Start` 出生点（最多 16 个），另存一份。
    - 可以用 `--pos X,Y` 指定坐标，也可以自动放置：放在已有出生点旁边（默认 450 单位），要求在可玩区域内、地面平坦（120 单位半径内高差 ≤ 12），并离其他出生点尽量远。
    - 地图对称（中心对称或沿 x/y 镜像）时成对放置，两边一样多。
    - 去掉地图的本地化名字标签，游戏里按文件名显示。
    - 能直接从 .big 里读地图（`--big MapsZH.big`）。
  - 用它做了两张测试图：Death Valley 12、Twilight Flame 12（各 12 个出生点，放在你的用户地图文件夹 `文档\Command and Conquer Generals Zero Hour Data\Maps` 里）。它们是用 EA 的地图改的，只用于测试，不放进仓库。
- **第一次 6v6**：`-skirmish death_valley_12 -skirmishAI 11 -skirmishTeams 2`。
  - 12 个参战玩家，两队各 6 人分在地图上下两半（队友出生点挨在一起），12 种颜色都用上了。
  - 新加的 `-skirmishReport <n>`：每 n 帧报告每个玩家的建筑数、其他物体数和钱。游戏时间 100 秒时，新出生点上的 GLA AI 有 12 座建筑、20 多个单位，和原有出生点上的一样。美国、中国 AI 在新旧出生点上都发展得比 GLA 慢（6–8 座建筑、钱没花完），是阵营的差别，与出生点无关。
- **修正：12 人对局的回放从第 0 帧起就对不上**：
  - 用新加的诊断开关查出原因。
    - `GGC_CRC_SECTIONS=1`：逐段输出逻辑 CRC（物体、分区、每个玩家、AI 各部分）。结果是所有部分都一样，只有 AI 编组的编号差 1。
    - `GGC_AIGROUP_TRACE=1`：输出每个 AI 编组的创建位置和对应的消息。结果是多出来的编组来自一条"反击模式"消息。
  - 开始新游戏的那一帧里，玩家列表只有中立方，中立方被当成本地玩家。它每秒检查一次反击模式，发出一条消息。这条消息录进回放时帧号是 0。录制时，它在游戏开始之后才处理；回放时，第 0 帧的命令在游戏开始之前就交给逻辑处理了。所以第 0 帧创建的 AI 编组编号错开一位。如果第 0 帧有一个编组一直存在（12 人地图上的 AI 脚本会建），之后每次 CRC 都对不上。
  - 改法：中立方不发这条消息（`Player::update`）。中立方在真实对局里从来不是本地玩家，这条消息本来就没有意义。
  - 只改录制这一侧，回放的处理不变，所以老回放照旧：test1.rep CRC 与基线一致，`ocn_plain.rep` 11 个检查点一致。修正后录的 6v6 回放 15 个检查点全部一致。
- 诊断开关（只在设置了环境变量时输出，平时只多一次判断）写进 `TestSkirmish.h` 的说明里。

### 阶段 3.3：规则版本 + 存档测试钩子
- **规则版本**（`GameInfo.h` 的 `RulesVersion`）：
  - 原版范围内（8 个槽位）的对局按原版规则（`RULES_RETAIL`），与原版完全一致。
  - 更大的对局按 OpenCNC 规则（现在是 `RULES_OPENCNC_1`）。以后为性能等原因改动大对局的逻辑时，放在新的规则版本后面。
  - 记录：槽位串里加 `RV=<n>`（只在不是原版规则时写，所以 8 人对局的串不变）；遭遇战存档的 `SkirmishGameInfo` 版本 5 存规则版本（原版规则的对局仍写版本 4，与原版字节一致）。
  - 读取：没有记录时按槽位推断；记录了本版本不认识的规则版本时拒绝（回放、存档、联机设置都一样）。
  - 目前逻辑里还没有按规则版本分支的地方，这一步先把记录和读取做好。
- **测试钩子**（写在 `TestSkirmish.h`）：
  - `-testSaveAtFrame <n>`：逻辑帧到 n 时存档为 `test_frame<n>.sav`。
  - `-testResaveAfterLoad`：和 `-loadsave <x>.sav` 一起用，读档后立即再存为 `<x>_resave.sav`。
  - `-testQuitAtFrame <n>`：逻辑帧到 n 时退出。
  - `GGC_CRC_LOG=1` 现在也输出正在进行的对局的逻辑 CRC（`logic crc frame`），原来只输出回放的。
  - `tools/savegame/compare_saves.py`：按块比较两个存档。
- **验证**：
  - 编译和 smoketest 全部通过；test1.rep 回放 CRC 与基线一致。
  - 16 个槽位（19 个玩家）的对局：槽位串里有 `RV=1`；它的回放 9 个检查点全部一致。
  - 存档测试，19 人（宽布局）和 11 人（原版布局）各做一遍：
    - 第 600 帧存档，读档后都能继续运行到第 1500 帧，读档后的玩家数、布局、规则版本都正确。
    - **已有问题**：两种布局下，读档后接着跑的 CRC 都和不中断时不同。读档后立即再存的存档也和原存档不同：GameStateMap、TeamFactory、Players、GameLogic、ScriptEngine、Partition 等块都不一样。再读再存一次，玩家块又大了约 1.6 KB，分区块又大了约 1.9 KB（每轮都增长，像是读档时某些列表被重复添加）。
    - 原版布局的对局也是这样，所以不是 3.1/3.2 引起的。原版游戏本来就不保证读档后与不中断时一致；但每存一次就增长的现象像个真问题，加入待办另查。
    - 两种布局下行为相同；雷达、阵营列表这些按玩家存的块在两种布局下都能原样存回。
  - 3.1 的"存档 → 读档 → 继续，CRC 与不中断时一致"这条验收，因为上面的已有问题没法达到，改为"两种布局下存档读档的行为一致，大对局读档后能继续"。

### 阶段 3.2：槽位上限 8 → 16（12 个参战 + 观战）
- **常量**（`NetworkDefs.h`）：
  - `MAX_SLOTS` = 16。
  - `MAX_PLAYING_SLOTS` = 12：最多 12 个参战，其余只能观战。
  - `MAX_SLOT_TEAMS` = 6：最多 6 个队伍。
  - `RETAIL_SLOT_COUNT` = 8：原版格式（GENREP 回放、GameSpy、原版槽位串）的 8 个槽位。
  - `SETUP_SLOT_COUNT` = 8：设置界面能显示的槽位，也就是 .wnd 里的 8 行。3.5 增加行之后改为 16。
- **槽位串**（回放头、存档、局域网都用）：
  - 写：第 9 个以后的槽位全部关闭时，只写原来的 8 项，所以 8 人以内的对局写出的串和原版完全一样。
  - 读：接受 8–16 项，缺的槽位按关闭处理。
- **回放**：原版 GENREP 按 8 个槽位读；OCNREP 头里本来就有槽位数，新回放写 16。
- **遭遇战存档**：`SkirmishGameInfo` 本来就存了槽位数。
  - 第 9 个以后的槽位都关闭时存 8（与原版字节一致），否则存 16。
  - 读档时没存的槽位按关闭处理。
- **队伍**：组队下拉框列出 6 个队伍。字符串表只有 Team:1–4，`GetTeamDisplayName` 把"Team:1"文字里的"1"换成 5、6 作为后备名字（全角"１"也认）。
- **颜色**：
  - Multiplayer.ini 只有 8 种玩家颜色，代码里在它之后加 4 种：白、棕、橄榄、炭灰。原有颜色的编号不变。字符串表里没有这 4 种的名字，先显示英文。
  - 随机颜色：只用前 8 个槽位的对局仍只从数据自带的 8 种里抽（与原版的随机数序列一致）；更大的对局从 12 种里抽。
  - 已占用的槽位比颜色多时（只在大对局里可能），观战者不分颜色，保证每个参战玩家都有颜色。
  - 原来的颜色循环在颜色用完时会死循环，现在先检查有没有空余颜色。
- **地图缓存**：读 `Player_1_Start` – `Player_16_Start`，人数限制在 16 以内。
- **界面**（三个助手按同一规则逐个检查，我审阅后合入）：
  - 遭遇战、局域网、GameSpy 设置界面：窗口相关的循环只到 `SETUP_SLOT_COUNT`，数据相关的循环保持 16。所有按槽位或出生点编号取窗口的地方都检查了空指针。这些界面开的对局只用前 8 个槽位。
  - 载入画面、结算画面、外交、断线界面、观战栏、建立连接界面：只有 8 行（断线界面 7 行），多出的玩家不显示、不崩溃。结算画面按分数显示前 8 名，本地玩家不在前 8 也照常记录战绩。
  - 遭遇战奖章：对手超过原来的 7 个时按 7 个算（战绩文件里的数不超过原版范围）。
- **网络**：局域网、直连、GameSpy 仍是 8 个槽位，线上的字节完全不变（转发掩码是 1 字节，新协议在 3.4 做）。
  - 局域网：只让人加入前 8 个槽位；收到用到第 9 个以后槽位的游戏设置一律拒绝（`GameOptionsUseRetailSlotsOnly`，GameSpy 客户端也用它）。
  - GameSpy：房间人数、"Pings" 消息、玩家键、"房间已满"判断都按 8。NAT 打洞表按 8 个节点，有人在第 9 个以后的槽位时按打洞失败处理。
  - 保活消息的周期保持 8 秒。
- **顺带修正的旧问题**：
  - `ConnectionManager::reset` 按历史长度（30、200）写每槽位数组，越界（该函数实际没被调用）。
  - NAT `CONNDONE` 消息里对方发来的节点编号没检查就查表。
  - 离开玩家编号、断线投票槽位等从网络读到的编号没检查范围。
  - 结算画面边界检查 `pos > MAX_SLOTS` 应为 `>=`。
- **测试启动器**（`TestSkirmish.cpp`）：命令行直接开一局遭遇战，不经过设置界面，用来测试大对局和长时间无人值守的运行。
  - `-skirmish <地图>`：地图文件、文件名的一部分（`_` 代表空格），或数字 n（第一张至少 n 个出生点的多人地图）。
  - `-skirmishAI <n>`：困难 AI 的数量。
  - `-skirmishTeams <k>`：k 个队伍，玩家轮流分配。
  - `-skirmishObservers <n>`：再加 n 个观战位。
  - `-skirmishObserve`：本地玩家只观战。
  - `-skirmishSeed <n>`：随机种子。
  - 开局后在 stderr 输出玩家、槽位、颜色、出生点和存档/CRC 布局（只读，不影响逻辑）。
- **验证**：
  - 编译和 smoketest 全部通过；test1.rep 回放 CRC 与基线逐行一致。
  - `ocn_plain.rep`（之前的版本录的遭遇战回放）11 个检查点全部一致。
    - `ocn_test.rep`、`genrep_test.rep` 对不上：它们是 RA3 测试局，开局后用 `-ra3spawn` 直接生成单位，不在指令流里，回放时没有这些单位。同样设置、没生成 RA3 单位的 `ocn_plain.rep` 完全一致。
  - `-skirmish 8 -skirmishAI 7`（Death Valley，8 人混战）：11 个玩家，原版布局，颜色都在原来的 8 种里，正常进入游戏。
  - `-skirmish 8 -skirmishAI 7 -skirmishObservers 8 -skirmishTeams 2`（16 个槽位）：
    - 19 个玩家，按宽布局（32 项）计算 CRC 和存档。
    - 参战玩家用到了新加的颜色，观战者没有颜色。
    - 游戏运行 70 秒无异常；它的回放 19 个检查点全部一致。这验证了 3.1 的"超过 16 人的对局回放能重现"。
  - **需要你在游戏里看一下**：遭遇战和局域网设置界面（8 行、组队下拉框里的 5、6 队、12 种颜色）。我改了这些界面的循环和空指针检查，但没法在这里点界面。
- **还没做**：
  - 设置界面只有 8 行（3.5）。
  - 网络对局仍是 8 人（3.4）。
  - 12 人地图（3.6）：现有地图最多 8 个出生点，所以现在只能用"8 个参战 + 观战"测大对局。
  - 超过 16 人对局的存档读档往返（3.3 加存档测试钩子）。

### 阶段 3.1：玩家上限 16 → 32（6v6 施工开始）
- **背景**：6v6 施工计划（项目文档 `claude/6v6施工计划.md`）。按你的决定，玩家总数上限扩到 32：12 个对战位，加上观战位、AI 和剧情用的玩家。
- **做法**：
  - `MAX_PLAYER_COUNT` 改为 32（`GameCommon.h`），新增 `LEGACY_PLAYER_COUNT = 16`。玩家掩码 `PlayerMaskType` 在阶段一已经是 32 位，`PLAYERMASK_ALL` 现在是 0xFFFFFFFF。
  - **存档和 CRC 有两种布局**：
    - 一局的玩家数 ≤ 16 时按原版布局写：玩家掩码 16 位，每玩家数组 16 项。所以老回放的 CRC、≤ 16 人对局的存档字节都和原版完全一样。
    - 超过 16 人的对局才写 32 位掩码和 32 项数组。
    - 布局由这局的玩家数决定：`PlayerList::newGame` 结尾调用 `Xfer::setLayoutPlayerCount`，在任何 xfer 之前；`init` 时重置为 1 人。
  - **新接口（`Xfer`）**：
    - `setLayoutPlayerCount` / `isWidePlayerLayout` / `getPlayerLayoutCount`。
    - `xferPlayerArray`：按布局写前 16 项或 32 项。
    - `xferPlayerArrayLength`：带长度的每玩家数组，写入布局的项数；读取时超过 32 项报错。
    - `xferPlayerMask`：宽布局写 32 位。
  - **改用这些接口的地方**：
    - Object 的 `m_visionSpiedBy`。
    - PartitionCell 的迷雾等级（crc 和 xfer）。
    - Player 的 `m_attackedBy`、MissionStats。
    - ScoreKeeper 的两个数组和摧毁统计。
    - ScriptEngine 的五个每玩家列表。
    - Radar 的隐藏和强制开启（原来用 static_assert 写死 16 字节）。
    - W3DGhostObject 的快照数。
    - 旧版存档读取时第 17–32 项保持默认值。比如迷雾等级要保持默认的"被动迷雾"，不能清零。
  - **渲染**：W3DScene 里被遮挡单位的轮廓用模板缓冲的 4 位存颜色编号，最多 15 种。
    - 超过 15 个玩家同时有被挡住的单位时，多出的玩家不画轮廓（原来会写坏模板位）。
    - 按玩家分桶的临时数组（32×512 个指针，128 KB）改为静态，不再放在栈上。
  - **脚本 `clearFlag`**：按"名字 + 玩家编号"清除每个玩家的标志。编号范围按布局，≤ 16 人时仍是 0–15，避免小对局里误清 "Flag116" 这类名字的标志。
  - **检查了其余用到 MAX_PLAYER_COUNT 的地方**（37 个文件）：
    - 遍历全部玩家的循环：多出的 16 个空玩家和原来的空位一样，什么也不做。
    - 分区管理器的价值/威胁查找和可见性失效：按玩家掩码或实际玩家数计算，结果不变。
- **内存**：每个分区格子多约 190 字节（大地图几千个格子，合计几百 KB）；每个物体的分区数据多约 150 字节。
- **验证**：
  - 编译和 smoketest 全部通过；回放 CRC 与基线逐行一致（100 个检查点）。
  - 回放第 1500 帧画面正常。和之前的截图相比只有镜头位置不同，因为测试时鼠标边缘滚动已恢复为开。
  - **已有问题**：无头回放跑完后，游戏以 139（段错误）退出。用改动前的代码重新编译后也一样，所以不是这次引入的。退出流程里崩溃，没有触发游戏的崩溃转储，已加入待办。
  - **尚未验证**：
    - 超过 16 人的对局：要等 3.2 增加槽位后才能开。
    - 存档读档往返：3.3 做存档版本时加测试钩子一起测。
- **下一步 3.2**：对战槽位 8 → 12，加观战位。

### 阶段 2.5：SMAA + 设置菜单里切换抗锯齿（阶段二完成）
- **SMAA**（`-aa smaa` / Options.ini `AntiAliasing = SMAA`）：按 SMAA 论文（Jimenez 等，2012）的算法自行编写，不需要下载官方代码和查找表纹理。
  - 第 1 步 边缘检测（`post_smaa_edges.frag`）：与左边、上边像素的亮度差超过 0.1 算边缘；局部对比度自适应（系数 2.0）去掉紧挨着更强边缘的弱边缘（通常是贴图细节）。输出到 RG8 图像。
  - 第 2 步 混合权重（`post_smaa_weights.frag`）：沿每条边缘向两端搜索（每边最多 32 像素），看两端的交叉边缘，判断形状（L、Z、U），重建这段锯齿代表的直线，像素权重 = 直线和边缘之间落在该像素里的面积。官方 SMAA 把这个面积预先算进查找纹理，这里直接按同样的公式在着色器里算。输出到 RGBA8 图像。
  - 第 3 步 邻域混合（`post_smaa_blend.frag`）：每个像素按权重和最强那条边对面的邻居混合（一次双线性采样），直接写到屏幕图像，然后照常画界面。
  - 与官方 SMAA "高"档相比没有做对角线模式和拐角保留。
  - `tools/aa/smaa_reference.py`：同样三步的 CPU 版本，用来对照着色器（输入帧转储的一块）。
- **设置菜单**（`OptionsMenu.cpp`）：
  - 抗锯齿下拉框改为：关、FXAA、SMAA、TAA、MSAA 2x/4x/8x；设备用不了的不列出（现在开发机上 MSAA 默认关闭，所以不显示，`VK8_ALLOW_MSAA=1` 时显示）。显示文字用字符串表里的 `GUI:AntiAliasing0`（"關"），其余用 `GUI:AntiAliasingFXAA` 等标签，字符串表里没有时显示 "FXAA"、"SMAA"、"TAA"、"MSAA 4x"。
  - 保存到 Options.ini `AntiAliasing`：MSAA 仍存采样数 2/4/8（与上游菜单兼容），其他存名字 FXAA/SMAA/TAA，关存 0。读取时两种写法都认。
  - 点"接受"后立即生效（下一帧起），不用重启；同时覆盖命令行的 `-aa`。
  - 新接口：`Display::setAntiAliasing` / `isAntiAliasingAvailable`（W3DDisplay 实现），`GfxAntiAliasingAvailable` / `VK8_AntiAliasingAvailable`。
- **切换的健壮性**：各模式的图像（TAA 历史和运动目标、SMAA 边缘和权重）在切到该模式的那一帧开始时创建，切走时释放；帧中途切换时本帧按开始时的模式画完。测试钩子 `VK8_AA_CYCLE=<n>`：每 n 帧在帧中途切到下一个模式（关 → FXAA → SMAA → TAA）。
- **验证**：
  - 编译和 smoketest 全部通过；回放 CRC 与基线一致。
  - 回放第 1500 帧 `-aa smaa`：与 CPU 参考实现逐像素对比，平均差 0.05（满分 765）；建筑轮廓、粉色描边、天线平滑，贴图细节不糊；帧间差 0.47（与不抗锯齿的 0.50 相当，没有 TAA 的轻微闪动）。
  - 验证层（核心 + 同步）下主菜单背景地图 60 秒，`VK8_AA_CYCLE=97` 在四种模式间切换 66 次：无任何错误或警告。
  - RA3 测试局 `-aa smaa`：画面正常，单位边缘平滑。
  - 设置菜单下拉框的显示和点选没有在游戏里手动点过（只确认了编译和读写逻辑），需要你在游戏里看一下。
- **阶段二验收**：移动的镜头（深度重投影）和移动、动画的单位（运动矢量）在 TAA 下不拖影；关、FXAA、SMAA、TAA（以及显卡允许时的 MSAA）可以在设置中切换并立即生效。

### 阶段 2.4（二）：物体运动矢量（移动、转动、动画的单位不拖影）
- **问题**：2.4 第一步只按"世界不动、镜头在动"重投影历史。会动的物体（行驶的单位、转动的炮塔和吊车臂、跑动的步兵）在历史里的位置是错的，只能靠邻域裁剪拉回来；裁剪拉不干净的地方会看到半透明的残影（例：回放第 1500 帧转动的吊车臂像是透明的）。
- **做法**：
  - 开 TAA 时，场景渲染多一个颜色附件"运动目标"（R16G16F，`vk8::kMotionFormat`），每帧清零；不透明且写深度的绘制往里写"这个像素上的表面上一帧在屏幕上的位置 − 现在的位置"（像素）。半透明绘制、不写深度的绘制不写（管线写掩码为 0），所以运动目标和深度缓冲描述的是同一个表面。需要设备的 independentBlend 特性（桌面显卡都有），没有时不建运动目标，退回第一步的做法。
  - 固定管线着色器：顶点着色器同时算本帧和上一帧的裁剪坐标（`ff.vert` 的 `vClip` / `vPrevClip`，xy 已换算成像素），片元着色器在透视除法后相减。片元着色器编成两个版本（`kVk8_ff_frag` / `kVk8_ff_frag_motion`，生成脚本支持预处理宏），没有运动目标的渲染范围用不带运动输出的版本。
  - 上一帧的位置怎么来：
    - `MeshClass` 记录自己最近两帧（按 `WW3D::Get_Frame_Count()`）的世界变换和蒙皮骨骼变换（`Update_Motion` / `Update_Bone_Motion`，首次使用时才分配）。连续两帧都画过、并且变换变了，才算"在动"。
    - 刚体网格：`GfxRenderer` 和 `MeshClass::Render_Material_Pass` 设置世界变换后，调用 `GfxWrapper::Set_Previous_World_Transform`；包装层在把世界矩阵交给设备之后再把上一帧的世界矩阵交给设备（设备设置世界矩阵会清掉它，保证不会错配到别的物体上）。设备在绘制时算出"上一帧世界 × 本帧视图 × 本帧投影"交给 Vulkan 层。
    - GPU 蒙皮：绑定骨骼矩阵后，把上一帧的骨骼矩阵（同样的排列）交给设备（`SetPreviousBlendMatrices`），顶点着色器用它算上一帧的位置。
    - 其他绘制（地形、水、静止的物体、广告牌、CPU 蒙皮、RA3 着色器程序）写 0，即"只随镜头动"。RA3 着色器程序不写运动目标（转换来的着色器没有这个输出），被它覆盖的像素保留下面的值。
  - TAA 通道：在 3x3 里取最近深度的那个像素的运动量，加到镜头重投影的结果上。运动量是用本帧镜头算的，和"用上一帧镜头"相比只差镜头运动和物体运动的二阶项，可忽略。
  - 调试：`VK8_TAA_DEBUG=1` 时 TAA 结果换成运动目标的可视化（红 = 横向、绿 = 纵向，其余画面变暗变灰）。
- **附带修正**：验证层在 RA3 测试局里报固定管线画点列表时顶点着色器没写 `gl_PointSize`，`ff.vert` 补上（恒为 1，与 D3D8 默认一致）。
- **验证**：
  - 编译和 smoketest 全部通过；回放 CRC 与基线一致。
  - 验证层（核心 + 同步）：主菜单背景地图 `-aa taa` 和 `-aa fxaa` 各 60 秒，无错误无警告。（第一次跑出 independentBlend 未开启、片元输出没有对应附件两类问题，已按上面的做法改掉。）
  - `VK8_TAA_DEBUG=1`：主菜单背景里行驶的气垫船、转动的雷达、跑动的步兵（GPU 蒙皮，四肢颜色各不相同）都有运动量，静止的战舰和地形没有。
  - 回放第 1500 帧转动的吊车臂：第一步时是半透明的残影，现在是实心的；静止部分的细节和稳定性与第一步相同（细节 0.89–0.91，帧间差 1.38）。
  - 主菜单背景里高速行驶的气垫船清晰、无拖尾。
- **已知**：RA3 测试局里验证层还报 RA3 着色器程序的顶点输入在顶点布局里找不到（`VUID-VkGraphicsPipelineCreateInfo-Input-07904`，2 处），这是 RA3 渲染原有的问题，与抗锯齿无关，放到 RA3 相关阶段处理。

### 阶段 2.4（一）：TAA（镜头抖动 + 深度重投影 + 历史裁剪）
- **设置**：`-aa taa`，或 Options.ini `AntiAliasing = TAA`。
- **做法**：
  - **镜头抖动**：开 TAA 时，场景里的每个绘制（固定管线和 RA3 着色器程序）都把视口挪一个亚像素偏移，8 帧一轮（Halton 2,3 序列，范围 ±0.5 像素）。已经是屏幕坐标的顶点（XYZRHW，屏幕叠加物）不挪。
  - **镜头参数**：`W3DView::draw` 每帧把主镜头的视图矩阵、投影矩阵和视口交给设备（新接口 `GfxSetSceneCamera` / `VK8_SetSceneCamera`）。
  - **TAA 通道**（`shaders/post_taa.frag`）：场景结束后，读场景颜色、深度缓冲（深度格式支持采样时，深度图像加上 SAMPLED 用途和一个只含深度的视图）和上一帧的历史图像，写新的历史图像（RGBA16F，两张轮换）。
    - 重投影：用当前像素 3x3 范围里最近的深度，经"本帧 uv+深度 → 上一帧 uv"矩阵（CPU 上用双精度把本帧镜头的逆矩阵、上一帧镜头矩阵、两帧的视口和 D3D 半像素约定合成一个矩阵）找到上一帧的位置，用 Catmull-Rom（5 次双线性采样）取历史。
    - 防拖影：历史颜色在 YCoCg 空间里裁剪到本帧 3x3 邻域的范围内（均值 ±1.25 倍标准差，再限制在最小/最大值之间），对不上的历史（物体移开、出现、被遮挡的地方）被拉回当前帧的颜色。
    - 混合：当前帧占 0.1，画面移动越快当前帧占得越多（最多再加 0.15）；按亮度倒数加权，减少亮点闪烁。
    - 当前帧颜色用 3x3 采样按到像素中心的距离加权（高斯，近似 Blackman-Harris），比直接取本像素的样本稳定得多。
  - **显示**：历史图像经对比度自适应锐化（仿 AMD CAS，强度 0.5，`shaders/post_resolve.frag`）画到屏幕上，再画界面。
  - 历史在这些情况下重新开始：刚开 TAA、窗口大小变化、上一帧没有 TAA 或没有镜头。
  - **场景结束提前**：`W3DView::draw` 画完 3D 世界后就清空排序渲染器并结束场景，血条、图标、文字、调试线改为画在抗锯齿结果之上（不再被柔化，也不受抖动影响）。`W3DDisplay` 里原来的结束场景调用保留（已结束时不做任何事）。
  - 调参用的环境变量：`VK8_TAA_WEIGHT`（当前帧占比）、`VK8_TAA_FILTER`（重建滤波衰减，0 为不滤波）、`VK8_TAA_SHARPEN`（锐化 0..1）。`VK8_TRACE_STDERR=1` 时每 300 帧输出一次统计（有历史的帧数、镜头移动的帧数和最大移动像素）。
- **调参记录**（回放第 1500 帧，镜头静止；"细节"= 拉普拉斯能量相对不抗锯齿的比例，"帧间差"= 1500 与 1501 两帧的平均差）：
  | 方案 | 细节 | 帧间差 |
  |---|---|---|
  | 不抗锯齿 | 1.00 | 0.50 |
  | 直接取本像素样本，不锐化 | 0.41–0.84 | 1.74 |
  | 直接取本像素样本，锐化 0.5 | 1.24–1.91（过锐、闪） | 3.19 |
  | 高斯重建 + 锐化 0.5（采用） | 0.69–0.96 | 1.27 |
- **验证**：
  - 编译和 smoketest 全部通过；回放 CRC 与基线一致（100 行）。
  - 验证层（核心 + 同步检查）下跑主菜单背景地图 60 秒（`-aa taa`）：无任何错误或警告。
  - 回放第 1500 帧（镜头静止）：建筑轮廓、天线、粉色描边平滑，贴图细节保留；血条、文字清晰。
  - 主菜单背景地图（镜头一直在移动，每帧最多移动约 40 像素）：战舰桅杆、天线连续平滑，无拖影。
  - RA3 测试局：画面正常，RA3 单位同样被抗锯齿。
- **未做**：物体自身的运动矢量（见 2.4 第二步）。现在移动的单位靠邻域裁剪防拖影。

### 阶段 2.3：MSAA（已实现，但在开发机上会让显卡设备丢失，默认关闭）
- **实现**：
  - `-aa msaa2|msaa4|msaa8` 或 Options.ini `AntiAliasing = MSAA2/4/8`。场景画到多重采样的颜色和深度图像，场景结束时由渲染范围自带的解析（颜色取平均，深度/模板取第 0 个样本）写入场景图像和深度缓冲；界面照常画在单采样的屏幕图像上。
  - 管线按当前渲染范围的采样数区分（`PipelineKey::samples`，RA3 着色器程序的管线哈希也加入采样数）。
  - 采样数取设备颜色、深度、模板都支持的最大不超过设定值的那一档。
- **问题**：在开发机（RTX 4070 Laptop，驱动 594.x）上，只要往多重采样图像里画任何东西，就会设备丢失（游戏第 3 帧，smoketest 第一个有绘制的帧）。
- **排查过程**（结论：我们的代码路径正确，问题出在多重采样本身）：
  - 在设备上从源码编译了 Khronos 验证层（`build/vvl`，tag vulkan-sdk-1.4.363.0；用法：`VK_LAYER_PATH=build\vvl\out\layers\Release`、`VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation`）。核心检查、同步检查、GPU 辅助检查全部无错误。
  - 逐项排除：不做深度解析、改用 `vkCmdResolveImage`、不挂深度附件、换颜色格式（R8G8B8A8）、换深度格式（D32S8）、关闭 robustBufferAccess、着色器改按 Vulkan 1.2 编译、专用内存分配、去掉 TRANSIENT 用法、2x/4x/8x —— 全部仍然设备丢失。
  - 用最简单的着色器（纯色全屏三角形，无纹理无常量）画一次也会设备丢失；同样的代码路径把图像改成单采样则完全正常。
- **处理**：MSAA 代码保留，默认关闭；设置为 MSAA 时退回不抗锯齿并在日志里说明，设环境变量 `VK8_ALLOW_MSAA=1` 才真正启用（用于以后换驱动或换机器再试）。
- 附带：Vulkan 层的错误在 `VK8_TRACE_STDERR=1` 时同时输出到标准错误（前 200 条）；环境变量 `VK8_AA=<模式编号>` 可在测试时强制抗锯齿模式。
- **验证**：编译和 smoketest 全部通过；`VK8_AA=3`（MSAA4）时 smoketest 全部通过（已退回不抗锯齿）。

### 阶段 2.2：后期处理框架 + FXAA
- **修改**：
  - 新增 `vk8_post.cpp`：后期处理所需的着色器、描述符、采样器和管线，首次使用时创建，交换链重建时重建管线。
  - 开启抗锯齿时，结束场景不再直接复制，而是用全屏三角形采样场景图像写到交换链图像，然后在同一个渲染范围里继续画界面。关闭时仍是原来的复制，画面与之前完全相同。
  - FXAA 着色器（`shaders/post_fxaa.frag`）按 FXAA 3.11 "quality" 的算法自行编写：按亮度对比找边缘，沿边缘走到两端（最多 12 步），按到较近端点的距离混合，另加亚像素混合。参数：亚像素 0.75，阈值 0.166，暗部阈值 0.0833。
  - 新接口：`VK8_SetAntiAliasing` / `GfxSetAntiAliasing`。设置来源：命令行 `-aa none|fxaa`，否则 Options.ini 的 `AntiAliasing = None|FXAA`，默认关闭。
  - 着色器生成脚本加入 `post.vert`、`post_fxaa.frag`。
- **验证**：
  - 编译和 smoketest 全部通过。
  - RA3 测试局 `-aa fxaa`：守护者坦克的天线、轮廓明显平滑；底部控制面板区域与不开抗锯齿时逐像素一致。
- **已知**：单位血条是在 3D 视图里画的，所以也会被 FXAA 柔化，以后把这类叠加图形移到场景之后画。

### 阶段 2.1：场景画到离屏图像，界面单独画在屏幕上
- **目的**：抗锯齿、TAA 等后期处理只作用于 3D 场景，不碰界面文字和图标。
- **修改**：
  - Vulkan 层新增离屏场景颜色图像（与交换链同格式同尺寸，可采样、可复制），随交换链一起创建和重建。
  - 每帧先画到场景图像。`VK8_EndScene()` 结束场景：把场景图像复制到交换链图像，然后在交换链图像上继续画（沿用同一个深度缓冲，场景深度会保存下来）。没有调用时，在 Present 前自动做这一步。
  - 获取交换链图像的信号量等待阶段加上 COPY。
  - 引擎：`W3DDisplay::draw` 在画完所有视图后，先清空排序渲染器（半透明物体），再调用 `GfxEndScene()`（`gfxprogram.h`），之后画界面、鼠标、视频、黑边和字幕。
- **验证**：
  - 编译和 smoketest 全部通过。
  - 回放第 1500 帧：底部控制面板区域与基线逐像素一致。场景部分因为镜头位置不同而有差异：测试时你在用鼠标，鼠标停在窗口边缘会让镜头滚动。之后测试时临时关闭 Options.ini 的 `ScreenEdgeScrollEnabledInWindowedApp`，跑完恢复。
  - RA3 测试局画面与改动前一致（差异是鼠标悬停提示和动画相位）。

### 阶段 1.8：数值上限整理，回放版本号
- **现状调查**：位集合基本都已是类型化的 `BitFlags`（KindOf、ModelCondition、ObjectStatus、Disabled、SpecialPower、WeaponSet、ArmorSet、DamageType、Upgrade 已扩到 512）。头文件里的数组基本都按命名常量或枚举定义，没有写死的 8/16。唯一的例外是玩家掩码。
- **玩家掩码**：
  - `PlayerMaskType` 从 16 位改为 32 位，`PLAYERMASK_ALL` 按 `MAX_PLAYER_COUNT` 计算，并用 `static_assert` 检查位数够用。
  - 原来的 `#if MAX_PLAYER_COUNT <= 16` 从来没起作用：预处理器看不到枚举值，条件恒为真。
  - 存档和 CRC 仍按 16 位存（新增 `Xfer::xferPlayerMask`，替换 4 处 `xferUser(&mask, sizeof(PlayerMaskType))`），字节与原来完全相同。`MAX_PLAYER_COUNT` 仍为 16；6v6 阶段提高它时，必须同时给这个格式加版本（已用 `static_assert` 拦住）。
  - `Object.cpp` 里取反的掩码（`~mask`）与 `PLAYERMASK_ALL` 相与，避免高位多出不存在的玩家。
- **回放版本号**：
  - 新录的回放以 `OCNREP` 开头（与 `GENREP` 同长），后跟格式版本（当前 1）和槽位数（当前 8），其余布局不变。录制时回填的字段偏移相应后移 8 字节。
  - 读取时两种都接受：`GENREP` 为版本 0、8 个槽位；`OCNREP` 检查版本和槽位数。
  - `RecorderClass::getReplayFormatVersion()`：播放时返回该回放的格式，否则返回当前格式。以后改变模拟结果的改动可以按它分支，让老回放照旧播放。
  - 代价：原版游戏和只认 `GENREP` 的第三方工具读不了新回放。
- **验证**：
  - 编译和 smoketest 全部通过。
  - test1.rep（GENREP）回放 CRC 与基线一致。
  - 新录一局普通遭遇战（`-ra3skirmish maps\floodedplains\floodedplains.map`，不加 RA3 参数）：文件头为 `OCNREP`、版本 1、8 个槽位；无界面回放全部 11 个 CRC 点一致。
  - 无界面回放结束时退出码 139，test1.rep 也一样，是原有现象，与本次无关。
  - 带 `-ra3spawn/-ra3test` 录的回放播放时在第 100 帧失步：测试注入的单位不进回放，与格式无关。

### 阶段 1.7：渲染频率与逻辑频率分开，渲染插值
- **问题**：原版每画一帧就跑一次逻辑，帧率上限就是游戏速度（默认 30）。上游已经能让渲染比逻辑快（逻辑时间缩放），粒子也已经插值，但单位位置只在逻辑帧变化，画面以 30 Hz 跳动。
- **修改**：
  - `FramePacer` 新增渲染帧率（`setRenderFramesPerSecond`）。它高于帧率上限时，帧率上限仍然是逻辑频率（游戏速度，遭遇战速度滑块照常起作用），屏幕按渲染帧率绘制。为 0 时和原版一样。快进模式（脚本加速、回放快进）关闭帧率上限，仍按原样不限速。联网时逻辑频率仍由网络决定。
  - 渲染帧率的来源：命令行 `-renderFps N`，否则 Options.ini 的 `RenderFPS`，否则显示器刷新率（最高 240）。`-renderFps 0` 每个逻辑帧画一次。无界面运行时为 0。
  - `Drawable::interpolateTransform`：有对象的 Drawable 按逻辑帧相位，在上一逻辑帧和当前逻辑帧的变换之间插值（位置线性，朝向球面插值，保留缩放）。只在连续两个逻辑帧都画过时插值；一帧内移动超过 60 视为瞬移，不插值。只影响绘制，逻辑看不到这些变换。画面因此最多晚一个逻辑帧。
  - 镜头锁定跟随单位时，用 `Drawable::getInterpolatedPosition` 跟随画出来的位置，避免单位相对镜头抖动。
  - 测试脚本 `claude-rungame.sh` 加上 `-renderFps ${RENDERFPS:-0}`，回放截图仍按逻辑帧对齐。
- **验证**：
  - 编译和 smoketest 全部通过。
  - 回放 CRC 与基线一致。
  - `-renderFps 0`：test1.rep 第 1500 帧的单位画面与基线一致（差异只有时钟和鼠标悬停提示、血条）。
  - `-renderFps 60`：帧率显示为 60[30]（渲染 60、逻辑 30），游戏时间与逻辑帧对应。
  - 主菜单背景地图（显示器 144 Hz）：临时跟踪一辆行进中的车辆，每个逻辑帧移动约 0.68，绘制时在一个逻辑帧内分 4 步等距前进，相位 0.208/0.417/0.625/0.833/1.0。跟踪代码已删除。
- **尚未插值**：炮塔转角、受逻辑驱动的骨骼动画参数、血条和选择框（按逻辑位置画，最多差一个逻辑帧的位移）。

### 阶段 1.6（四）：GPU 蒙皮
- **问题**：每帧把每个可见的蒙皮网格（步兵等）在 CPU 上逐顶点乘骨骼矩阵，再写进动态顶点缓冲。W3D 蒙皮每个顶点只绑一根骨骼。
- **修改**：
  - 渲染层实现 D3D8 的索引顶点混合（`GFXRS_INDEXEDVERTEXBLENDENABLE` + `GFXVBF_0WEIGHTS`，顶点格式 `XYZB1|LASTBETA_UBYTE4`），每个顶点一个矩阵。矩阵来自 `GFXTS_WORLDMATRIX(n)`；新增设备扩展 `SetVertexBlendMatrixCount` 指定用几个。
  - 顶点着色器先用顶点的骨骼矩阵把顶点变到世界空间，再乘 view / projection；法线同样处理，光照和纹理坐标生成不变。矩阵每次绘制拷进上传环，着色器用 buffer device address 读取，不改描述符布局。着色器改按 Vulkan 1.3 编译（`scripts/win64/gen_shaders.py`）。
  - 蒙皮容器：骨骼不超过 255 根、不需要排序的蒙皮网格，从模型自己的静态顶点缓冲（静止姿态顶点 + 骨骼编号，首次使用时生成，常驻显存）绘制，骨骼矩阵用该网格的 htree 变换。其他情况仍走 CPU 变形。骨骼编号存成 骨骼+1，因为 `WORLDMATRIX(0)` 就是 `GFXTS_WORLD`，由包装层管理。
  - 附加材质通道（`Render_Material_Pass`）走同样的绑定。
  - 修正 `FVFInfoClass` 对 `XYZB1..XYZB5` 法线偏移的计算（原来只认 `XYZB4|UBYTE4`）。
  - 修正 `GfxWrapper::Set_Vertex_Buffer`：从动态顶点缓冲（有 `vba_offset`）切到普通顶点缓冲时，没有重设索引起点。
  - 环境变量：`OPENCNC_CPU_SKIN=1` 全部改回 CPU 变形（用于对比）；`OPENCNC_SKIN_STATS=1` 每 300 次渲染打印两条路径的网格数和顶点数。
- **验证**：
  - 编译和 smoketest 全部通过。
  - 主菜单背景地图（大量步兵）：统计显示全部蒙皮走 GPU（900 次渲染 22866 个网格、383 万顶点，CPU 0）。与 `OPENCNC_CPU_SKIN=1` 的截图对照，士兵姿态和外形正常（背景地图本身不确定，不能逐像素比较）。
  - test1.rep 第 1500 帧除时钟外逐像素一致。
  - RA3 测试局画面正常（差异是鼠标悬停提示和动画相位）。
  - 回放 CRC 与基线一致。

### 阶段 1.6（三）：静态顶点、索引缓冲常驻显存
- **问题**：以前每次绘制都把顶点和索引复制进当帧的上传环，还要在 CPU 上扫描索引求顶点范围。静态模型每帧重复上传同样的数据。
- **修改**：
  - Vulkan 层新增 GPU 缓冲：`VK8_CreateBuffer` / `VK8_UploadBuffer` / `VK8_DestroyBuffer` / `VK8_FrameSerial`。缓冲放在显存里，从独立于纹理的内存块分配；销毁按帧序号延迟，等用过它的帧完成后才释放。上传时只等最后一个用过该缓冲的帧，新缓冲上传不等待。
  - `VK8_DrawCall` 和 `VK8_ProgramDraw` 可以直接指定 GPU 缓冲和偏移，不再复制。两者可以混用（例如顶点在显存、索引走上传环）。
  - 设备开启 `robustBufferAccess`（若支持）：超出缓冲的索引读到 0，不会出错，因此 GPU 路径不再扫描索引。
  - Gfx 设备：没有 `GFXUSAGE_DYNAMIC` 的缓冲在第一次绘制时上传到显存；写锁定（非只读）后标记为脏，下一帧首次绘制时重新上传。同一帧里已经画过的缓冲如果又被改写，这一帧剩下的绘制仍走上传环，保持 D3D8 的语义。30 帧内被改写两次以上的缓冲改为一直走上传环，避免反复上传和等待。
  - RA3Render 的模型部件第一次绘制时把顶点和索引上传到显存，之后直接引用；程序接口表增加了三个缓冲函数。
- **验证**：
  - 编译和 smoketest 全部通过。设备日志显示 `robust=1`，建立了独立的缓冲内存块。
  - RA3 测试局第 900 帧与基线一致（只有时钟、帧率数字和炮塔动画相位不同）。
  - test1.rep 第 1500 帧除时钟外逐像素一致。
  - 回放 CRC 与基线一致。

### 阶段 1.6（二）：网格三角形索引改为 32 位
- **修改**：
  - `TriIndex` 从 `Vector3i16` 改为 `Vector3i`。原代码里本来就留着这一行注释。
  - 网格渲染器（`gfxrenderer.cpp`）拼装索引时的最小、最大顶点号和中间变量改为 `GfxIndex`，不再截断成 16 位。
  - 蒙皮网格的流式顶点缓冲上限从 65535 提高到 2^20。超出的网格标记从 `0xffff` 改为 `-1`，因为偏移量现在可以超过 0xffff。
  - `mesh.cpp`、`decalmsh.cpp`、`dynamesh.cpp` 里写索引时的 `(unsigned short)` 强制转换改为 `GfxIndex`。
  - 删除 `AABTreeBuilderClass::Build_AABTree` 的 16 位重载：`TriIndex` 现在就是 `Vector3i`，两个重载重复了。
- **结果**：W3D 网格不再受 65536 顶点的限制。
- **验证**：
  - 编译和 smoketest 全部通过。
  - test1.rep 第 1500 帧与改动前逐像素一致。
  - RA3 测试局正常。
  - 回放 CRC 与基线一致。

### 阶段 1.6（一）：索引缓冲改为 32 位
- **修改**：
  - 新类型 `GfxIndex`（32 位），定义在 `gfxindexbuffer.h`。
  - `GfxIndexBufferClass` 创建 `GFXFMT_INDEX32` 缓冲。排序渲染器的索引数组、动态索引缓冲的锁定指针都改为 `GfxIndex*`。
  - 索引数、顶点数、偏移量都从 16 位改为 32 位，涉及 `IndexBufferClass`、`VertexBufferClass`、`DynamicIB/VBAccessClass`、`GfxWrapper::Draw_*`/`Set_Index_Buffer` 和 `SortingRenderer`。
  - 约 60 处写索引的代码改为 `GfxIndex*`，覆盖地形、道路、桥、树、水面轨迹、阴影、粒子、2D 渲染、WorldBuilder 等。
- **两处按字节复制、类型检查发现不了的地方**：
  - `W3DTerrainParticles` 用 `memcpy` 把 16 位索引拷进缓冲，改为逐个转换。
  - 排序渲染器把锁定的索引当作 3 个 `unsigned short` 的结构体写入，结构体改为 3 个 `GfxIndex`。
- **未改动**：直接向设备申请 16 位缓冲的代码（水面网格、体积阴影的批量缓冲），它们自身一致，后端同时支持 16 位和 32 位。
- **验证**：
  - 编译和 smoketest 全部通过。
  - RA3 测试局画面正常。
  - test1.rep 渲染运行，第 1500 帧与改动前逐像素一致（只有时钟不同）。

### 阶段 1.5：RA3 渲染并入场景渲染流程
- **原来**：RA3 模型在整个 W3D 场景（包括烟雾和粒子）画完之后才画。烟雾和粒子不写深度，所以挡在坦克前面的烟会被坦克盖住。
- **修改**：
  - `RTS3DScene::Flush` 里分两步画 RA3 模型（`RA3ModelDraw::renderPass`）：
    - 不透明部分紧跟场景的不透明几何。
    - 混合部分放在排序的半透明多边形（粒子等）之前。
  - 姿态（骨骼、动画时钟）每帧只算一次，两步共用。
  - 每帧结束由 `W3DView::draw` 调用 `RA3ModelDraw::endFrame()`。
  - 新增 `gfx/gfxprogram.h`：渲染设备的着色器程序接口（`GfxGetProgramApi`、`GfxDrawingToBackBuffer`）。RA3Render 改为通过它绘制，不再直接调用 Vulkan 后端。
  - 离屏渲染目标（水面反射等）期间跳过 RA3 绘制，和设备丢弃自身绘制的规则一致。
- **验证**：编译和 smoketest 全部通过；RA3 测试局第 300、900 帧正常，守护者坦克显示正确。
- **留到 R2**：运动矢量（TAA 需要）。

### 阶段 1.3（二）+ 1.4：清理 D3D8 头文件
- **删除**：
  - D3DX 头文件（`d3dx8*.h`）：已经没有任何代码引用。
  - `scripts/win64/gen_dx8stub.py`：它生成的 COM 桩在 1.2 已经删除。
- **移动**：`d3d8.h`、`d3d8types.h`、`d3d8caps.h` 移到 `min-dx8-sdk/d3d8-reference/`。这个目录不在任何 include 路径上，只作为 `gen_gfxtypes.py` 和 `check_gfxtypes.py` 的输入，所以引擎代码已经没法再包含 D3D8 头文件了。`min-dx8-sdk` 里还剩 `dinput.h`（键盘输入，不属于 Direct3D）。
- **重新生成**：重新生成 `gfxtypes.h`，去掉了已不再使用的 `GFX_SDK_VERSION`。746 项核对全部通过。
- **汇编着色器暂不删**：
  - D3D8 汇编着色器（地形噪声层、水面、单色滤镜等 `.pso`）在 Vulkan 下创建失败，引擎一直走固定管线的备用路径。
  - 但这些路径挂在显卡型号判断 `W3DShaderManager::getChipset()` 上，而这个判断还决定画质预设（RTX 4070 被识别为 `DC_GEFORCE4`）。
  - 现在删除容易改变画质选择，又没有收益，所以留到 R5（PBR）重写地形和水面着色器时一起处理。
- **验证**：编译和 smoketest 全部通过。

### 阶段 1.3（一）：引擎里的 DX8 / D3D 命名全部改成 Gfx
- **决定**：用户选择现在就用脚本全部改名。以后合并上游前，先对上游代码依次运行 `tools/gfx/rename_d3d.py` 和 `rename_dx8.py`。
- **修改**：`tools/gfx/rename_dx8.py`，共 168 个文件。
  - 改名示例：`DX8Wrapper` → `GfxWrapper`，`Set_DX8_Render_State` → `Set_Gfx_Render_State`，`DX8VertexBufferClass` → `GfxVertexBufferClass`，`_Get_D3D_Device8` → `_Get_Gfx_Device`，`Peek_D3D_Texture` → `Peek_Gfx_Texture`。
  - 11 个 `dx8*.cpp/.h` 文件改名为 `gfx*`（`gfxwrapper.h` 等），`Backend/DX8Backend.cpp` 改为 `GfxBackend.cpp`。
  - 字符串内容不改：其中有数据键，比如 `"ERROR:D3DFailurePrompt"` 是本地化字符串的键。
  - 不改的部分：RA3 目录（它说的是 D3D9 的数据）、DirectSound3D 相关的名字、外部浏览器组件的方法名。
- **踩坑**：改名后游戏启动就崩溃（退出码 139）。原因是 Rust 内存池表 `rust/memory/src/table.rs` 用字符串登记类名，三个被池化的类改了名，池就找不到了。表已同步修改，改名脚本以后也会处理这张表。
- **验证**：
  - 编译和 smoketest 全部通过。
  - RA3 测试局第 900 帧与原基线一致。
  - 回放 CRC 与基线完全一致。

### 阶段 1.2：D3D8 接口换成引擎自己的渲染设备（Gfx）
- **背景**：游戏代码原来调用 D3D8 的 COM 接口，由"假 D3D8"（自动生成的 COM 桩 + d3d8.dll 转发）转到 Vulkan。现在引擎直接使用自己的类。
- **修改**：
  - 新目录 `WW3D2/gfx/`：
    - `gfx.h/.cpp`：`GfxAdapter`、`GfxDevice`、`GfxTexture`、`GfxSurface`、`GfxVertexBuffer` 等普通 C++ 类，引用计数保留，没有 COM，只保留引擎实际调用的方法。
    - `gfxtypes.h`：由 `tools/gfx/gen_gfxtypes.py` 生成，只声明引擎用到的 575 个名字。数值与 D3D8 完全相同，已用 747 条 `static_assert` 核对数值、结构大小和字段偏移。
    - `gfxx.h/.cpp`：原 D3DX 兼容层，即矩阵、向量、贴图和字体辅助函数。
    - `gfx_support/draw/texture.cpp`：原 `vulkan_d3d8_*` 实现，内容不变，只是改了名字。
  - 用 `tools/gfx/rename_d3d.py` 改名，共 113 个文件（`D3DRS_*` → `GFXRS_*`，`IDirect3DTexture8` → `GfxTexture`，`D3DXMATRIX` → `GfxMatrix4`……）。
  - 删除 d3d8.dll 转发（`d3d8_shim.cpp`、`vulkanbackend.cpp`、xmake 目标 `z_d3d8_shim`）。`DX8Wrapper::Init` 改为直接调用 `GfxCreateAdapter()`，不再 `LoadLibrary("D3D8.DLL")`。
  - `RA3Render` 直接调用 `VK8_GetProgramApi()`，不再到 d3d8.dll 里找导出函数。
  - smoketest 的第 2–4 阶段改为直接使用 Gfx 设备。
- **验证**：
  - 全量编译和 smoketest 全部通过。
  - RA3 测试局第 300、900 帧与改动前一致（只有时钟和粒子有差别）。
  - test1.rep 渲染运行，第 1500 帧正常。
  - 回放 CRC 与基线完全一致（100 个检查点）。
- **说明**：D3D8 的汇编着色器在 Vulkan 下一直创建失败，引擎走的是固定管线路径。下一步（1.3）删除这些死代码和其余 D3D 痕迹。

### 阶段 1.1：Vulkan 层升级到 1.3 基准
- **背景**：整体工期计划（项目文档 `claude/整体工期计划.md`）第 1 阶段的第 1 小步。只改 Vulkan 层内部，游戏代码不动。
- **修改**：`vk8_core.cpp`、`vk8_draw.cpp`、`vk8_program.cpp`、`vk8_texture.cpp`、`vk8_internal.h`。
  - 实例和设备都要求 Vulkan 1.3。选卡时检查 dynamicRendering、synchronization2、timelineSemaphore、descriptorIndexing（含 runtimeDescriptorArray、partiallyBound、非一致索引）、bufferDeviceAddress；缺哪项就在错误信息里写出来。
  - 删除 RenderPass 和 Framebuffer，改为动态渲染（`vkCmdBeginRendering`）。管线通过 `VkPipelineRenderingCreateInfo` 声明附件格式。
  - 帧同步从 fence 改为时间线信号量：第 N 帧提交时把信号量推到 N，等待帧完成就是等待值 N。
  - 所有屏障改为 `vkCmdPipelineBarrier2`，所有提交改为 `vkQueueSubmit2`。
- **验证**：
  - smoketest 全部通过；AMD 核显（1.3）和 RTX 4070（1.4）都通过 1.3 检查。
  - RA3 测试局（守护者坦克）运行 40 秒，第 300、900 帧截图与之前一致。

### 统一的武器系统：将军和 RA3 共用，命中后执行"效果列表"
- **目标**：一个武器系统同时支持将军和 RA3 的武器。开火部分（射程、瞄准、炮塔、射速、弹匣、炮弹飞行）共用将军原有代码；命中后执行一串效果，RA3 的 Nugget 和将军的固定字段都写成效果。
- **修改**：
  - **`WeaponEffect`**（`GameLogic/WeaponEffect.h/.cpp`）：武器 INI 里可以写 `Effect = <类型> ... End`。效果类型有：
    - `Standard`：将军武器原有的伤害；武器没写 Effect 时执行它，代码就是原来那段。
    - `Damage`：RA3 DamageNugget，包括数值、半径、衰减、伤害类型、死亡类型。
    - `Warhead`：执行另一个武器的效果，用于 RA3 炮弹的弹头，可嵌套。
    - `Suppression`、`InformTarget`：已读入，但引擎还没有对应系统，暂时不起作用。
  - `WeaponTemplate::dealDamageInternal` 改为执行效果列表，原来的伤害代码移到 `dealStandardDamage`，逻辑没有改动。
  - **伤害类型**：把 RA3 有、将军没有的 26 种伤害类型加进引擎（CANNON、GUN、ROCKET、PRISM、TESLA 等）。两边同名的类型（CRUSH、FLAME、LASER、SNIPER 等）合为一种。
  - **装甲规则（方案二）**：装甲没写某种伤害类型时，有 `DEFAULT` 就按 DEFAULT，没有就按 100%。所以将军"全免疫"的装甲（树、无敌物体）对 RA3 伤害同样免疫。
  - **RA3 方向装甲**：`SideDamageScalar`、`RearDamageScalar`、`DamageScalar`。攻击者在单位正面 ±60° 内算正面，背后 ±60° 内算背面，其余算侧面。将军的装甲都没有这几项，不受影响。
  - **导入器**：
    - RA3 武器的每个 Nugget 生成一个 Effect；ProjectileNugget 导入炮弹对象（DumbProjectileBehavior，直线飞行）和弹头武器。
    - 伤害类型和装甲直接用 RA3 的名字，去掉了原来的对照表。
    - 炮弹的弹头半径为 0 时，打到的是炮弹触碰到的最近的单位（5 个单位以内）。
  - 回放 CRC 日志：设置环境变量 `GGC_CRC_LOG=1` 后，回放时打印每次比对的逻辑 CRC，并且失步后不暂停，方便比较两个版本。
- **验证**：
  - **将军行为不变**：`-headless -replay test1.rep` 全程 100 个 CRC 点（到第 9901 帧），改动前后逐个相同。三步改动各验证了一次。
  - **守护者**：发射真正的炮弹，命中后由弹头造成 60 点 CANNON 伤害，十字军的装甲没写 CANNON，按 100% 计算。从背后挨十字军的炮，每发 66（110%），从正面挨每发 60。
- **未做**：
  - 炮弹没有画面（RA3 的炮弹外观是特效，特效系统还没做）。
  - 炮弹只能直线飞行。
  - 压制和"即将命中"通知还不起作用。
  - RA3 的包抄惩罚（FlankedPenalty）没做。
  - 守护者身上有几条黄色细线的位置不对（不是炮口火光），还要查。

### 第一个 RA3 单位进入游戏：守护者坦克（不带技能）
- **目标**：用原版 RA3 数据，把一辆守护者坦克放进将军的游戏里，能选中、能移动、能开火。
- **做法**：RA3 的游戏对象由引擎在启动时直接读取，把 RA3 模块映射到将军已有的模块，写成将军格式的定义，交给引擎自己的 INI 解析器加载。
- **修改**：
  - `SageTokenized`（只依赖标准库）：按字段名读取 GameObject、WeaponTemplate、ArmorTemplate 这类自带字段表的资源，包括基类型头、列表、多态模块。
  - `SageObjectImport`（只依赖标准库）：GameObject 转成引擎定义。
    - ActiveBody、AIUpdate、WeaponSetUpdate（武器和炮塔）、Physics、DestroyDie、无条件的 ArmorSet、NORMAL LocomotorSet、Geometry、KindOf 等映射到引擎模块。
    - 武器伤害沿 ProjectileNugget 找到弹头的 DamageNugget；炮弹还没导入，暂时瞬间命中。
    - RA3 伤害类型按对照表换成引擎的类型，装甲用同一张表。
    - Locomotor 按固定偏移读（`tools/sage/layout.py`）：半圈转向时间换算成转速，加速时间换算成加速度。
    - 需要特定状态才能用的武器（技能）、特殊能力、升级、音效等略去并记录。
  - `SageEnums.h`：由 `tools/sage/gen_enums.py` 从 XSD 生成。
  - `INI::loadFromMemory`：解析内存里的 INI 文本；INI 出错信息加上停下的行号。
  - `RA3ModelDraw` 绘制模块：在世界里画 RA3 模型（游戏镜头、深度缓冲），炮塔和炮管骨骼跟随单位的炮塔角度，移动时播放 MOVA 动画，开火时显示炮口火光，队伍色取玩家颜色。模型不在 W3D 场景里，所以在 3D 场景之后统一绘制，点选按碰撞体积判断（`W3DView::pickDrawable`）。
  - `RA3Render`：从 RA3ModelPreview 拆出的共用绘制代码（模型缓存、姿势、着色器参数）。
  - `RA3Game`：命令行 `-ra3spawn <GameObject>`（导入并在开局时给本地玩家一辆）、`-ra3skirmish <地图>`（直接开一局遭遇战，对手为简单 AI）、`-ra3test`（自动测试：放一辆敌方十字军坦克，守护者开过去攻击，每秒记录状态）。
  - 内存池表（`rust/memory/src/table.rs`）加 `RA3ModelDraw`，否则创建对象时报 ERROR_OUT_OF_MEMORY。
- **验证**（`-ra3game C:/personal/56134 -ra3spawn AlliedAntiVehicleVehicleTech1 -ra3skirmish maps\floodedplains\floodedplains.map -ra3test`）：
  - 导入成功（略去 34 个模块和字段）；坦克出现在基地旁，模型、贴图、队伍色正常。
  - 下达移动命令后开到目标位置，播放行驶动画。
  - 自动发现敌方坦克，炮塔转向目标并开火，每发 60 伤害，约 2 秒一发，把 480 血的十字军打爆。
  - 在单位的屏幕位置点选，选中的是守护者（显示血条）。
- **已知问题**：
  - 名字显示为 `MISSING:`（RA3 的字符串表还没加载）。
  - 没有命令按钮（CommandSet 未导入），也不能在工厂里建造；右键移动、攻击可用。
  - 没有炮弹、开火特效、音效、阴影、死亡效果。
  - xmake 不会因为 `ggc_memory.lib`（Rust）变化而重新链接 exe，改了内存池表后要碰一下任意源文件。

## 2026-10-17

### RA3 渲染第二步：修正骨骼，接上动画，按表达式计算渲染状态
- **目标**：模型各部件放在正确的骨骼上，并播放原版动画。
- **原因**（骨骼问题）：蒙皮网格的顶点不在模型空间，而在各自骨骼的局部空间。上一版把所有骨骼当成单位矩阵，所以炮管、传感器发光等部件错位。离线验证：按骨骼变换后的蒙皮包围盒与网格自带的包围盒一致。
- **修改**：
  - **SageW3D** 新增 `readAnimation`：读取 W3DAnimation（编译后为 W3DAnimationRuntime），时间码通道按关键帧插值（四元数用 slerp），差分压缩通道按 motchan 滤波表展开，得到每帧的值。
  - **RA3ModelPreview**：
    - 按 `HTree::Anim_Update` 计算每个骨骼的世界变换：父骨骼 × 基础平移 × 基础旋转 × 动画平移 × 动画旋转（动画通道是相对基础姿势的增量）。
    - 蒙皮网格的 `WorldBones` 按骨骼调色板填入各骨骼的四元数和平移；非蒙皮网格的 World 用所挂骨骼的变换，骨骼不可见时不画。
    - 自动找出所有以本模型骨架为 Hierarchy 的动画，每个至少播放 6 秒后换下一个；`-ra3anim <名字>` 只播放指定动画。
    - 枪口火光等特效子对象（名字含 MUZZLE，或 WEAPON+FX）隐藏；BlendMode≠0 的部件在不透明部件之后画，也不计入包围盒。
    - 渲染状态（AlphaBlendEnable、SrcBlend、CullMode 等）由 pass 里的表达式按当前参数计算。
  - **fx2spirv.py**：定义 `DISABLE_EXPRESSION_EVALUATORS`，让渲染状态写成显式表达式而不是 Effect 的预计算函数；重新生成 `RA3EffectData.cpp`。
  - `stream_test.cpp`：环境变量 `MODEL`（打印骨骼）、`DUMPMESH`、`ANIM`（解码动画）。
- **验证**：
  - stream_test：原版 1573 个动画全部解码成功。
  - 游戏内 `-ra3view AUANTIVEHICLEVEHICLETECH1_SKN`：守护者坦克炮塔、炮管、传感器发光位置正确，MOVA 动画播放。
  - 游戏内 `-ra3view AUANTIINFANTRYINFANTRY_SKN`：维和步兵依次播放 ABTB、AIDA、AIDX、AIFA 等动画，姿势正确，原来的黑色方块（枪口火光）消失。
- **未做**：特效（粒子、枪口火光）、阴影、环境立方体贴图；动画混合与过渡。

### RA3 数据格式研究：sage-dump 工具（`tools/sage/`）
- **目标**：为将来支持红警3的 .big 打基础，先弄清 RA3 编译后的资源格式。
- **结论**：
  - RA3 的数据不是加密，是编译成二进制的资源流（manifest/bin/relo/imp）。
  - 容器、哈希、manifest、分段格式已全部读通。
  - 两类实例都能还原成 XML：GameObject/WeaponTemplate/ArmorTemplate 自带字段表；其余类型是按 XSD 生成的 C 结构，布局规则已整理清楚，并用重定位表逐个核对指针位置。
- **修改**：新增 `tools/sage/`（Python 3，无第三方依赖，不参与游戏编译），说明见 `tools/sage/README.md`。
- **验证**：
  - 哈希与 SDK 的 `StringHashes.xml` 1565/1565 吻合。
  - test3 Mod：41 个资源 2153 个字段与源 XML 全部一致。
  - RA3 Epic War 1.8：2190 个资源、34 种类型，92708 个字段一致，313 处不一致或缺失（99.7%），剩下的基本是源码自身的重复定义、覆盖等问题。
- **未做**：美术资源（模型、贴图、动画）、AudioFile、Video。（后续已补上，见下一条）

### RA3 渲染第一步：着色器转换 + Vulkan 着色器程序 + 画出一个原版单位
- **目标**：用 RA3 自己的着色器，在引擎里画出 RA3 的模型。
- **修改**：
  - **着色器转换**（`tools/ra3shaders/`，说明见其 README）：
    - `fx2spirv.py` 把 D3D9 Effect 改写成现代 HLSL，用 DXC 编成 SPIR-V。参数按 D3D9 寄存器布局放进一个常量块，sampler 改为 combined image sampler，顶点和阶段间变量按语义固定 location，alpha test 改在像素着色器里做。
    - `pack_effects.py` 把选中的 Effect 打包成 `RA3EffectData.cpp`（12 个 Effect，SPIR-V 1.4 MB）。
    - 89 个 `.fx` 中 59 个全部编译通过（单位、建筑、步兵、DefaultW3D 等）。
  - **Vulkan 后端**新增着色器程序接口（`vk8_program.cpp`，`VK8_CreateProgram` / `VK8_DrawProgram`）：每个程序有自己的描述符布局，管线按顶点布局和渲染状态缓存；顶点数据缺少的输入用 stride 0 的常量绑定补上；新增灰色默认立方体贴图。
  - **d3d8.dll** 导出 `D3D8Shim_ProgramApi()`：游戏通过 d3d8.dll 用的是 DLL 里那份后端，exe 必须经它调用。
  - **SageW3D**（只依赖标准库）：读取 W3DContainer / W3DHierarchy / W3DMesh（顶点缓冲与声明、三角形、FXShader 材质常量）/ Texture（DDS）。
  - **RA3ModelPreview**：`-ra3view <W3DContainer>` 在屏幕右下角画出这个模型（静止姿势、默认灯光、`-ra3color` 队伍色），慢慢旋转。
- **验证**：
  - stream_test 在原版数据上读取全部 1555 个网格、578 个容器、560 个骨架、1003 张贴图，没有失败。
  - 游戏内 `-ra3game C:/personal/56134 -ra3view AUANTIVEHICLEVEHICLETECH1_SKN`：守护者坦克的 3 个部件（ObjectsAllied、ObjectsAlliedTread、DefaultW3D）都正常画出，有贴图、法线贴图光照和蓝色队伍色。
- **未做**：动画、立方体环境贴图、阴影、点光源；没有转换的 Effect（粒子、地形等）。（骨骼与动画后续已补上，见上一条）

### RA3 加载层：读取完整的原版 RA3（补丁链、压缩、链接资源），Mod 叠加其上
- **目标**：走原生路线的第一步——引擎能读原版 RA3 1.12 的全部资源，Mod 叠在上面，引用全部能解析。
- **结论**（格式见 `tools/sage/README.md`"原版游戏的数据怎么拼起来"）：
  - `.skudef` 是一条链：1.12 → 1.11 → … → 1.0，先列出的档案优先；Mod 的 `mod-game 1.12` 指向游戏的这条链。
  - static/global/audio 的四个文件各自用 RefPack 压缩。
  - `static.version` 指向当前补丁流 `static.12`，补丁流只带改动过的资源，其余按实例哈希链接到老版本的数据。
- **修改**：
  - 新增 `SageAssetDatabase`（只依赖标准库）：RefPack 解压、.skudef 链展开、`.version` 跳转、依赖加载（防循环）、链接资源、跨流解析引用。
  - `SageAssetManager` 改为薄的引擎适配层：按优先级挂载档案（不覆盖已挂载的），通过 `TheFileSystem` 流式读取。
  - 命令行改为 `-ra3game <RA3 目录>`、`-ra3mod <.skudef>`、`-ra3lang <语言>`（默认取第一个完整的语言链）。
  - `tools/sage/refpack.py`，`sagefiles.py` 能读压缩的流；`stream_test.cpp` 可以挂载整个游戏测试。
- **验证**：
  - 设备 Linux 虚拟机里 stream_test：原版 16 个流、35320 个资源、349 MB，2.2 秒，内存 530 MB；Mod 叠加后 17 个流。
  - 游戏内 `-ra3game C:/personal/56134 -ra3mod test3_1.0.skudef`：挂载 39 个档案，18 个流、35824 个资源、360 MB；154318 个条目链接到老版本，0 个找不到数据；71779 个引用中只剩 13 个未解析，全是 test3 引用了不存在的 FX（`FX_NODRedeemerTriPointLaserFire` 等，C&C3 的名字）和命令 `Command_ConstructSTAntiVehicleVehicleTech2`。游戏照常运行。
- **未做**：cdata（按需贴图）、地图流、AptUI 流、低/中画质流；游戏系统还没有使用这些资源。

### RA3 加载层：引擎挂载 BIG4 并读取资源流
- **目标**：让引擎本身能读 RA3 数据，作为以后接入游戏逻辑、渲染的基础。
- **修改**：
  - `BIGFileSystem` 同时接受 `BIGF` 和 `BIG4`（RA3 档案布局相同）；`ArchiveFileSystem` 新增 `loadArchive()`，单独挂载一个档案。
  - 新增 `SageAssetStream`（只依赖标准库）：解析 manifest v6 和 .bin/.relo/.imp，校验校验和、大小、每个指针槽和引用槽的范围。64 位下不能把 32 位偏移原地改成指针，所以指针槽保留为"相对实例的偏移"，访问时用 `Asset::pointer()` / `Asset::reference()` 解析。
  - 新增 `SageAssetManager`：命令行 `-ra3mod <.skudef>` 时，挂载 skudef 里的 `add-big` 档案，加载 `data\mod.manifest` 及其依赖的 manifest，跨流解析资源引用，按 (类型哈希, 实例哈希) 查找。结果写入调试日志和 stderr（前缀 `[ra3]`）。
  - `tools/sage/stream_test.cpp`：脱离引擎单独测试解析器。
- **验证**：
  - 云端用 stream_test（ASan/UBSan）跑 test3（498 个资源）和 Epic War（4515 个资源），全部通过，类型/实例 ID 与名字哈希全部吻合。
  - 游戏内 `-ra3mod test3_1.0.skudef`：挂载成功，498 个资源、82109 个指针槽全部通过校验；1482 个引用中 517 个指向原版 RA3 的 static/global/audio.manifest，因为没有原版数据而未解析；游戏照常运行。
- **未做**：mod_l/mod_m（低/中画质的链接流，本身不含数据）；原版 RA3 数据的挂载；游戏系统还没有使用这些资源。

### sage-dump：美术资源还原为 .w3x，导出整个 Mod 源码
- **目标**：把编译后的模型、动画、贴图还原成 SDK 能用的源文件（.w3x、.dds、.xml）。
- **结论**：
  - W3DMesh 的顶点数据编译后合并成一个顶点缓冲，带一个声明字符串（如 `p0:00:3f32 n0:0C:3f32 ...`），按它拆回各个元素即可；贴图 V 坐标翻转、权重存成字节、骨骼序号经 u16 调色板。
  - W3DAnimation 编译后是运行时格式，通道用 Timecoded 或自适应 Delta 压缩，后者与将军 `motchan.cpp` 算法相同。压缩有损，只能还原到"播放效果一致"。
  - Texture 里直接是完整的 DDS 文件；AudioFile、OnDemandTexture 只有元数据，声音和按需贴图本体不在资源流里。
- **修改**：`tools/sage/` 新增 `w3dmesh.py`、`w3danim.py`、`art.py`，`sage_dump.py` 新增 `export` 命令（按 manifest 记录的源路径重建目录）。
- **验证**：
  - test3 全部 498 个资源：2839822 个字段一致，网格、骨骼、碰撞盒、容器逐字段一致；3798 处差异全部是有损压缩的动画帧。
  - test3 导出的 25 个 .dds 与 Mod 源码里的原文件逐字节相同。
  - Epic War：4515 个资源导出到 1191 个文件，无失败。
- **限制**：Texture 的 pipelineOnly 属性（如 AllowAutomaticResize）、AudioFile 的源路径无法从游戏数据还原。

### 清理指针截断警告（C4311/C4312）
- **现象**：全部重编有 299 个指针截断警告（C4311 130、C4312 169），涉及 233 处代码。
- **原因**：原代码按 32 位写，常把指针存进 `int`/`long`/`DWORD`，或把小整数借 `void*` 传递。大部分无害，但有几处会截掉真正指针的高 32 位。
- **修改**：
  - 真 bug：WWAudio 声音句柄（`MILES_HANDLE` 改为 `uintptr_t`）、WWAudio 把对象指针存进 Miles 的 32 位用户数据槽（改用旁路表）、`On_Event` 指针参数、`GLM_GET_SELECTION`、线程句柄、`Except.cpp` 的 imagehlp 函数地址、注册表 `Key`、`Compare_EXE_Version` 的模块句柄、`surfaceclass` 像素指针、输入法候选列表、`huffencode` 指针差、调试输出地址格式。
  - 其余是"小整数借 `void*` 传递"，统一经 `intptr_t` 中转，行为不变。
- **详细说明**：`CHANGES-2026-10-17-ptr.md`。
- **验证**：`xmake -r -w` 后 C4311、C4312、C4302 均为 0；全部重编 95 秒通过，16 个产物全部 x64，smoketest 通过，回放 80 秒正常。

### 删除 CMake、清理 DX8 残留、改用 xmake 自动编译
- **修改**：
  - 删除全部 CMake 文件（126 个：84 个 `CMakeLists.txt`、`cmake/` 目录、`CMakePresets.json`、`vcpkg.json`、基于 CMake 的脚本）；第三方库快照里自带的 CMake 文件保留。
  - `scripts/win64/build-all.sh` 改用 xmake，新增 `smoketest.sh`；VS Code 配置改为 xmake 扩展。
  - 删除 DX8 残留 18 个：32 位导入库、没用到的 D3DX 网格/几何体/特效头文件、`extra/` 目录、EA 的 DX8 笔记。D3D8 接口本身保留（它是引擎和 Vulkan 后端之间的接口）。
  - 上游 32 位 CMake 工作流全部删除，`ci.yml` 改为 xmake x64 编译 + 产物检查 + Rust 单元测试。
- **详细说明**：`CHANGES-2026-10-17-cleanup.md`。
- **验证**：全部重编 98 秒通过，16 个产物全部 x64，smoketest 通过，回放 60 秒正常。新的 CI 要推送后才会第一次运行。

### 编译系统迁移到 xmake
- **原因**：CMake 配置分散在几十个文件里，还需要 `env.sh` 先准备编译环境，越来越难维护。
- **修改**：
  - 新增根目录 `xmake.lua`（公共设置）和 `xmake/targets.lua`（每个目标的源文件、宏、头文件目录、链接库）。
  - `targets.lua` 是从 CMake 生成的完整编译图自动转换来的，保证每个文件的编译选项和每个产物的链接库与 CMake 一致。
  - CMake 编译时生成的固定内容文件（MIDL 输出、版本号头文件）放进 `xmake/generated/`；`gitinfo.cpp` 由 xmake 规则在加载时用 git 生成。
  - Rust 内存库由 xmake 调用 cargo；FFmpeg DLL 自动复制到 exe 旁边。
  - 用法见 `xmake/README.md`。
- **验证**：从零完整编译 101 秒，全绿；16 个产物（11 个 + 5 个 FFmpeg DLL）全部 PE32+/AMD64；smoketest ALL CHECKS PASSED；xmake 编出的游戏回放 75 秒正常；产物大小与 CMake 版相差不到 0.1%。
- **现状**：CMake 暂时保留做对照，确认后删除。

### 声音：在 miniaudio 上模拟 Miles 接口
- **现象**：x64 版完全没有声音。
- **原因**：Miles（`mss32.dll`）只有 32 位版本，x64 下 `MilesLoader` 直接放弃加载。
- **修改**：
  - `Dependencies/Miles/MilesEmulation.cpp`：用 miniaudio 0.11.22（单头文件，放在 `Dependencies/x64-deps/miniaudio`）实现游戏用到的 83 个 Miles 函数：2D 音效、"Fast 2D Positional" 3D 音效（按距离衰减、按方向左右声像）、通过游戏文件回调读取的音乐流（WAV、IMA ADPCM、MP3）、循环次数、播放结束回调、`AIL_WAV_info`、`AIL_decompress_ADPCM`。
  - `MilesLoader.cpp`：x64 下把所有 Miles 函数指针绑定到模拟实现。`MilesAudioManager` 的逻辑没有改。
  - 修了一个 64 位 bug：`notifyOfAudioCompletion` / `findPlayingAudioFrom` 用 `UnsignedInt` 接收音效句柄，64 位指针被截断，改成 `uintptr_t`。
- **诊断**：环境变量 `MILES_EMU_TRACE=1` 把声卡、音乐流和错误信息打印到 stderr。
- **验证**：回放中声卡正常打开（48 kHz 立体声），背景音乐 `USA_01.mp3` 正常解码播放。

### 过场视频：FFmpeg 播放 Bink
- **原因**：Bink（`binkw32.dll`）只有 32 位版本。
- **修改**：
  - 启用上游已有的 `VideoDevice/FFmpeg` 播放器。FFmpeg 用预编译的 LGPL 版（8.1），由 `scripts/win64/fetch-ffmpeg.py` 下载到 `Dependencies/x64-deps/ffmpeg`；DLL 约 130 MB，不进 git。
  - `cmake/ffmpeg-x64.cmake`：目录存在时自动启用，并把 5 个 FFmpeg DLL 复制到 exe 旁边。目录不存在时照常编译，只是没有过场视频。
  - 视频的声音：上游代码用 OpenAL 播放，我们没有 OpenAL，改成推给 `MilesEmulation` 新增的视频音轨接口（环形缓冲，缓冲空时播放静音）。
- **验证**：启动时片头和 Zero Hour 中文开场视频正常播放，视频音轨已打开（44.1/48 kHz 立体声）。

### 第二阶段：内存池子系统改用 Rust
- **原因**：旧的内存池（`GameMemory.cpp`）所有池共用一把全局锁，DMA 另有一把，一次 `new` 要进两把；池满时线性遍历所有 blob。
- **修改**：
  - 新增 Rust 库 `rust/memory`（crate `ggc-memory`）：定长池、7 级 DMA、池参数表、`MemoryPools.ini` 覆盖、统计、C 接口 `ggc_memory.h`。
  - `GameMemory.h` 改成内联调用 Rust 的薄包装，宏名和类名不变，引擎其余代码没改。
  - 新增 `GameMemoryRust.cpp`（全局 `operator new/delete`、WW3D 池函数、报告）和 `cmake/ggc-memory.cmake`（CMake 调用 cargo）。
  - 删除 `GameMemory.cpp`、`GameMemoryInit.cpp` 和 4 个池参数表 `.inl`。
  - 新增环境变量 `GGC_MEM_REPORT`：正常退出时写出每个池的用量 CSV。
- **前置条件**：编译机要装 Rust（rustup 默认的 `x86_64-pc-windows-msvc`）。
- **详细说明**：`CHANGES-2026-10-17.md`；审计清单：`MEMORY-AUDIT-2026-10-17.md`。
- **验证**：build-all 通过，11/11 PE32+；smoketest ALL CHECKS PASSED；回放 90 秒无崩溃；Rust 单元测试 11/11。

## 2026-10-16

### 步兵显示为黑色剪影（固定管线光照未实现）
- **现象**：步兵是纯黑的；建筑上的阵营色缺失。
- **原因**：`SetMaterial`/`SetLight`/`LightEnable` 都是空实现，着色器直接输出顶点颜色。步兵顶点自带颜色（几乎全黑），车辆不带颜色，被当成白色，所以看起来正常。
- **修改**：
  - D3D8 层保存材质和灯光状态，在每次 draw 时转换到相机空间。
  - 顶点着色器实现 D3D8 光照：方向光、点光源、聚光灯、衰减、环境光、自发光、镜面高光（LOCALVIEWER），以及 `D3DMCS_*` 颜色来源和 `COLORVERTEX`。
- **提交**：`9a7da89f4`
- **验证**：步兵正常显示，阵营色出现（用户截图确认）。

### 窗口模式下屏幕边缘滚动无效（设计如此）
- **原因**：上游默认只在全屏下开启边缘滚动（`ScreenEdgeScrollMode_Default`）。
- **处理**：在用户数据目录的 `Options.ini` 加 `ScreenEdgeScrollEnabledInWindowedApp = yes`。原文件已备份为 `Options.ini.bak-claude`。
- 小地图点击不能移动摄像机：原版就没有这个功能。

### 输入诊断开关 `GGC_TRACE_SCROLL`（临时）
- 设置 `GGC_TRACE_SCROLL=1` 后，会把以下信息输出到 stderr：
  - 摄像机模块收到的按键和右键消息；
  - 每一帧的滚动计算；
  - 被哪个消息处理器（按优先级编号）吞掉的输入。
- `build\run-zh-x64.bat` 已经打开这个开关，日志写到 `build\gamerun\manual-stderr.txt`。
- **提交**：`d6e77e9c5`、`a95fb7d44`。查完问题后删除。

### 远处地形发黑（D3DX 生成的 mip 没上传）
- **现象**：地形近处能看到一点，越远越黑。
- **原因**：
  - 游戏 exe 自己也静态链接了一份后端。`D3DXFilterTexture` 和 `D3DXLoadSurfaceFromSurface` 跑的是 exe 里那份。
  - 那份后端从没初始化，生成的 mip 上传全部悄悄失败，GPU 上第 1 级以后都是黑的。
- **修改**：`vulkan_d3d8_texture.cpp`。这两个函数改为只通过 COM 接口（`GetDesc`/`LockRect`/`UnlockRect`）操作，和真正的 D3DX 一样。
- **提交**：`1600e163c`
- **验证**：回放中地形完整显示。

### 地形全黑（假装支持像素着色器）
- **现象**：地形是黑的，只能看到道路和悬崖边。
- **原因**：
  - 引擎按显卡厂商 ID 判断芯片组，RTX 4070 被当成"GeForce4 以上"，于是加载 `terrain.pso`。
  - 我们的 `CreatePixelShader` 什么都不做却返回成功，地形就带着像素着色器的纹理阶段设置走了固定管线，结果是黑的。
- **修改**：`gen_dx8stub.py` 和生成的 stub。`CreateVertexShader`/`CreatePixelShader` 返回失败并把句柄置 0，引擎回退到固定管线着色器。
- **提交**：`4c117ebb2`

### 纹理坐标生成与纹理变换
- **原因**：地形的迷雾、云影和噪声 pass 依赖 `D3DTSS_TCI_CAMERASPACE*` 和 `D3DTS_TEXTUREn` 矩阵，着色器之前没有实现。
- **修改**：
  - `vk8_core.h`、`vk8_draw.cpp`、`vulkan_d3d8_draw.cpp` 和 `shaders/`。
  - 顶点布局增加法线，draw 带上 world×view 矩阵。
  - 新增诊断开关 `VK8_TRACE_DRAWS`。
- **提交**：`9dfe21cde`

### 后端日志写满 4 KB 后不再输出
- **修改**：`vk8_core.cpp`。实时输出不再依赖启动缓冲区。
- **提交**：`ade4de56a`

### 退出游戏时崩溃（~TextureBaseClass）
- **原因**：`DX8Wrapper::Shutdown` 先 `FreeLibrary` 了 d3d8.dll，之后残留纹理析构时又调用了已卸载的代码。
- **修改**：`d3d8_shim.cpp`。第一次调用时用 `GET_MODULE_HANDLE_EX_FLAG_PIN` 把 DLL 钉在内存里。
- **提交**：`ccfdbd24b`

### 3D 物体全部显示为洋红色（DDS 头解析失败）
- **现象**：建筑和单位都是纯洋红色，即引擎的"缺失纹理"占位图 `0x7FFF00FF`。
- **原因**：`ddsfile.h` 的 `LegacyDDSURFACEDESC2` 里有一个 `void* Surface` 字段。64 位下结构体超过了文件里的 124 字节，所有 DDS 头都读错。
- **修改**：改成 `unsigned Surface`，并加 `static_assert(sizeof == 124)`。
- **提交**：`f8a9d6b79`

### 新增纹理转储诊断 `VK8_DUMP_TEXTURES`
- **修改**：`vulkan_d3d8_texture.cpp`。纹理上传时，把指定格式的前 200 张 level 0 存成 ARGB 原始数据。
- **用途**：区分是纹理内容本身错了，还是 GPU 采样或绘制错了。
- **提交**：`f344bf2fb`

### 主菜单中文文字下方出现残缺字形
- **现象**：每个菜单文字下方都多出一行被截断的其他汉字。
- **原因**：上游代码的 bug，与 64 位和 Vulkan 无关。
  - 码值大于 255 的字符（中文）由 `AlternateUnicodeFont` 提供，它的字形缓存按自己的 `CharHeight` 紧密排列。
  - `FontCharsClass::Blit_Char` 却按当前字体更高的 `CharHeight` 读取，越界读进了缓存里下一个字形的上半部分。
  - 这是用纹理转储确认的：错误已经存在于字体纹理里，不是采样造成的。
- **修改**：`render2dsentence.cpp`。`Blit_Char` 最多只读字形所属字体的行数。
- **提交**：`b60042705`
- **验证**：主菜单文字显示干净（用户截图确认）。

### 进入主菜单时崩溃（访问违例）
- **现象**：Vulkan 初始化成功后，在 `GadgetStaticTextSystem` 里访问地址 `0xa031dcf8`，导致崩溃。
- **原因**：64 位指针被截断。
  - 这个地址正好是栈地址 `0x88a031dcf8` 去掉高 32 位后的值。
  - GUI 窗口消息的两个参数类型 `WindowMsgData` 定义为 32 位的 `UnsignedInt`，而 UI 代码通过它传递 `UnicodeString*` 等指针。
- **修改**：`Core/GameEngine/Include/GameClient/GameWindow.h`，把类型改为 `typedef uintptr_t WindowMsgData;`。32 位构建下大小不变。
- **提交**：`e39c4124f`
- **验证**：进入主菜单，运行 60 秒不崩溃，共执行 5700 多次 draw。

### 启动 2 秒后报错 "Uncaught Exception during initialization"
- **现象**：弹出 Technical Difficulties 对话框，此时 `d3d8.dll` 还没有加载。
- **原因**：
  - 异常类型是 INI 错误，抛出点在 `INI::loadFileDirectory("Data\INI\Default\Weather")`。
  - 根源是游戏启动时把工作目录切换到了 exe 所在目录（`CommandLine` → `setExecutableWorkingDirectory`）。
  - 于是 ZH 自己的 .big（INIZH.big 等）全都没有加载，只加载了注册表指向的原版 Generals 包，而 `Default\Weather.ini` 只存在于 INIZH.big 里。
- **修改**：不改代码。启动时加 `-useCwd`，见上面的运行方法。
- **验证**：初始化通过，Vulkan 后端加载成功。

### 注册表缺失
- **现象**：BTpig 安装包自带的 `注册表修复.bat` / RegSetup 运行后，没有写入任何键。
- **修改**：生成 `build\generals-zh-registry.reg`，只写 `WOW6432Node` 下的 InstallPath、Language、Version 等键，不包含 CD Key。由用户导入。

### 注册表读取改为 32 位视图
- **原因**：x64 进程默认读取 64 位注册表视图，读不到 32 位安装程序写的键。
- **修改**：三处 `registry.cpp` 统一加上 `KEY_WOW64_32KEY`。
- **提交**：`d091f3bfa`

### 帧转储 `VK8_DUMP_FRAMES`
- **提交**：`b5e203242`

### M2 渲染：纹理、纹理阶段、混合、深度/模板
- **提交**：`1b34874d3`
- **验证**：smoketest Phase 4 通过；MSVC 编译没有新增警告。

### M1：通过 D3D8 接口画出第一个三角形
- **提交**：`1be900ad4`
- **验证**：smoketest Phase 3 通过。

### 合并协作者未推送的快照
- **提交**：`9c119ca8a`，基于上游 `0af9db488`。
- **说明**：仅保留 Zero Hour。

---

## 待办

- [ ] 存档读档：读档后立即再存，数据与原存档不同；每读档再存一次，玩家块约增长 1.6 KB、分区块约增长 1.9 KB（原版布局同样）。查是哪些列表在读档时被重复添加（阶段 3.3 发现）。
- [ ] 无头回放（`-headless -replay`）跑完退出时段错误（退出码 139），阶段 3.1 前就有，没有崩溃转储；需要查退出流程。
- [ ] 进入游戏内（遭遇战 / 战役），检查地形、单位、阴影、水面的渲染。
- [ ] 渲染到纹理（目前直接丢弃画到非 backbuffer 的 draw）、立方体纹理、可编程着色器。
- [ ] 光照、雾。
- [ ] 指针截断警告：C4311 有 343 条，C4312 有 390 条，需要逐个排查，`WindowMsgData` 这类问题可能还有。
- [ ] 中间件：Miles（mss32）和 Bink 只有 32 位 DLL，需要 64 位替代方案。
- [ ] M4：CMakePresets 的 win64 预设和 `.vscode` 配置。
- [ ] M5：确定 DX8 移除的范围。
