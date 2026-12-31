# 交接：寻路系统现代化重设计（P1–P3）

更新于 2026-10-30（原先“无 RA3 数据”的阻塞已解除，见 §五）。
设计文档：`docs/navigation/NAVIGATION-REDESIGN.md`（§9 实施进度、§10 审计与修复记录）；现状调研：`docs/navigation/PATHFINDING-COLLISION-AUDIT.md`。
已批准的决策：**ORCA 用 RVO2、navmesh 用 Recast/Detour，全部直接用开源依赖，不自实现**；每完成一个小阶段更新 `NAVIGATION-REDESIGN.md §9/§10` 和本文件。

## 一、总路线与状态（以代码与实测为准）

| 阶段 | 内容 | 状态 |
|---|---|---|
| P1-S0 | 设计文档补充开源依赖决策 | ✅ |
| P1-S1 | 基线计数器（SteeringBaseline）+ 三基准场景 + steerbench.sh | ✅ 已实跑 |
| P1-S2 | RVO2 接入 + SteeringSystem + `-ra3steering` | ✅ |
| P1-S3 | 建筑真实几何障碍 + 悬崖边界线段 | ✅ |
| P1-S4 | 速度施加与仲裁（网格探针校验、物理斥力降级） | ✅ |
| P1-S5 | 基准 A/B + 调参 + 验收 | ✅ 通过（§9：v5/v6 数据） |
| P2-1 | Recast/Detour 依赖接入（targets.lua，zlib） | ✅ |
| P2-2 | NavMeshSystem：网格→贪心矩形→tiled mesh | ✅ |
| P2-3 | Detour 查询 + computePath 分流（miss 回落格子） | ✅ |
| P2-4 | 脏 tile 每帧 ≤2 重建 | ✅ |
| P2-5 | AI 全场回归 | ✅ 通过（ai2 场景 6007 帧，`-ra3navmesh -ra3navquery`，无崩溃）。桥层 off-mesh link 与 DebugMode 可视化**未做**（见 §四） |
| P3-1 | FlowFieldCache 流场 | ✅ |
| P3-2 | 编队车道（steering 层槽位偏移） | ✅ |
| P3-3 | 格子占位退役 | ❌ **已撤回**：实测 choke 场景 collisions 9.7→445.7/帧，元凶是该退役（A* 盟友罚分在密集场景不可替代）。guard 改为 DISABLED 注释（AIPathfind.cpp updateGoal/updatePos 各一处） |
| 审计修复 | A1-A6、B1 按 §10 优先级修复 | ✅ 见 §10.1；v6 实测见 §10.2 |

## 二、文件清单

新增：
- `Core/GameEngine/Include|Source/GameLogic/AI/Steering/SteeringBaseline.{h,cpp}` —— 基线计数器（始终编译，零行为变化）
- `Core/GameEngine/Include|Source/GameLogic/AI/Steering/SteeringSystem.{h,cpp}` —— ORCA 层（`TheSteering`）
- `Core/GameEngine/Include|Source/GameLogic/AI/NavMesh/NavMeshSystem.{h,cpp}` —— Detour tiled navmesh（`TheNavMesh`）
- `Core/GameEngine/Include|Source/GameLogic/AI/FlowField/FlowFieldCache.{h,cpp}` —— 流场（`TheFlowField`）
- `tools/ra3/scenarios/steer_{open,choke,column}.txt`、`tools/ra3/steerbench.sh`
- `Dependencies/x64-deps/rvo2/`（Apache-2.0）、`Dependencies/x64-deps/recast/`（zlib）

修改（grep `CustomSageEngine nav redesign` / `P1-S1` / `audit A` 可查）：
- `xmake/targets.lua`：z_gameengine 增三个新 .cpp、rvo2 六个 .cc、recast 18 个 .cpp；include 目录；`RVO_STATIC_DEFINE`、`DT_POLYREF64=0`
- `GlobalData.h/.cpp`：`m_ra3Steering` / `m_ra3Navmesh` / `m_ra3NavQuery` / `m_ra3FlowField`（默认全 FALSE）
- `CommandLine.cpp`：`-ra3steering` / `-ra3navmesh` / `-ra3navquery`（隐含开 navmesh）/ `-ra3flowfield`
- `GameLogic.cpp`：init 创建三单例、析构删除、update 末尾调 Steering（navmesh 懒构建也在末尾）
- `AIUpdate.cpp`：doLocomotor 注册；processCollision 计数；computePath 的 P2-3 分流（navmesh 命中优先、miss 回落）
- `PhysicsUpdate.cpp`：onCollide 对 `TheSteering->isSteered()` 单位跳过动态对方弹簧斥力
- `AIPathfind.cpp`：classifyObjectFootprint 的三个 hook（障碍/脏 tile/流场失效）、newMap reset、forceMapRecalculation markAllDirty、P3-3 guard 已 DISABLED
- `PerfStats.cpp`：shutdown 时 SteeringBaseline::report（stderr `[steer]` 行）

## 三、关键实现事实（后续 Agent 必读）

1. **双源码树共建**：`z_gameengine` 同时编译 `Core/GameEngine`（寻路核心）与 `GeneralsMD/Code/GameEngine`（物理/AI 执行）；新文件必须手动 `add_files`（targets.lua ~1384 行起）。
2. **完整游戏目标名是 `z_customsageengine`**（产出 `customsageengine.exe`）。`xmake b z_customsageengine` 验证。
3. **RA3 数据可用**：`D:\Steam\steamapps\common\Command and Conquer Red Alert 3`（含 `RA3_english_*.SkuDef`）。headless 基准命令见 `tools/ra3/steerbench.sh`（`RA3GAME=<该目录>`）。本轮全部实测均以此跑通。
4. **RVO2 API 与当前真实参数**：`addAgent(pos, 60.0f, 15, 5.0f, 5.0f, radius, 30.0f)`；复用槽位时逐个 `setAgent{Position,Radius,NeighborDist,MaxNeighbors,TimeHorizon,TimeHorizonObst,MaxSpeed,PrefVelocity,Velocity}`；`doStep()`；`getAgentVelocity(i)`。**timestep 每帧设为 1/LOGICFRAMES_PER_SECOND**（RA3 逻辑 15fps，此前设 1/30 导致解时域错位）。**RVO2 无 removeAgent：槽位复用 + 停靠（`parkAgent`/`retireAgent`/`Impl::freeAgents`）**。
5. **期望速度来源**：方向取 `PathNode::getNextOptimized`；流场开启且同目标 ≥8 时改取场坡度（含 P3-2 车道偏移）；速度取**物理实测速度**（下限 15），距目标格 ≤1 格时置零（C1）。
6. **施加点**：`SteeringSystem::update()` 在 `GameLogic::update` **末尾**（AI/locomotor 之后）——RA3 `applyMotiveForce` 同帧替换语义，必须后施加；力 = (vDes−vCur)×fps，下帧积分。物理侧：仅**本帧真施加了力**的单位（`m_appliedFrame`）跳过弹簧斥力；探针拒绝则保留弹簧。
7. **CRC/联机红线**：新逻辑不得进入 retail 兼容路径；四个 flag 默认关=行为逐帧一致。
8. **Scenario DSL**：完整命令表在 `RA3Game.cpp:423-545` 注释。坑：负角度 `facing` 解析失败（用 270 不用 -90）；`enemy` owner 在同队局为 null（用 `p2`）；scenario 路径要绝对路径（exe 工作目录是 RA3Base）。
9. **崩溃诊断**：dump 在 `%USERPROFILE%\Documents\Command and Conquer Generals Zero Hour Data\CrashDumps\CrashFZ-*.dmp`；`python tools/crash/minidump_stack.py <dmp> build/xmake/GeneralsMD/customsageengine.exe` 取 `customsageengine.exe+offset`；用 VS BuildTools 的 `llvm-symbolizer.exe --obj=... --relative-address` 换函数名。已修的两处崩溃都是“Pathfinder 构造先于 newMap（m_map null、extent=0）”，守卫模式：`extent.x<=0||extent.y<=0` 直接 return 且**不置 built 标记**（下帧重试）。
10. **编辑坑**：`AIPathfind.cpp`/`AIUpdate.cpp` 等是 **CRLF** 行尾，`SteeringSystem.cpp` 是 LF；用 edit 工具时行尾必须匹配，必要时按行处理。Python heredoc 经 shell 传输会吞 `\n` 转义与 tab，含转义的批量补丁不要走 heredoc。

## 四、下一步（均为文档化的未完成项）

1. **重新调参 neighborDist**：§10.2 事实——A2 修复后 60/15 真正生效，open 改善从 v5 的 -33% 变成 -14%（参数语义变了，不可比）。建议扫 30/40/60 三档再定，属调参不属于修复。
2. **P2-5 未尽项**：桥层独立 mesh + `DT_OFFMESH_CON`（对齐 `PathfindLayer.cpp:568` 的 connectLayer 双向语义）；DebugMode 新旧路径对比可视化；attack/closest 入口分流（当前只有 computePath 分流）。
3. **B2-B5/C2-C4**（§10 未被要求修复的性能/打磨项）：同帧缓存 Object*/AI 指针；lane 脏标记；探针 2×2；流场方向双线性；转向锥按 turnRate 自适应；探针拒绝后投影而非全弃。
4. **可选深化**：完整槽位编队（AIGroup 中心路径投影）——先看 §9 的 column 场景是否开 `-ra3flowfield` 后改善再定。

## 五、风险与注意事项（事实）

- 三个单例（TheSteering/TheNavMesh/TheFlowField）创建于 `GameLogic::init`，销毁于 `~GameLogic`；`Pathfinder::newMap` 里 reset 三者。注意 newMap 之后才可访问网格/构建（见 §三.9）。
- `SteeringSystem::update` 必须在 `GameLogic::update` 末尾（§三.6）；改模块相位要重新验证。
- `applySolvedVelocities` 探针是整格判定（粗）；拒绝率高时单位保留 locomotor 行为+弹簧（不会堆叠）。
- **A4**：`classifyObjectFootprint` 的 footprint 变化会 `TheFlowField->reset()`（全部场失效，惰性重建）——建筑频繁增删时会有重建成本，当前未实测其量级。
- rvo2 的 .cc 带 C4819 代码页警告（无碍）；`DEBUG_ASSERTCRASH` 在 release 不生效。
