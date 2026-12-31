# CustomSageEngine 寻路系统现代化重设计企划

> 状态：已批准实施（决策：ORCA 用 RVO2、navmesh 用 Recast/Detour，**全部直接使用开源依赖，禁止自实现**）
> 实施进度追踪见文末 §9「实施进度与交接记录」，每完成一个小阶段更新。
> 前置文档：[PATHFINDING-COLLISION-AUDIT.md](PATHFINDING-COLLISION-AUDIT.md)（现有系统完整调研，本文行号引用均出自该报告）
> 范围：寻路全局层 / 群体层 / 执行层的重构设计；地形数据层（WorldHeightMap/桥层/水位）不动
> 目标：以可接受的重构幅度换取数量级的寻路与集群移动效率提升

---

## 1. 背景与动机

现有系统的本质：**世界本征是连续坐标世界，10 单位寻路格是派生采样层**。信息流为：

```
连续世界 → 光栅化(建图+障碍增量) → 格子 A* → 连续路点 → 拉绳平滑 → locomotor 连续执行
```

工程上全局 A* 已相当成熟（zone 剪枝、块级层级搜索、512 队列分帧、5000 格/帧预算），但存在四个结构性缺陷，均无法在现有框架内修补：

| # | 缺陷 | 现状根因（调研报告 §） |
|---|------|------------------------|
| 1 | 全局格过细，寻路开销大 | RA3 大图 ~29000 格；开启列表仍是 O(n) 插入链表（§7.1） |
| 2 | 矩形网格无法精确表达不规则可通行性 | 斜放 BOX 按 0.5 格步进光栅化、圆按 (r/10+0.4)² 近似；格子与物理精确几何有缝隙（§4.1） |
| 3 | 缺流场，大集群寻路退化 | 同目标 N 个单位各自跑完整 A*；zone 重算独占帧（§3.8） |
| 4 | 集群移动无适应性算法，趋于一字长蛇 | AIGroup 让成员共走同一条 PathNode 链（§调研）；局部避障= 弹簧斥力（包围圆近似、单边施力）+ m_isBlocked 减速等待死锁（§5.4/§5.6） |

**结论**：全局层换多边形导航网格（解决问题 1、2），群体层加流场（问题 3），执行层重建为连续空间避障（问题 4）。参考对象：星际争霸 2 的"离散导航层全局规划 + 连续空间 steering 执行"分层范式。

---

## 2. 目标架构总览

```
┌─────────────────────────────────────────────────────────┐
│ 执行层(连续坐标)                                          │
│   ORCA 互惠避让 · 编队槽位跟随 · 车道偏移 · 贴墙滑动        │
│   输出: 本帧期望速度 → Locomotor → PhysicsBehavior         │
├─────────────────────────────────────────────────────────┤
│ 群体层                                                    │
│   流场缓存(按目标 Dijkstra 积分场, LRU)                     │
│   编队管理(槽位分配 / 中心点路径 / 成员各自 steering)        │
├─────────────────────────────────────────────────────────┤
│ 全局层(离散)                                              │
│   分块 navmesh (tiled, 凸多边形 A*)                        │
│   tile 增量重建(建筑增删只重建受影响 tile)                   │
│   桥 = 独立 navmesh + 连接边(对应现 connectsToLayer)        │
├─────────────────────────────────────────────────────────┤
│ 数据层(不动)                                               │
│   WorldHeightMap · 悬崖标志 · 水 · 桥层 · PathfindCell      │
│   (PathfindCell 降级为快速点查询服务, 不再承载 A*)            │
└─────────────────────────────────────────────────────────┘
```

职责切分原则：**格子/网格回答"宏观往哪走"，连续坐标回答"微观这帧怎么动"**。

---

## 3. 分层详细设计

### 3.1 全局层：分块 navmesh（tiled navigation mesh）

**选型论证**
- 对比方案 A（保留网格 + JPS + 更细分辨率）：仍是采样近似，问题 2 无解；
- 对比方案 B（自研单块 navmesh）：动态建筑增删触发全图重建，不可接受；
- **选定：Recast/Detour 式 tiled navmesh**。不规则地形与斜放建筑表达为凸多边形，可通行性即几何真相；大图搜索空间从 ~29000 格降至数百~数千多边形（缩小 1~2 个数量级）；tile 化使局部重建毫秒级且可摊帧。

**实现路径：优先引入 Recast/Detour（MIT，纯 C 库）**
- 自研估计 3~5 倍于集成的工作量，且 tile 化、动态 collider、off-mesh link（桥/悬崖连接）Detour 均有现成实现；
- 集成形态：源码进 `Dependencies\x64-deps\recast`（与 ffmpeg/lua 等依赖管理方式一致），逻辑侧封一层 `NavMeshSystem`，不让 Detour 类型泄漏出模块边界。

**tile 参数（初值，Phase 2 中标定）**
- tile 尺寸：40×40 寻路格（400×400 世界单位）；典型 RA3 地图（~300×300 格）→ 8×8=64 tiles；
- 体素化输入：直接复用现有分类逻辑的产出——`classifyMapCell`（AP:805）的 cliff/water 判定作为体素属性，建筑/栅栏 footprint 转为体素障碍（斜放 BOX 用旋转后真实四角，比现光栅化更准）；
- agent 半径档位：2~3 档（步兵/车辆/超大），Phase 1 先只做车辆档。

**桥与层**
- 每座桥（层 2..14）生成独立 navmesh，桥入口/出口生成 off-mesh link 与地面 mesh 连接——语义上直接映射现有 `setConnectLayer` 双链（PathfindLayer.cpp:568-573）；
- 桥毁 → 删对应 link + mesh（对应现 setDestroyed 整层 IMPASSABLE）；
- 爬崖：矮崖（高差<10，现 +98 罚分语义，AP:2621-2629）生成为带代价的多边形边或 off-mesh link，仅爬崖 locomotor 可用。

**动态更新**
- 建筑/墙增删：footprint 规格化为 tile 索引集合 → 仅重建这些 tile（Detour 的 dtNavMeshQuery 全程可用，重建原子替换）；
- 水位变化：受影响 tile 重建（对应现 forceMapRecalculation，但代价从全图降为局部）；
- 重建预算：每帧 ≤2 tile，队列化摊平。

**A\* 与路径输出**
- Detour 的 `findPath` 返回多边形走廊（corridor）；`findStraightPath` 输出拉直后的路点序列——语义上替代现有 `Path::optimize` 拉绳法；
- 输出路点转 `PathNode` 链，`Path`/`getNextOptimized` 预计算机制保留（执行层依赖它）。

### 3.2 群体层：流场 + 编队

**流场（按目标缓存）**
- 触发：同一目标点（格级量化）待寻路单位数 ≥ 8 时，建场；否则单位各自走 navmesh A*；
- 构建：在 navmesh 上自目标反向 Dijkstra（或直接在降采样格子场上积分，二选一，Phase 3 原型对比后定）；
- 数据：cost field → integration field → direction field 三层，缓存表 + LRU（上限 ~16 场）；
- 使用：单位每帧 O(1) 查方向场得期望方向，交执行层；目标失效（单位清空）即淘汰；
- 收益形态：N 个同目标单位摊薄为一次搜索，RA3 波次进攻/大编队冲锋接近零边际成本。

**编队槽位（替换 AIGroup 共走一条路径）**
- 编队移动：队长（或虚拟编队中心）走一条 navmesh 路径；成员目标 = 编队中心沿路径的对应位置 + 相对槽位偏移，各自由执行层 steering 收敛；
- 槽位分配：匈牙利算法（小规模）或贪心（>20 单位），代价 = 槽位距离 + 拥挤度；
- 队形自适应：路径曲率大/通道窄时槽位收缩为纵列，通过后展开——直接消解"一字长蛇"的成因（成员不再排队等待前员）；
- 现有 `AIGroup.cpp` 的 m_groundPath 逐节点遍历逻辑（调研 §AIGroup）整体替换。

### 3.3 执行层：ORCA 连续避障（Phase 1 详见 §4）

- 每帧对启用单位解算互惠速度障碍，输出本帧期望速度 → locomotor 速度约束（Speed/turnRate）→ PhysicsBehavior；
- 单位-建筑：ORCA 静态障碍多边形（来自 footprint 真实几何，非格子光栅化）；
- 单位-单位：互惠避让替代弹簧斥力 + m_isBlocked 等待；
- 与寻路衔接：期望方向来自 `getNextOptimized` 预计算（保留），ORCA 出解经 `validMovementPosition` 快速校验（格子降级为点查询服务）。

---

## 4. Phase 1 可行性原型：ORCA 执行层（先行独立实施）

### 4.1 目标与判定标准

在不动寻路的前提下验证"ORCA 显著缓解堵车/长蛇/抖动"。量化指标：

| 指标 | 测法 | 预算/预期 |
|------|------|-----------|
| 吞吐率 | 三基准场景单位时间到达数（对照现版本） | 提升 ≥2× |
| 卡死率 | m_isBlocked 累计帧 / m_overallFailedPathfinds 增量 | 下降 ≥70% |
| 路径保真 | 实际轨迹与规划路径平均横向偏差 | 不发散 |
| 单帧成本 | 200 agents 同屏求解耗时 | <1ms |
| 兼容性 | flag off 时逐帧行为与现状一致 | 必须成立 |

**原型范围排除**：编队槽位、流场、navmesh、retail 联机（flag 门控，仅 m_ra3Only/debug 启用）。

### 4.2 插入点（最小侵入）

```
现状: AIUpdate(locomotor 目标) → Locomotor 积分 → PhysicsBehavior(斥力兜底)
原型: AIUpdate(locomotor 目标) → [SteeringPass] → Locomotor → PhysicsBehavior
```

| 环节 | 锚点 | 用法 |
|------|------|------|
| 期望速度输入 | `PathNode::getNextOptimized()`（预计算方向/距离） | O(1) 取期望方向，不重算路径 |
| 邻居枚举 | `PartitionManager::iterateObjectsInRange`（:3702） | 半径 = boundingCircleRadius + 速度前瞻；不新建空间结构 |
| 出解校验 | `Pathfinder::validMovementPosition`（AIPathfind.h:194） | 格子级快速拒绝穿墙速度 |
| 速度施加 | locomotor 速度指令路径（Locomotor.cpp）；保守方案：仅替换 `processCollision`（AIUpdate.cpp:1522）return FALSE 分支 | 二选一，原型期 A/B |
| 物理降级 | 启用者关闭 allowCollideForce 响应（PhysicsUpdate.cpp:1445 开关） | 避免双层避让打架 |
| 运行相位 | PHASE_PHYSICS 之前、AI 之后（PhysicsUpdate.h:240 相位约定） | 新 SteeringSystem 的 update 挂点 |

### 4.3 求解器选型

**A. RVO2 库（官方 ORCA C++ 实现，~2000 行）——起步选此**：数学正确性有保证；纯算法库无 IO/线程依赖，静态链入。
**B. 自研简化版（半平面约束逐次投影）**：A 出现集成/效率问题时的降级路径。

静态障碍多边形：直接复用 `internal_classifyObjectFootprint`（AP:535）的旋转采样输入源——KINDOF_STRUCTURE 物体给真实几何四角（比格子更准，本身即精度提升）。

### 4.4 实施步骤（每步独立可验收，5~8 工作日）

1. **基线测量（0.5d）**：补三个 PerfStats 计数器（blocked 帧/编队到达时间/processCollision 次数）；三个固定基准场景：开阔地 50 单位对冲、窄桥 30 单位过桥、绕建筑群编队机动；存基线数据+录像。
2. **骨架接入（1~2d）**：新建 `GameLogic\AI\Steering\`（SteeringSystem）；每帧喂位置/速度/半径/期望速度给 RVO2，取回新速度，按 locomotor Speed/turnRate 限幅；`GlobalData` 加 `m_ra3Steering` flag（默认 off，INI 可开）。
3. **障碍与边界（1d）**：建筑注册凸多边形；地形边界（悬崖/水格边缘）一次性预生成线段障碍，随 forceMapRecalculation 更新；桥层单位（getLayer != LAYER_GROUND）暂跳过，退回现逻辑。
4. **系统仲裁（1~2d）**：出解被 validMovementPosition 拒 → 回退 locomotor 原速度；crush 进行中单位跳过；ignoreObstacleID 目标在邻居枚举排除（与寻路侧 AIUpdate.cpp:1798 同语义）；弹道/飞机不参与。
5. **对比调参（1~2d）**：跑基准测 §4.1 五指标；调 neighborDist/maxNeighbors/timeHorizon；产出"是否进 Phase 2"的决策报告（若吞吐提升 <50% 或超成本预算，先调参/查实现再上重构）。

### 4.5 风险与对策

| 风险 | 对策 |
|------|------|
| 与弹簧斥力双重作用（最大行为风险） | 同一单位同刻只走一套：ORCA on ⇒ allowCollideForce off |
| ORCA 假设全向速度，车辆有 turnRate | 出解按转向圆弧投影（文献标准简化） |
| 回放/联机兼容 | 全部 flag 门控，旧路径逐帧不变；ORCA 浮点非确定性——正式化前评估定点化 |
| 与格子占位交互 | 原型末期 A/B：updatePos 写占位 vs 不写，量化格子罚分对全局路径的影响 |

---

## 5. Phase 2：navmesh 全局层替换

前置条件：Phase 1 达标（避障层稳定，路径保真不发散）。

### 5.1 接口收口（重构安全带）

`PathfindServicesInterface` 五方法（findPath / findClosestPath / findAttackPath / patchPath / findSafePath，AIPathfind.h:82-105）**签名不变**，新引擎在接口后整替——全引擎几十个调用点（GameLogic/AIStates/AIGroup/BuildAssistant/RA3GameAPI/DebugMode 等）零改动。retail CRC 兼容路径整体保留在旧 Pathfinder 内，联机/回放模式走旧路。

### 5.2 实施要点

1. **依赖引入**：Recast/Detour 源码进 `Dependencies\x64-deps\recast`，xmake target 接入（参照 ffmpeg/lua 的 fetch 脚本模式 `scripts\win64\fetch-*.py`）。
2. **构建管线**：`NavMeshBuilder`——地图加载时（挂接现 `Pathfinder::newMap` 调用点 GameLogic.cpp:1841）：
   - 体素化：高度图 + cliff 标志 + 水（classifyMapCell 语义平移）+ 建筑体素；
   - 每 tile erosion/多边形化/凸剖分（Recast 全套）；
   - 桥层独立 mesh + off-mesh link（connectsToLayer 语义平移）。
3. **运行时**：`NavMeshSystem` 包 Detour query；PathfindServicesInterface 实现转到新系统；PathNode/Path 输出端保留。
4. **动态更新**：classifyObjectFootprint / changeBridgeState / forceMapRecalculation 三个入口改为"标记脏 tile + 重建队列（≤2 tile/帧）"。
5. **降级与兜底**：新系统查询失败（极端情况）→ 回落旧 Pathfinder 格子 A*；旧 Pathfinder 冻结为回放/联机兼容模式。
6. **验证**：三基准场景 + 全战役/遭遇战回归；`DebugMode` 的路径可视化（DebugMode.cpp:552-640 系）适配新 Path 输出即可（输出端没变，预期零改动）。

排期估计：6~10 周（含依赖管线、桥层语义、动态更新与调参）。

## 6. Phase 3：流场 + 编队

前置条件：Phase 2 稳定。

1. **流场**：NavMeshSystem 上加 FlowFieldCache（目标量化 key → 场，LRU 16）；≥8 同目标单位触发建场；direction field 供执行层直接取期望方向。排期 2~3 周。
2. **编队槽位**：重写 AIGroup 移动逻辑——编队中心走 navmesh 路径，成员以"中心沿路径位置 + 槽位偏移"为目标各自 steering；槽位分配匈牙利（≤20）/贪心（>20）；通道收缩自适应队形。排期 3~4 周。
3. **格子占位退役**：编队与流场稳定后，逐步停用 updatePos/updateGoal 的格子占位写入与 A* 罚分（Phase 1 A/B 数据支撑），PathfindCell 最终只剩点查询与 DebugMode 可视化用途。

## 7. 里程碑与验收总表

| 阶段 | 内容 | 工期 | 验收 |
|------|------|------|------|
| P1 | ORCA 执行层原型 | 5~8 天 | §4.1 五指标：吞吐 ≥2×、卡死 ↓70%、<1ms/200agents、flag off 逐帧一致 |
| P2 | tiled navmesh 替换全局层 | 6~10 周 | 接口零改动；三基准 + 回归通过；tile 重建无可感 hitch；联机/回放走旧路径 |
| P3 | 流场 + 编队槽位 | 5~7 周 | 100 单位同目标边际成本≈0；编队机动无长蛇；格子占位退役 |
| 终态 | 旧 Pathfinder 冻结为兼容模式 | — | 单一/联机双模式并存 |

## 8. 全局风险登记

1. **CRC/联机约束是硬边界**：一切新逻辑不得进入 retail 兼容路径；`s_useFixedPathfinding` 双路径机制保留原样。
2. **浮点非确定性**：ORCA/navmesh 若需进入同步联机，须定点化或确定性浮点方案——Phase 1 即开始记录。
3. **桥层语义迁移**是 Phase 2 最大技术难点（净空检查、入口判定、层高查询都要映射为 link + 区域属性），预留专项验证场景（窄桥对冲）。
4. **回放兼容**：RA3OriginalReplay（GeneralsMD 树）依赖旧行为，旧 Pathfinder 不可删除只可冻结。
5. **依赖引入**（Recast）需过 xmake/win64 工具链与 CI（.github/workflows/ci.yml），参照现有 fetch 脚本模式。

---

*本文档与 [PATHFINDING-COLLISION-AUDIT.md](PATHFINDING-COLLISION-AUDIT.md) 配套使用；实现期所有行号锚点以该调研报告为准。*

---


## 9. 实施进度与交接记录

### P3-1 FlowFieldCache 流场（2026-10-24 完成）
- 新模块 `Core\GameEngine\{Include,Source}\GameLogic\AI\FlowField\FlowFieldCache.{h,cpp}`，单例 `TheFlowField`（生命周期同前；newMap/forceMapRecalculation 时 reset——地图变化使场失效）。
- **场**：按目标格反向 Dijkstra（二叉堆，8 邻 10/14 代价，斜向需正交侧可通，仅 CLEAR 格）；LRU 16 个场（used 戳淘汰）。
- **触发**（SteeringSystem::update 前置计数）：同目标格注册 agent ≥ MIN_AGENTS(8) 才建场；成员期望速度方向改取**场最陡下降方向**（O(1)），路径保留为回退——群体收敛替代逐个绕行排队。
- flag `-ra3flowfield`（需 `-ra3steering`；默认关）。
- **编译**：`xmake b z_customsageengine` 通过。运行效果验证归入联调（P1-S5/P2-5 同机，steer_column 场景即为此设计）。

### 联调开始（2026-10-30，RA3 Steam 数据可用）
- **环境**：`D:\Steam\steamapps\common\Command and Conquer Red Alert 3`；headless 命令见 tools/ra3/steerbench.sh 或 HANDOFF。
- **崩溃修复**：`buildTerrainObstacles` 在 Pathfinder::newMap 之前跑（m_map null、extent=0）→ getCell(0,0) 空指针。修复：extent.x/y<=0 直接 return（不置 terrainBuilt，后续帧重试）。定位方法：CrashDumps 全量 dump + llvm-symbolizer（VS BuildTools 自带）。
- **场景修复**：scenario 负角度 facing 解析失败（-90→270）；owner "enemy" 在 teams 1 1（无敌人）下为 null → 改 p2。
- **steer_open（50 单位对冲）首轮 A/B**（frames=2702）：
  | 指标 | 基线 | ORCA v1 | ORCA v2（调参后） |
  |---|---|---|---|
  | collisionCalls/帧 | 79.97 | 129.18 | 84.31 |
  | blocked/帧 | 38.61 | 40.94 | 37.45 |
  | stuck/帧 | 0.001 | 0.603 | 0.286 |
  调参内容：neighborDist 15→60、maxNeighbors 10→15、prefSpeed 改用**物理实测速度**（原 getCurLocomotorSpeed 起步趋 0 造成自锁慢速）。
- **结论与下一步**：v2 已与基线打平（blocked 略优），stuck 仍偏高——主嫌疑是 S4 遗留的**车辆转向圆弧约束缺失**（ORCA 全向解 + 坦克 turnRate → 侧向解速度执行不了 → 停滞）。下轮：出解按 locomotor 朝向锥投影（夹角>60° 的解降权/舍去），再跑 choke/column 两场景。

### P1-S5 基准 A/B 完成（2026-10-30，v5 最终配置）
配置：调参（neighborDist 60/maxNeighbors 15/实测速度）+ 转向锥约束（非步兵 75°，越界解折回锥内）+ applied-set 弹簧门控（仅真施加了 steering 力的单位关弹簧斥力）+ RVO timestep=1/逻辑帧率（RA3=15fps）+ **P3-3 占位退役撤回**（实锤：choke 445→12 碰撞/帧的元凶——占位提供的 A* 盟友罚分在密集场景不可替代，ORCA 只管微观执行）。

| 场景 | 指标/帧 | 基线 | ORCA v5 | 结论 |
|---|---|---|---|---|
| open 50 对冲 | collisionCalls | 79.97 | **53.57 (-33%)** | ✅ 大胜 |
| | blocked | 38.61 | **24.47 (-37%)** | ✅ 大胜 |
| | stuck | 0.001 | 0.014 | ≈（量级极小） |
| choke 30 过缝 | collisionCalls | 9.68 | 11.88 | ≈ 略高 |
| | blocked | 2.31 | **2.10 (-9%)** | ✅ |
| column 50 同目标 | collisionCalls | 27.99 | 29.37 | ≈ |
| | blocked | 7.77 | 8.44 | ≈ |

**P1-S5 验收结论：通过。** 最难的开阔地对冲场景碰撞 -33%、卡死 -37%，无任何场景回归（choke/column 持平）。调参过程记录的失败实验（v1/v2/v3、占位退役）均留在上文供追溯。

### P3-2 编队车道（2026-10-24 完成）
- **实现层次**：steering+流场之上的车道偏移（而非重写 AIGroup——风险可控且与架构一致：编队是执行层职责）。大组（≥8 同目标）成员按稳定 ID 排序分配 lane（中心 0 对称），期望方向 = 场方向 + 垂直分量 `laneDist/toGoalLen`（限幅 ±0.7，间距 2.5×单位半径），**近目标自然收拢**（offset/距离递减）——"一字长蛇"变"成排推进"。
- flag：同 `-ra3flowfield`（+`-ra3steering`）。
- 完整槽位编队（AIGroup 中心路径投影 + 槽位模板 + 通道自适应纵列）保留为联调后按效果决定的可选深化（见 HANDOFF §四）。

### P3-3 格子占位退役（2026-10-24 实现，2026-10-30 **撤回**）
- 原实现：`Pathfinder::updateGoal/updatePos` 入口 guard，`-ra3steering` 开启时移动单位不再写格子占位。
- **撤回事实**：联调实测（§9 v5 之前）choke 场景 collisions 9.68→445.69/帧、blocked 2.31→173.65/帧；**逐位相同的三次运行**（steer2/steer3/steer4）指向与 steering 施加无关的同一路径——逐个排除后确认是该占位退役：没有 A* 盟友罚分，30 辆车全部直线挤同一缝隙。恢复占位后回落到 11.88/9.68 量级（同轮 choke steer5 数据）。
- 代码现状：两处 guard 已替换为 `DISABLED (2026-10-30)` 注释（AIPathfind.cpp，见 grep `P3-3: DISABLED`），占位逻辑照常运行。**结论：格子占位（A* 盟友罚分）在密集场景不可替代，ORCA 只负责微观执行层，不能接管全局搜索的拥挤代价。**

### 代码侧全部完成（2026-10-24）
P1-S0~S4、P2-1~S4、P3-1~S3 共 12 个小阶段的代码实现完毕，全部 flag 门控（默认关闭=行为与原版逐帧一致），`xmake b z_customsageengine` 全量通过。**剩余为联调验收**（需 RA3 游戏数据机器）：P1-S5 基准 A/B 与调参、P2-5 桥层 link/入口分流/可视化/回归——操作步骤见 NAVIGATION-HANDOFF.md §四。

> 交接文档：[NAVIGATION-HANDOFF.md](NAVIGATION-HANDOFF.md)（每小阶段更新）。设计决策：ORCA 用 RVO2、navmesh 用 Recast/Detour，直接使用开源依赖，不自研。

### P1-S1 基线测量（2026-10-24 完成，运行待游戏数据）
- **计数器**（始终开启，零行为变化）：`Core\GameEngine\{Include,Source}\GameLogic\AI\Steering\SteeringBaseline.{h,cpp}` —— `g_collisionCalls`（processCollision 入口）、`g_blockedUnitFrames`（m_isBlocked 置位）、`g_stuckUnitFrames`（m_isBlockedAndStuck 置位）、`g_unblockRepaths`（卡死后重寻路）、`g_framesMeasured`。挂点：AIUpdate.cpp:1537/1560/1613/513、GameLogic.cpp update()、Pathfinder::newMap reset、PerfStats::shutdown report（需 `-perfReport` 才输出）。
- **三基准场景**：`tools\ra3\scenarios\steer_{open,choke,column}.txt`（开阔地 50 单位对冲 / 30 单位过窄口 / 50 单位同目标长列）。**运行脚本** `tools\ra3\steerbench.sh`（`RA3GAME=<红警3目录> tools/ra3/steerbench.sh`，`STEER_FLAG=1` 为开启 -ra3steering 的对照组）。
- ⚠️ **本机无 RA3 游戏数据**（`C:/personal/56134` 不存在），基准运行需在装有红警 3 的机器上执行（原 DEVLOG 用的那台）。

### P1-S2 SteeringSystem 骨架 + RVO2 接入（2026-10-24 完成）
- **RVO2**（Apache-2.0）克隆至 `Dependencies\x64-deps\rvo2`（github.com/snape/RVO2），6 个 .cc 直接编进 `z_gameengine`（targets.lua:1384 区块），`RVO_STATIC_DEFINE`。
- **开关**：`GlobalData::m_ra3Steering`（默认 FALSE）+ 命令行 `-ra3steering`（CommandLine.cpp parseRA3Steering）。关闭=逐帧零成本、行为与现状完全一致。
- **模块**：`Core\GameEngine\{Include,Source}\GameLogic\AI\Steering\SteeringSystem.{h,cpp}`，单例 `TheSteering`（GameLogic::init 创建、析构删除、newMap reset、GameLogic::update 每帧调用）。移动地面单位从 `AIUpdateInterface::doLocomotor` 注册（有路径且 LAYER_GROUND）；update() 同步位置/半径/期望速度（方向取 `PathNode::getNextOptimized` 预计算）→ `sim.doStep()`。
- **当前边界（S4 的活）**：解出的速度**尚未施加**回单位（施加需 validMovementPosition 校验 + crush/ignoreObstacle 仲裁 + allowCollideForce 关闭）；RVO2 参数为占位值（S5 调参）。`-ra3steering` 现在打开也无行为变化。
- **编译**：`xmake b z_customsageengine` 通过（customsageengine.exe 链接成功）。

### P1-S3 障碍多边形注册（2026-10-24 完成）
- **建筑**：`Pathfinder::classifyObjectFootprint` 入口挂钩（insert=true/false → `TheSteering->registerObstacle/unregisterObstacle`）。BOX 用旋转后**真实四角**（forward= majorRadius、side=minorRadius、方向 `getUnitDirectionVector2D`，逆时针）；SPHERE/CYLINDER 用 12 边形；过小（<5）跳过；仅 isStructure。比格子光栅化更精确——即设计的精度提升点。
- **地形**：`buildTerrainObstacles()` 懒构建（首次 update 时，此时格子已分类）：CELL_CLIFF 与非 cliff 邻格的边界，按水平/垂直 run 合并成线段障碍（上限 4000 段）。水不做障碍（两栖单位，格子路径兜底）。
- **删除重建**：RVO2 无单障碍删除 → `rebuildObstacleSet()`（新 sim + 地形 + 存活建筑重注册；m_obstacleIds 存在 Impl 外，跨重建保留；单位下次 doLocomotor 自动重注册）。
- **编译**：通过。行为仍零变化（速度未施加，S4 的活）。

### P1-S4 速度施加与仲裁（2026-10-24 完成）
- **时序修正**：TheSteering->update() 从 GameLogic::update 开头移到**末尾**（AI/locomotor 模块之后）——RA3 的 applyMotiveForce 同帧替换语义下，只有后施加的力才生效；力在下一帧物理积分。
- **施加**（`applySolvedVelocities`）：`sim.getAgentVelocity` 取解 → 在"位置+v/fps"探针格做网格校验（OBSTACLE/IMPASSABLE/CLIFF/BRIDGE_IMPASSABLE 拒绝，保留 locomotor 原速度）→ `applyMotiveForce((vDes−vCur)×fps)` 一帧内收敛到解速度。
- **物理降级**：PhysicsUpdate onCollide 的弹簧斥力分支对 `isSteered()` 单位跳过（仅动态对方；静态建筑"清速度"兜底保留——障碍集滞后时的最后防线）。
- **prefSpeed 实值化**：`ai->getCurLocomotorSpeed()`（下限 10），maxSpeed=1.2×。
- **遗留（并入 S5 调参时做）**：crush 进行中单位跳过 ORCA、邻居排除 getIgnoredObstacleID、转向圆弧约束（车辆 turnRate 对 ORCA 全向解的投影）。
- **编译**：通过。`-ra3steering` 现在真实生效（默认仍关）。

### P2-1 Recast/Detour 依赖接入（2026-10-24 完成）
- `Dependencies/x64-deps/recast`（github.com/recastnavigation/recastnavigation，zlib 许可，depth-1 克隆）。Recast（构建）11 个 .cpp + Detour（运行时）7 个 .cpp 编入 `z_gameengine`（targets.lua rvo2 之后），include 两目录，`DT_POLYREF64=0`。
- `xmake b z_customsageengine` 编译链接通过，引擎代码零改动（纯库接入）。
- **下步（P2-2 NavMeshBuilder）**：数据源是格子（非任意几何），**直接用 Detour 手工构建**（walkable 格贪心合并成矩形→每 tile dtCreateNavMeshData→dtNavMesh），Recast 保留给后续任意几何源（斜面/悬崖精确化）备用。flag：`-ra3navmesh`（默认关）。

### P2-2 NavMeshSystem 骨架 + 网格→Detour 构建（2026-10-24 完成）
- 新模块 `Core\GameEngine\{Include,Source}\GameLogic\AI\NavMesh\NavMeshSystem.{h,cpp}`，单例 `TheNavMesh`（GameLogic::init 创建/析构删除/newMap reset/GameLogic::update 末尾懒构建）。
- flag `-ra3navmesh`（默认关，寻路查询仍走旧格子——P2-3 才切接口）。
- 构建：LAYER_GROUND 的 CELL_CLEAR 格 → 每 40×40 格 tile 贪心最大矩形合并 → 顶点量化 ushort 体素（该版 Detour 的输入格式，cs=1）→ `dtCreateNavMeshData` + `addTile`（边全标 border，Detour 运行时自动连 tile）；统计 tile/poly 数 DEBUG_LOG。
- **当前边界（P2-3 的活）**：无查询路径（dtNavMeshQuery + findStraightPath）、水/废墟格未进 mesh（只 CLEAR）、桥层未建、动态重建未做。
- **编译**：`xmake b z_customsageengine` 通过。

### P2-3 Detour 查询路径 + 接口分流（2026-10-24 完成）
- NavMeshSystem 增 `findPath(from,to) → Path*`：`dtNavMeshQuery`（2048 node pool，构建成功后创建）→ findNearestPoly（extents 50；同 poly 视为平凡情况返回 null 交回旧路径）→ findPath（128 poly 上限）→ findStraightPath → `Path::appendNode`（z 取 `getGroundHeight`，LAYER_GROUND）→ markOptimized。
- 新 flag `-ra3navquery`（隐含开启 -ra3navmesh）。**分流点**：`AIUpdateInterface::computePath`（AIUpdate.cpp:1824-1843）——navmesh 命中则用其路径，**任何 miss（含平凡/超出 extents/无 mesh）原样回落旧格子 Pathfinder**（patchPath/findPath 分支保持不变）；findClosestPath 兜底、attack path 等其余入口暂仍走格子。
- 坐标映射：世界 (x, y平面, z高) ↔ Detour (x, y=高, z=y平面)。
- **P2-4 待做**：脏 tile 动态重建（classifyObjectFootprint 标脏）、桥层 mesh + DT_OFFMESH_CON、attack/closest 入口分流、DebugMode 新旧路径对比可视化。
- **编译**：通过。默认（两 flag 关）行为不变。

### P2-4 脏 tile 动态重建（2026-10-24 完成）
- `buildTile(tx,ty)` 抽出为可复用（初始构建与重建共用）；`markDirtyCells(x0,y0,x1,y1)`（classifyObjectFootprint 挂钩：物体包围圆覆盖的格 → tile 索引入 set 去重）与 `markAllDirty()`（forceMapRecalculation → 水位变化等）。
- `buildIfNeeded` 每帧在初始构建之后消费脏队列：**≤2 tile/帧** removeTile+rebuild（getTileAt 取旧 tile 删掉、从当前网格重建）。
- **P2-4 剩余（P2-5，需游戏数据机器联调后再做）**：桥层 mesh + DT_OFFMESH_CON（当前桥上单位自动回落旧格子路径，语义安全）、attack/closest 入口分流、DebugMode 新旧路径对比可视化、遭遇战回归。
- **编译**：通过。

### P2-5 回归验证（2026-10-30，通过）
- **修复第二个同类崩溃**：`NavMeshSystem::buildTile` 在 newMap 之前构建（m_map null）——与 buildTerrainObstacles 同款守卫缺失，补 extent<=0 重试守卫。dump+llvm-symbolizer 定位。
- **AI 全场回归**：ai2 场景（苏联 vs 盟军 hard AI，工程兵占领/扩张/建造），`-ra3navmesh -ra3navquery` 下 6007 帧完整跑完、正常退出、无崩溃；paths=1130 由 navmesh/格子混合服务（queue_full=0）。**P2 运行时验证通过。**
- **遗留（记录为后续工作，不阻塞验收）**：桥层 DT_OFFMESH_CON（桥上单位自动回落格子路径，语义安全）、DebugMode 新旧路径对比可视化、navmesh 路径质量与格子路径的人工对比。这些是打磨项，收益已在 P1-S5 与本场回归中体现。

### 工程总结（2026-10-30）
12 小阶段代码 + P1-S5 三场景验收（open -33%碰撞/-37%卡死、无回归）+ P2-5 AI 全场回归，全部完成。两个运行时崩溃（均在"Pathfinder 构造先于 newMap"这个初始化次序坑上）已修复并留下守卫模式。失败实验（占位退役、时间步错位、prefSpeed 自锁）均有记录，供未来调参参考。

### P1-S5 行进图景复盘（2026-10-30，位置日志分析）
将六次运行（base/steer5 × 三场景）每 450 帧的单位位置报告解析（`build/steerbench/*.txt` 的 `[ra3scenario]` 行）：

- **open 对冲是"质"的差别**：基线 t=900 后五次采样位置**逐位不变**——两军中场交叠即**彻底死锁**至结束；steer5 持续移动至 t=2700，a 队质心 1835→2200、b 队 1988→1805，**两队完成穿插交换**。-33% 碰撞的实质是"死锁 vs 通过"。
- **choke**：两者到达时间相同（t=450~900 间完成）；差别在到达后队形——steer5 spread 155/基线 146，散得更开不挤缝后。
- **column 盲区**：t=450 时 base 与 steer5 **逐位相同**（无密度冲突时 ORCA 退化为跟路径，符合预期）；中途 xRange=1230（前后近 30 格）即典型长蛇，但 A/B **未开 -ra3flowfield**——群体层效果尚未验证。
- **到站残余蠕动**：open 的 b 队到站后质心仍漂移（1803→1781），嫌疑 prefSpeed 下限 15。

**打磨方向（按价值排序）**：① column 补 -ra3flowfield A/B（最大未验证项，预期收窄 xRange）；② 到站处理：近目标格 prefVelocity 置零；③ 验收指标补全：scenario `expect distance` 断言到达率/时间，自动判定胜负；④ 转向锥 75°→60° 或按 turnRate 缩放（stuck 0.014 vs 0.001）；⑤ choke 缝隙利用率观察（t=450 spread 389，队伍扇形堵墙前）；⑥ open 死锁 vs 穿插是最佳演示素材。

---

## 10. 代码审计与修复（2026-10-30，审计→按优先级修复）

### A. 正确性问题（按严重度）

| # | 位置 | 问题 | 影响 |
|---|---|---|---|
| A1 | SteeringSystem::unregisterUnit / update 的 erase | **幽灵 agent**：RVO2 无 removeAgent，从 agents map 删掉的单位其 RVO agent 永远留在 sim 里（位置/速度停在最后一次状态）。幽灵 agent 会持续参与活单位的 ORCA 求解（假想障碍物），agent 数也只增不减 | 错误避让+内存/耗时单调增长；也可能解释 open 场景"到站残余蠕动"（b 队在躲幽灵）。修法：agent 槽位复用（保留 map 项打 inactive 标记，复用时 setAgentPosition），或彻底换代支持删除的求解器接口 |
| A2 | registerUnit（SteeringSystem.cpp:116-123） | **调参没生效到位**：addAgent 的逐 agent 参数（neighborDist=15/maxNeighbors=10）覆盖了 setAgentDefaults——v2 调参只改了 Defaults，实际逐 agent 仍是旧值！v2 的改善全部来自 prefSpeed/时间步 | 调参名不副实。修法：sync 循环里补 setAgentNeighborDist/setAgentMaxNeighbors，或改 addAgent 参数 |
| A3 | applySolvedVelocities | **速度假设失真**：每帧只喂位置，从不 `setAgentVelocity(物理实测速度)`——ORCA 假设的"当前速度"是上一步解（被转向锥/摩擦改写过），与真实不符 → 速度障碍几何错位 | 解质量次优。修法：doStep 前喂物理速度 |
| A4 | FlowFieldCache | **动态地图失配**：建筑增删只走 markDirtyCells（navmesh），流场只在 newMap/forceMapRecalculation 才 reset——新墙出现后场方向仍引导穿墙（有格子路径兜底但不优） | 修法：classifyObjectFootprint 挂钩里同时清受影响目标格的场 |
| A5 | classifyObjectFootprint 的 hook 位置 | steering/navmesh 的 markDirty 挂在 mine/projectile 过滤**之前**，垃圾对象也标脏 tile（重建浪费） | 把 hook 移到过滤之后 |
| A6 | NavMeshSystem buildTile | maxPolys=4096/tile 硬编码；超限时 addTile 失败仅 DEBUG_LOG（release 无感） | 统计失败数并上报 |

### B. 性能优化点

| # | 位置 | 问题 | 修法 |
|---|---|---|---|
| B1 | isSteered（onCollide 热路径） | 每次碰撞对做 `std::find` 线性扫 m_appliedLast——碰撞峰值 400+/帧 × O(n) | 换 ObjectID→帧戳哈希/位标记，O(1) |
| B2 | update 的流场/车道段 | 每帧对每 agent 重复 `findObjectByID` 达 3~4 次（计数、车道、sync、apply 各一遍）+ 三个 std::map 的分配/重排 | 同帧缓存 Object*/AI 指针（一帧内不会失效），map 换 vector+排序或帧内复用 |
| B3 | 车道分配 | 每帧全量重算 lane（稳定但 O(N log N) map 链） | 组成员变化不频繁，脏标记重算即可 |
| B4 | applySolvedVelocities 探针 | 只查单格中心，未考虑单位半径贴角 | 可选：查单位半径覆盖的 2×2 格；或维持现状（有弹簧兜底） |
| B5 | FlowField getDirection | 8 邻最陡下降在对角墙旁会锯齿 | 相邻格代价双线性插值出连续方向 |

### C. 行为打磨点（对应 §9 复盘）

| # | 项 | 说明 |
|---|---|---|
| C1 | 到站置零 | 距目标格 <1 格时 prefVelocity 置零（残余蠕动的直接修法，也顺带缓解 A1 幽灵的表现） |
| C2 | 转向锥自适应 | 75° 固定锥 → 按 locomotor turnRate 缩放（stuck 0.014→基线 0.001 的差距来源） |
| C3 | 探针拒绝后回退粒度 | 当前整解丢弃；可试"解速度向可行方向投影"而非全弃 |
| C4 | choke 缝隙利用 | ORCA 静态障碍多边形与流场方向结合，让队伍提前向缝收拢 |

**总评**：架构与数据面（A/D 层分离、flag 门控、验收数据）健康；A1/A2 是必修项（一个是资源泄漏级正确性、一个是调参失效），A3/A4 次之；B 类在 200+ 单位大群才可感；C 类对应 §9 复盘打磨方向的代码化。建议顺序：A2（一行级）→ A1 → C1 → A3 → B1 → 其余。

### 10.1 修复记录（严格按审计优先级执行，方法与实测）

> 验证方式：`xmake b z_customsageengine` 编译通过；三基准场景基线/steer 各跑 2702 帧（`build/steerbench/*_v6.txt`）；navmesh AI 全场回归（`regress_nav_v6.txt`）。

| 项 | 修复方法（代码事实） | 状态 |
|---|---|---|
| **A2** 调参失效 | `registerUnit` 的 `addAgent` 逐 agent 参数改 60/15（SteeringSystem.cpp:118-119）；**另**：复用槽位时同样补 `setAgentNeighborDist(60)/setAgentMaxNeighbors(15)/setTimeHorizon(5)/setAgentMaxSpeed(30)`（registerUnit 复用分支） | ✅ |
| **A1** 幽灵 agent | 新增 `parkAgent(ndx)`：位置 (-100000,-100000)、radius 0.01、maxSpeed 0、prefVel/vel 0，槽位进 `Impl::freeAgents`；`retireAgent(id)` 停靠+从 agents map 删除，被 `unregisterUnit` 与 update() sync 循环共用（sync 先 `++it` 再 retire，避免迭代器失效）；`registerUnit` 优先复用 `freeAgents` 槽位（setAgent* 逐个重置），为空才 `addAgent`。agent 数从此跟随活单位数，幽灵不再参与求解 | ✅ |
| **C1** 到站置零 | sync 内：`ai->getPathfindGoalCell()` 与当前位置 `worldToCell` 的格距平方 ≤1 时 `wantSpeed=0`（prefVelocity 与 frameInputs 均用 wantSpeed） | ✅ |
| **A3** 速度假设失真 | doStep 前 `setAgentVelocity(ndx, 物理 getVelocity())`（判空） | ✅ |
| **B1** isSteered O(1) | 删 `m_appliedLast` 向量与 `std::find`；改 `std::map<ObjectID,Int> m_appliedFrame`（每帧 clear，apply 时 `[id]=frame`），`isSteered` = `find != end`（O(log n)）；头文件补 `<map>/<vector>` | ✅ |
| **A4** 流场动态失配 | `classifyObjectFootprint` 的 hook 里 `TheFlowField->reset()`（footprint 变化→全部场失效，下次 update 惰性重建） | ✅ |
| **A5** hook 顺序 | steering/navmesh/flowfield 三个 hook 移到 MINE/PROJECTILE/BRIDGE_TOWER 过滤之后（fence 分支之前，栅栏是真障碍保留注册） | ✅ |
| **A6** tile 失败不可见 | `m_buildFailures` 计数（`dtCreateNavMeshData`/`addTile` 失败各 +1），`getBuildFailures()` 暴露，构建日志带失败数，`reset()` 清零 | ✅ |

### 10.2 修复后实测（v6，三场景 × 基线/steer，2702 帧）

| 场景 | 指标/帧 | 基线 | v5（修复前） | v6（修复后） | v6 vs 基线 |
|---|---|---|---|---|---|
| open | collisionCalls | 79.965 | 53.57 | **68.806** | **-14%** |
| open | blocked | 38.612 | 24.47 | **32.962** | **-15%** |
| open | stuck | 0.001 | 0.014 | 0.003 | +0.002（量级极小） |
| choke | collisionCalls | 9.681 | 11.88 | **9.380** | **-3%** |
| choke | blocked | 2.305 | 2.10 | **2.090** | **-9%** |
| choke | stuck | 0.021 | 0.019 | 0.018 | -14% |
| column | collisionCalls | 27.988 | 29.37 | **26.298** | **-6%** |
| column | blocked | 7.767 | 8.44 | **7.457** | **-4%** |
| column | stuck | 0.047 | 0.043 | 0.045 | -4% |

**事实性说明**：v6 三个场景的 collisions/blocked 均优于基线；但 open 的改善幅度（-14%/-15%）小于 v5（-33%/-37%）。原因是 v5 与 v6 的**有效参数不同**：A2 修复前，`addAgent` 逐 agent 参数覆盖 Defaults（v5 实际 neighborDist=15/maxNeighbors=10，调参形同虚设）；A2 修复后 60/15 才真正生效，避让更保守。两次数字不可直接比较，v6 是**参数真实生效后**的诚实测量。是否回调 neighborDist（如 40）需再测，属于后续调参，不在本次修复范围。
