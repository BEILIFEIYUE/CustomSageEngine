# 起义时刻（RAU）地图脚本：归类、实现和待办

范围：只做起义时刻独有的部分。红警 3 也有的脚本只评估、只记录，没有改。地址都是 `ra3ep1_1.0.game` 的。

- 起义时刻比红警 3 多 4 个条件（156–159）和 28 个动作名（573–604，其中 598–602 共用一个名字）。两边都有的脚本编号和参数相同（条件表 0x571760，动作表 0x5619F0）。
- 代码：`RAUScriptTables.inl`、`RAUScriptConds.inl`、`RAUScriptOps.inl`、`RAUScriptEvents.inl`，只在起义时刻的数据下生效。
- 关掉：`GGC_RAU_SCRIPTS_OLD=1`。
- 检查：场景 `rau_script_actions`、`rau_script_events`；窗口测试 `-ra3ui tests/challenge/one`（`CAMPAIGN_MISSION` 1–50）和 `tests/campaign/rau_one`（1–13）。

## 1. 指挥官挑战 50 关

“挑战条件”指用了 GAME_TYPE_IS_COMMANDERS_CHALLENGE。以前引擎不认识它，这些关卡的专用脚本从来没有运行过。

| 关卡 | 地图 | 脚本数 | 挑战条件 | 其他起义时刻独有的脚本 | 缺的共有脚本 |
|---|---|---|---|---|---|
| 01 死期 | map_cc_2_feasel4_ep1 | 21 | 是 | FOR_EACH_TEAM_MEMBER_EXECUTE_SCRIPT | — |
| 02 血戰 | map_cc_4_feasel5_ep1 | 11 | 是 | — | — |
| 03 濱海殺戮 | map_mp_4_feasel2_ep1 | 8 | 是 | — | — |
| 04 火炮四射 | map_mp_4_feasel4_ep1 | 2 | 是 | — | — |
| 05 可惡的蒙古人 | map_mp_2_feasel5_ep1 | 31 | 是 | FOR_EACH_TEAM_MEMBER_EXECUTE_SCRIPT、MOVE_NAMED_UNIT_TO_UNIT、SET_REFERENCE_TO_RANDOM_TEAM_MEMBER | DISTANCE_BETWEEN_TEAM、UNIT_SET_EXPERIENCE_POINTS |
| 06 超級指揮官 | map_cc_5_schafeamon1_ep1 | 1 | 是 | — | — |
| 07 衛星終結站 | map_mp_2_feasel12_ep1 | 24 | 是 | — | — |
| 08 不敵守護者 | map_mp_2_feasel2_ep1 | 12 | 是 | IS_OBJECT_OF_TYPE、事件脚本×2 | — |
| 09 你的金礦坍塌了 | map_mp_2_feasel5 | 3 | 是 | ORE_NODE_SET_MAX_GATHER_VALUE | — |
| 10 女人爭鬥 | map_mp_4_feasel3_ep1 | 8 | 是 | — | — |
| 11 無處可躲 | map_cc_2_schafeamon1_ep1 | 8 | 是 | — | — |
| 12 機械人與忍者 | map_mp_4_feasel3 | 2 | 是 | — | — |
| 13 雙面刃 | map_mp_4_feasel6 | 4 | 是 | IS_OBJECT_OF_TYPE、事件脚本×2 | — |
| 14 捲入戰火 | map_mp_3_feasel1_ep1 | 17 | 是 | FOR_EACH_TEAM_MEMBER_EXECUTE_SCRIPT | — |
| 15 群島防禦 | map_mp_6_feasel1_ep1 | 11 | 是 | — | — |
| 16 大逃殺 | map_mp_4_black_xslice | 1 | 否 | — | — |
| 17 展現武力 | map_mp_4_feasel7_ep1 | 6 | 是 | FOR_EACH_PLAYER_OBJECT_EXECUTE_SCRIPT | — |
| 18 萬獸之王 | map_mp_3_feasel2 | 6 | 是 | — | TEAM_WANDER |
| 19 海上對決 | map_mp_4_feasel6_ep1 | 0 | 否 | — | — |
| 20 賤招 | map_mp_2_feasel8 | 12 | 是 | — | — |
| 21 放馬過來 | map_mp_6_feasel2 | 3 | 是 | — | — |
| 22 危險的天空 | map_mp_3_feasel1 | 0 | 否 | — | — |
| 23 雅典娜之怒 | map_mp_4_feasel9_ep1 | 11 | 是 | — | — |
| 24 奧米茄計畫 | map_cc_4_schafeamon1_ep1 | 8 | 是 | IS_OBJECT_OF_TYPE、事件脚本×2 | — |
| 25 祖國 | map_mp_6_feasel3 | 1 | 是 | — | — |
| 26 生死之戰 | map_mp_4_feasel8_ep1 | 5 | 是 | — | — |
| 27 雙管齊下 | map_mp_2_feasel6_ep1 | 7 | 是 | — | — |
| 28 最後倒數 | map_cc_4_feasel7 | 4 | 是 | — | — |
| 29 死亡迫近 | map_mp_2_rao1 | 6 | 是 | — | — |
| 30 撥雲見日 | map_mp_2_feasel2 | 27 | 是 | SET_REFERENCE_TO_RANDOM_TEAM_MEMBER | — |
| 31 戰鬥室 | map_mp_6_feasel2_ep1 | 10 | 是 | — | — |
| 32 你夠格嗎？ | map_mp_2_feasel3_ep1 | 8 | 是 | — | — |
| 33 鐵幕之後 | map_mp_4_ssmith2-remix | 11 | 是 | — | — |
| 34 箱子與紅桶 | map_mp_4_stewart_1 | 14 | 是 | CREATE_UNNAMED_ON_TEAM_AT_NAMED_OBJECT_LOCATION、IS_OBJECT_OF_TYPE、SET_LAST_CREATED_UNIT_TO_REFERENCE、SET_REFERENCE_TO_RANDOM_TEAM_MEMBER、UNIT_EXECUTE_SEQUENTIAL_SCRIPT_COPY、事件脚本×2 | — |
| 35 鋼鐵交響曲 | map_mp_4_feasel10_ep1 | 1 | 是 | — | — |
| 36 帝國之怒 | map_mp_2_feasel10_ep1 | 32 | 是 | — | — |
| 37 盡情收割 | map_mp_2_feasel8_ep1 | 0 | 否 | — | — |
| 38 盡情殺戮 | map_mp_4_feasel13_ep1 | 40 | 是 | FOR_EACH_PLAYER_OBJECT_EXECUTE_SCRIPT、FOR_EACH_TEAM_MEMBER_EXECUTE_SCRIPT、MOVE_NAMED_UNIT_TO_UNIT、SET_REFERENCE_TO_RANDOM_TEAM_MEMBER | DISTANCE_BETWEEN_OBJ、UNIT_GAIN_LEVEL |
| 39 紅色突襲 | map_mp_2_feasel1_ep1 | 1 | 是 | — | — |
| 40 破冰之戰 | map_mp_2_feasel11_ep1 | 3 | 是 | — | — |
| 41 準備出擊 | map_mp_4_feasel12_ep1 | 8 | 是 | IS_OBJECT_OF_TYPE、UNIT_EXECUTE_SEQUENTIAL_SCRIPT_COPY、事件脚本×1 | — |
| 42 惡性循環 | map_mp_3_feasel2_ep1 | 3 | 是 | — | — |
| 43 軍備競賽 | map_mp_2_feasel6 | 3 | 是 | — | — |
| 44 拾荒者 | map_mp_3_feasel4 | 2 | 是 | TEAM_SET_DISABLED | — |
| 45 磁爆城堡 | map_cc_4_feasel11_ep1 | 17 | 是 | IS_OBJECT_OF_TYPE、MOVE_NAMED_UNIT_TO_UNIT、SET_REFERENCE_TO_RANDOM_TEAM_MEMBER、UNIT_EXECUTE_SEQUENTIAL_SCRIPT_COPY、事件脚本×1 | — |
| 46 縮小地區 | map_mp_promo_feasel1 | 7 | 是 | IS_OBJECT_OF_TYPE、事件脚本×1 | — |
| 47 高水位線 | map_mp_4_feasel4 | 3 | 是 | — | — |
| 48 超時空 | map_mp_4_feasel1_ep1 | 28 | 是 | FOR_EACH_TEAM_MEMBER_EXECUTE_SCRIPT、SET_REFERENCE_TO_RANDOM_TEAM_MEMBER、UNIT_EXECUTE_SEQUENTIAL_SCRIPT_COPY、事件脚本×2 | — |
| 49 美國頭號威脅 | map_mp_2_feasel7_ep1 | 2 | 是 | — | — |
| 50 未來戰爭 | map_mp_6_feasel3_ep1 | 2 | 是 | — | — |

## 2. 起义时刻独有的脚本

### 已实现

| 编号 | 名字 | 依据 |
|---|---|---|
| 条件 156 | PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA_WITH_MODELCONDITION | 0x58FD50 |
| 条件 157 | GAME_TYPE_IS_COMMANDERS_CHALLENGE | 0x5A8829 |
| 条件 158 | IS_OBJECT_OF_TYPE | 0x59D2B0 |
| 条件 159 | OBJECT_IS_DISGUISED_AS_TYPE | 0x59D340 |
| 动作 573、577–584、586–591、593、603 | 见 `RAUScriptOps.inl` 每个函数上的地址 | 同左 |
| 动作 574 | TELEPORT_STRUCTURE | 0x59C270 |
| 动作 585 | SOUND_3D_ONLY_SET_VOLUME | 0x55E010 |
| 动作 592 | BORDER_SHROUD_SET_OPACITY | 0x55DF00、0x5CA4B0 |
| 动作 594 | SET_TEXTURE_LOOKUP_TABLE | 0x58F8F0 |
| 动作 595 | SET_BLOOM_INTENSITY | 0x587640 |
| 动作 597 | TOGGLE_SHADER_OVERRIDE | 0x59CD20 |
| 动作 604 | RESET_CAMERA_AT_OBJECT | 0x5981D0 |
| 动作 575 | TOGGLE_RADAR_UI | 0x587600；界面的监听者 0xAE93D0（0xACB160、0xACB170）让右上角一栏淡入淡出（0xAF5290） |
| 动作 576 | TOGGLE_LOCK_CURRENT_SELECTION | 0x587620；TheDrawableSelection（0x5227A0、0x5227B0）上锁后，玩家的选中 0x546B70、取消 0x53D4D0、清空 0x548A20 都不起作用，脚本的仍然有效 |
| 事件脚本 | 受伤 0、造好 1、死亡 2 | 0x7E1A60、0x73B510、0x7E4F40、0x5AD9A0 |

配套的规则（遭遇战和挑战共用）：

- 参战玩家叫 `Player_<出生点>`（0x62D830），接管地图里同名阵营的脚本和小队（0x858050、0x850270）。
- 地图阵营只留中立、PlyrCivilian、PlyrCreeps（0x876C70）。
- PlyrCreeps 不算对手，也不会被判失败（0x57E7C0、0x57EC80）。
- 不参战的 `Player_N` 的物体不摆出来（0x621F40）。

### 没有实现

| 动作 | 用到的地图 | 缺什么 |
|---|---|---|
| 596 OVERRIDE_GLOBAL_TERRAIN_HEIGHT | y01、y03 | 0x5CE300 把一份高度图整片填成一个值并保留原图，谁读这份图没查清 |
| 598–602 AUDIO_SET_SOUNDEFFECTS_SLIDER_FADEABLE | y02 | 0x504540 只是给淡出做标记；淡出本身（AUDIO_FADE_VOLUME）是红警 3 也有的脚本，引擎里还没有 |

## 3. 红警 3 也有、但引擎里没有实现的脚本（只记录）

起义时刻的地图用到 35 个。整理在 [RA3-SKIPPED-SCRIPTS.md](RA3-SKIPPED-SCRIPTS.md)：每条的作用、原版地址、用到的地图和缺什么。

## 4. 战役 13 关

苏联 4、盟军 3、日本 3、百合子 3，全部能载入并跑到第 600 帧。

- 百合子 3 关以前的本地玩家是观察者，不能玩。原因是 `SidesList.cpp` 不认识 `PlayerTemplate:Yuriko`，已修好（见 DEVLOG 2026-12-24）。
- 百合子 3 关有自己的界面（`Data/Lua/hud/yuriko.lua`），开场剧情结束后她一直被选中。窗口测试 `-ra3ui tests/campaign/rau_yuriko_ui`（`CAMPAIGN_MISSION` 11–13）。
- 只跑了开头，后面才触发的脚本没有在关卡里验证。

## 5. 其他已知缺口

- 前端挑战界面的“开始”仍是模拟通关，没有接到真正的对局；挑战对局目前只能从测试或场景启动。
- 0x4E1510 的挑战规则（可造单位的限制等）没有做。
- 红警 3 的遭遇战也有 `Player_N` 命名和小队归属（0x6051C0、0x6229B0、0x868610、0x849AA0），引擎没有照做，只记录。
- 没有挂“造好”事件的地方：技能书（0x84A090）、0x749890、工程车 0x76A480。
- 只编译通过、没有单独看过效果的动作：585、592、594、595、604。
