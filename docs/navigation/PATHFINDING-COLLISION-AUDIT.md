# CustomSageEngine 碰撞 / 底层网格 / 障碍 / 寻路算法 完整调研报告

> 调研范围：全仓通读，重点为 `Core\GameEngine\`（RA3 移植主代码）与 `GeneralsMD\Code\`（原版 Generals 代码，双树共存）。
> 所有行号相对所引文件。本报告作为后续寻路/碰撞改进的基础调研文档。

---

## 0. 代码地图

| 主题 | 文件 |
|---|---|
| 寻路核心 | `Core\GameEngine\Include\GameLogic\AIPathfind.h`（494 行）<br>`Core\GameEngine\Source\GameLogic\AI\AIPathfind.cpp`（约 7600 行，下文简写 AP） |
| 寻路子模块 | `Core\GameEngine\{Include\GameLogic\Pathfinder, Source\GameLogic\AI\Pathfinder}\`：<br>Path / PathfindCell / PathfindCellInfo / PathfindCellList / PathfindConstants / PathfindLayer / PathfindZoneManager / PathNode / ZoneBlock（各 .h/.cpp） |
| 地形逻辑 | `Core\GameEngine\Include\GameLogic\TerrainLogic.h`<br>`Core\GameEngine\Source\GameLogic\Map\TerrainLogic.cpp`（3020 行） |
| 地形设备层 | `GeneralsMD\Code\GameEngineDevice\{Include\W3DDevice\GameLogic\W3DTerrainLogic.h, Source\W3DDevice\GameLogic\W3DTerrainLogic.cpp}`（386 行） |
| 高度图 | `Core\GameEngineDevice\Include\W3DDevice\GameClient\WorldHeightMap.h`<br>`Core\GameEngineDevice\Source\W3DDevice\GameClient\WorldHeightMap.cpp` / `BaseHeightMap.cpp` |
| 几何 | `GeneralsMD\Code\GameEngine\{Include\Common\Geometry.h, Source\Common\System\Geometry.cpp}` |
| 物理 | `GeneralsMD\Code\GameEngine\Source\GameLogic\Object\Update\PhysicsUpdate.cpp`（2094 行）<br>`GeneralsMD\Code\GameEngine\Include\GameLogic\Module\PhysicsUpdate.h` |
| 空间分区 | `GeneralsMD\Code\GameEngine\Source\GameLogic\Object\PartitionManager.cpp`（5963 行）<br>`GeneralsMD\Code\GameEngine\Include\GameLogic\PartitionManager.h` |
| 碰撞行为 | `GeneralsMD\Code\GameEngine\Source\GameLogic\Object\Collide\`（CollideModule / SquishCollide / FireWeaponCollide / RA3FireWeaponCollide / CrateCollide） |
| 单位 AI/移动 | `GeneralsMD\Code\GameEngine\Source\GameLogic\Object\Update\AIUpdate.cpp`、`AI\AIStates.cpp`、`GameLogic\Locomotor.cpp` |

勘误：
- `Common\Terrain.h` 仅 40 行（只有 `MAX_TERRAIN_NAME_LEN`），无实质内容；真正的公共地形数据在 `WorldHeightMap`。
- `GlobalData.h` 中**没有** MaxLineDistance / UsePathfind 等 pathfind 设置；墙高在 AiData（AP:846 `m_wallHeight = TheAI->getAiData()->m_wallHeight`，map.ini 可覆盖）。

---

## 1. 底层网格与地形

### 1.1 网格尺度
- **一格 = 10 世界单位**：高度图采样格（`MAP_XY_FACTOR = 10.0f`，`Core\GameEngine\Include\Common\MapObject.h:57`）、寻路格（`PATHFIND_CELL_SIZE = 10`，`PathfindConstants.h:27`）。分区格（PartitionManager）独立配置（`GlobalData->m_partitionCellSize`）。
- `PATHFIND_CELL_SIZE_F=10.0f` 有宏版（RETAIL_COMPATIBLE_CRC 下保 VC6 浮点行为，除法→乘法）。

### 1.2 高度图（WorldHeightMap）
- 数据 `m_data[y*width+x]`（WorldHeightMap.h:279）；采样类型 `UnsignedShort`（:56）：Generals 地图字节 0..255，RA3 地图 16 位 0..4095（`K_MAX_HEIGHT_WIDE`）。
- `MAP_HEIGHT_SCALE = 10/16 = 0.625` 世界单位/采样（MapObject.h:58）→ RA3 最高约 4095×0.625 ≈ 2559 世界单位——CustomSageEngine 为 RA3 高地形做的关键扩展。
- 地图含不可玩 border（`m_borderSize`）与多套 boundary（`getAllBoundaries`，WorldHeightMap.h:241）。
- `W3DTerrainLogic::loadMap`（W3DTerrainLogic.cpp:113-174）用"仅逻辑数据"的 WorldHeightMap 读图 → 取边界、扫 min/max 高度（:155-156）→ 基类 loadMap 读 waypoint → `TheTerrainVisual->load`。

### 1.3 悬崖（cliff）
- **不存几何，存 per-cell 标志** `m_cellCliffState`（WorldHeightMap.h:149），由高度推导：格内 4 顶点高度 max−min > `PATHFIND_CLIFF_SLOPE_LIMIT_F = 9.8f`（WorldHeightMap.cpp:70）即 cliff。
- 查询链：`TerrainLogic::isCliffCell` → `W3DTerrainLogic::isCliffCell`（W3DTerrainLogic.cpp:340）→ `BaseHeightMap::isCliffCell`（BaseHeightMap.cpp:1265-1289，+border 偏移 → getCliffState）。
- ⚠️ 9.8 硬编码，RA3 高地形（16 位采样）下是否合适是改进点。

### 1.4 水
两种：
1. **PolygonTrigger 多边形水面**（isWaterArea，z 取第 0 点）；
2. **grid water**：全局单一 `m_gridWaterHandle`，靠 "WaveGuide1" waypoint 激活（TerrainLogic.cpp:1099-1103）。

`isUnderwater`（TerrainLogic.cpp:2117-2153）= 地面高 < 水面高（`getWaterHandle` :2158-2217 取多水面最高者）。水位变化触发 `TheAI->pathfinder()->forceMapRecalculation()`（:2332-2338）。

### 1.5 层（Layer）机制
层枚举（`Core\GameEngine\Include\Common\GameType.h:187`）：
```
LAYER_INVALID=0, LAYER_GROUND=1, 桥层 2..14, LAYER_WALL=15, LAYER_LAST=15
```
- **每座桥占一个层号**（`Pathfinder::addBridge`，AP:299-314，自底向上找空层，耗尽即 DEBUG_CRASH）→ 最多 13 座独立桥层。
- 层是主网格上的一个**子矩形独立 PathfindCell 数组**（`PathfindLayer::allocateCells`，PathfindLayer.cpp:198-232）。
- 桥入口格 `setConnectLayer(LAYER_GROUND)` 并回写地面格 `setConnectLayer(层号)`（:568-573）——层切换双链机制。
- 净空检查：地面高 + `LAYER_Z_CLOSE_ENOUGH_F(10.0)` > 桥高时地面格标 IMPASSABLE（:580-596）。
- 桥毁（setDestroyed）→ 整层 BRIDGE_IMPASSABLE 并断开连接（:352-372）；桥修 → `changeBridgeState`。
- LAYER_WALL 是墙层：由墙段联合包围盒构建（allocateCellsForWallLayer :237-287），KINDOF_WALK_ON_TOP_OF_WALL 单位可行走；墙段移除时把墙上单位摔死（AP:489-505）。

### 1.6 关键接口（TerrainLogic）
- `getGroundHeight`：逻辑层默认 0；W3D 版委托 `TheTerrainRenderObject->getHeightMapHeight`（W3DTerrainLogic.cpp:259-281）。
- `getLayerHeight`（W3DTerrainLogic.cpp:286-335）：地面高 → LAYER_WALL 返墙高 → findBridgeLayerAt 取桥面高（仅当桥面高于地面，防"埋地桥"，:325-328）。
- `getLayerForDestination`（TerrainLogic.cpp:1656-1684）：返回 z **距离最近**的层；`getHighestLayerForDestination`（:1689-1721）：返回 **≤z 的最高层**（可排除残桥，onlyHealthyBridges）。
- `alignOnTerrain`（:1474-1492）：选层 → 取法线 → makeAlignToNormalMatrix；桥上 +2.5f 的 brutal hack（:1483-1486）。
- extent 三件套：`getExtent`（当前激活 boundary ×10，W3DTerrainLogic.cpp:179-198）；**`getMaximumPathfindExtent`（所有 boundary 最大值——寻路网格尺寸来源，:203-226）**；`getExtentIncludingBorder`（:231-241）。setActiveBoundary 重建 PartitionManager 但**不重建寻路**（TerrainLogic.cpp:2611）。
- 桥交互判定 `objectInteractsWithBridgeLayer/End`（:1726-1823），z 容差 `LAYER_Z_CLOSE_ENOUGH_F=10.0`。

### 1.7 寻路网格生成（地图 → 格子）
分类不在 Terrain/MapCache，而在 **AIPathfind.cpp**：
- **`Pathfinder::newMap`（AP:844-894）**：`getMaximumPathfindExtent ÷ PATHFIND_CELL_SIZE_F` 得格 bounds（hi 再 −1）；分配 `m_map`（PathfindCell** 一维块 + 列指针数组）与 `m_layers`；`classifyMap()`；注册已存在对象。调用点：`GeneralsMD\...\System\GameLogic.cpp:1841`（地图加载，桥/墙对象已先行特殊加载 :1793-1831）和 :5346。
- **`classifyMapCell`（AP:805-839）** 单格：CLEAR → `isCliffCell(左上角)` ⇒ CELL_CLIFF（**只查左上角一个点**）→ 4 角任一 `isUnderwater` ⇒ CELL_WATER（后写覆盖 cliff）→ 保留 OBSTACLE。
- **`classifyMap`（AP:899-974）**：悬崖向邻格扩散一轮（邻接 CLEAR 标 pinched → 转 CELL_CLIFF，:911-943），再给悬崖外圈标 pinched（:944-963）；逐桥层 classifyCells + classifyWallCells；`calculateZones`。
- 桥层分类 `PathfindLayer::classifyLayerMapCell`（PathfindLayer.cpp:498-589）：4 角全在桥 ⇒ CLEAR；部分在 ⇒ BRIDGE_IMPASSABLE（retail 兼容路径为 CLIFF）；`isCellOnEnd/OnSide/IsEntryPoint`（TerrainLogic.cpp:625-800，LineInRegion 线段求交）判入口并连层。

### 1.8 逻辑层与设备层分工
- TerrainLogic（Core，设备无关）：waypoint/桥/水/边界的逻辑状态与纯数学查询；但高度/extent 为 stub（DEBUG_CRASH，TerrainLogic.h:232-234）。
- W3DTerrainLogic（GeneralsMD 设备层）：override 高度/extent/cliff，委托 TheTerrainRenderObject。
- ⚠️ 逻辑层多处穿透渲染对象（TheSuperHackers 注释自认 "W3DTerrainLogic shouldn't depend on TheTerrainRenderObject!"，W3DTerrainLogic.cpp:263-264、342-343；isUnderwater 亦用 TheTerrainVisual，TerrainLogic.cpp:2198）——headless 逻辑 / 寻路重写的解耦点。

---

## 2. 格子数据结构与 Zone（连通域）

### 2.1 PathfindCell（PathfindCell.h:38-206）
位域紧凑存储（:192-206），单格约 4~8 字节：
- `m_type:4` —— CellType 枚举（:45-54）：
  `CELL_CLEAR=0x00, CELL_WATER=0x01, CELL_CLIFF=0x02, CELL_RUBBLE=0x03, CELL_OBSTACLE=0x04, CELL_BRIDGE_IMPASSABLE=0x05, CELL_IMPASSABLE=0x06`
  （**整型非位掩码**，但代码常当掩码用，如 AP:917 `getType() & CELL_CLIFF`——隐患。）
- `m_flags:4` —— 单位占用（:56-63）：`NO_UNITS=0, UNIT_GOAL=1, UNIT_PRESENT_MOVING=2, UNIT_PRESENT_FIXED=3, UNIT_GOAL_OTHER_MOVING=5`，由 setGoalUnit/setPosUnit 状态机维护（PathfindCell.cpp:235-347）。
- `m_zone:14`、`m_aircraftGoal:1`、`m_pinched:1`（**pinched 是位标志，不是 CellType**）、`m_connectsToLayer:4`、`m_layer:4`、`m_obstacleID`、`m_blockedByAlly/m_obstacleIsFence/m_obstacleIsTransparent` 各 1 bit。

### 2.2 PathfindCellInfo（搜索期数据，懒分配）
- **全局固定池 30000 个**（PathfindCellInfo.cpp:21 `CELL_INFOS_TO_ALLOCATE`），空闲链表用 `m_pathParent` 指针串链（:42-53）。
- 内容：open/closed 双向链指针、A* 父节点、格子坐标、**16 位** `m_totalCost/m_costSoFar`、goal/pos/aircraft/obstacle 四个 ObjectID、open/closed 位。
- CustomSageEngine(R9.5) 新增：`m_lineStamp`（直线检查 memo）；retail 模式 `m_openBlock/m_openEpoch`。

### 2.3 PathNode / Path
- `PathNode`（PathNode.h）：双向链 + **优化链** `m_nextOpti`（预计算 `m_nextOptiDist2D/m_nextOptiDirNorm2D`，PathNode.cpp:41-61）；`m_canOptimize`（悬崖边节点禁平滑，AP:5384-5395）；`m_layer`。内存池分配（MemoryPoolObject）。
- `Path`：首尾指针 + `m_isOptimized` + `m_blockedByAlly`；`computePointOnPath` 有 20 次缓存（Path.h:75）。

### 2.4 Zone 机制（PathfindZoneManager + ZoneBlock）
- **zone = 同类地形的连通域**。`calculateZones`（PathfindZoneManager.cpp:277-640）非显式 flood-fill，而是"逐格扫描 + 并查集式等价表合并"：每 10×10 `ZONE_BLOCK_SIZE` 块内与左/上邻 type 相同则合并（:343-351），最后坍缩成连续编号（:376-396）。
- 之上 6 张**元 zone 等价表**（:443-577）：
  `m_groundCliffZones`（爬崖）/ `m_groundWaterZones`（两栖）/ `m_groundRubbleZones` / `m_terrainZones`（忽略建筑，OBSTACLE 视作 CLEAR）/ `m_crusherZones`（碾 fence）/ `m_hierarchicalZones`（桥连接合并）。
  `getEffectiveZone`（:928-982）：空气单位恒 zone 1；两栖用 water 表等——**"同 effective zone 才可能可达"是所有搜索前的 O(1) 剪枝**。
- 每 ZoneBlock 自带局部等价表（ZoneBlock.cpp:60-125），供分层搜索 getBlockZone（PathfindZoneManager.cpp:891-915）。
- 增量更新：`updateZonesForModify`（:646-765）建筑增删后只重扫受影响 block（双向扫两遍）；`markZonesDirty` 把全量重算推迟到 `ZONE_UPDATE_FREQUENCY=300` 帧内。

### 2.5 网格预算常量（PathfindConstants.h）
```
PATHFIND_CELL_SIZE=10          PATHFIND_QUEUE_LEN=512
PATHFIND_CELLS_PER_FRAME=5000  MAX_CELL_COUNT=500（checkPathCost 上限）
MAX_ADJUSTMENT_CELL_COUNT=400  MAX_SAFE_PATH_CELL_COUNT=2000
COST_ORTHOGONAL=10             COST_DIAGONAL=14
ZONE_UPDATE_FREQUENCY=300      MAX_WALL_PIECES=128
LAYER_Z_CLOSE_ENOUGH_F=10.0
```
RA3 大图搜索规模：约 25000~29000 cells（PathfindCell.cpp:497 注释）。

---

## 3. 寻路算法（A* 本体）

### 3.1 总体流程（findPath，AP:2708-2733）
1. `clientSafeQuickDoesPathExist`（AP:4460-4511）——zone 等价表快查，不可达直接 null；
2. `findHierarchicalPath` 块级 A* 把途经块标 passable（未跑到则 setAllPassable，即不加块级剪枝）；
3. 格级 `internalFindPath`（AP:2738-3029）。

### 3.2 开启列表：排序双向链表（非堆）
`m_openList`（PathfindCellList），`putOnSortedOpenList`（PathfindCell.cpp:966-984）：
- **retail 兼容路径**：`forwardInsertionSortRetailCompatible`（:793-862）——从头线性 walk 插入（与零售逐位一致，5000 步上限）；**CustomSageEngine R9.5 新增 `PathfindOpenIndex`**（:490-790）：链表切 ≤64 块、每块记 maxCost 上界整块跳过，结果与零售完全一致（RA3 大图 500 万步 → 块级）。
- **修复路径**（`s_useFixedPathfinding`）：按 `canReverseSort`（PathfindCellList.cpp:31-37）选正/反向插入排序（长路径省 50-66%）。
- closed 列表是普通头插链表（:1087-1121）。

### 3.3 代价与启发式
- `costSoFar`（PathfindCell.cpp:1238-1298）：parent + 10/14（正交/斜向），pinched +14，**转弯罚 4/8/16（45°/90°/135°）**（:1262-1291）。
- `costToGoal`（:1201-1223）：非标准 octile——`10*max(dx,dy) + 5*min(dx,dy)`（斜向半价，乐观偏慢热但便宜、非严格可采纳）。分层搜索 `costToHierGoal = round(10*欧氏距离)`（:1225-1236）。
- `m_totalCost` 为 **16 位整数**（溢出风险点）。

### 3.4 主循环（AP:2897-2951）
取链头（最小 totalCost）→ 是 goal 则 `buildActualPath`；否则 putOnClosedList → `checkChangeLayers`（AP:2273-2303：本格 `m_connectsToLayer` 有效时把对应层同坐标格以相同代价推入 open——桥上下切换零成本）→ `examineNeighboringCells`。

### 3.5 节点展开（examineNeighboringCells，AP:2431-2701）
- **直线拉直（goal 拉直加速）**：非攻击、非 tunneling 时先 `iterateCellsAlongLine(parent→goal)` 跑 `examineCellsCallback`（AP:2325-2428）：Bresenham 直线逐格检查可通行/非 pinch/无占位，全通过且每格仅 +5 代价直达目标。CustomSageEngine 加 `isLineChecked` memo（`s_lineStamp`，同一搜索中同格重复检查直接跳过；失效条件 AP:2441-2463）。
- **8 邻居**：斜向必须两侧正交格至少一个开放（AP:2547-2552）；downhill-only 移动器做重力检查（:2555-2564）；dozer 可穿己方建筑（dozerHack :2567-2574）。
- **动态附加代价**：盟军固定单位 +3×14 且 setBlockedByAlly（:2635-2643）；盟军移动 +3×14（:2617-2619）；**可爬矮崖（cliff 格高差 <10）+7×14=98**（:2621-2629）；pinched +10；块不可通行 +100×10；OBSTACLE +100×10（:2667-2673）；tunneling 非法格 +10×10（:2675-2679）。攻击搜索 costRemaining = 10×欧氏距离 − attackDistance/2（:2647-2655）。
- 搜索信息生命周期：`startPathfind`（PathfindCell.cpp:82-104）初始化；分配 info 计入 cellCount（喂帧预算）；结束 `cleanOpenAndClosedLists`（AP:1106-1139）释放回池。

### 3.6 路径构建与平滑
- `buildActualPath` → `prependCells`（AP:5307-5445）：沿 parent 链回溯生成 PathNode；同坐标不同层 = 层转换只改节点 layer（:5373-5381）；悬崖边界节点 `canOptimize=false`（:5384-5395）。
- `Path::optimize`（Path.cpp:260-383）：**拉绳法**——anchor 向最远 LOS 可达节点直连（isLinePassable Bresenham）；水平/垂直/±45° 折线直接放行（:321-361）；桥层切换限 3 步（ALLOWED_STEPS :283）。
- `optimizeGroundPath`（:388-506）：额外 jig-jog 消除（短于 ~2 格的中间点删除，:491-502）。

### 3.7 目标不可达 / goal seeking
- **`findClosestPath`（AP:4941-5288）**：主搜到 goal 后若 goal 不可作为目的地，继续搜并维护 closestCell：评分 = 到 goal 的格距² + costSoFar²·COST_TO_DISTANCE_FACTOR_SQR·pathCostMultiplier（:5170-5183）；剪枝：比当前最近点远 2×（距离平方 4×）且无分层路径/超 2000 格/已在 10 格内则跳过（:5186-5204）；最终改写 `rawTo` 为最近格中心（:5240-5241）。
- 起点卡死（validMovementPosition 失败或被敌占）→ `m_isTunneling=true` 放宽约束（:5031-5043）；tunneling 下 costRemaining=0 退化为 Dijkstra 式"找最近合法格"（:2684-2686）。
- `findClosestHierarchicalPath`（closestOK=true）：块级搜索失败时返回 closestCell 粗路径（AP:4328-4349）。
- `adjustDestination`（AP:1646-1732）：目标被占时逆时针方形螺旋（MAX 400 格）找空格；CustomSageEngine 修复：单人单编队保持精确落点不吸附格心（:1683-1692）。另有 `adjustToLandingDestination`（:1571-1639，禁 cliff/water）、`adjustTargetDestination`（:1753-1812，射程内落点）、`adjustToPossibleDestination`（:1839-1944，zone 等价螺旋找可达点）。
- `findAttackPath`（AP:6995-7352）：先直线试 10 步（:7007-7050），再以"射程圆"为启发搜可射击格，含 LOS 检查与载具倒退剥离（:7205-7261）。
- 其它路径 API：`patchPath`（既有路径补段）、`findSafePath`（远离排斥源）、`getAircraftPath`（航空直线 + 绕高楼）、`findGroundPath`（指定宽度地面路径，供放置/建造用）、`getMoveAwayFromPath`。

### 3.8 异步分帧（processPathfindQueue，AP:2180-2270）
- 请求侧 `queueForPath(id)`（AP:1951-1991）：512 环形队列、去重、满则丢（PerfStats::pathfindQueueFull）。
- 每逻辑帧：① zone 需重算时先 `calculateZones` 并**独占该帧直接 return**（:2197-2200）；② 刷新 m_logicalExtent（人类单位不可越出，AI 可越界，:2203-2213）；③ 循环 `ai->doPathfind(this)` 直到累计分配 cell ≥ 5000 或队列空（:2217-2245）——预算按"实际分配的 cell info 数"计，单个请求不可分割。
- `findPath` 等入口是 private，只能经 `doPathfind` 回调进入（AIPathfind.h:75-113）——分帧摊开的机制本体。

### 3.9 视线检测（与寻路共用网格）
- `isViewBlockedByObstacle` 转发 `isAttackViewBlockedByObstacle`（AP:5717-5736）。
- 后者 = `m_attackUsesLineOfSight` 开关 + KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT → LOS_TERRAIN（武器级，AP:5762-5791）→ Bresenham 障碍扫描 `attackBlockedByObstacleCallback`（AP:5666-5714；忽略自己/受害者/容器/slaver/透明建筑/受害者所在建筑边界）。
- **桥上攻击者 skipCount=3**（站桥/顶者可"看穿"3 格出桥，AP:5802-5812）。
- 航空绕高楼：`segmentIntersectsTallBuilding/circleClipsTallBuilding`（AP:5819-5929，KINDOF_AIRCRAFT_PATH_AROUND）。

---

## 4. 动态障碍

### 4.1 建筑类注册（classifyObjectFootprint，AP:446-533 → 535-797）
- 过滤：地雷/弹道/桥塔不注册；fenceWidth>0 且非 DEFENSIVE_WALL → `classifyFence`（AP:335-439，按朝向旋转的细长采样，halfsizeY=1，步长 cell/2）；仅 KINDOF_STRUCTURE 且非移动、非 small、贴地（ZH 例外：BLAST_CRATER 永久保留，AP:526-531）才进 `internal_classifyObjectFootprint`。
- **GEOMETRY_BOX（支持斜放建筑）**：朝向 cos/sin，从旋转后左上角以 `STEP_SIZE = cell×0.5` 双重步进采样，`(x+0.5)/10` 取整写格（:548-616）。
- **SPHERE/CYLINDER**：圆光栅化，中心距 ≤ (radius/10+0.4)² 判定（:619-689）。
- 写格 `setTypeAsObstacle`（PathfindCell.cpp:371-424，记 m_obstacleID / isFence / isTransparent=KINDOF_CAN_SEE_THROUGH；残骸状态变 CELL_RUBBLE）；移除后 IMPASSABLE 恢复 CLEAR（:713-723）。
- **pinch 检测**（:724-755）：受影响区域每个 CLEAR 格数 8 邻开放数，正交 <2 或总数 <4 → pinched；retail 模式直接转 IMPASSABLE（:757-768）。建筑外扩 1 圈相邻格也标 pinched（:770-796，防贴墙蹭角）。
- 非 retail：受影响格 zone 置 UNINITIALIZED（:599-606）+ `markZonesDirty` + `updateZonesForModify` 增量重算（:701）。

### 4.2 临时墙
`createAWallFromMyFootprint / removeWallFromMyFootprint`（AIPathfind.h:171-174）= `internal_classifyObjectFootprint(obj, true/false)`——把任意对象临时当墙写入（**期间对象不得移动**，jba 注释）。

### 4.3 IgnoreObstacle 机制（两级）
- **Pathfinder 级** `m_ignoreObstacleID`：`validMovementPosition`（AP:1145-1166）命中该障碍时视为可通行；`slowDoesPathExist`（AP:4577-4596）临时设置后还原。
- **单位级** `AIUpdateInterface::getIgnoredObstacleID`：checkDestination（AP:1219-1222）、checkForMovement（AP:1324-1327）、moveAllies 等处处尊重。
- 典型用途：走出自己所属建筑/机场、停靠、进容器、攻击目标自身（AIStates.cpp:2508）、JetAI 的生产机场（JetAIUpdate.cpp:360 等）。

### 4.4 移动单位动态占用
`updateGoal/updatePos`（AP:6091-6411）按 `getRadiusAndCenter`（AP:6060-6086，bounding circle 直径算 radius，奇数直径居中，MAX_RADIUS=2）在 (2r+1)² 格写 goal/pos 单位 ID；`removeGoal/removePos` 清除；步兵互穿由 `INFANTRY_MOVES_THROUGH_INFANTRY` 放行（AP:1354-1359）。RA3 小队（sameSquad，AP:1170-1181/1256-1259，`m_ra3Only` 门控）成员共享 goal 格不互卡。

---

## 5. 碰撞系统

### 5.1 几何表示（GeometryInfo，Geometry.h）
- `GeometryType`（:48-56）：`GEOMETRY_SPHERE`（majorRadius=半径）/ `GEOMETRY_CYLINDER`（半径+height）/ `GEOMETRY_BOX`（majorRadius=前向半长，minorRadius=侧向半长，height）。
- ⚠️ **枚举顺序不可改**：PartitionManager 的 `theCollideTestProcs` 3×3 函数表按枚举顺序裸索引（PartitionManager.cpp:935-946、:2016、:2055、:2094）。
- 字段 `m_type/m_isSmall/m_height/m_majorRadius/m_minorRadius`（:100-107），派生 m_boundingCircleRadius(2D)/m_boundingSphereRadius(3D)（Geometry.cpp:531）。
- `isSmall`：几何可放进单分区格，走 doSmallFill 快速路径（PartitionManager.cpp:2142-2145、doSmallFill :1904，半径钳到半格）。
- **RA3 多形状 `RA3Shape`**（Geometry.h:90-97）：一个物体多个形状，带位置偏移随朝向旋转（parseRA3Shape Geometry.cpp:89-107；getRA3Shape :110-118）。⚠️ `set/setMajorRadius/setMinorRadius` 会把 m_ra3Shapes 置空（:123）——动态改几何静默退化单形状。
- 其它：`isIntersectedByLineSegment`（:200，点到线段测试，武器射线用）、getMaxHeightAbove/BelowPosition（碰撞 z 区间）。

### 5.2 物理积分（PhysicsBehavior::update，PhysicsUpdate.cpp:655-1003）
- 顺序：applyGravitationalForces（:470）→ applyFrictionalForces（:483-533，地面按前向/侧向分解摩擦，motive 期间跳过前向摩擦；空中空气阻力 + YPR 阻尼）→ **显式欧拉** m_vel += m_accel（:692-694，速度 <0.001 清零）→ 位置积分（:718-720；BRAKING 不积分 XY）→ YPR 积分（:745-795，PitchRollYawFactor，重心偏移扶正）。
- 地面约束 getLayerHeight（:798）；RA3 附加：海面作船底/潜艇顶（:805-815）、OVER_WATER 浮建筑、舰载机停机坪高度（:816-835）。handleBounce（:537-587）。
- 落地伤害（:925-973）：v=sqrt(2gh) 反推，>MinFallSpeed 且坡度 tan≥3 → DAMAGE_FALLING/DEATH_SPLATTED；RA3 飞机免疫（:924）；落地对自身 `onCollide(nullptr,...)`（:934，"撞地"事件约定）。
- 帧末 m_accel 清零；`m_previousOverlap=m_currentOverlap` 滚动（:908-909）。
- **睡眠优化**（calcSleepTime :1006-1025）：速度/加速度全零、无 YPR、非 motive、贴地无 overlap → UPDATE_SLEEP_FOREVER；applyForce/applyMotiveForce 唤醒。RA3：applyMotiveForce（:423-448）防唤醒帧力翻倍；getForwardSpeed2D/3D 用点积投影修复对角线 sqrt(2) 超速（:1042-1063）。

### 5.3 碰撞检测流程（PartitionManager::update，PartitionManager.cpp:2815-2866）
检测**不在** PhysicsUpdate 内：
1. 物体移动/注册 → `PartitionData::makeDirty` 挂脏链表；每帧遍历脏对象 `updateCellsTouched`（:2106-2199）把几何光栅化到分区格（isSmall→doSmallFill；SPHERE/CYLINDER→doCircleFill[Precise]；BOX→doRectFill）。
2. 非静态（非 KINDOF_IMMOBILE）脏对象 `addPossibleCollisions`（:1950-1984）：同格其它 PartitionData 成对加入 PartitionContactList（哈希去重 5381 桶，:2459-2545）。
3. `processContactList`（:2576-2634）：每对先精确判定 `collidesWith`（:2025-2063）——先 z 区间相交（:2042-2046），再 3×3 theCollideTestProcs（球/柱/箱两两，XY 圆-圆/圆-矩/矩-矩 + z，实现 :333-742）；RA3 多形状 `ra3ShapesCollide`（:1990-2022）逐对形状测试。KINDOF_NO_COLLIDE 排除（:2030）。
4. 通过后**双向分发** `obj->onCollide(other)` / `other->onCollide(obj)`（法线翻转，:2605-2615）；双方重新 makeDirty（:2623-2632）。OBJECT_STATUS_NO_COLLISIONS 跳过。

`Object::onCollide`（Object.cpp:2622-2641）转发给对象的所有 CollideModule：PhysicsBehavior、SquishCollide、FireWeaponCollide/RA3FireWeaponCollide、CrateCollide、MinefieldBehavior、ToppleUpdate 等。

### 5.4 碰撞响应（PhysicsBehavior::onCollide，PhysicsUpdate.cpp:1269-1571）
前置过滤链：弹道自理（:1272-1277）→ 撞地转发容器（:1284）→ 互为容器跳过（:1296-1300）→ 双降落伞跳过（:1304）→ **ignoredObstacle/setIgnoreCollisionsWith 跳过（:1310-1347）**（步兵撞 DISABLED_UNMANNED 无人载具转驾驶员特例 :1316-1334）→ RA3 静态建筑不被推（:1354）→ 对方无 Physics 且非静态跳过（:1365-1373）→ checkForOverlapCollision 为真进踩踏分支（:1376-1382）→ **AI 对象交 `ai->processCollision` 决定是否施力**（:1388-1400；AI 单位通常"自己让路"而非被弹开）。

响应本体（**包围球/圆近似**，TODO 注明未支持非圆柱）：
- 动态对方：**弹簧斥力** `force = -min(overlap,5) * delta/dist`（:1557-1566）经 applyForce（F=ma，:323-364；motive 时只接受侧向分量 :335-342）下一帧推开。力只作用于自己（注释 :1263-1265 承认非对称，靠双方各调一次弥补）；allowCollideForce=false 不施力（:1445）。
- 静态对方：按 structureStiffness 以 −|v|·mass·stiffness 反弹（:1473-1484）后**直接清速度**（:1552-1555，防连帧弹跳的 cheat）；降落伞位置硬推 10% 半径（:1451-1467）；下落撞建筑：VehicleCrashesIntoBuildingWeapon + destroyObject（:1487-1518）。

### 5.5 压扁 crush（checkForOverlapCollision，PhysicsUpdate.cpp:1615-1946）
- 前提：自己在动（速度极小 false，:1618）；`canCrushOrSquish`（Object.cpp:1164-1241：crusherLevel > crushableLevel 且非盟友、非 DISABLED_UNMANNED）。
- 被压方被动重叠不弹开（:1640-1643）；crusher 首次 overlap 发 0 伤害 DAMAGE_CRUSH（仅 DamageFX，:1657-1667）。
- 压碎点判定：被压方前/中/后三压碎点（crushPointOffset=majorRadius/2，:1681-1686），crusher 前向射线到各点垂距取最近（:1574-1860），要求已越点（dot<0）且距离 <1.5×（:1863-1923）。RA3 15fps 补丁 crushPointPassed（:1600-1612）：本帧跨过压碎点也算命中，防大步长漏判。
- 命中：HUGE_DAMAGE_AMOUNT 的 DAMAGE_CRUSH/DEATH_CRUSHED（:1925-1941）+ RA3 SoundCrushing。BodyModule frontCrushed/backCrushed 分段压（:1672-1702）。
- `SquishCollide`（SquishCollide.cpp:66-141）：步兵侧冗余路径——对方 crusherLevel>0 且非盟友、缩小到半径 1.0 的几何验证真接触、对方向朝己（to·vel>0）→ DAMAGE_CRUSH 自杀（劫机者/TNT 豁免）。

### 5.6 与寻路的衔接
- `m_ignoreObstacleID` 同一忽略关系**同时**作用于：物理（PhysicsUpdate.cpp:1310-1342 不做响应）与寻路（AIUpdate.cpp:1798、:2063 传给 `pathfinder()->setIgnoreObstacleID()`）——"去停靠/进容器"不被目标自身卡住。
- `processCollision`（AIUpdate.cpp:1522+）：物理对 AI 单位不直接施力，内部按 blockedBy/isMoving 决定 return TRUE（允许弹开，如步兵 Panic）或 FALSE（AI 自行减速 m_curMaxBlockedSpeed、标记 m_isBlocked、等待路径）。**物理斥力是"推挤"表现，真正避障/堵车判定在 AI/locomotor 层。**

### 5.7 PartitionManager 其它角色
- **均匀 2D 格网**（非 quadtree）：m_cells 按 m_partitionCellSize 划分，CellAndObjectIntersection(COI) 双向链表；每对象 PartitionData 持 m_coiArray（calcMaxCoiForObject :2273）。
- 邻近查询：getClosestObjects（:3304+，4 种 DistCalcProc）、iterateObjectsInRange（:3702）、iteratePotentialCollisions（:3742）、大量 PartitionFilter*（:5039-5611，WouldCollide 过滤器 :5286 用 theCollideTestProcs）。
- **无统一 raycast API**：近似能力为 iterateCellsAlongLine（:4433）、isClearLineOfSightTerrain（:4601）、GeometryInfo::isIntersectedByLineSegment——武器命中走 Geometry 线段测试 + 分区候选。
- 附带承载 shroud/威胁/现金值（PartitionCell :1207-1244）。
- tryPosition/findPositionAround（:3814/:3992）找不碰撞空位（放置/下客）。

---

## 6. CustomSageEngine / 移植层魔改汇总（相对原版 Generals/ZH）

1. **PathfindOpenIndex**（PathfindCell.cpp:490-790）：retail 兼容 open 列表的块索引（≤64/块按 maxCost 跳块），RA3 大图 100-200ms/帧 → 块级，结果与零售逐位一致（保联机 CRC）。
2. **isLineChecked / s_lineStamp** 直线检查 memo（PathfindCell.h:127-132；AP:2441-2464）。
3. **ZoneRelabeler + flattenZonesFast**（PathfindZoneManager.cpp:29-150）：等价表合并 O(zones)/次 → 按值链表只访变化项（12 人图 30ms→约 5ms，CRC 相同）。
4. **sameSquad**（AP:1170-1181、:1256-1259，m_ra3Only 门控）：RA3/C&C3 步兵小队与成员共享 goal 格。
5. **反向插入排序**（PathfindCell.cpp:916-984 + PathfindCellList.cpp:31-37）：修复路径下长路径插入省 50-66%。
6. **PerfStats 全量埋点**（PP_FIND/PP_HIER/PP_CLOSEST/...、g_openListSteps 等）。
7. **retail 崩溃兜底**：s_useFixedPathfinding / s_forceCleanCells / forceCleanCells（AP:115-147；PathfindCell.cpp 多处 crash guard），崩溃点自动切修复路径。
8. **单人精确落点**（AP:1683-1692）等 TheSuperHackers bugfix。
9. **可爬崖语义**：分类阶段 cliff 外扩一圈（pinched→CLIFF，AP:911-943）；搜索阶段高差 <10 的 cliff 仅 +98 可通行（AP:2621-2629）；LOCOMOTORSURFACE_CLIFF 爬崖 locomotor + groundCliff zone 表；回溯时悬崖过渡节点禁平滑（AP:5384-5395）。
10. **CELL_WATER**：四角任一 underwater（AP:829-832），groundWater zone 表两栖；checkForLanding 禁水上降落（AP:1552-1558）。
11. **16 位高度采样**（WorldHeightMap）支持 RA3 高地形。
12. **RA3Shape 多形状几何** + ra3ShapesCollide。
13. classifyFence non-retail 路径修复 + zone 增量更新（AP:363-438）。

---

## 7. 已知弱点 / 改进切入点

### 寻路
1. **开启列表仍是 O(n) 插入链表**（即便有块索引）——修复路径下换二叉堆/桶排是最大性能点；retail 路径受 CRC 约束不能换语义。
2. **16 位 totalCost + 5·dx+5·dy 启发式**：可能溢出/次优；改动需评估 CRC 兼容。
3. **5 处重复 A* 主循环**：checkPathCost / findGroundPath / patchPath / getMoveAwayFromPath / findSafePath（AP:4797-4916、3518-3649、6908-6991、6666-6739、7417-7504）各自内联，重构可合并。
4. **zone 全量重算独占一帧**（AP:2197-2200）：大图每次建筑变化最多 300 帧后一次 hitch（ZoneRelabeler 已缓解）。
5. **cliff 分类粗采样**：classifyMapCell 只查左上角、water 查四角；悬崖阈值 9.8 硬编码（WorldHeightMap.cpp:70），RA3 高地形需重估。
6. CellType 整型被当位掩码用（`getType() & CELL_CLIFF`）。

### 碰撞
7. **响应用包围球近似与精确检测不一致**（onCollide :1411-1426）：精确相交后斥力按圆算，窄长 BOX 被过推。
8. **斥力单边施加**，依赖双方各调一次；单边 allowCollideForce=false 不对称。
9. 静态对方"清速度"cheat 高速瞬停（:1548-1555）。
10. **RA3Shape 与动态改几何互斥**（Geometry.cpp:123 静默退化单形状）。
11. **无统一 raycast API**；射线逻辑分散（Geometry 线段测试、iterateCellsAlongLine）。
12. **theCollideTestProcs 依赖枚举顺序裸索引**（PartitionManager.cpp:935 等 4 处），重构需同步 Geometry.h 顺序警告。

### 架构
13. **逻辑层穿透渲染对象**（W3DTerrainLogic → TheTerrainRenderObject、TerrainLogic::isUnderwater → TheTerrainVisual）——headless 逻辑/寻路重写需解耦。
14. 寻路用 getMaximumPathfindExtent（全边界最大），激活边界缩小后多余格子仍参与搜索。

---

*生成于项目调研（三个并行深度阅读任务：寻路 A* 本体 / 碰撞物理 / 地形网格），所有结论均附源文件行号可回查。*
