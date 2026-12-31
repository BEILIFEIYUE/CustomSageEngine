# 阶段 14：其余共用文件，与原版的几处差距（2026-12-23）

接 [阶段 13](RA3-STAGE13-GAMELOGIC.md)。做完 [计划](RA3-NEXT-STEPS.md)第三节剩下的五批和第四节。先只搬代码，结果不变，再按 IDA 改行为。

从这一阶段起不再考虑对 C&C3、KW、CC4 的影响；起义时刻用的就是红警 3 的代码，仍在检查范围内。

## 一、搬出去的代码

ZH 的类只留默认什么都不做的虚函数或扩展对象，由 `create()` / `get()` 按 `m_ra3Only` 选红警 3 的那一个。

| 批次 | ZH 一侧 | 红警 3 一侧 |
| :-- | :-- | :-- |
| 物理 | `LogicPhysics.cpp/.h` 删除；`Locomotor`、`PhysicsUpdate`、`SquishCollide` 回到上游写法 | `RA3CrushRules`、`RA3PhysicsBehavior`、`RA3Locomotor` |
| 命令 | `CommandXlatExtension.h` | `RA3CommandXlat.cpp`、`RA3GameLogicDispatch.cpp`、`RA3PickAndPlayInfo.h` |
| 界面、镜头 | `InGameUIExtension.h`、`W3DView::create()` | `RA3InGameUI`、`RA3View` |
| 管理类 | `create()` 工厂、`GeometryExtension` | `RA3ActionManager`、`RA3BuildAssistant`、`RA3PartitionManager` |
| 其余逻辑 | `GameLogicExtension` 新增的钩子；`JetAIUpdate` 回到上游写法；`ElimVictoryConditions.h` | `RA3GameLogicRules.cpp`、`RA3VictoryConditions.cpp`、`SageWeaponEffects.cpp` |
| 绘制 | `W3DWorldExtension.h`、`ClientGhostSnapshot` | `RA3World.cpp`、`SageScorch.cpp` |

### 剩下的红警 3 名字

共用文件里的红警 3 名字从约 2000 处减到 477 处，分布在 21 个文件，都是登记和启动配置，不再拆：

- 模块登记：`ModuleFactory.cpp`（198）、`W3DModuleFactory.cpp`（9）。
- 启动、命令行、自测：`GameEngine.cpp`（65）、`CommandLine.cpp`（59）、`TestSkirmish.cpp`（52）。
- 选项、消息编号、统计：`GlobalData`（26）、`MessageStream`（34）、`PerfStats`（17）、`GameLOD.cpp`（3）。
- 零星：`BIGFileSystem`、`WeaponEffect.h`、`FFmpegVideoPlayer`、`W3DDisplay`、`Win32Mouse`、`registry`、`AI.cpp`（选寻路类）、`ControlBar.cpp`、`FramePacer`，各 1–3 处。

重数：`#include` 不算，注释不算，`m_ra3Only` 不算。

## 二、按原版改的行为

| 内容 | 原版（1.12） | 以前 | 换回旧行为 |
| :-- | :-- | :-- | :-- |
| 碾压的状态限制 | `7A34E0`、`716770`：克隆体不能碾；被附着的、自己钩住的不能被碾 | 没有这些限制 | `CSE_RA3_CRUSH_STATUS_OLD=1` |
| 碾压致死 | `7A34E0`、`78E220`：等碾压延时到了才死 | 接触时又立即杀一次 | `CSE_RA3_SQUISH_TWICE_OLD=1` |
| 百合子念力的动作 | `7CD840`：步兵 `REACT_1`、建筑 `REACT_3`、其余 `REACT_2`，保持到抓下一个；坠机的不设 | 不设，三种动作都不出现 | `CSE_RA3_REACTION_STATES_OLD=1` |
| 附着的动作 | `73B690` 设 `ATTACHED`，`7A9BE0` 清 | 只设数据里写的状态，爆裂机器人没有抱住的动作 | 同上 |
| 受击的动作 | `72C4F0` 设 `HIT_REACTION` 和 `HIT_LEVEL_1…3`，`703EC0` 清 | 只有转身，没有动作 | 同上 |
| 镜头锁定的高度 | `5EB7D0`：眼睛在目标上方 `CameraLockHeightDelta`（350） | 保持原来的高度（550） | `CSE_RA3_CAMERA_OLD=1`（连同其他镜头改动） |
| 镜头拴住时的跟随 | `5EB7D0`：每帧走剩余路程的 `CameraEaseFactor`（0.2） | 0.5 | 同上 |

镜头锁定只有地图脚本用到（`CAMERA_FOLLOW_NAMED`、`PLAYER_CAMERA_TETHER_NAMED` 等）。

### 查过、没有做的

- `ScrollPitchMultiplier`：`5C3000` 用它算出一个值，但没找到读这个值的地方，照它做也没有效果。
- `REACT_4`、`REACT_5`、`LOCOMOTOR_PANIC`、`FORMATION_PREVIEW`、`BUILD_PLACEMENT_HINT`、`WEAPONSLOTID_01…03`、`FROZEN`、`CHRONORIFT`：在反编译里按编号、按位、按掩码都没找到设置处。这不等于原版一定没有，间接设置搜不到。冰冻的外观另有来源：属性修正器的 `ShaderOverride_ObjectsFrozen`。

## 三、检查

最终版本与搬代码之前逐批对比：

| 检查 | 结果 |
| :-- | :-- |
| ZH 回放三份 | CRC 全部不变 |
| RA3 回放两份 | CRC 不变（ra3 `27001:E83ECD74`、ra3m3 `27001:72058402`） |
| 界面 Lua | 66 / 0 |
| 标准场景 60 个（含起义时刻 4 个） | 只有 `ai_combat_assign` 的 CRC 从第 2600 帧起不同，来自碾压致死那一条：停着的车和售货车改为延时后才死。通过数不变 |
| 飞机、附着、受击等专项 41 个 | 通过数和 CRC 都不变，原有的失败项仍在 |
| 新场景 `reaction_states` | 14 / 0；改动前的版本 8 / 6 |
| 镜头锁定（窗口运行） | 眼高 560 = 目标 210 + 350；旧开关下 760 |
| 画面（窗口截图） | 红警 3 六张只有水面和云影的动画时刻不同；将军开局两张看不出差别 |

没有查的：战役地图里脚本锁定镜头的实际画面；与原版游戏并排对照动作；将军的水面画面。

新增场景：`crush_status`（碾压的状态限制）、`reaction_states`（三组动作状态）。场景命令新增 `camera follow <单位>`、`camera tether <单位> <松紧>`、`camera free`，`camera where` 多打印一行眼睛的位置。
