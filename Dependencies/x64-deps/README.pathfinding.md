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

（暂无）
