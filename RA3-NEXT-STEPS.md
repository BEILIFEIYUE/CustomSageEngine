# RA3 与 ZH 分离：后续计划

截至阶段 11（2026-12-23）。编号沿用梳理表的 24 项；已完成部分的做法和证据见：
[阶段 9 全局配置](RA3-STAGE9-GLOBAL-SETTINGS-PLAN.md)、[阶段 10 对象模板](RA3-STAGE10-OBJECT-TEMPLATE.md)、[阶段 11 枚举](RA3-STAGE11-ENUMS.md)。

## 一、总原则

1. **先把 RA3 代码从 ZH 完全剥离**：ZH 的类、枚举、数据表和源文件里最终不留 RA3 的字段、分支和命名。
2. **同时兼容其他 CC 游戏**：起义时刻、C&C3、KW、CC4 的现有功能不能失效；几个游戏共用的代码用中性的 `Sage*` 名字。
3. **以原版行为为准**：先用 IDA 查清再改；RA3 的 CRC 只用来定位变化，变了要有证据并更新基线。
4. **ZH 录像的 CRC 不能变。**

## 二、进度

| 编号 | 内容 | 状态 |
| :-- | :-- | :-: |
| 1–6、9 | 全局配置 | 完成（阶段 9） |
| 10–13 | 对象模板 | 完成（阶段 10） |
| 14–17 | 共用枚举 | 完成（阶段 11） |
| 21、22 | 寻路与 AI | **下一批** |
| 20 | 遭遇战 AI | 完成（见 [RA3-SKIRMISH-AI-SPLIT.md](RA3-SKIRMISH-AI-SPLIT.md)） |
| 7、8、18、19、23、24 | 其余各项 | 可穿插 |

## 三、主线：21、22（风险最大，先拆小的）

“处”是文件里含 `RA3` 的行数，只反映规模。

| 顺序 | 内容 | 规模 | 做法 |
| :-: | :-- | :-: | :-- |
| 1 | `TurretAI`（22） | 源文件约 450 处 | 炮塔分配、忙碌状态、瞄准规则移到 RA3 自己的炮塔类，ZH 只留中性接口 |
| 2 | `AIStates`（22） | 约 360 处 | RA3 状态移到 `RA3FsmTable` / `RA3StateMachine` |
| 3 | `AIUpdate.cpp`（22） | 约 290 处 | 移到 `RA3AIUpdateInterface` |
| 4 | `AIPathfind`、`Path`（21） | `AIPathfind.cpp` 约 2370 处 | 先列出规则 2 / 3 / 4 各自的分支，再把 RA3 寻路抽成独立类；每次只搬一组函数 |

每一步都分两次做：先只搬代码（全部 CRC 必须不变），再按 IDA 改行为。

## 四、可穿插的项目

| 编号 | 内容 | 优先级 |
| :-: | :-- | :-: |
| 23 | `Player`、`Eva`、`Money`、`Energy`、`Scripts`、`W3DRadar`、`W3DRoadBuffer`、`TerrainLogic` 里的 RA3 字段 | 中 |
| 18 | `RA3Weapon*` 继承 ZH 武器类、共用武器仓库；连同 `GameType.h` 里的 `RA3_SLOT4…12`、`RA3_WEAPONSLOT_COUNT` | 中 |
| 8 | 音频资产不再转成 ZH 音频 INI | 中 |
| 19 | `RA3AIUpdateInterface`、`RA3PhysicsBehavior`、`RA3ProductionEntry` 仍带 ZH 基类字段（`RA3AIUpdateInterface` 宜在 22 之后做） | 中 |
| 7 | `Mouse` / `MouseCursor`：ZH 光标枚举多出约 30 项，可照阶段 11 的名单做法 | 低 |
| 24 | C&C3 依赖 RA3 类（`RA3FXList`、`RA3AttributeModifierPool`、`RA3ChronoSpecialPower`）：改成中性名字 | 低 |

## 五、与原版的差距（查到、还没做）

**逻辑**
- `HasFiredRecentlyTime`（`7183F0`）：刚开过火的隐形单位应暴露约 2 秒。
- 百合子技能特效的对象过滤（现按 `COMMANDO` 判断）：没有用 IDA 核对。
- 起义时刻的造价、工期公式沿用 RA3 1.12 的，没有单独反汇编核对。

**画面**
- 已知设置处的模型状态：`CAPTURING` 和 `CAPTURE_0…100`（`801BB0`、`709A50`）、`PREPARING`（`74052C`、`7BB5F9`）、`COLLAPSING`（`7523E0`）、`HARVEST_ACTION`（`805E10`）、`WALKING`（`777DC0`）；落地状态 `ParachuteLandTime`（`7EE000`）。
- 还要找设置处的：`HIT_REACTION`、`REACT_1…5`、`ATTACHED`、`LOCOMOTOR_PANIC`、`FORMATION_PREVIEW`、`BUILD_PLACEMENT_HINT`、`WEAPONSLOTID_01…03`、`FROZEN`、`CHRONORIFT`。
- 镜头：`CameraEaseFactor`、`CameraLockHeightDelta`、`ScrollPitchMultiplier`、`CameraTerrainSampleRadiusForHeight`、`DefaultScrollSpeedScalar`。

**只影响 Mod**（官方数据全是默认值）：视野高度加成、`FiringArc`、`UseCrushAttack`、`CrushKnockback`、`ProductionModifier` 等，全表见阶段 10 第三节。

## 六、还缺的验证

- 开窗口看阶段 11 的五个模型状态：出厂、移动中死亡、麻痹、低电停机、进驻。
- 用旧的 RA3 存档试读一次。
- C&C3 对局：现在停在导入阶段（改动前就有），要先查这个问题。
- KW、CC4：本机没有数据。
- 场景里原有的失败项：`yard_pay_steps` 11、`dep_unpack` 7、`vehcrush` 4、`yard_cancel` 4、`yard_two_queues` 3、`miner_t19` 2、`yard_soviet_resume` 2，`ai_combat_assign`、`batch1b3_parity`、`lookpowers`、`slots_mc_javelin` 各 1。

## 七、每一批的门禁

| 检查 | 现在的基线 |
| :-- | :-- |
| ZH 回放（不能变） | test1 `9901:66226C94`、6v6 `17901:4B8580D9`、6v6m2 `18001:A3934DEF` |
| RA3 回放（变了要有证据） | ra3 `27001:63D286CC`、ra3m3 `27001:72058402` |
| 界面 Lua | 66 / 0 |
| 场景 | 13 个快速场景，加与改动相关的专项和起义时刻场景，新旧两版对比 |
| 直接检查改动 | `build_seconds`（工期）、`model_conditions`（模型状态） |
