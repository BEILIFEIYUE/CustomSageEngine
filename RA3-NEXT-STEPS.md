# 红警 3 与 ZH 分离：接下来的计划

截至阶段 14（2026-12-23）。编号沿用梳理表的 24 项；已完成部分的做法和证据见：
[阶段 9 全局配置](RA3-STAGE9-GLOBAL-SETTINGS-PLAN.md)、[阶段 10 对象模板](RA3-STAGE10-OBJECT-TEMPLATE.md)、[阶段 11 枚举](RA3-STAGE11-ENUMS.md)、[阶段 12 AI 与运行时类](RA3-STAGE12-AI-AND-RUNTIME.md)、[阶段 13 GameLogic](RA3-STAGE13-GAMELOGIC.md)、[阶段 14 其余共用文件](RA3-STAGE14-SHARED-FILES.md)。

## 一、总原则

1. **先把 RA3 代码从 ZH 完全剥离**：ZH 的类、枚举、数据表和源文件里最终不留 RA3 的字段、分支和命名。
2. **不考虑对其他 CC 游戏的影响**：C&C3、KW、CC4 不检查、不为它们留开关。起义时刻用红警 3 的代码，仍要检查。
3. **以原版行为为准**：先用 IDA 查清再改；RA3 的 CRC 只用来定位变化，变了要有证据并更新基线。
4. **ZH 录像的 CRC 不能变。**

## 二、进度

| 编号 | 内容 | 状态 |
| :-- | :-- | :-: |
| 1–6、9 | 全局配置 | 完成（阶段 9） |
| 10–13 | 对象模板 | 完成（阶段 10） |
| 14–17 | 共用枚举 | 完成（阶段 11） |
| 7、8、21–24 | 光标、音频、寻路、AI、运行时类、共用命名 | 完成（阶段 12） |
| 18、19 | 武器、物理、生产的继承 | 不再另拆，原因见阶段 12 第一节 |
| 20 | 遭遇战 AI | 完成（见 [RA3-SKIRMISH-AI-SPLIT.md](RA3-SKIRMISH-AI-SPLIT.md)） |
| 表外 | 第三节的共用文件 | 完成（阶段 13、14） |

## 三、表外的共用文件

梳理表没有列到的六批都已完成：`GameLogic` 在阶段 13，其余在阶段 14。共用文件里还剩 21 个文件、477 处红警 3 名字，都是模块登记、启动和命令行配置，清单见阶段 14 第一节，不再拆。

## 四、与原版的差距（查到、还没做）

- 没找到设置处的模型状态：`REACT_4`、`REACT_5`、`LOCOMOTOR_PANIC`、`FORMATION_PREVIEW`、`BUILD_PLACEMENT_HINT`、`WEAPONSLOTID_01…03`、`FROZEN`、`CHRONORIFT`（阶段 14 第二节）。
- 查过、不值得做的：阶段 12 第三节。
- 只影响 Mod（官方数据全是默认值）：视野高度加成、`FiringArc`、`UseCrushAttack`、`CrushKnockback`、`ProductionModifier`、每个单位自己的 `HasFiredRecentlyTime` 等，全表见阶段 10 第三节。

## 五、还缺的验证

- **红警 3 读档崩溃**（阶段 10 就有；存档暂不考虑，以后再修）：读档时地图物体没有先导入，读取失败后清场崩在 `Radar::deleteList`。重现：`-testSaveAtFrame 120` 存，`-loadsave test_frame120.sav` 读。修好后再试旧存档（`Player` 存档现在是 15 版，`GameLogic` 13 版）。
- 场景里原有的失败项：`yard_pay_steps` 11、`dep_unpack` 7、`vehcrush` 4、`yard_cancel` 4、`yard_two_queues` 3、`miner_t19` 2、`yard_soviet_resume` 2，`ai_combat_assign`、`batch1b3_parity`、`lookpowers`、`slots_mc_javelin`、`nugget_frames`、`irradiate_parentdie` 各 1。

## 六、每一批的门禁

| 检查 | 现在的基线 |
| :-- | :-- |
| ZH 回放（不能变） | test1 `9901:66226C94`、6v6 `17901:4B8580D9`、6v6m2 `18001:A3934DEF` |
| RA3 回放（变了要有证据） | ra3 `27001:E83ECD74`（阶段 13 更新）、ra3m3 `27001:72058402` |
| 界面 Lua | 66 / 0 |
| 场景 | 13 个快速场景，加与改动相关的专项和起义时刻场景，新旧两版对比 |
| 直接检查改动 | `build_seconds`（工期）、`model_conditions`（模型状态）、`fired_recently`（开火后被电脑看见）、`dot_ticks`（持续伤害）、`crush_status`（碾压限制）、`reaction_states`（动作状态） |
