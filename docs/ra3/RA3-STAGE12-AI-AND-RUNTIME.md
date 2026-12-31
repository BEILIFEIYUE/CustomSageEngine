# 阶段 12：AI、寻路与运行时类（2026-12-23）

接 [阶段 11](RA3-STAGE11-ENUMS.md)。做的是 24 项里的 7、8、21–24。前半只搬代码，后半按原版补行为。

## 一、做法

- ZH 的类恢复成没有红警 3 分支的样子，只留中性的虚函数。
- 红警 3 的完整代码在派生类里，由 `X::create()` 按游戏建哪一种。条件是 `m_ra3Only`，所以 C&C3 / KW / CC4 走的仍是和以前相同的代码。
- 取用：`RA3X::of(…)` 或 `RA3X::get()`，不是红警 3 时为空。

| 编号 | ZH 一侧 | 新的一侧 |
| :-: | :-- | :-- |
| 22 | `TurretAI` | `RA3TurretAI`、`RA3TurretAIData` |
| 22 | `AIUpdateInterface` | `RA3AIUpdateInterface`（命令、寻路请求、选目标在 `RA3AIUpdateOrders.cpp`） |
| 22 | `AIStates.cpp` | `SageAIStates.cpp`：同一批状态类，函数名加 `Sage`，C&C3 也用 |
| 21 | `Pathfinder`、`Path` | `RA3Pathfinder`、`RA3Path` |
| 23 | `Player`、`Money`、`Energy` | `RA3Player`（钱的零头、断电者名单也在这里） |
| 23 | `Eva`、`W3DRadar`、`W3DRoadBuffer`、`Bridge` | `RA3Eva`、`RA3Radar`、`RA3RoadBuffer`、`RA3Bridge` |
| 23 | `Scripts` | 没有拆：那几个字段是后期 SAGE 地图的通用格式，改成中性名字（`m_symbolName`、`m_isEnabled` 等） |
| 7 | `Mouse::MouseCursor` | `RA3MouseCursors.h`：30 个光标接在 ZH 的后面，由 `Mouse::addGameCursors` 登记 |
| 8 | 音频 INI 文字 | `SageAudioEventImport`：资产直接填进 `AudioEventInfo` |
| 24 | `RA3FXList`、`RA3AttributeModifierPool`、`RA3ChronoSpecialPower` | 改名 `Sage…` |

18、19、20（红警 3 的武器、物理、生产、电脑玩家继承 ZH 类）：`Weapon`、`WeaponSet`、`AIPlayer.h` 里已经没有红警 3 的代码，继承本身就是上面的做法，不再另拆。`AIPlayer.cpp` 还剩少量，见第四节。

## 二、按原版改的行为

| 内容 | 原版 | 我们 |
| :-- | :-- | :-- |
| 刚开过火的隐身单位 | `7185B0`、`7AC770`、`719810`、`79E0B0`：看的玩家 `+44 == 1`（电脑）且 `7183F0`（2 秒内开过火）时看得见。**真人玩家看不见**，以前文档写错了 | `RA3Player::seesStealthed`；`CSE_RA3_FIRED_RECENTLY_OLD=1` 关闭。2 秒是固定值，没有读每个单位的 `HasFiredRecentlyTime`（官方数据没人改） |
| `WALKING` | `777DC0` | 以前算好了没写到模型上，现在写上 |
| `CAPTURING` | `801BB0` / `801C30`：工程师占领期间 | 照做 |
| 起义时刻的 `GrantFX` | `862A80` → `848240` → `71D580` → `6FE050`：在“技能需要这个科技”的物体上播放，不看单位类型 | 去掉按 `COMMANDO` 的判断 |
| 起义时刻的造价、工期 | `6D46C0`、`6D4750`：与 RA3 1.12 的 `7DF7E0`、`7DF870` 相同 | 不用改 |

第 8 项顺带修好两个旧错误：音效名单长的事件在 INI 一行里被截断（`Impact_BulletVsGeneric` 127 个只剩 60 个，共 3 个事件）；多重音效的权重因 `=` 被拆开，全变成 1000（2 个事件受影响）。

## 三、查过、没有做的

- `HARVEST_ACTION`：唯一用到它的动画与待机相同。`CAPTURE_0…100`、`COLLAPSING`：只有官方没启用的占领点等内容用到。`PARACHUTE_LAND`：数据里没有。`PREPARING`：只用于一处群体音效。
- `CaptureSpecialAbilityUpdate`：我们没有准备时间（数据里 10 秒），同属没启用的占领点。
- 镜头：`DefaultScrollSpeedScalar` 官方值是 1，没有作用。`CameraEaseFactor`、`CameraLockHeightDelta`（`5EB7D0`，镜头锁定跟随）和 `ScrollPitchMultiplier`（`5C3000`，读取处没找到）要对着原版画面调。`CameraTerrainSampleRadiusForHeight` 是 1 个单位，影响极小。

## 四、表外还剩的红警 3 代码

逐个文件数过：88 个共用文件里还有约 2000 处。 数的是名字出现次数，不含注释和共用开关 `m_ra3Only`。最多的几个：

| 文件 | 处 |
| :-- | :-: |
| `GameLogic.cpp` | 257 |
| `ModuleFactory.cpp`（登记表） | 198 |
| `LogicPhysics.cpp` | 149 |
| `CommandXlat.cpp` | 145 |
| `InGameUI.cpp` | 109 |
| `WeaponEffect.cpp` | 68 |

这些不在原来的 24 项里，列为下一批，见 [RA3-NEXT-STEPS.md](RA3-NEXT-STEPS.md)。

`ModuleFactory.cpp`、`W3DModuleFactory.cpp` 是模块登记表，本来就要列出所有模块。

## 五、测试

- 分六批做，每批都跑全套：ZH 三个回放（`66226C94`、`4B8580D9`、`A3934DEF`）、RA3 两个（`63D286CC`、`72058402`）、界面 Lua 66 / 0、约 60 个场景（含起义时刻 4 个），与阶段 10 的程序对比，全部相同。补行为之后也没有变：正常对局里很少遇到“2 秒内开过火又已重新隐身”。
- 新场景 `tools/ra3/scenarios/fired_recently.txt`：直接造出这种情况，开关两边各 4 项全过。
- 音频新旧两条路径逐条对比：RA3 5334 条、起义时刻 5633 条一致，各有 5 条不同，都是第二节说的旧错误。对比代码已删。
- 开窗口新旧对照：道路、地形、雷达、界面看不出差别。
- 没有做：`CAPTURING`、`WALKING`、`GrantFX` 的画面；ZH 自己的画面（雷达、道路、光标）；C&C3、KW、CC4 的对局；局域网联机。
- 发现一个老问题：红警 3 **读档会崩溃**，阶段 10 的程序也一样。读档时地图物体没有先导入（136 种里 135 种找不到），失败后清场时崩在 `Radar::deleteList`。因此旧存档的兼容没法实测。
