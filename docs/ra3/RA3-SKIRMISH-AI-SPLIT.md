# RA3 与 ZH 分离：遭遇战 AI（第 20 项）

承接 [后续计划](RA3-NEXT-STEPS.md) 第 20 项"`RA3AIPlayer` 继承 ZH `AIPlayer`"。
范围只有电脑玩家（遭遇战 AI）；单位的 AI、炮塔、状态机、寻路（第 21、22 项）不动。

证据来自红警 3 1.12（`ra3_1.12.game.i64` 的副本，Hex-Rays + 机器码，E1 + E2）。

## 一、原版的结构

`Player` 里有**两个并列的对象**，不是继承关系：

| 偏移 | 类 | 谁建 |
|---|---|---|
| `Player+0x8C` | `AIPlayer`（0x815790，160 字节，虚表 0xC5A048）或 `AISkirmishPlayer`（0x815F30，200 字节，虚表 0xC5A0C0） | `setPlayerType` 0x844850：每个电脑玩家都有 |
| `Player+0x90` | `SkirmishAI`（0x8D5650，2324 字节） | 同一函数，在前者之后：阵营有 AI 定义（0x890BB0）时才建 |

前者是引擎原有的类，虚函数顺序和 ZH 的 `AIPlayer` 几乎一样；后者是红警 3 自己的遭遇战 AI，也就是我们的 `RA3AIPlayer`。

### 事件转发给谁

| `Player` 的函数 | 地址 | `+0x8C` | `+0x90` |
|---|---|---|---|
| `update` | 0x859D50 | 先（虚表 +0x14） | 后（0x8CC130） |
| `onUnitCreated` | 0x84D460 | 先（+0x1C） | 后（0x890BF0） |
| `onStructureConstructionComplete` | 0x838AB0 | 是（+0x20） | 否 |
| `newMap` | 0x83B3C0 | 是（+0x18） | 否 |
| `isSkirmishAIPlayer` | 0x8388D0 | 是（+0x2C） | 否 |
| `getCurrentEnemy` | 0x838920 | 是（+0x30） | 否 |
| `getPlayerDifficulty` | 0x8389A0 | 是（字段 +0x3C） | 否 |
| `computeSuperweaponTarget` / `checkBridges` / `repairStructure` | 0x8388F0 / 0x8389C0 / 0x838A10 | 是 | 否 |
| `isSupplySourceSafe` / `isSupplySourceAttacked`（脚本条件 77 / 78） | 0x838A30 / 0x838A50 | 是 | 否 |

### 引擎的类在红警 3 里和 ZH 不同的地方

| 函数 | 地址 | 红警 3 | ZH |
|---|---|---|---|
| `update`（两个类） | 0x82FAF0 | 建基地、查就绪队伍、查排队队伍、造队伍、修桥 | 另有"升级和技能" |
| `AISkirmishPlayer::newMap` | 虚表 +0x18 = 0x5FF8A0 | 空函数（`retn`） | 取阵营建造表并建初始建筑 |
| `AIPlayer::newMap` | 0x806EB0 | 只走建造表：初始建筑建出来，其余重建次数 +1 | 还把工厂加进建造表、算基地中心 |
| `isSkirmishAI`（两个类） | 0x7A8B70 | 恒为 1 | `AIPlayer` 为 0 |
| `checkBridges`（两个类） | 0x707930 | 恒为 0 | `AISkirmishPlayer` 会找桥 |
| `findSupplyCenter` | 0x815C40 | 矿点模块 | 补给仓库模块 |

## 二、拆法

| 文件 | 内容 |
|---|---|
| `GameLogic/SkirmishAI.h`（新，中性） | 接口 `SkirmishAI`：`update`、`onUnitProduced`、`onStructureProduced`；以及建两个对象的入口。`Player` 和 `AI` 只认它 |
| `GameLogic/RA3EngineAIPlayer.h/.cpp`（新） | 引擎两个类的红警 3 版本，只放第一节列出的不同之处 |
| `RA3AIPlayer` | 改为直接实现 `SkirmishAI`，不再继承 `AIPlayer` |
| `AIPlayer.cpp` | 去掉红警的头文件和三处矿点 / 精炼厂判断，换成三个中性虚函数；ZH 的结果不变 |
| `AI.cpp` | "电脑玩家先于寻路第二批"（0x4F81F0）的判断和存令清理移到红警一侧 |
| `Player` | 两个指针：`m_ai`、`m_skirmishAI`，转发次序照上表 |

**开关** `GGC_RA3_ENGINE_AI_OLD`：不设 = 照上面的原版；=1 = 和拆分前相同（有 `SkirmishAI` 的玩家，引擎的类不做事；没有的走 ZH 的函数）。

## 三、没有改、记下来的差别

- **存档格式不变**：有 `SkirmishAI` 的玩家，那个位置仍然只存 `SkirmishAI`，所以引擎的类读档后回到初始状态。原版两个都存（`Player_xfer` 0x858110）。
- `onStructureProduced`：原版不通知 `SkirmishAI`，我们的重建系统靠它，保留。
- `AIPlayer` 构造：原版不碰"允许造兵"（0x815790 不写 `Player+0x104`），ZH 会先关掉。没有 `SkirmishAI` 的电脑仍照 ZH。
- 起义时刻沿用红警 3 的结论：手头没有它的 IDA 库，没有单独核对。C&C3、KW、CC4 不走新的类。
