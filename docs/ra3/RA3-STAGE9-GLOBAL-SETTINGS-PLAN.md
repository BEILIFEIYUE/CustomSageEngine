# 阶段 9 施工计划：RA3 全局配置独立化

> **状态：代码已完成。** 实际做法、IDA 证据和测试结果见第八节；前面各节是施工前的计划，与第八节不同的地方以第八节为准。

承接阶段 8。范围是梳理表里的第 1–6、9 项：`PlayerTemplate`、`MultiplayerColor` / `MultiplayerSettings`、`CameraSettings`、`UnitAISettings`、`AIData`、`BuildSystemSettings` / `PathfindSettings`，以及 `RA3Base` 里手写的 INI。

计划部分的行号以提交 `2cfc81442` 为准。

---

## 一、目标与红线

1. **总原则：先把 RA3 代码从 ZH 完全剥离，同时在代码里兼容其他 CC 系列游戏。**
   - **剥离**：这是整个计划的第一步，优先于其他改进。ZH 的类、枚举、数据表和源文件里最终不留 RA3 的字段、分支和命名；RA3 逻辑只放在 RA3 自己的文件里。
   - **兼容**：起义时刻（EP1 / RAU）、泰伯利亚战争（C&C3）、凯恩之怒（KW）、泰伯利亚黄昏（CC4）的现有功能不能因剥离而失效。它们用到的代码要先有去处，再从 ZH 里移走，具体规则见 3.3。
   - 本阶段只完成全局配置这一块，其余部分按梳理表的后续批次继续，直到 ZH 清零。
2. **每个 XSD 一个 RA3 类**：从二进制资产直接读，一类一对 `.h/.cpp`，不再经过 INI 文本。
3. **RA3 数值只有一个来源**：Mod 改了 XML，游戏里就要生效。
4. **ZH 不变**：ZH 录像的 CRC 逐点一致。
5. **以原版行为为准**：每个字段先用 IDA 查清原版在哪里读、怎么算，与我们不一致的直接改成原版做法。RA3 的 CRC 只用来定位哪里变了，不要求不变；每处变化都要有 IDA 证据，再更新基线。

---

## 二、现状

### 2.1 `UnitAISettings`：44 个字段（起义时刻 45 个）

| 类别 | 数量 | 字段 | 现状 |
| :-- | :-: | :-- | :-- |
| 已导入 | 15 | 低电三项、`SellPercentage`、`SkipMoveMinDistance`、`FormationMoveClusterRange`、三个重复命令距离、`ScatterDistance`、`AttackMovementPersistFrames`（仅起义时刻）、`CaptureWaitTime` / `Distance`、两个胜利条件过滤器 | 分散在 `GlobalData`、`RA3Game.cpp` 静态变量、`TAiData` 三处 |
| 手写在 `GameData.ini` | 7 | `PartitionCellSize`、`DefaultStructureRubbleHeight`、`MovementPenaltyDamageState`、`SupplyBuildBorder`、`MinDistFromEdgeOfMapForBuild`、`MaxLineBuildObjects`、`MaxTunnelCapacity` | 值等于 XSD 默认值，官方 XML 也没有改它们，所以现在没有差别；Mod 改了不生效 |
| 未导入 | 23 | 其余 | 见 2.2 |

### 2.2 未导入字段中值得注意的

| 字段 | XSD 默认 | 官方 XML | 引擎现在 | 判断 |
| :-- | :-: | :-: | :-: | :-- |
| `UnlookPersistDuration` | 10 秒 | 未改 | 30 帧（RA3 每秒 15 逻辑帧，约 2 秒） | **数值不一致**，影响视野残留，9F 处理 |
| `GroupMoveClickToGatherAreaFactor` | 0.5 | 未改 | 1.0 | **数值不一致**；RA3 编队移动是否走到这段代码要先查，9F 处理 |
| `GarrisonedRangeMultiplier` | 1.5 | 1.0 | 没有读取 | 官方数据下无影响，Mod 改了不生效 |
| `DamageRadiusMinimumForSplash` | 0 | 未改 | 没有读取 | 同上 |
| `SelectionFlashSaturationFactor` / `HouseColor` | 0.5 / false | 0.5 | 0.5 / false（引擎默认值恰好相同） | 直接接上 |
| `ParachuteDriftSpeed` | 2.0 | RA3 4.0，EP1 8.0 | 没找到读取处 | 9F 查原版用途 |
| `LinearDragSubmerged`、`AutomaticReverseAngle` / `Distance`、`BuilderFade*`、`TimeAfterDamageUntilRepairAllowed` 等 | – | 未改 | 没找到读取处 | 先载入，不接行为 |

`ScatterDistance` 另有一处疑点：代码注释写 SDK 默认 35，而本机 XSD 是 100。正常情况下用的是二进制里的值，35 只在缺字段时出现。9A 打印实际值确认。

### 2.3 其他配置

| XSD | 现在 | 位置 |
| :-- | :-- | :-- |
| `AIData` | 拼成 `AIData` 文本写进 `TAiData`；水深两项由寻路直接读资产 | `SageGameData.cpp:205` 起、`AIPathfind.cpp:3624` |
| `BuildSystemSettings` | 不读；高差 3.0 写死两处 | `RA3ProjectedBuildabilityInfo.cpp:530`、`:1462` |
| `PathfindSettings` | 不读；写死每帧格数 8000（2000×4）、额外避让 1、额外碰撞 5、调整格数 400、层高 10 | `AIPathfind.cpp:3474`、`:3475`、`:6026`；`PathfindConstants.h:25`、`:39` |
| `CameraSettings` | 写进 `GlobalData`；20 个字段里 `ScrollPitchMultiplier`、`CameraLockHeightDelta`、`CameraEaseFactor` 等没有导入 | `RA3Game.cpp:7156` |
| `MultiplayerSettings` | 拼文本；五档 `InitialCredits*` 没有导入 | `SageGameData.cpp` |
| `PlayerTemplate` | `RA3PlayerTemplateStore` 已完整，但另外拼一份 ZH `PlayerTemplate` | `SageGameData.cpp:205` 起 |

---

## 三、总体设计

### 3.1 新文件

目录 `GeneralsMD/Code/GameEngine/{Include,Source}/Common/RA3Settings/`，共 7 对、14 个文件：

| 类 | XSD | 子阶段 |
| :-- | :-- | :-: |
| `RA3UnitAISettings` | `System/UnitAISettings.xsd` | 9A |
| `RA3BuildSystemSettings` | `System/BuildSystemSettings.xsd` | 9B |
| `RA3PathfindSettings` | `System/PathfindSettings.xsd` | 9B |
| `RA3AIDataSettings` | `AssetTypeAIData.xsd` | 9C |
| `RA3CameraSettings` | `System/CameraSettings.xsd` | 9D |
| `RA3MultiplayerSettings` | `AssetTypeMultiplayerSettings.xsd` | 9D |
| `RA3MultiplayerColor` | `AssetTypeMultiplayerColor.xsd` | 9D |

读法沿用 `RA3GlobalSettings1C::loadFromDatabase()`：`singleAsset` + `Sage::TokenObject`，字段初值取 XSD 默认值。

### 3.2 与共用代码的唯一桥梁

`PartitionManager`、`BuildAssistant`、`W3DView`、`ThingTemplate::calcTimeToBuild` 等代码由 ZH 和各 CC 游戏共用，仍读 `TheGlobalData`。做法：

- **RA3 专用代码**直接读 RA3 类，不再读 `GlobalData` 里的对应字段。
- **共用代码**不动。每个 RA3 类提供一个 `applyToEngine()`，由 `RA3Game::importGameData()` 统一调用，这是 RA3 值进入 `GlobalData` 的唯一入口。

这样 `GlobalData` 里只剩一份由 RA3 类发布的副本，不会有第二个来源。依赖方向是 RA3 → ZH：ZH 代码里不出现 RA3 的名字，符合总原则。共用代码仍通过 ZH 结构拿值，这约 20 处读取点本阶段不改。

### 3.3 对其他 CC 系列游戏的兼容规则

| 游戏 | 本阶段涉及的数据来源 | 兼容要求 |
| :-- | :-- | :-- |
| 起义时刻（EP1，单独运行） | 与 RA3 相同的资产，个别字段和枚举不同 | 共用 RA3 类，按字段名读取，差异用 `Sage::isUprisingData()` 在 RA3 类内部处理 |
| RAU（RA3 + 起义时刻双数据） | 第二个资产库，定义带 `RAU_` 前缀 | 每个新类做成可按资产库创建的实例，不用全局静态变量；`FactionRAU*` 阵营照常建立 |
| C&C3、KW | `playertemplate.ini`、`gamedata.ini`；没有 `UnitAISettings`、`AIData`、`CameraSettings` 资产 | 保留 `writeGameDataIni` 的对应分支和 `GameData.ini` 的底层值 |
| CC4 | 有自己的 `PlayerTemplate` 资产和布局 | 保留 `writeGameDataIni` 的 CC4 分支；有同名资产时也要继续导入 |

通用规则：

1. **先查使用者再移走**：一段标着 RA3 的代码若也被其他 CC 游戏使用，改成中性名字放到共用的 SAGE 层；只有 RA3 / EP1 用的才放进 RA3 文件。
2. **按游戏判断**：用 `Sage::currentGame()`、`isRedAlert3Family()`、`structuredGame()`，不能用 `m_ra3Only` 判断是不是 RA3，因为其他 CC 游戏运行时它也为真。
3. **没有对应资产时退回底层值**：RA3 类没有载入成功就不执行 `applyToEngine()`，不能用 RA3 的默认值覆盖其他游戏。
4. **删除旧路径前逐个游戏确认**：五个游戏都不再经过它，才能删。

### 3.4 必须遵守的细节

| 事项 | 规则 |
| :-- | :-- |
| 数值舍入 | `AIData` 现在经 `%g` 文本再解析。直接绑定后逐字段比对旧值的**位模式**，不同就复现旧的舍入 |
| 时长 | `GuardChaseUnitFrames` 等虽叫 Frames，实为毫秒（官方值 15000），用 `SageBinaryBinder::msToFramesDuration` |
| 加载顺序 | `importGameData` 在 `GameEngine.cpp:670`，早于 `TheRA3PlayerTemplateStore`（:726）；`importAIData` 在 :754，晚于 `TheAI`。不调整顺序，免得 NameKey 序号变化 |
| INI 校验 | `RA3Base` 的 INI 计入 `m_iniCRC`，写进录像头，也用于联机比对。9A–9E 不改这些文件 |
| C&C3 依赖 | C&C3 没有 `UnitAISettings`，靠 `GameData.ini` 的那 7 个值。**不能从 INI 里删**，只能由 RA3 类在 RA3 / EP1 下覆盖 |
| 双数据模式 | RA3 与起义时刻同时加载时，全局配置继续只取主数据库的，与现在一致 |
| 开关 | 每个子阶段一个 `CSE_RA3_*_OLD=1`，切回旧来源，便于二分；9F 完成后再决定是否删除 |

---

## 四、子阶段

### 9A：`RA3UnitAISettings`

1. 新类载入全部 44 / 45 个字段，包括两个 `RA3ObjectFilter`。
2. `applyToEngine()` 发布低电三项、卖出比例，以及原来手写在 INI 的 7 项。
3. 删除 `RA3Game.cpp:7081–7083`的静态变量；`RA3Game::skipMoveMinDistance()` 等 7 个函数改为转调新类，之后逐步替换调用处。
4. `RA3StructureSellUpdate`、`RA3Locomotor`、`RA3ActiveBody`、`RA3GameAPI`、`RA3UIData` 里的对应读取改为直接读新类。
5. 启动日志打印全部字段的实际值，与旧来源对照。

**验收**：RA3 和 ZH 的 CRC 全部不变；日志里已接入字段新旧值一致。

### 9B：`RA3BuildSystemSettings` 与 `RA3PathfindSettings`

1. 建造高差的两处 `3.0f` 改读 `AllowedHeightVariationForBuildingPlacement`。
2. 寻路改读 `MaxPathfindCellsPerFrame`（保留 ×4：RA3 一格等于我们四格）、`MaxExtraMoveAwayFromPathPathsPerFrame`、`MaxExtraCollisionResponsePathsPerFrame`。
3. `MAX_ADJUSTMENT_CELL_COUNT` 和 `LAYER_Z_CLOSE_ENOUGH_F` 是 ZH 共用常量，保持不变，只在现有的 RA3 分支里换成新值，不在 ZH 路径上新增分支。寻路里的 RA3 分支本身由后续批次（梳理表第 21 项）移出。
4. `RA3_PATH_CELL_CAP`（来自原版 `CB11BC`）不属于这个 XSD，不动。
5. 其余寻路字段先载入，注明没有对应实现。

**验收**：CRC 全部不变。寻路每帧都用这些值，所以 `ra3`、`ra3m3` 两个长录像必跑。

### 9C：`RA3AIDataSettings`

1. 载入 `AIData` 全部字段，直接写 `TAiData` 中对应的 27 项，RA3 / EP1 不再使用 `g_aiData` 文本；CC4 若有 `AIData` 资产，继续走原路径。
2. `CaptureWait*` 和两个胜利条件过滤器从 `TAiData` 移到 `RA3UnitAISettings`，改 `RA3FsmTable.cpp:8088`、`:8256` 和 `VictoryConditions.cpp:400–474`，并删掉 `AI.cpp:218–221` 四条解析项。
3. `AIPathfind.cpp:3624` 的水深两项改读新类。

**验收**：CRC 不变；`TAiData` 逐字段位模式相同；`AI.h` 中 `m_ra3*` 字段为 0。胜利条件单独跑一局打到结束的场景。

### 9D：镜头与多人设置

1. `RA3CameraSettings` 载入 20 个字段，发布现有的那些；C&C3 / KW 仍从 `gamedata.ini` 取镜头；没有导入的只载入，不改手感。`RA3_CAMERA` 和 `CSE_RA3_CAMERA_OLD` 两个调试开关保留。
2. `RA3MultiplayerColor`、`RA3MultiplayerSettings` 直接填 `TheMultiplayerSettings`，颜色顺序与现在完全一致（录像和联机存的是颜色序号）。
3. 五档初始资金先载入；默认开局资金仍取首个可玩阵营的 `StartingMoney`。

**验收**：CRC 不变；颜色列表逐项相同；固定镜头截图对比。

### 9E：`PlayerTemplate` 收成薄壳

ZH 的 `PlayerTemplate` 不能取消：开局、录像、联机都按 `ThePlayerTemplateStore` 的序号选阵营。

1. 仍在 :670 建立 ZH 薄壳，但直接从资产填 `Side`、`PlayableSide`、`IsObserver`、`DisplayName`、`PreferredColor`、`StartingBuilding` 六项，不再拼 INI。
2. 阵营排序和名字（`FactionAllies`、`FactionRAU*`）原样保留。
3. RA3 专用代码中的 `RA3GameAPI`、`RA3Game`、`RA3Lan`、`RA3Scripts` 改为用序号取名后查 `TheRA3PlayerTemplateStore`。
4. `writeGameDataIni` 删掉 RA3 / EP1 分支，留下 C&C3、KW、CC4 的分支。

**验收**：CRC 不变；阵营列表的序号、名字、阵营名与旧版逐项相同；两台客户端 LAN 开局一次。

### 9F：会改变行为的差异

每条单独做：先用 IDA 确认原版怎么用，再改，再更新 CRC 基线并说明原因。

| 序 | 项目 | 先要确认的 |
| :-: | :-- | :-- |
| 1 | `UnlookPersistDuration` 2 秒 → 10 秒 | 原版离开视野后的残留是否就是这个值 |
| 2 | `GroupMoveClickToGatherAreaFactor` 1.0 → 0.5 | RA3 编队移动是否经过 `AIGroup.cpp:1645`、`:1932` |
| 3 | `GarrisonedRangeMultiplier`、`DamageRadiusMinimumForSplash` | 官方数据下应无变化，只为 Mod 接通 |
| 4 | `ParachuteDriftSpeed` | 原版读取处；RA3 与 EP1 的值不同 |
| 5 | `RA3Base` 各 INI 逐字段标注来源 | 哪些是引擎自用，哪些在 RA3 里另有资产 |

---

## 五、每个子阶段的回归门禁

| 检查 | 标准 |
| :-- | :-- |
| `xmake build z_customsageengine` | 零错误 |
| `tools/ra3/ra3test_local.sh lua` | 66 通过，0 失败 |
| `tools/ra3/ra3test_local.sh quick` | 171/171，CRC 与改动前相同 |
| `tools/crccheck_local.sh zh` | 三个录像不变，6v6m2 末点 `18001:A3934DEF` |
| RA3 录像 `ra3` / `ra3m3` | 各 271 点不变，末点 `54D15C23` / `5116E88D` |
| 其他 CC 游戏的兼容审查 | 逐个列出 EP1、RAU、C&C3、KW、CC4 经过的路径，确认没有失去数据；能运行的实际启动一次，不能运行的注明只做了编译和审查 |
| **Mod 生效测试**（新增） | 临时改一个字段的值再跑场景，确认结果跟着变；9A–9D 每个类至少一项 |

最后一项是本阶段的关键：官方数据下新旧结果相同，只有改值才能证明真的接上了。实现上加一个仅供测试的环境变量，例如 `CSE_RA3_SETTING_TEST="UnitAISettings.SupplyBuildBorder=80"`。

**验证不到的**：C&C3 在本机跑不起来，只能编译加代码审查；`ocn_ra3_ai12_m4.rep` 缺失，ra3m4 跑不了。

---

## 六、顺序与提交

9A → 9B → 9C → 9D → 9E → 9F。9C 依赖 9A（胜利条件和占领参数要搬过去），其余互不依赖。每个子阶段单独一个提交，方便回退。

## 七、本阶段不做

- 鼠标光标、音频（梳理表第 7、8 项）。
- `GameObject` 双写、枚举、AI 与寻路的结构拆分（第 10–22 项）；9B 只替换寻路里的常量。
- 上面这些仍属于总原则“从 ZH 完全剥离”的范围，只是排在后续批次。
- `GlobalData.h` 中 `m_ra3Only` 等模式开关，它们是启动参数，不是 XSD 数据。

---

## 八、实施结果

### 8.1 与计划不同的地方

- **类名用 `Sage*`，不用 `RA3*`**：CC4 也有 `UnitAISettings`、`AIData`、`CameraSettings`，C&C3 / KW 也有多人设置和颜色资产。按总原则，多个游戏共用的类用中性名字，目录是 `Common/SageSettings/`。
- **不再分“先搬家、后改行为”**：9A–9E 与 9F 合并，查清原版后一次改对。
- **没有逐步开关**：改用 `CSE_RA3_SETTING_TEST=<类型>.<字段>=<值>`，可以把任意字段调回旧值，不用保留两套代码。
- `writeGameDataIni` 里 RA3 / EP1 的分支全部删除，只剩 CC4 的阵营、C&C3 / KW 的阵营与镜头，以及鼠标光标。

### 8.2 原版证据与改动（`ra3_1.12.game`）

配置指针：`UnitAISettings` 是 `CE9808`（EP1 `CFF388`），`PathfindSettings` 是 `CE3E2C`，`BuildSystemSettings` 是 `CE97FC`，`CameraSettings` 是 `CE1360`，`AIData` 是 `**(CE8908+52)`。每个字段的读取函数写在各头文件的注释里。

| 字段 | 原版 | 原来 | 现在 |
| :-- | :-- | :-- | :-- |
| `GuardEnemyScanRate`、`GuardEnemyReturnScanRate`、`GuardChaseUnitFrames` | 直接当逻辑帧数（`7F2150`、`821E40`、`8258C0`；时间倍率 `4D5840` 为 1） | 当毫秒换算：8、15、225 帧 | 500、1000、15000 帧 |
| `UnlookPersistDuration` | 秒数 × 15，开图时交给迷雾管理器（`6234A0` → `9908E0`） | 30 帧 | 150 帧 |
| `MinDistFromEdgeOfMapForBuild` | **从不读取**；只要求每格的角严格在地图内（`4E7590`、`5535F0`） | 界面提示按离边 30 判断；建造规则本身早已按原版网格 | 界面提示也不再留边。实测同一批坐标新旧结果相同 |
| `GroupMoveClickToGatherAreaFactor` | `833E80`，脚本等触发的编队移动；玩家的多选移动走 `832C20` / `82B410`，不经过这里 | 1.0 | 0.5 |
| `ParachuteDriftSpeed` | `UnitAIDriftState`（`7F40D0`）每帧下降这么多 | 估计值 4.5 | RA3 4.0，EP1 8.0 |
| `GarrisonedRangeMultiplier` | 驻守时乘进射程和以自身为中心的爆炸半径（`6F9260`） | 没有实现 | 已接上（官方值 1.0，无变化） |
| `DamageRadiusMinimumForSplash` | 半径不大于它时只伤一个目标（`7BE8D0`、`7262D0`） | 没有实现 | 已接上（官方值 0，无变化） |
| `InvisibilityOpacityCycleFrames` | 隐身透明度按客户端帧循环（`532AC0`） | 每帧 0.2 弧度 | 由字段算出（约 0.209） |
| 建造高差、转向步数、显示半径、寻路各上限、桥面高差 | 见头文件 | 写死 | 读字段（数值不变） |

原版载入但从不读取的字段没有放进类里，头文件列了名单，例如 `LinearDragSubmerged`、`AutomaticReverse*`、`TimeAfterDamageUntilRepairAllowed`。

### 8.3 查到但没有做的

- `ParachuteLandTime`（`7EE000`）：落地后置模型状态 18 一段时间，引擎枚举里没有这个状态，留给枚举批次。
- 镜头的 `CameraEaseFactor`、`CameraLockHeightDelta`、`ScrollPitchMultiplier`、`CameraTerrainSampleRadiusForHeight`、`DefaultScrollSpeedScalar`：原版有对应的镜头行为，我们的镜头没有，需要单独做。
- 寻路的 `+12`、`+20`、`+24`、`+28` 四个上限：对应的原版搜索没有照原版实现，接上数值没有意义。
- `RA3Base/GameData.ini` 没有改：C&C3 / KW / CC4 仍要用，它也计入 INI 校验。

### 8.4 测试结果

| 检查 | 结果 |
| :-- | :-- |
| 编译、Lua 自测 | 通过；66 / 0 |
| ZH 录像 `6v6m2` / `6v6` / `test1` | 不变：`A3934DEF`、`4B8580D9`、`66226C94` |
| 13 个快速场景 | 171 / 171 |
| 24 个专项场景（驻守、守卫、降落伞、卖建筑、胜利条件等） | 每个场景的通过数与旧版相同；`guardian` 的 2 项和 `fogghost` 的 1 项失败是原有的 |
| 起义时刻 7 个场景 | 通过数与旧版相同（`rau_gigafortress` 原有 1 项失败） |
| RAU 双数据模式 | 能启动，阵营的序号、名字、颜色与旧版相同；Lua 66 / 0 |
| C&C3 | 只能跑到配置导入，导入信息与旧版相同；之后本机数据版本不支持 |

**CRC 变化已定位**：用 `CSE_RA3_SETTING_TEST` 把上表改动过的字段调回旧值后，13 个场景以及 `ra3`、`ra3m3` 两个录像都逐点回到旧基线（`54D15C23`、`5116E88D`），说明除了有证据的改动，没有别的变化。新基线：

| 录像 | 旧末点 | 新末点 |
| :-- | :-- | :-- |
| `ra3` | `54D15C23` | `B54D9C87` |
| `ra3m3` | `5116E88D` | `ABF1183A` |

**改值测试**：卖价、降落速度、驻守射程、溅射下限、建造高差、每帧寻路格数、两种目标调整格数、水深、守卫扫描、占领等待、最小移动距离，改值后结果都跟着变。最低电力速度、报复距离只确认写进了引擎，所用场景没有触发。

**没有验证**：KW、CC4（本机没有数据）；`ocn_ra3_ai12_m4.rep` 缺失。原版的对照是静态的 IDA 证据，没有在原版游戏里逐项实测。
