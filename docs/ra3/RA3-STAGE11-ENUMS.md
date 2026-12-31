# 阶段 11：共用枚举里的 RA3 条目（梳理表第 14–17 项）

> **状态：代码已完成。** 原则同阶段 9、10：RA3 从 ZH 剥离、兼容其他 CC 游戏、以原版行为为准（IDA）、ZH 录像 CRC 不变。

## 一、做法

后来的游戏加进 ZH 枚举的条目全部移到一个中性文件 `EngineCore/GameEngine/Include/Common/SageEngineEnums.h`。每个枚举一份名单，枚举条目和名字表都由它展开，两边不会再对不上。ZH 的头文件里只剩一行 `SAGE_…(…)`。

| 项 | 枚举 | 名单 | 说明 |
| :-- | :-- | :-- | :-- |
| 14 | `ModelConditionFlagType` | `SAGE_MODEL_CONDITIONS` | 原有 116 个，加上 RA3 / 起义时刻 XSD 里其余的 249 个 |
| 15 | `ObjectStatusTypes` | 无 | ZH 枚举里本来就没有 RA3 条目，见第二节 |
| 16 | `DamageType`、`DeathType` | `SAGE_DAMAGE_TYPES`、`SAGE_DEATH_TYPES` | 26 个和 11 个；`DAMAGE_RA3_X` 改名 `DAMAGE_X` |
| 17 | `WeaponSetType`、`WhichTurretType`、`LocomotorSetType`、`TurretStateType` | `SAGE_WEAPONSETS`、`SAGE_TURRETS`、`SAGE_LOCOMOTOR_SETS`、`SAGE_TURRETAI_STATES` | 13、7、3、5 个；枚举名里的 `RA3_` 去掉；武器组标志存进存档的名字仍是 `RA3_STATUS_1` 等，旧存档不受影响 |
| — | `KindOfType` | `SAGE_KINDOFS` | 7 个，C&C3 和 RA3 共用 |

已有条目的数值和次序都没有变。名单只能在末尾加：伤害、死亡、炮塔类型在存档里按数值保存。

C&C3 / KW / CC4 独有的模型状态没有补进来：引擎有的不变，其余和以前一样按“没有”处理。全部补上会让每个物体的状态位再多一倍，而这些游戏没有代码会设置它们。

## 二、物体状态（第 15 项）

RA3 的 224 个状态仍在 `RA3WeaponStatuses`，与 ZH 同名的 28 个要两边同步。以前各模块各写一遍同步代码，其中 `RA3MovementSpecialPower` 和 `RA3LureObjectsUpdate` 漏了“引擎自己管理的状态不要改”这条限制。现在统一成 `RA3WeaponStatuses::setByData` 和 `has`。脚本的 `setStatus` 有自己的特殊处理，没有动。

## 三、按原版补上的行为（`ra3_1.12.game`）

以前引擎不认识的状态，用到它的模型和动画状态会被整条丢掉。名字补齐后，数据自己设置的状态（属性修正、武器效果等）直接可用。下面五个由原版代码设置，已照做：

| 状态 | 原版 | 作用 |
| :-- | :-- | :-- |
| `COMING_OUT_OF_FACTORY` | `7BB46A`：每个新单位出厂起 1 秒 | 出厂动作 |
| `DYING_WASMOVING` | `79ECB0`：死亡时正在移动 | 奔跑中倒地 |
| `PARALYZED` | `7AE860` / `745A50`：随禁用类型 `USER_PARALYZED` | 麻痹动作 |
| `UNDERPOWERED` | `841E40`：低电停机的建筑 | 停机外观 |
| `INSIDE_GARRISON` | `802AD0` / `802B20`：进驻期间 | 驻军姿势 |

`INSIDE_GARRISON` 是替代做法：按状态 61 判断，不是按进驻的 AI 状态。

## 四、永远不成立的 KindOf 判断

RA3 文件里有 657 处 `isKindOf(KINDOF_…)`，601 处查的是两边同名的 KindOf。它们由同一份数据得出，结果相同，所以没有替换。其余查的是 RA3 没有的名字，改了确定有误的四处：

- 战后统计的单位数漏掉舰船：查 `BOAT`，RA3 叫 `SHIP`。
- 界面接口的 `ship` 字段恒为假：同上（两处）。
- 合作战役电脑找不到战车工厂：查 `FS_WARFACTORY`，RA3 叫 `FS_WAR_FACTORY`（以前靠建筑名兜底）。
- 百合子得到技能时的特效从不播放：查 `HERO`，改为 `COMMANDO`。只按数据判断（九个这样的协议都是百合子的），没有用 IDA 核对。

## 五、查到但没有做的

原版代码会设置、官方数据也用到，但设置处较复杂，留待以后：`CAPTURING` 和 `CAPTURE_0…100`（`801BB0`、`709A50`）、`PREPARING`（`74052C`、`7BB5F9`）、`COLLAPSING`（`7523E0`）、`HARVEST_ACTION`（`805E10`）、`WALKING`（`777DC0`）。
设置处没有找到的：`HIT_REACTION`、`REACT_1…5`、`ATTACHED`、`LOCOMOTOR_PANIC`、`FORMATION_PREVIEW`、`BUILD_PLACEMENT_HINT`、`WEAPONSLOTID_01…03`、`FROZEN`、`CHRONORIFT`。

武器槽的 `RA3_SLOT4…12` 和 `RA3_WEAPONSLOT_COUNT` 还在 `GameType.h`，归第 18 项（武器类）一起处理。

## 六、测试

- 只搬枚举的版本：ZH 三个、RA3 两个回放都与阶段 10 相同。
- 最终版本：ZH 不变（`66226C94`、`4B8580D9`、`A3934DEF`）；RA3 也与阶段 10 相同（ra3 `63D286CC`、ra3m3 `72058402`），新加的状态只影响画面。界面 Lua 自测 66 / 0。最后恢复存档名字后，重跑了 test1、两个 RA3 回放和 6 个用到武器组标志的场景，结果不变。
- 场景 40 个，新旧两版通过数和逻辑 CRC 全部相同（`dep_unpack` 7 项、`slots_mc_javelin` 1 项失败，旧版也一样）。起义时刻 4 个场景也相同。
- 新场景 `tools/ra3/scenarios/model_conditions.txt`：13 项全过，直接检查上面五个状态。场景命令新增 `drawcondition` / `nodrawcondition`。
- 日志“引擎没有此模型状态”在这些场景里从 13 种降到 0。
- 没有做：开窗口看画面；C&C3、KW、CC4 的对局（C&C3 停在导入阶段，另两个没有数据）；旧存档的读取。
