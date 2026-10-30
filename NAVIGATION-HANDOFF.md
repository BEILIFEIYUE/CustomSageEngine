# 交接：寻路系统现代化重设计（P1–P3）

写于 2026-10-24。本文档交接**寻路重设计**工作流（Phase 1–3）的进度，供后续 Agent 接手。
设计文档：`NAVIGATION-REDESIGN.md`（含 §9 实施进度）；现状调研：`PATHFINDING-COLLISION-AUDIT.md`。
已批准的决策：**ORCA 用 RVO2、navmesh 用 Recast/Detour，全部直接用开源依赖，不自实现**；
每完成一个小阶段更新 `NAVIGATION-REDESIGN.md §9` 和本文件。

## 一、总路线（12 个小阶段）

| 阶段 | 内容 | 状态 |
|---|---|---|
| P1-S0 | 设计文档补充开源依赖决策 | ✅ |
| P1-S1 | 基线计数器 + 三基准场景 + 运行脚本 | ✅ 代码完成；**运行需 RA3 游戏数据** |
| P1-S2 | RVO2 接入 + SteeringSystem 骨架 + `-ra3steering` flag | ✅ 编译链接通过 |
| P1-S3 | 障碍多边形注册（建筑真实几何 + 悬崖边界线段） | ✅ 编译通过 |
| P1-S4 | 系统仲裁与速度施加 | ✅ 核心完成；crush 豁免与 ignoreObstacle 邻居排除并入 S5 |
| P1-S5 | 基准 A/B 对比 + RVO2 调参 + 验收报告 | ⬜ |
| P2 | P2-1~P2-4 ✅（依赖/构建/查询分流/脏 tile 重建）；P2-5 联调类（桥层 link/入口分流/可视化/回归，需 RA3 数据） | ✅ 代码侧完成 |
| P3 | FlowFieldCache 流场、编队槽位重写 AIGroup、格子占位退役 | ⬜ |

## 二、已落地的文件（P1 部分）

新增：
- `Core/GameEngine/Include/GameLogic/AI/Steering/SteeringBaseline.h` + `Source/.../SteeringBaseline.cpp` —— 基线计数器（始终编译，零行为变化）
- `Core/GameEngine/Include/GameLogic/AI/Steering/SteeringSystem.h` + `Source/.../SteeringSystem.cpp` —— ORCA 层骨架（`TheSteering` 单例）
- `tools/ra3/scenarios/steer_{open,choke,column}.txt` —— 三基准场景（scenario DSL 用法见 RA3Game.cpp:423-545 注释）
- `tools/ra3/steerbench.sh` —— 基准运行脚本（`RA3GAME=<RA3目录> tools/ra3/steerbench.sh [open|choke|column]`；`STEER_FLAG=1` 加 `-ra3steering`；`STEER_MAP` 换图）
- `Dependencies/x64-deps/rvo2/` —— RVO2 完整克隆（git，Apache-2.0）

修改（都带 `OpenCNC nav redesign P1` / `P1-S1` 注释，grep 可查）：
- `xmake/targets.lua`（z_gameengine：+SteeringSystem.cpp、SteeringBaseline.cpp、rvo2 六个 .cc、include、`RVO_STATIC_DEFINE`）
- `GeneralsMD/Code/GameEngine/Include/Common/GlobalData.h`（`m_ra3Steering`）+ `Source/Common/GlobalData.cpp`（默认 FALSE）
- `Core/GameEngine/Source/Common/CommandLine.cpp`（`-ra3steering`）
- `GeneralsMD/Code/GameEngine/Source/GameLogic/System/GameLogic.cpp`（init 创建/析构删除/update 调用 TheSteering）
- `GeneralsMD/Code/GameEngine/Source/GameLogic/Object/Update/AIUpdate.cpp`（doLocomotor 注册、4 处计数器）
- `Core/GameEngine/Source/GameLogic/AI/AIPathfind.cpp`（newMap 里 reset）
- `Core/GameEngine/Source/Common/PerfStats.cpp`（shutdown 时 report，需 `-perfReport`）

## 三、关键实现事实（后续 Agent 必读）

1. **双源码树共建**：`z_gameengine` 同时编译 `Core/GameEngine`（寻路核心在此）与 `GeneralsMD/Code/GameEngine`（物理/AI 执行在此）的文件，逐文件登记在 `xmake/targets.lua` ~1384 行起。**新文件必须手动 add_files**。
2. **完整游戏目标名是 `z_generals`**（产出 `generalszh.exe`），不是 generalszh。链接验证：`xmake b z_generals`。
3. **本机没有红警 3 游戏数据**（`-ra3game` 需要 RA3 安装目录；DEVLOG 里的 `C:/personal/56134` 是另一台机器）。所有需要跑游戏的验证（基准、回归）都做不了，只能编译级验证。计数器输出走 `DEBUG_LOG` → stderr，`-perfReport <n>` 才启用。
4. **RVO2 API 摘要**：`RVOSimulator::addAgent(pos, neighborDist, maxNeighbors, timeHorizon, timeHorizonObst, radius, maxSpeed)`；`setAgent{Position,Radius,PrefVelocity,Velocity,MaxSpeed}`；`doStep()`；`getAgentVelocity(i)`。agent 是持久对象，index 会因删除漂移——SteeringSystem 的 sync 已处理（死了就 erase 重建）。当前占位参数：neighborDist=15, maxNeighbors=10, timeHorizon=5/5, maxSpeed=30。
5. **期望速度来源**：`PathNode::getNextOptimized(&dir, &dist)`（预计算好的规范化方向），见 SteeringSystem.cpp 的 update()。骨架里 prefSpeed=10 固定值，S4 应换成 locomotor 实际速度。
6. **施加点（S4 核心）**：设计是解出速度 → `Pathfinder::validMovementPosition` 快速校验 → 通过则用 `PhysicsBehavior::applyMotiveForce`（力=(vDes−vCur)×fps）驱动；同时该单位物理侧 `allowCollideForce` 响应关闭（PhysicsUpdate.cpp:1445 附近），crush 进行中的单位和 `getIgnoredObstacleID` 命中的邻居跳过。**ORCA 与弹簧斥力绝不能同时作用**。
7. **CRC/联机红线**：一切新逻辑不得进入 retail 兼容路径；flag 默认关闭=行为逐帧一致。浮点非确定性（ORCA）在 S5 评估定点化必要性。
8. **Scenario DSL**：`tools/ra3/scenarios/*.txt`，完整命令表在 `RA3Game.cpp:423-545` 注释（spawn/squad/move/attackmove/expect/measure/report/quit；`near start <dx> <dy>` 相对出生点）。

## 四、下一步（P1-S5 → P2）怎么开工

P1-S4 已完成（applySolvedVelocities / isSteered 物理降级 / update 移到 GameLogic::update 末尾，见 §9）。

**P1-S5**（需要装有红警 3 的机器）：
1. `RA3GAME=<RA3目录> tools/ra3/steerbench.sh` 跑基线（无 flag），记录三场景的 SteeringBaseline 计数与到达时间；
2. `STEER_FLAG=1` 再跑，对比吞吐/卡死率；
3. 调 RVO2 参数（SteeringSystem.cpp Impl 构造：neighborDist/maxNeighbors/timeHorizon；以及探针校验的 dt）；
4. 顺手补 S4 遗留：crush 进行中单位跳过 ORCA（m_currentOverlap）、邻居排除 getIgnoredObstacleID、车辆转向圆弧约束；
5. 写验收报告进 §9，决定 Phase 2 开工。

**P2——P2-1/2/3/4 已完成**（依赖、构建、查询分流、脏 tile 动态重建；桥层单位自动回落旧格子，语义安全）。剩余 P2-5（联调类，需 RA3 数据机器）：桥层 mesh + DT_OFFMESH_CON 对齐 connectsToLayer、attack/closest 入口分流、DebugMode 新旧路径对比可视化、遭遇战回归（-ra3navmesh -ra3navquery 开/关对比 + steerbench）。可直接开工 **代码侧 12 个小阶段全部完成**（P1-S0~S4、P2-1~S4、P3-1~3），全 flag 门控、`xmake b z_generals` 通过。**剩余联调验收（需 RA3 游戏数据机器）**：

1. **P1-S5 基准与调参**：`RA3GAME=<RA3目录> tools/ra3/steerbench.sh`（基线）→ `STEER_FLAG=1`（+`-ra3steering`）→ 追加 `-ra3flowfield`；对比吞吐/卡死率/长蛇形态；调 RVO2 参数（SteeringSystem.cpp Impl 构造）与探针校验；补 S4 遗留（crush 豁免、ignoreObstacle 邻居排除、转向圆弧）。
2. **P2-5**：桥层 mesh + DT_OFFMESH_CON（对齐 PathfindLayer.cpp:568 connectLayer）、attack/closest 入口分流、DebugMode 新旧路径可视化、遭遇战回归（-ra3navmesh -ra3navquery 开/关）。
3. **验收后决定**：车道编队是否升级为完整槽位模板（AIGroup 中心路径投影）、占位退役的 A/B 量化（对比 g_collisionCalls/blocked 曲线）。

## 五、风险提醒

> **当前阻塞（2026-10-24，连续 4 轮确认）**：本机（D:
a3\OpenCNC 所在 Windows）**没有任何红警 3 游戏数据**——C/D 盘 4 层深度内无 `RA3.exe`、`*.skudef`、`*.big`，DEVLOG 引用的 `C:/personal/56134` 属另一台开发机。因此所有需要启动游戏 的验证（P1-S5 基准、P2-5 回归、三场景 A/B）无法在本机执行。代码侧 12 小阶段已全部完成并编译通过；**在有 RA3 安装的机器上按本文件 §四 的步骤即可收尾**。


- SteeringSystem::update 现挂在 GameLogic::update **末尾**（AI/locomotor 之后）——因为 RA3 的 applyMotiveForce 同帧替换语义，先施加会被 locomotor 覆盖。若改动物理/模块相位，重新确认这一前提。
- applySolvedVelocities 的探针校验用整格判定（粗）：拒绝率过高（单位在障碍格边缘蹭墙）时 S5 放宽为只拒绝 OBSTACLE/IMPASSABLE。
- rvo2 的 .cc 带 C4819 代码页警告（无碍）；MSVC 2026 编译无错误。
- `DEBUG_ASSERTCRASH` 在 release 不生效，别依赖它做控制流。
