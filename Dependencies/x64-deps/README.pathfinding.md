# 第三方源码：RVO2 和 Recast/Detour（新寻路用）

这两份源码原来是没有登记的子模块（只有提交号，没有 `.gitmodules`），别人克隆 `main` 后是空目录，编译不了。2026-10-31 改成直接放进仓库，只留编译用到的文件，内容和上游完全相同，没有改动。

| 目录 | 上游 | 提交 | 许可证 | 留下的文件 |
|---|---|---|---|---|
| `rvo2/` | https://github.com/snape/RVO2 | `6b4eb00a93a9f3abf723235ff006d6aad3e2f212` | Apache-2.0（`rvo2/LICENSE`） | `src/*.cc`、`src/*.h` |
| `recast/` | https://github.com/recastnavigation/recastnavigation | `9f4ce64458dfae86e1239c525ddc219c4e9e06f1` | zlib（`recast/License.txt`） | `Recast/Include`、`Recast/Source`、`Detour/Include`、`Detour/Source` |

- 编译设置在 `xmake/targets.lua`（`RVO_STATIC_DEFINE`、`DT_POLYREF64=0`）。
- 游戏代码用到的头文件：`RVO.h`、`DetourNavMesh.h`、`DetourNavMeshBuilder.h`、`DetourNavMeshQuery.h`。Recast（建图）现在没被调用，留着是因为 `targets.lua` 编译了它，以后建图可能要用。
- **以后要改这些源码**（规则里允许对 RVO2 做小改动：受控方承担全部避让、动态障碍）：改动写在这个文件的下面，每条写清楚改了哪个函数、为什么、从哪个规则版本起生效。升级上游时先对照这份清单。

## 本地改动

| 日期 | 文件 | 改了什么 | 为什么 | 规则版本 |
|---|---|---|---|---|
| 10-31 | `rvo2/src/RVOSimulator.h/.cc`、`Agent.h/.cc` | `doStep` 的逐个求解可以交给外面给的并行函数（`setParallelFor`）；新增"不活动"的单位（`setAgentActive`）：只当邻居，不求新速度，保留原速度；去掉 OpenMP 的 `#pragma` | 5000 个单位时避让每帧约 14 ms：用户决定避让可以多线程；没在走的单位的解从来不用。每个单位只读步前的状态、只写自己的新速度，结果和线程数、分法无关 | 新寻路（还不在规则版本里） |
| 11-01 | `rvo2/src/RVOSimulator.h/.cc`、`Agent.h/.cc` | 新增每个单位可以忽略一个别的单位（`setAgentIgnore`）：`insertAgentNeighbor` 不把它算作邻居 | 单位要上的运输船、要停靠的建筑、要打的目标不该被它当成要绕开的邻居（红警 3 普查：动员兵绕着要上的牛蛙走） | 规则版本 3（红警 3） |
