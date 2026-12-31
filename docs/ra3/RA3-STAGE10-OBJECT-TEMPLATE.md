# 阶段 10：RA3 对象模板的数据来源（梳理表第 10–13 项）

> **状态：代码已完成。** 原则同阶段 9：RA3 从 ZH 剥离、兼容其他 CC 游戏、以原版行为为准（IDA）、ZH 录像 CRC 不变。

## 一、做法

| 项 | 以前 | 现在 |
| :-- | :-- | :-- |
| 10 造价、工期、视野、清雾、碾压等级、电力、运输格、可否升级 | 只在 ZH `ThingTemplate`，RA3 代码读 ZH 的字段 | 来源是 `RA3ObjectResourceInfo`、`RA3VisionInfo`、`RA3CrusherInfo`、`RA3GameObjectTemplate`；`RA3GameObjectTemplate::applyToEngine` 是唯一写进 `ThingTemplate` 的地方，供与 ZH 共用的代码读。RA3 文件里直接读这些模板值的地方改读 RA3 类 |
| 11 KindOf | 三份：ZH 位、RA3 位、“附加”位（导入器再列一次名字） | 导入器只给一份原名列表，`RA3GameObjectTemplate::setKindOf` 同时得出 RA3 位和附加位；`RA3KindOfExtra` 的导入字段、INI 行和重复名单删掉。完整的位只给 RA3 / 起义时刻：有代码按 RA3 的位号查询，同一位号在 C&C3 是别的 KindOf |
| 12 经验 | `RA3ExperienceTracker` 查不到等级时退回 ZH 的四级数组和模板上的两个副本 | 只用 `RA3ExperienceLevelStore`；两个副本字段删掉。ZH 数组仍写入，给 C&C3 / KW 的 ZH 经验代码和共用代码 |
| 13 几何 | 第一个形状在 ZH `GeometryInfo`，多形状列表挂在同一个 `GeometryInfo` 上 | 不改结构：这是同一份数据，不是两份。只改 `Shape` 的开关字段名（XSD 是 `Active`，以前查 `BActive`；官方数据没有关掉的形状） |

ZH 一侧新增的都是中性接口，没有 RA3 名字：`ThingTemplateBaseData`（`getBaseData` / `setBaseData`）和 `ThingTemplateExtension` 的 `takeBaseData`、`calcCostToBuild`、`calcTimeToBuild`。`Player` 上的三个中转函数 `scaleCostFactor`、`scaleTimeFactor`、`applyBuildSpeed` 删掉。
INI 里写的 `BuildCost`、`VisionRange` 等在读完后经 `takeBaseData` 进入 RA3 类。

## 二、按原版改的行为（`ra3_1.12.game`）

| 内容 | 原版 | 以前 | 依据 |
| :-- | :-- | :-- | :-- |
| 工期取整 | 每一步都截成整秒，最后才乘 15 帧。低电 5 秒 ÷ 0.3636 = 13 秒 = 195 帧 | 按帧截断，206 帧 | `7DF870`、`7E2E90` |
| 不产电也不耗电 | 当作电力充足，速率 1（75 帧） | 当作没有电，速率 0.3（249 帧） | `83B0C0` |
| 折扣让步的顺序 | 让步系数在电力之后 | 在电力之前 | `7DF870` |
| 电脑估价、估工期 | 没有生产建筑，不带协议折扣 | 带折扣 | `7DF7E0` 的各个 AI 调用处第三个参数是 0 |
| `UseObjectTemplateForCostDiscount` 的升级 | 升级自己的价钱，用该物体的折扣 | 返回了该物体的价钱 | `547140`；官方数据没有用到 |
| `MultipleFactory` | 公式里没有 | 走 ZH 公式（RA3 的值是 0，没有影响） | `7DF870` |

起义时刻用同一套公式，没有单独反汇编核对。C&C3、KW、CC4 仍用 `ThingTemplate` 的公式。

## 三、查到但没有做的

- 原版有读取处、但官方数据全是默认值的字段没有加：`VisionBonus*`（只有没被使用的 `Squad` 模板写了）、`VisionSide` / `VisionRear`、`FiringArc`、`UseCrushAttack`（默认真，唯一写假的也是 `Squad`）、`CrushKnockback`、`CrushZFactor`、`SlopeLimitIndex`、`CanPathThroughGates`、`BountyValue`、`ProductionTimeDelayScalar`、`ProductionModifier`。Mod 要用时再加。
- `ShroudClearingHeight`：两个建筑写了 500（默认 50），没有加，读取处没有找到。
- `HasFiredRecentlyTime`（默认 2 秒，`7183F0`）是真实差距：刚开过火的单位会被看见。属于隐形和侦测逻辑，不在本批。
- RA3 文件里的 `isKindOf(` 仍查 ZH 位。它由同一份名单按 `SageObjectImport` 的对应表得出，全部换成 RA3 位要逐处判断含义，留到枚举那一批（第 14–17 项）。

## 四、测试

- ZH 回放不变：test1 `9901:66226C94`、6v6 `17901:4B8580D9`、6v6m2 `18001:A3934DEF`。
- RA3 回放新基线：ra3 `27001:63D286CC`、ra3m3 `27001:72058402`。用同样的代码、只把造价和工期公式临时换回旧的，两个回放最后的值等于阶段 9 的基线（`B54D9C87`、`ABF1183A`）：变化只来自第二节。
- 快速场景 13 个、专项场景 46 个、起义时刻场景 4 个：新旧两版通过数相同；除 `ai_island` 外 CRC 相同（它跑电脑玩家 18000 帧，受第二节影响）。旧版就有的失败仍在：`yard_pay_steps` 11、`vehcrush` 4、`yard_cancel` 4、`yard_two_queues` 3、`miner_t19` 2、`yard_soviet_resume` 2，`ai_combat_assign`、`batch1b3_parity`、`lookpowers` 各 1。
- 新场景 `tools/ra3/scenarios/build_seconds.txt`：新版 7 项全过，旧版失败 2 项。
- 界面 Lua 自测 66 / 0。
- C&C3：两版都停在导入阶段（100 秒超时），导入日志相同，没有进到对局。KW、CC4 没有本机数据，没有测。
