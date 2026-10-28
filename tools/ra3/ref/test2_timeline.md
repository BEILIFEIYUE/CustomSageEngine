# test2（盟军单位）— 红警3 1.12 原版行为参照时间线 / RA3 original behaviour reference timeline

Generated 2026-10-27 from the replay commands plus checks in both videos. Purpose: compare each Allied unit's behaviour in the
original game against our engine, side by side. All times are in **seconds of the video files**; "frame" = the replay's logic
frame (15 per game second).

## 1. 资料 Sources

| what | file | notes |
|---|---|---|
| replay | `outsidedata/原版测试和录像/test2（盟军单位）/test2.RA3Replay` | Cabana Republic (`map_mp_2_feasel1`), player "111" (Allies, slot 0) vs Easy AI (简单, random side), observer slot "post". 11225 frames = 748.3 game s; 581 commands (249 of them CRC), 922 camera chunks. Read with `tools/ra3/ra3replay.py` (names: `tools/ra3/ra3names.txt`). |
| live video ("L") | `2026-10-27 19-18-50.mp4`, 750.7 s | recorded while playing: starts in the skirmish setup (遭遇战), loading screen at 2 s; the player's own camera and UI (selection portrait = what is selected; matches the replay's camera chunks). |
| playback video ("P") | `2026-10-27 19-31-53.mp4`, 770.3 s | recorded while playing the replay back: starts in the replay list (录像文件). The camera was moved by hand during playback (it does **not** follow the recorded camera); no command UI. Main reference for the side-by-side comparison. |
| work files | `build/ra3ref/test2/work/` | `cmdtimes.txt` (every command with frame / P / L), `perunit.txt`, `segments.txt`, scripts, 2-fps proxies (`pb/`, `live/`). |
| contact sheets | `build/ra3ref/test2/sheets/` | `<segment>_pb.jpg` and `<segment>_live.jpg`, thumbnails labelled with video time and replay frame (section 7). |

## 2. 视频对齐 Alignment

    live:      L = frame × 0.0661985 + 2.79        (= frame / 15.106 + 2.79)
    playback:  P = L + 19.65 = frame × 0.0661985 + 22.44
    inverse:   frame = (P − 22.44) / 0.0661985 = (L − 2.79) / 0.0661985

- **Live**: least-squares fit of 64 camera jumps in the replay's camera chunks (a jump of > 250 units within one chunk step) to the
  cuts in the live video (frame difference on 10-fps 64×36 proxies): residual σ 0.09 s, max 0.46 s, from frame 1148 (L 78.8) to
  11201 (L 744.3). The slope is not 1/15: the game ran 0.7 % faster than 15 logic frames per second of the recorder's clock
  (a constant offset would drift 4.7 s over the game: +2.27 s at frame 1148, −2.43 s at frame 11201).
- **Playback**: the first 98 s of P (camera still on the construction yard in both videos) match L frame by frame at +19.7 s;
  at the end the five full-screen flashes of the proton collider are at L 650.3 / 651.1 / 652.1 / 653.1 / 654.1 and
  P 669.8 / 670.7 / 671.7 / 672.7 / 673.7 (+19.5…19.6). Mid-game checks (Vindicator bomb impacts, Mirage field, Athena beam,
  shield, sell, units leaving the sold naval yard) agree. So the playback ran at the same speed as the live game; use +19.65 ± 0.1 s.
  (Like test1: there the playback offset was ≈ frame/15 + 21.5 s.)
- Frame 0 is at L 2.8 / P 22.4; the game picture appears at ≈4 s in both videos (the playback holds the first picture ≈18 s).
- An order's visible effect starts ≈0.1–0.5 s after its frame time (plus turning / aiming / flight time).
- Audio could not be used (the live and playback sound tracks differ: music and positional sound; cross-correlation ≈0.1).


## 3. 命令含义 Command meanings

The command byte is followed by a player byte whose low 3 bits go with the command: 2 for orders 00–48, 1 for F5–FF, 0 for
the end-of-game 01 (so `01 10` and `01 12` are different commands). "power" = a SpecialPowerTemplate. Evidence: argument
patterns, the ids (section 4), what is selected in the live video at that moment, and the effect in the videos.

| id | meaning | arguments | evidence | confidence |
|---|---|---|---|---|
| 00 | power at a position with a facing | power, position, angle, target 0, (0, 1), unit | Prospector 1096 SpecialPower_UnpackReplaceSelf, angle 3.927 like a building placement | high (1 case) |
| 01 (low bits 2) | power on an object | power, target, (0, 1), unit, target position | Cryocopter shrink ray on Prospector 1012; Carrier EMP missile on Riptide 1095 (missile seen) | high |
| 01 (low bits 0) | end of game (quit) | none | last command of test1 and test2, at the last frame | high |
| 02 | rally point | (building, 0), position, false, 0 | barracks, naval yard | high |
| 03 | start upgrade | (upgrade, 1), building | Upgrade_AlliedTech2/Tech3 at the construction yard 977 | high |
| 04 | cancel upgrade | (upgrade, 1), building | twice right after 03 (hold, then cancel?); 03 again later | medium |
| 05 | produce | building, unit, false, queue | queue 2 barracks, 3 war factory, 4 airfield, 6 naval yard; units appear in queue order (ids). The bool may be "5 at once" (never true here) | high (bool unknown) |
| 07 | construct (start a building) | construction yard, (building, queue) | queue 0 buildings, 1 for both superweapons (the 2nd build queue) | high |
| 08 | cancel construct | construction yard, (0, building) | twice after 07 AlliedWarFactory, rebuilt later | medium-high |
| 09 | place building | construction yard, (building, 1), position, angle | each followed by the building's id | high |
| 0A | sell | building | sell button lit, naval yard / war factory / tech structure pack up, infantry come out (L597–606, P617–626) | high |
| 0C | evacuate | 1, transport | IFV 1087 (passengers come out; next orders move the IFV) | high |
| 0D | attack (normal right-click) | target | targets are enemy units (1158 killed by the Destroyer), or a damaged own unit when the IFV carries an engineer (repair) | high |
| 0E | force attack (Ctrl) | target | targets are own units (red target outline in the live video, e.g. IFV → PK 1078, Vindicator → Hydrofoil) | high |
| 0F | force fire at a ground position | position | Vindicator bombs hit the water there (P314.4), Athena beam at the point, Javelin laser dot on the ground | high |
| 10 | enter (garrison / board / capture) | (0, target) or (0, int5 id) | PKs garrison civilian buildings 925/927 (portrait 民用建筑, garrison markers L104); infantry board the IFV, engineer boards the bomber. The int5 form: engineers ordered on the minimap to map objects 68/75 (test1 has the same 75 as an object id) | high (int5: medium) |
| 14 | move | position | everywhere | high |
| 1A | stop | none | after a force-fire of PK 1715 (from Generals' MSG_DO_STOP place in the list; effect not visible) | medium |
| 21 | CRC | crc, (0, frame), (false, false) | every 45 frames | high |
| 2C | move with facing (right-drag) | position, angle, int (2–4, ?), (false, false) | green ghost of the unit turned to the drag direction at the destination (IFV L315.9–316.6, Prospector L336.2–336.8) | high (int unknown) |
| 47 | ? game start | 0 | frame 1 of test1 and test2 | low |
| 48 | harvest / dock? | object 973 (a map object) | the shrunk Prospector 1012 sent to an ore mine next to the refinery | medium-low |
| F5 | select | (true, false), objects (none = clicked on nothing) | live portrait shows the selected unit | high |
| F8 | deselect all | true | the portrait goes empty right after (L236.0, 237.3, 322.3) | high |
| F9 | remove an object from the selection | object | sent 1–3 s after a selected unit was ordered into a building/transport, when it disappears inside | high |
| FE | power without a target (toggle / instant) | (power, 0, 1), (unit, 0) | Bark, RiotShield, TargetPainter, RadarLock, MirageField, ShieldSphere, MagneticArmor, WeaponScrambler, AlliedEngineerHeal, ReturnToProducer, Bribe, EjectPassengersUntargeted | high |
| FF | power at a position | power, position, target 0, (0, 1), unit or building | Dolphin jump; Chronosphere select/spawn (building 1178); proton collider (building 1105) | high |

Not seen in test2: 06 (cancel unit), 15/16 (attack-move / force-move?), groups (Ctrl+number), stances, waypoints, beacons.

## 4. 对象编号 Object ids → units

Ids are given in creation order to everything in the game (both players, buildings, a refinery's free Prospector, survivors of a
sold building, ...); a produced unit takes its id when it comes out. Map objects have ids below 977. Gaps are the AI's objects
and other spawned objects. Identification: "portrait" = the selection portrait read in the live video right after the select.

| id | object | how known | created ≈ (game s) |
|---:|---|---|---:|
| 68, 75 | map objects the engineers were sent to (int5 targets) | test1 uses 75 as an object id | map |
| 925, 927 | civilian buildings in the town east (garrisoned) | portrait 民用建筑 | map |
| 973 | ore mine (Prospector sent there by order 48) | order 48 target | map |
| 977 | Construction yard 建造场 | portrait; all 07/09 orders | start |
| 979 | Barracks 新兵训练营 | placed f196; portrait | 13.1 |
| 1005, 1006 | Engineers 工程师 | portrait; queue | 27.9, 37.9 |
| 1008, 1009 | Attack dogs 军犬 | portrait | ≈40–42 |
| 1011, 1014, 1016, 1018, 1021, 1024, 1025, 1028 | Peacekeepers 镇暴队 (first batch of 10) | portrait | ≈47–92 |
| 1012 | Prospector 勘探矿车 (free with the 1st refinery, placed f709) | portrait | 47.3 |
| 1026 | Power plant 发电厂 (placed f1268) | portrait at L592.8 | 84.5 |
| 1033 | Naval yard 海港 | placed f1684; portrait; produce queue 6 | 112.3 |
| 1041 | Attack dog | portrait | ≈130.5 |
| 1060 | Engineer | portrait | ≈140.5 |
| 1065 | War factory 装甲车辆厂 | placed f2158; portrait | 143.9 |
| 1078 | Peacekeeper | portrait | ≈145.5 |
| 1082 | Javelin soldier 标枪导弹手 | portrait; SpecialPower_RadarLock | ≈150.5 |
| 1086 | Hydrofoil 水翼船 | portrait | ≈165.7 |
| 1087 | Multigunner IFV 多功能步兵战车 | portrait | ≈169 |
| 1090 | Dolphin 海豚 | portrait | ≈175.7 |
| 1091 | Airfield 空军基地 | placed f2658; portrait | 177.2 |
| 1095 | Riptide ACV 激流气垫船 (naval yard) | portrait | ≈185.7 |
| 1096 | Prospector (war factory) | portrait | ≈189 |
| 1100 | Tech structure (AlliedTechStructure, placed f3231) | sold f9104 (building in the water seen packing up) | 215.4 |
| 1105 | Proton collider (AlliedSuperWeaponAdvanced, placed f3758) | source of SpecialPowerParticleCannon | 250.5 |
| 1106 | MCV 基地车 | portrait | ≈250 |
| 1107 | Vindicator 维护者 | portrait | ≈252.9 |
| 1126 | Apollo fighter 阿波罗战斗机 | portrait | ≈262.9 |
| 1145 | Spy 间谍 | portrait | ≈271.3 |
| 1146 | Peacekeeper | portrait | ≈276.3 |
| 1147 | Cryocopter 冷冻直升机 | portrait | ≈277.9 |
| 1150 | Assault destroyer 突击驱逐舰 | portrait | ≈296 |
| 1158 | enemy boat (AI), frozen by the Cryocopter and killed by the Destroyer | 0D target, video P423–427 | ≈300 |
| 1175 | Athena cannon 雅典娜大炮 | portrait | ≈358.5 |
| 1178 | Chronosphere (AlliedSuperWeapon, placed f5497) | source of SpecialPowerChronosphereObject* | 366.5 |
| 1192 | Guardian tank 守护者坦克 | portrait | ≈368.5 |
| 1283 | Mirage tank 幻影坦克 | portrait | ≈383.5 |
| 1304 | Aircraft carrier 航空母舰 | portrait | ≈412 |
| 1244, 1306, 1479, 1718 | enemy (AI) units attacking the base | 0D targets; blue units in the videos | — |
| 1715 | Peacekeeper, survivor of a sold building | portrait; appears after the sells | ≈600–607 |
| 1936 | Century bomber 世纪轰炸机 | portrait | ≈707.5 |

The war factory's Riptide (AlliedAntiInfantryVehicle_Ground, out ≈159) is never selected (id unknown, between 1082 and 1086).

## 5. 建造与生产 Construction and production

Buildings placed (order 09; the id is the next free one at that moment):

| frame | P / L | building | id |
|---:|---|---|---:|

| 196 | 35.4 / 15.8 | Barracks | 979 |
| 376 | 47.3 / 27.7 | Power plant |  |
| 709 | 69.4 / 49.7 | Refinery (+ free Prospector 1012) |  |
| 1048 | 91.8 / 72.2 | Refinery |  |
| 1268 | 106.4 / 86.7 | Power plant | 1026 |
| 1684 | 133.9 / 114.3 | Naval yard | 1033 |
| 2158 | 165.3 / 145.6 | War factory | 1065 |
| 2393 | 180.9 / 161.2 | Power plant |  |
| 2658 | 198.4 / 178.7 | Airfield | 1091 |
| 3231 | 236.3 / 216.7 | Tech structure (after Upgrade_AlliedTech2) | 1100 |
| 3675 | 265.7 / 246.1 | Power plant |  |
| 3758 | 271.2 / 251.6 | Proton collider (AlliedSuperWeaponAdvanced) | 1105 |
| 5455 | 383.6 / 363.9 | Power plant |  |
| 5497 | 386.3 / 366.7 | Chronosphere (AlliedSuperWeapon) | 1178 |

Upgrades: Upgrade_AlliedTech2 started f2696 (P200.9), cancelled f2722/f2724, started again f3260 (P238.2); Upgrade_AlliedTech3 f3698 (P267.2).

Production (order 05; "out ≈" = estimate from the queue and the build time; the ids confirm the order):

| queued frame | P | factory | unit | out ≈ game s | out ≈ P | id |
|---:|---:|---|---|---:|---:|---|

| 268 | 40.2 | barracks 979 | Engineer | 27.9 | 50.1 | 1005 |
| 283 | 41.2 | barracks 979 | Engineer | 37.9 | 60.1 | 1006 |
| 292 | 41.8 | barracks 979 | Attack dog | 39.9 | 62.1 | 1008/1009 |
| 300 | 42.3 | barracks 979 | Attack dog | 41.9 | 64.0 | 1008/1009 |
| 308 | 42.8 | barracks 979 | Peacekeeper ×10 (f308–340) | 46.9 | 69.0 | 1011…1028 (every 5 s to ≈91.9) |
| 1927 | 150.0 | barracks 979 | Attack dog | 130.5 | 152.0 | 1041 |
| 1932 | 150.3 | barracks 979 | Engineer | 140.5 | 162.0 | 1060 |
| 1938 | 150.7 | barracks 979 | Peacekeeper | 145.5 | 166.9 | 1078 |
| 1943 | 151.1 | barracks 979 | Javelin | 150.5 | 171.9 | 1082 |
| 2235 | 170.4 | war factory 1065 | Riptide ACV (_Ground) | 159.0 | 180.3 | ? |
| 2242 | 170.9 | war factory 1065 | IFV | 169.0 | 190.3 | 1087 |
| 2255 | 171.7 | war factory 1065 | Prospector | 189.0 | 210.1 | 1096 |
| 2265 | 172.4 | war factory 1065 | MCV | 249.0 | 269.7 | 1106 |
| 2335 | 177.0 | naval yard 1033 | Hydrofoil | 165.7 | 187.0 | 1086 |
| 2346 | 177.7 | naval yard 1033 | Dolphin | 175.7 | 196.9 | 1090 |
| 2350 | 178.0 | naval yard 1033 | Riptide ACV | 185.7 | 206.8 | 1095 |
| 3569 | 258.7 | airfield 1091 | Vindicator | 252.9 | 273.6 | 1107 |
| 3574 | 259.0 | airfield 1091 | Apollo | 262.9 | 283.5 | 1126 |
| 3581 | 259.5 | airfield 1091 | Cryocopter | 277.9 | 298.4 | 1147 |
| 3920 | 281.9 | barracks 979 | Spy | 271.3 | 291.8 | 1145 |
| 3954 | 284.2 | barracks 979 | Peacekeeper | 276.3 | 296.8 | 1146 |
| 4140 | 296.5 | naval yard 1033 | Assault destroyer | 296.0 | 316.4 | 1150 |
| 5077 | 358.5 | war factory 1065 | Athena cannon | 358.5 | 378.4 | 1175 |
| 5083 | 358.9 | war factory 1065 | Guardian tank | 368.5 | 388.4 | 1192 |
| 5089 | 359.3 | war factory 1065 | Mirage tank | 383.5 | 403.2 | 1283 |
| 5730 | 401.8 | naval yard 1033 | Aircraft carrier | 412.0 | 431.5 | 1304 |
| 10313 | 705.1 | airfield 1091 | Century bomber | 707.5 | 725.0 | 1936 |


## 6. 每个单位的时间线 (per-unit timeline)

Times: **frame** = replay logic frame (15 per game second); **pb** = playback video `2026-10-27 19-31-53.mp4`, **live** = live video `2026-10-27 19-18-50.mp4`, seconds. "out ≈" production times are estimates (sequential factory queue × build time from build/unitfacts.txt), good to a few seconds; the id order agrees with them. Each event table lists every replay command that names the unit (as actor via the current selection, or as target).

### Vindicator 维护者 (AlliedAntiGroundAircraft) — object 1107

- **produced**: Airfield 1091, queued f3569 (g237.9) → out ≈g252.9 (est., build 15 s) = P273.6 / L253.9; first selected f4232.
- **P 302.6–315.7** (L 282.9–296.1, frames 4232–4400): moves (turn), force-fire at a ground point
- **P 610.2–613.6** (L 590.5–594.0, frames 8878–8900): attack enemy 1479
- **P 706.1–710.3** (L 686.4–690.6, frames 10327–10360): force-attack own Hydrofoil 1086
- **seen**: Force-fire ground f4388: bombing run on the water by the naval yard, impacts seen P314.4 (blue flash) and P315.4 (orange). f10348: red attack line to the Hydrofoil (L688.0), hit/explosion on the Hydrofoil ≈P712 (L692.5); the Hydrofoil survives (moved f10412).
- **fate**: alive at the end (no death seen)
- **sheets**: `sheets/03_vindicator_pb.jpg` / `_live.jpg`, `sheets/20_sell_pb.jpg` / `_live.jpg`, `sheets/25_vindicator_hydrofoil_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 4232 | 302.6 | 282.9 | 1107 | select |
| 4295 | 306.8 | 287.1 | 1107 | move [718.43, 1480.53, 200.0] |
| 4343 | 309.9 | 290.3 | 1107 | move [1311.07, 1063.87, 200.0] |
| 4388 | 312.9 | 293.3 | 1107 | force-fire ground [1305.13, 1082.1, 200.0] |
| 8878 | 610.2 | 590.5 | 1107 | select |
| 8894 | 611.2 | 591.6 | 1107 | attack obj 1479 enemy (AI) |
| 10327 | 706.1 | 686.4 | 1107 | select |
| 10348 | 707.5 | 687.8 | 1107 | force-attack obj 1086 Hydrofoil |

### Apollo fighter 阿波罗战斗机 (AlliedFighterAircraft) — object 1126

- **produced**: Airfield, queued f3574 (g238.3) → out ≈g262.9 (est.) = P283.5 / L263.8; first selected f4439.
- **P 316.3–328.3** (L 296.6–308.6, frames 4439–4590): moves, force-attack own Cryocopter 1147 (air-to-air), return to airfield
- **seen**: Cannon fire at the Cryocopter over the base visible as muzzle flashes ≈P322–326. Return-to-producer f4575 (SpecialPowerReturnToProducer, order FE).
- **fate**: alive
- **sheets**: `sheets/04_apollo_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 4439 | 316.3 | 296.6 | 1126 | select |
| 4447 | 316.8 | 297.2 | 1126 | move [1295.28, 1088.64, 200.0] |
| 4480 | 319.0 | 299.4 | 1126 | move [1308.94, 1089.12, 200.0] |
| 4506 | 320.7 | 301.1 | 1126 | force-attack obj 1147 Cryocopter |
| 4539 | 322.9 | 303.3 | 1126 | move [804.19, 1352.71, 200.0] |
| 4554 | 323.9 | 304.3 | 1126 | move [804.0, 1353.47, 200.0] |
| 4575 | 325.3 | 305.6 | 1126 | ability SpecialPowerReturnToProducer |

### Cryocopter 冷冻直升机 (AlliedSupportAircraft) — object 1147

- **produced**: Airfield, queued f3581 (g238.7) → out ≈g277.9 (est.) = P298.4 / L278.7; first selected f4603.
- **P 327.2–335.6** (L 307.5–315.9, frames 4603–4700): moves
- **P 336.8–344.2** (L 317.1–324.5, frames 4748–4830): cryo beam (force attack) on own IFV 1087
- **P 348.5–376.6** (L 328.8–357.0, frames 4925–5320): moves, shrink ray on Prospector 1012
- **P 398.4–403.1** (L 378.7–383.4, frames 5679–5720): flies to the naval area
- **P 631.5–634.5** (L 611.9–614.8, frames 9201–9215): move
- **seen**: Cryo beam on the IFV: blue beam ≈P340–348 (L321.5–323.5), IFV frozen (sheet 05). Shrink ray f5308 (order 01, target 1012). Was itself the target of the Apollo (f4506) and of the Hydrofoil (f5933, f6000; weapon scrambler beam on it ≈P420–422). Around P423–426 it freezes an enemy boat (1158) that the Destroyer then kills.
- **fate**: alive (selected again f9201)
- **sheets**: `sheets/05_cryocopter_pb.jpg` / `_live.jpg`, `sheets/06_ifv_move_frozen_pb.jpg` / `_live.jpg`, `sheets/07_prospectors_pb.jpg` / `_live.jpg`, `sheets/08_hydrofoil_pb.jpg` / `_live.jpg`, `sheets/09_destroyer_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 4506 | 320.7 | 301.1 | 1147 | TARGET of force-attack obj by 1126 Apollo |
| 4603 | 327.2 | 307.5 | 1147 | select |
| 4676 | 332.0 | 312.3 | 1147 | move [1452.0, 1773.41, 210.0] |
| 4748 | 336.8 | 317.1 | 1147 | select |
| 4766 | 337.9 | 318.3 | 1147 | move [1536.3, 1909.34, 210.0] |
| 4774 | 338.5 | 318.8 | 1147 | move [1628.4, 1887.12, 210.0] |
| 4795 | 339.9 | 320.2 | 1147 | force-attack obj 1087 IFV |
| 4827 | 342.0 | 322.3 | 1147 | deselect-all |
| 4925 | 348.5 | 328.8 | 1147 | select |
| 4931 | 348.9 | 329.2 | 1147 | move [1564.24, 1805.28, 210.0] |
| 5005 | 353.8 | 334.1 | 1147 | select |
| 5268 | 371.2 | 351.5 | 1147 | select |
| 5308 | 373.8 | 354.2 | 1147 | ability(01) SpecialPower_ShrinkRay target=1012 Prospector(refinery) pos=[1420.62, 1860.28, 210.0] |
| 5679 | 398.4 | 378.7 | 1147 | select |
| 5682 | 398.6 | 378.9 | 1147 | move [1612.73, 1831.01, 210.0] |
| 5704 | 400.0 | 380.4 | 1147 | move [1456.19, 397.88, 200.0] |
| 5933 | 415.2 | 395.5 | 1147 | TARGET of force-attack obj by 1086 Hydrofoil |
| 6000 | 419.6 | 400.0 | 1147 | TARGET of force-attack obj by 1086 Hydrofoil |
| 9201 | 631.5 | 611.9 | 1147 | select |
| 9208 | 632.0 | 612.3 | 1147 | move [1568.48, 710.79, 200.0] |

### Century bomber 世纪轰炸机 (AlliedBomberAircraft) — object 1936

- **produced**: Airfield, queued f10313 (g687.5) → out ≈g707.5 (est.) = P725.0 / L705.3; Engineer 1060 boards it f10659.
- **P 728.1–730.8** (L 708.4–711.1, frames 10659–10670): Engineer 1060 enters (passenger)
- **P 744.6–763.2** (L 725.0–743.6, frames 10909–11160): move, attack enemy 1718 twice, move, eject passengers (paradrop)
- **seen**: Bombing run on the enemy 1718 (a blue enemy vehicle north of the base) ≈P750–753; eject passengers f11149 = 3 s before the replay ends (P≈760.5), the drop itself may be cut off.
- **fate**: alive at the end
- **sheets**: `sheets/26_bomber_engineer_dog_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 10659 | 728.1 | 708.4 | 1936 | TARGET of enter by 1060 Engineer |
| 10909 | 744.6 | 725.0 | 1936 | select |
| 10920 | 745.3 | 725.7 | 1936 | move [1289.55, 1407.67, 205.61] |
| 10995 | 750.3 | 730.6 | 1936 | attack obj 1718 enemy (AI) |
| 11022 | 752.1 | 732.4 | 1936 | attack obj 1718 enemy (AI) |
| 11105 | 757.6 | 737.9 | 1936 | move [1633.95, 2019.92, 210.0] |
| 11149 | 760.5 | 740.8 | 1936 | ability SpecialPower_EjectPassengersUntargeted |

### Multigunner IFV 多功能步兵战车 (AlliedAntiAirVehicleTech1) — object 1087

- **produced**: War factory 1065, queued f2242 (g149.5) → out ≈g169 (est.) = P190.3 / L170.6; first selected f4691.
- **P 333.0–342.2** (L 313.3–322.5, frames 4691–4800): move, move with facing (turn), frozen by the Cryocopter
- **P 365.5–368.0** (L 345.8–348.4, frames 5182–5190): move
- **P 527.8–535.5** (L 508.2–515.8, frames 7634–7720): Engineer enters → repair weapon: repairs the MCV 1106 (order 0D)
- **P 538.1–551.4** (L 518.4–531.7, frames 7789–7960): evacuate; PK 1146 enters, force-fire at ground with the PK weapon, evacuate
- **P 591.4–607.6** (L 571.7–588.0, frames 8594–8810): Spy enters; force-attacks PK 1146 and PK 1078 (riot shield up); evacuate
- **P 652.3–659.3** (L 632.7–639.6, frames 9515–9590): Spy enters again; attacks enemy 1306; evacuate
- **seen**: Move-with-facing f4736: green ghost preview turned to the drag direction (L315.9–316.6). Frozen ≈P340–346. Passenger tests: engineer (repair), peacekeeper, spy; each followed by evacuate (order 0C). F9 "unselect" is sent each time a selected infantry boards it.
- **fate**: alive
- **sheets**: `sheets/06_ifv_move_frozen_pb.jpg` / `_live.jpg`, `sheets/16_engineer_ifv_pb.jpg` / `_live.jpg`, `sheets/19_spy_ifv_pk_pb.jpg` / `_live.jpg`, `sheets/22_ifv_spy_dog_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 4691 | 333.0 | 313.3 | 1087 | select |
| 4703 | 333.8 | 314.1 | 1087 | move [1426.9, 1823.88, 210.0] |
| 4736 | 336.0 | 316.3 | 1087 | move+facing [1420.82, 1824.5, 210.0] |
| 4795 | 339.9 | 320.2 | 1087 | TARGET of force-attack obj by 1147 Cryocopter |
| 5182 | 365.5 | 345.8 | 1087 | select |
| 5186 | 365.7 | 346.1 | 1087 | move [1406.14, 1726.18, 210.0] |
| 7634 | 527.8 | 508.2 | 1087 | select |
| 7642 | 528.3 | 508.7 | 1087 | move [1371.84, 1889.88, 210.0] |
| 7670 | 530.2 | 510.5 | 1087 | TARGET of enter by 1060 Engineer |
| 7686 | 531.2 | 511.6 | 1087 | TARGET of enter by 1060 Engineer |
| 7700 | 532.2 | 512.5 | 1087 | select |
| 7711 | 532.9 | 513.2 | 1087 | attack obj 1106 MCV |
| 7789 | 538.1 | 518.4 | 1087 | select |
| 7819 | 540.0 | 520.4 | 1087 | evacuate [1] [] |
| 7839 | 541.4 | 521.7 | 1087 | move [1356.0, 1929.55, 210.0] |
| 7849 | 542.0 | 522.4 | 1087 | move [1385.39, 1950.74, 210.0] |
| 7859 | 542.7 | 523.0 | 1087 | deselect-all |
| 7877 | 543.9 | 524.2 | 1087 | TARGET of enter by 1146 PK |
| 7890 | 544.7 | 525.1 | 1087 | select |
| 7905 | 545.7 | 526.1 | 1087 | force-fire ground [1379.75, 1846.64, 210.0] |
| 7949 | 548.7 | 529.0 | 1087 | evacuate [1] [] |
| 8594 | 591.4 | 571.7 | 1087 | TARGET of enter by 1145 Spy |
| 8613 | 592.6 | 573.0 | 1087 | select |
| 8619 | 593.0 | 573.4 | 1087 | move [1305.43, 1897.88, 210.0] |
| 8653 | 595.3 | 575.6 | 1087 | force-attack obj 1146 PK |
| 8675 | 596.7 | 577.1 | 1087 | move [1435.14, 1968.47, 210.0] |
| 8729 | 600.3 | 580.6 | 1087 | select |
| 8747 | 601.5 | 581.8 | 1087 | select |
| 8752 | 601.8 | 582.2 | 1087 | move [1483.34, 1900.95, 210.0] |
| 8768 | 602.9 | 583.2 | 1087 | force-attack obj 1078 PK |
| 8802 | 605.1 | 585.5 | 1087 | evacuate [1] [] |
| 9515 | 652.3 | 632.7 | 1087 | TARGET of enter by 1145 Spy |
| 9525 | 653.0 | 633.3 | 1087 | select |
| 9537 | 653.8 | 634.1 | 1087 | attack obj 1306 enemy (AI) |
| 9583 | 656.8 | 637.2 | 1087 | evacuate [1] [] |

### Guardian tank 守护者坦克 (AlliedAntiVehicleVehicleTech1) — object 1192

- **produced**: War factory, queued f5083 (g338.9) → out ≈g368.5 (est.) = P388.4 / L368.7; first selected f7067.
- **P 490.3–504.4** (L 470.6–484.7, frames 7067–7250): force-attack own MCV 1106, target painter on/off, move
- **seen**: Cannon on the MCV from f7091; target painter (SpecialPower_ToggleTargetPainter) on f7180, off f7230.
- **fate**: alive
- **sheets**: `sheets/13_mcv_guardian_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 7067 | 490.3 | 470.6 | 1192 | select |
| 7091 | 491.9 | 472.2 | 1192 | force-attack obj 1106 MCV |
| 7180 | 497.7 | 478.1 | 1192 | ability SpecialPower_ToggleTargetPainter |
| 7230 | 501.1 | 481.4 | 1192 | ability SpecialPower_ToggleTargetPainter |
| 7243 | 501.9 | 482.3 | 1192 | move [1110.14, 1937.36, 210.0] |

### Athena cannon 雅典娜大炮 (AlliedAntiStructureVehicle) — object 1175

- **produced**: War factory, queued f5077 (g338.5) → out ≈g358.5 (est.) = P378.4 / L358.8; first selected f7961.
- **P 549.4–558.0** (L 529.8–538.4, frames 7961–8060): force-fire at ground (orbital beam), Aegis shield
- **seen**: Orbital beam on the ground point from ≈P552 (order f7977 at P550.5) continuously until ≈P574.5; Aegis shield bubble from ≈P556 (f8058 P555.9), shrinking, gone ≈P575.
- **fate**: alive
- **sheets**: `sheets/17_athena_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 7961 | 549.4 | 529.8 | 1175 | select |
| 7977 | 550.5 | 530.9 | 1175 | force-fire ground [1638.55, 1844.38, 210.0] |
| 8058 | 555.9 | 536.2 | 1175 | ability SpecialPower_ToggleShieldSphere |

### Mirage tank 幻影坦克 (AlliedAntiVehicleVehicleTech3) — object 1283

- **produced**: War factory, queued f5089 (g339.3) → out ≈g383.5 (est.) = P403.2 / L383.6; first selected f7252.
- **P 502.5–518.3** (L 482.9–498.6, frames 7252–7460): moves (three orders 0.4–0.6 s apart = turning), force-attack own MCV, mirage field on/off, move
- **P 569.8–572.9** (L 550.1–553.2, frames 8268–8285): two moves
- **seen**: Mirage field (disguise bubble over nearby units) visible ≈P511–515 (on f7378, off f7443).
- **fate**: alive
- **sheets**: `sheets/14_mirage_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 7252 | 502.5 | 482.9 | 1283 | select |
| 7258 | 502.9 | 483.3 | 1283 | move [1327.36, 1956.17, 210.0] |
| 7264 | 503.3 | 483.7 | 1283 | move [1151.14, 1842.13, 210.0] |
| 7273 | 503.9 | 484.3 | 1283 | move [1306.82, 1953.45, 210.0] |
| 7301 | 505.8 | 486.1 | 1283 | force-attack obj 1106 MCV |
| 7370 | 510.3 | 490.7 | 1283 | move [1380.21, 1915.38, 210.0] |
| 7378 | 510.9 | 491.2 | 1283 | ability SpecialPower_ToggleMirageField |
| 7443 | 515.2 | 495.5 | 1283 | ability SpecialPower_ToggleMirageField |
| 7457 | 516.1 | 496.4 | 1283 | move [1487.81, 1873.8, 210.0] |
| 8268 | 569.8 | 550.1 | 1283 | select |
| 8274 | 570.2 | 550.5 | 1283 | move [1445.81, 1792.06, 210.0] |
| 8282 | 570.7 | 551.0 | 1283 | move [1416.34, 1768.2, 210.0] |

### MCV 基地车 (AlliedMCV) — object 1106

- **produced**: War factory, queued f2265 (g151.0) → out ≈g249–251 (est.; id 1106 is just after the proton collider placed at g250.5) = P270.7 / L251.0; first selected f7037.
- **P 488.3–491.8** (L 468.6–472.2, frames 7037–7060): two moves (turn)
- **P 491.9–495.1** (L 472.2–475.5, frames 7091–7110): target of the Guardian
- **P 505.8–509.0** (L 486.1–489.4, frames 7301–7320): target of the Mirage
- **P 532.9–535.5** (L 513.2–515.8, frames 7711–7720): repaired by the IFV (engineer inside)
- **seen**: Used as the target dummy for the vehicle weapons (5000 hp).
- **fate**: alive (no death seen)
- **sheets**: `sheets/13_mcv_guardian_pb.jpg` / `_live.jpg`, `sheets/14_mirage_pb.jpg` / `_live.jpg`, `sheets/16_engineer_ifv_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 7037 | 488.3 | 468.6 | 1106 | select |
| 7041 | 488.5 | 468.9 | 1106 | move [1145.11, 1968.47, 210.0] |
| 7057 | 489.6 | 470.0 | 1106 | move [1196.1, 2001.99, 210.0] |
| 7091 | 491.9 | 472.2 | 1106 | TARGET of force-attack obj by 1192 Guardian |
| 7301 | 505.8 | 486.1 | 1106 | TARGET of force-attack obj by 1283 Mirage |
| 7711 | 532.9 | 513.2 | 1106 | TARGET of attack obj by 1087 IFV |

### Prospector 勘探矿车 (AlliedMiner) — object 1012, 1096

- **produced**: 1012: the free Prospector of the first refinery (placed f709, g47.3). 1096: war factory, queued f2255 (g150.3) → out ≈g189 (est.) = P210.1 / L190.5.
- **P 355.0–358.7** (L 335.3–339.1, frames 5023–5050): 1096 move with facing
- **P 361.9–372.6** (L 342.3–353.0, frames 5128–5260): 1012 move, two moves with facing (turn in place)
- **P 373.8–376.6** (L 354.2–357.0, frames 5308–5320): 1012 shrunk by the Cryocopter
- **P 376.1–381.6** (L 356.4–361.9, frames 5342–5395): 1012 sent to the ore mine 973 (order 48)
- **P 517.6–522.6** (L 498.0–502.9, frames 7480–7525): 1096 unpack (order 00, facing 3.927 rad)
- **seen**: Move-with-facing ghosts seen L336.2–336.8. Unpack (SpecialPower_UnpackReplaceSelf) of 1096 at f7519 = P520.2.
- **fate**: 1096 replaced by its unpacked form at f7519
- **sheets**: `sheets/07_prospectors_pb.jpg` / `_live.jpg`, `sheets/15_prospector_unpack_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 5023 | 355.0 | 335.3 | 1096 | select |
| 5044 | 356.3 | 336.7 | 1096 | move+facing [1374.72, 1865.66, 210.0] |
| 5128 | 361.9 | 342.3 | 1012 | select |
| 5135 | 362.4 | 342.7 | 1012 | move [1571.62, 1730.79, 210.0] |
| 5198 | 366.5 | 346.9 | 1012 | select |
| 5223 | 368.2 | 348.5 | 1012 | move+facing [1424.93, 1867.66, 210.0] |
| 5253 | 370.2 | 350.5 | 1012 | move+facing [1423.11, 1850.15, 210.0] |
| 5308 | 373.8 | 354.2 | 1012 | TARGET of 01 SpecialPower_ShrinkRay from 1147 Cryocopter |
| 5342 | 376.1 | 356.4 | 1012 | select |
| 5390 | 379.3 | 359.6 | 1012 | ?48 973 ? |
| 7480 | 517.6 | 498.0 | 1096 | select |
| 7519 | 520.2 | 500.5 | 1096 | ability(00) SpecialPower_UnpackReplaceSelf target=- pos=[1482.02, 1996.95, 210.0] |

### Riptide ACV 激流气垫船 (AlliedAntiInfantryVehicle) — object 1095

- **produced**: Naval yard 1033, queued f2350 (g156.7) → out ≈g185.7 (est.) = P206.8 / L187.2. (A second, AlliedAntiInfantryVehicle_Ground from the war factory, queued f2235, out ≈g159, was never ordered: id unknown, ≈1083–1085.)
- **P 448.6–468.3** (L 429.0–448.7, frames 6438–6705): moves (turn tests), force-fire at the water, force-attack own Dolphin 1090, move with facing
- **P 473.6–476.6** (L 453.9–456.9, frames 6815–6830): hit by the Carrier's EMP missile
- **seen**: EMP (blackout) missile flies from the Carrier ≈L456–460 / P476–480.
- **fate**: not referenced after the EMP (fate not checked)
- **sheets**: `sheets/11_riptide_pb.jpg` / `_live.jpg`, `sheets/12_carrier_emp_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 6438 | 448.6 | 429.0 | 1095 | select |
| 6447 | 449.2 | 429.6 | 1095 | move [1355.85, 391.6, 200.0] |
| 6466 | 450.5 | 430.8 | 1095 | force-fire ground [1437.94, 425.64, 200.0] |
| 6486 | 451.8 | 432.2 | 1095 | move [1508.84, 416.15, 200.0] |
| 6518 | 453.9 | 434.3 | 1095 | move [1269.39, 445.72, 200.0] |
| 6547 | 455.8 | 436.2 | 1095 | move [1573.54, 369.56, 200.0] |
| 6560 | 456.7 | 437.1 | 1095 | force-attack obj 1090 Dolphin |
| 6664 | 463.6 | 443.9 | 1095 | move [1324.58, 447.4, 200.0] |
| 6678 | 464.5 | 444.9 | 1095 | move [1566.02, 403.21, 200.0] |
| 6699 | 465.9 | 446.3 | 1095 | move+facing [1664.13, 425.64, 200.0] |
| 6815 | 473.6 | 453.9 | 1095 | TARGET of 01 SpecialPower_TriggerEMPCruiseMissle from 1304 Carrier |

### Dolphin 海豚 (AlliedAntiNavalScout) — object 1090

- **produced**: Naval yard, queued f2346 (g156.4) → out ≈g175.7 (est.) = P196.9 / L177.3.
- **P 437.9–448.1** (L 418.3–428.5, frames 6276–6400): move, force-fire at the water, jump (order FF, position)
- **P 456.7–459.4** (L 437.1–439.7, frames 6560–6570): force-attacked by the Riptide
- **seen**: Jump f6391 (SpecialPower_TriggerJump at a position) = P445.5.
- **fate**: not referenced after f6560 (fate not checked)
- **sheets**: `sheets/10_dolphin_pb.jpg` / `_live.jpg`, `sheets/11_riptide_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 6276 | 437.9 | 418.3 | 1090 | select |
| 6282 | 438.3 | 418.6 | 1090 | move [1427.56, 399.14, 200.0] |
| 6311 | 440.2 | 420.6 | 1090 | force-fire ground [1600.2, 418.24, 200.0] |
| 6391 | 445.5 | 425.9 | 1090 | ability(FF) SpecialPower_TriggerJump target=- pos=[1628.37, 428.31, 200.0] |
| 6560 | 456.7 | 437.1 | 1090 | TARGET of force-attack obj by 1095 Riptide |

### Hydrofoil 水翼船 (AlliedAntiAirShip) — object 1086

- **produced**: Naval yard, queued f2335 (g155.7) → out ≈g165.7 (est.) = P187.0 / L167.3.
- **P 390.1–399.1** (L 370.5–379.5, frames 5554–5660): five moves within 6 s (turn tests)
- **P 413.7–425.6** (L 394.0–406.0, frames 5910–6060): force-attack the Cryocopter (phalanx), weapon scrambler, moves
- **P 647.7–650.7** (L 628.0–631.0, frames 9445–9460): move
- **P 707.5–714.2** (L 687.8–694.6, frames 10348–10420): force-attacked by the Vindicator; move
- **seen**: Weapon scrambler beam (green grid) on the Cryocopter ≈P420–422.
- **fate**: alive (hit by the Vindicator ≈P712, still moves)
- **sheets**: `sheets/08_hydrofoil_pb.jpg` / `_live.jpg`, `sheets/25_vindicator_hydrofoil_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 5554 | 390.1 | 370.5 | 1086 | select |
| 5568 | 391.0 | 371.4 | 1086 | move [1146.31, 333.45, 200.0] |
| 5579 | 391.8 | 372.1 | 1086 | move [1058.03, 342.11, 200.0] |
| 5584 | 392.1 | 372.4 | 1086 | move [1008.76, 342.6, 200.0] |
| 5598 | 393.0 | 373.4 | 1086 | move [1122.18, 623.88, 200.0] |
| 5650 | 396.5 | 376.8 | 1086 | move [1253.2, 475.86, 200.0] |
| 5910 | 413.7 | 394.0 | 1086 | select |
| 5933 | 415.2 | 395.5 | 1086 | force-attack obj 1147 Cryocopter |
| 5968 | 417.5 | 397.9 | 1086 | move [1223.63, 555.03, 200.0] |
| 5976 | 418.0 | 398.4 | 1086 | ability SpecialPower_ToggleWeaponScrambler |
| 5986 | 418.7 | 399.1 | 1086 | move [1469.67, 515.66, 200.0] |
| 6000 | 419.6 | 400.0 | 1086 | force-attack obj 1147 Cryocopter |
| 6043 | 422.5 | 402.8 | 1086 | move [1214.02, 604.34, 200.0] |
| 6052 | 423.1 | 403.4 | 1086 | move [1245.28, 504.51, 200.0] |
| 9445 | 647.7 | 628.0 | 1086 | select |
| 9453 | 648.2 | 628.6 | 1086 | move [1001.65, 987.18, 200.0] |
| 10348 | 707.5 | 687.8 | 1086 | TARGET of force-attack obj by 1107 Vindicator |
| 10404 | 711.2 | 691.5 | 1086 | select |
| 10412 | 711.7 | 692.0 | 1086 | move [1125.43, 1109.21, 200.0] |

### Assault destroyer 突击驱逐舰 (AlliedAntiNavyShipTech1) — object 1150

- **produced**: Naval yard, queued f4140 (g276.0) → out ≈g296 (est.) = P316.4 / L296.7.
- **P 423.9–439.5** (L 404.2–419.9, frames 6064–6270): move, attack an enemy boat 1158, force-fire at the water, black-hole armor on/off, moves
- **P 634.1–637.4** (L 614.5–617.8, frames 9240–9260): moves
- **seen**: The enemy 1158 (frozen by the Cryocopter) is destroyed ≈P426.2–427 (debris). Black-hole armor on f6179 (P431.5), off f6232 (P435.0).
- **fate**: alive
- **sheets**: `sheets/09_destroyer_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 6064 | 423.9 | 404.2 | 1150 | select |
| 6071 | 424.3 | 404.7 | 1150 | move [1467.79, 411.45, 200.0] |
| 6089 | 425.5 | 405.9 | 1150 | attack obj 1158 enemy (AI) |
| 6118 | 427.4 | 407.8 | 1150 | force-fire ground [1530.7, 437.5, 200.0] |
| 6179 | 431.5 | 411.8 | 1150 | ability SpecialPower_ToggleMagneticArmor |
| 6232 | 435.0 | 415.3 | 1150 | ability SpecialPower_ToggleMagneticArmor |
| 6252 | 436.3 | 416.7 | 1150 | move [1307.65, 474.66, 200.0] |
| 6265 | 437.2 | 417.5 | 1150 | move [1129.23, 557.73, 200.0] |
| 6868 | 477.1 | 457.4 | 1150 | select |
| 9240 | 634.1 | 614.5 | 1150 | select |
| 9245 | 634.4 | 614.8 | 1150 | move [1302.29, 801.24, 200.0] |
| 9254 | 635.0 | 615.4 | 1150 | move [1468.69, 835.19, 200.0] |

### Aircraft carrier 航空母舰 (AlliedAntiStructureShip) — object 1304

- **produced**: Naval yard, queued f5730 (g382.0) → out ≈g412 (est.) = P431.5 / L411.9; first selected f6715.
- **P 467.0–476.6** (L 447.3–456.9, frames 6715–6830): EMP (blackout) missile on own Riptide 1095 (order 01)
- **seen**: No drone attack ordered; only the missile (in flight ≈P476–480, L456–460).
- **fate**: alive
- **sheets**: `sheets/12_carrier_emp_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 6715 | 467.0 | 447.3 | 1304 | select |
| 6815 | 473.6 | 453.9 | 1304 | ability(01) SpecialPower_TriggerEMPCruiseMissle target=1095 Riptide pos=[1666.75, 421.41, 200.0] |

### Engineer 工程师 (AlliedEngineer) — object 1005, 1006, 1060

- **produced**: 1005, 1006: barracks, queued f268/f283 → out ≈g27.9 / g37.9. 1060: barracks, queued f1932 (g128.8) → out ≈g140.5 = P162.0 / L142.3.
- **P 52.0–56.2** (L 32.4–36.6, frames 447–480): 1005 enter/capture a map object (target 68 given on the minimap)
- **P 62.0–66.1** (L 42.4–46.5, frames 598–630): 1006 same (target 75)
- **P 521.4–528.9** (L 501.8–509.2, frames 7538–7620): 1060 moves, medical tent on/off
- **P 529.5–534.2** (L 509.8–514.5, frames 7659–7700): 1060 enters the IFV
- **P 719.1–730.4** (L 699.5–710.8, frames 10524–10665): 1060 move, enters the Century bomber
- **seen**: The early engineers walk off-screen (captures not visible in either video). Heal tent (SpecialPower_ToggleAlliedEngineerHeal) on f7580, off f7614.
- **fate**: 1060 aboard the bomber at the end
- **sheets**: `sheets/01_engineers_capture_pb.jpg` / `_live.jpg`, `sheets/16_engineer_ifv_pb.jpg` / `_live.jpg`, `sheets/26_bomber_engineer_dog_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 447 | 52.0 | 32.4 | 1005 | select |
| 471 | 53.6 | 34.0 | 1005 | enter |
| 598 | 62.0 | 42.4 | 1006 | select |
| 624 | 63.7 | 44.1 | 1006 | enter |
| 7538 | 521.4 | 501.8 | 1060 | select |
| 7547 | 522.0 | 502.4 | 1060 | move [1358.63, 1962.97, 210.0] |
| 7564 | 523.2 | 503.5 | 1060 | move [1378.03, 1973.4, 210.0] |
| 7580 | 524.2 | 504.6 | 1060 | ability SpecialPower_ToggleAlliedEngineerHeal |
| 7614 | 526.5 | 506.8 | 1060 | ability SpecialPower_ToggleAlliedEngineerHeal |
| 7659 | 529.5 | 509.8 | 1060 | select |
| 7670 | 530.2 | 510.5 | 1060 | enter 1087 IFV |
| 7686 | 531.2 | 511.6 | 1060 | enter 1087 IFV |
| 7696 | 531.9 | 512.3 | 1060 | removed from selection |
| 10524 | 719.1 | 699.5 | 1060 | select |
| 10533 | 719.7 | 700.1 | 1060 | move [1270.12, 1661.49, 210.0] |
| 10659 | 728.1 | 708.4 | 1060 | enter 1936 Century |

### Attack dog 军犬 (AlliedScoutInfantry) — object 1008, 1009, 1041

- **produced**: 1008, 1009: barracks, queued f292/f300 → out ≈g39.9 / g41.9. 1041: queued f1927 (g128.5) → out ≈g130.5 = P152.0 / L132.4.
- **P 116.4–119.1** (L 96.7–99.5, frames 1419–1430): 1008+1009 move to the east rally area
- **P 657.6–662.9** (L 638.0–643.3, frames 9595–9645): 1041 move, bark
- **P 734.9–738.1** (L 715.3–718.4, frames 10763–10780): 1041 attacks enemy 1244
- **seen**: Bark (SpecialPower_Bark) f9642 = P660.7.
- **fate**: alive
- **sheets**: `sheets/02_dogs_pk_garrison_pb.jpg` / `_live.jpg`, `sheets/22_ifv_spy_dog_pb.jpg` / `_live.jpg`, `sheets/26_bomber_engineer_dog_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 1419 | 116.4 | 96.7 | 1008 | select |
| 1419 | 116.4 | 96.7 | 1009 | select |
| 1428 | 117.0 | 97.3 | 1008 | move [3867.5, 2114.17, 210.0] |
| 1428 | 117.0 | 97.3 | 1009 | move [3867.5, 2114.17, 210.0] |
| 3876 | 279.0 | 259.4 | 1041 | select |
| 9595 | 657.6 | 638.0 | 1041 | select |
| 9601 | 658.0 | 638.4 | 1041 | move [1423.72, 2116.12, 210.0] |
| 9642 | 660.7 | 641.1 | 1041 | ability SpecialPower_Bark |
| 10763 | 734.9 | 715.3 | 1041 | select |
| 10774 | 735.7 | 716.0 | 1041 | attack obj 1244 enemy (AI) |
| 10794 | 737.0 | 717.3 | 1041 | deselect-all |

### Peacekeeper 镇暴队 (AlliedAntiInfantryInfantry) — object 1011, 1014, 1016, 1018, 1021, 1024, 1025, 1028, 1078, 1146, 1715

- **produced**: First 10: barracks, queued f308–f340 → out every 5 s ≈g46.9–91.9 (ids 1011…1028, 8 of them ordered). 1078: queued f1938 → ≈g145.5. 1146: queued f3954 (g263.6) → ≈g276.3. 1715: a survivor of the buildings sold at g598.8–606.9.
- **P 120.0–165.1** (L 100.3–145.5, frames 1473–2125): eight PKs garrison civilian buildings 925/927 in the town east (order 10)
- **P 543.5–546.7** (L 523.8–527.1, frames 7871–7890): 1146 enters the IFV
- **P 598.6–601.7** (L 579.0–582.0, frames 8704–8720): 1078 riot shield
- **P 602.9–605.3** (L 583.2–585.7, frames 8768–8775): 1078 force-attacked by the IFV
- **P 688.7–701.7** (L 669.0–682.0, frames 10064–10230): 1715 move, riot shield on/off, force-fire at ground, stop
- **seen**: Garrisoning seen in the live video L100–111 (yellow garrison markers on the buildings). Riot shield (SpecialPower_ToggleRiotShield) 1078 on f8718; 1715 on f10082, off f10138.
- **fate**: 1146: no reference after f8653 (fate not checked)
- **sheets**: `sheets/02_dogs_pk_garrison_pb.jpg` / `_live.jpg`, `sheets/16_engineer_ifv_pb.jpg` / `_live.jpg`, `sheets/19_spy_ifv_pk_pb.jpg` / `_live.jpg`, `sheets/24_pk_survivor_shield_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 1473 | 120.0 | 100.3 | 1011 | select |
| 1476 | 120.1 | 100.5 | 1011 | enter 925 CivBuilding |
| 1526 | 123.5 | 103.8 | 1011 | removed from selection |
| 1528 | 123.6 | 103.9 | 1014 | select |
| 1534 | 124.0 | 104.3 | 1014 | enter 927 CivBuilding2 |
| 1554 | 125.3 | 105.7 | 1014 | enter 925 CivBuilding |
| 1571 | 126.4 | 106.8 | 1016 | select |
| 1584 | 127.3 | 107.6 | 1016 | enter 925 CivBuilding |
| 1633 | 130.5 | 110.9 | 1018 | select |
| 1641 | 131.1 | 111.4 | 1018 | enter 925 CivBuilding |
| 1764 | 139.2 | 119.6 | 1018 | select |
| 1764 | 139.2 | 119.6 | 1021 | select |
| 1771 | 139.7 | 120.0 | 1018 | enter 925 CivBuilding |
| 1771 | 139.7 | 120.0 | 1021 | enter 925 CivBuilding |
| 1780 | 140.3 | 120.6 | 1018 | removed from selection |
| 1983 | 153.7 | 134.1 | 1025 | select |
| 1988 | 154.0 | 134.4 | 1025 | enter 925 CivBuilding |
| 2033 | 157.0 | 137.4 | 1024 | select |
| 2042 | 157.6 | 138.0 | 1024 | enter 925 CivBuilding |
| 2078 | 160.0 | 140.4 | 1024 | removed from selection |
| 2095 | 161.1 | 141.5 | 1028 | select |
| 2100 | 161.5 | 141.8 | 1028 | enter 925 CivBuilding |
| 2121 | 162.8 | 143.2 | 1028 | removed from selection |
| 7871 | 543.5 | 523.8 | 1146 | select |
| 7877 | 543.9 | 524.2 | 1146 | enter 1087 IFV |
| 7886 | 544.5 | 524.8 | 1146 | removed from selection |
| 8653 | 595.3 | 575.6 | 1146 | TARGET of force-attack obj by 1087 IFV |
| 8704 | 598.6 | 579.0 | 1078 | select |
| 8718 | 599.6 | 579.9 | 1078 | ability SpecialPower_ToggleRiotShield |
| 8768 | 602.9 | 583.2 | 1078 | TARGET of force-attack obj by 1087 IFV |
| 10064 | 688.7 | 669.0 | 1715 | select |
| 10069 | 689.0 | 669.3 | 1715 | move [1243.61, 1804.43, 210.0] |
| 10082 | 689.9 | 670.2 | 1715 | ability SpecialPower_ToggleRiotShield |
| 10138 | 693.6 | 673.9 | 1715 | ability SpecialPower_ToggleRiotShield |
| 10161 | 695.1 | 675.4 | 1715 | force-fire ground [1180.44, 1766.71, 210.0] |
| 10225 | 699.3 | 679.7 | 1715 | stop |

### Javelin soldier 标枪导弹手 (AlliedAntiVehicleInfantry) — object 1082

- **produced**: Barracks, queued f1943 (g129.5) → out ≈g150.5 = P171.9 / L152.2.
- **P 563.3–585.8** (L 543.7–566.2, frames 8171–8480): moves, laser lock on, force-fire at ground, laser lock off, moves
- **seen**: Laser lock = SpecialPower_RadarLock (on f8226, off f8399). Force-fire with the laser on: red laser line and red dot on the ground ≈P572.6–577.5, then hits on the point ≈P578.5 and ≈P582.5.
- **fate**: alive
- **sheets**: `sheets/18_javelin_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 8171 | 563.3 | 543.7 | 1082 | select |
| 8199 | 565.2 | 545.6 | 1082 | move [1477.79, 1930.84, 210.0] |
| 8213 | 566.1 | 546.5 | 1082 | move [1445.63, 1877.93, 210.0] |
| 8226 | 567.0 | 547.3 | 1082 | ability SpecialPower_RadarLock |
| 8247 | 568.4 | 548.7 | 1082 | force-fire ground [1571.93, 1775.03, 210.0] |
| 8380 | 577.2 | 557.5 | 1082 | select |
| 8399 | 578.4 | 558.8 | 1082 | ability SpecialPower_RadarLock |
| 8459 | 582.4 | 562.8 | 1082 | move [1516.8, 1850.6, 210.0] |
| 8469 | 583.1 | 563.4 | 1082 | move [1438.33, 1890.54, 210.0] |

### Spy 间谍 (AlliedInfiltrationInfantry) — object 1145

- **produced**: Barracks, queued f3920 (g261.3) → out ≈g271.3 = P291.8 / L272.2.
- **P 584.1–594.4** (L 564.4–574.8, frames 8484–8610): moves, bribe button, enters the IFV
- **P 651.7–654.7** (L 632.0–635.0, frames 9505–9520): enters the IFV again
- **seen**: Bribe was sent as FE (no target) at f8528; a green targeting ring shows ≈P588–590 but no 01 (power on object) followed, so the bribe was not used on anything.
- **fate**: alive (inside/outside the IFV)
- **sheets**: `sheets/19_spy_ifv_pk_pb.jpg` / `_live.jpg`, `sheets/22_ifv_spy_dog_pb.jpg` / `_live.jpg`

| frame | pb video | live video | object | event |
|---:|---:|---:|---:|---|
| 8484 | 584.1 | 564.4 | 1145 | select |
| 8488 | 584.3 | 564.7 | 1145 | move [1481.1, 1902.89, 210.0] |
| 8503 | 585.3 | 565.7 | 1145 | move [1432.0, 1861.47, 210.0] |
| 8528 | 587.0 | 567.3 | 1145 | ability SpecialPower_Bribe |
| 8594 | 591.4 | 571.7 | 1145 | enter 1087 IFV |
| 8606 | 592.1 | 572.5 | 1145 | removed from selection |
| 9505 | 651.7 | 632.0 | 1145 | select |
| 9515 | 652.3 | 632.7 | 1145 | enter 1087 IFV |
| 9519 | 652.6 | 632.9 | 1145 | removed from selection |

### Superweapons and selling

- **Proton collider 质子对撞机 (AlliedSuperWeaponAdvanced) 1105**: placed f3758 (g250.5) = P271.2 / L251.6; fires f9728 at (2603,1736) = P666.4 / L646.8; five full-screen flashes L650.3–654.1 / P669.8–673.7. Sheet `sheets/23_proton_collider_pb.jpg`.
- **Chronosphere 超时空传送仪 (AlliedSuperWeapon) 1178**: placed f5497 (g366.5) = P386.3 / L366.7; select f9381 at (1281,594) = P643.4 / L623.8, spawn f9418 at (788,918) = P645.9 / L626.2. Sheet `sheets/21_chronosphere_pb.jpg`.
- **Sell**: naval yard 1033 f8982 = P617.0 / L597.4, war factory 1065 f9040 = P620.9 / L601.2, tech structure 1100 f9104 = P625.1 / L605.5; survivor infantry swim/walk out (one of them is PK 1715). Sheet `sheets/20_sell_pb.jpg`.

## 7. 截图表 Contact sheets

`build/ra3ref/test2/sheets/<name>_pb.jpg` (playback) and `<name>_live.jpg` (live, shows the selection portrait), up to 24 thumbnails each, labelled with the video time and the replay frame.

| sheet | P range | L range | content |
|---|---|---|---|
| 01_engineers_capture | 51.2–84.0 | 31.6–64.4 | Engineers 1005/1006: order 10 (enter/capture) given on the minimap (type-5 target) |
| 02_dogs_pk_garrison | 115.8–167.4 | 96.1–147.8 | Dogs 1008+1009 move (95.2); PKs 1011..1028 garrison civilian buildings 925/927 (order 10) |
| 03_vindicator | 301.5–319.3 | 281.8–299.7 | Vindicator 1107: moves 286/289, force-fire ground 292.5 |
| 04_apollo | 315.4–331.3 | 295.7–311.6 | Apollo 1126: moves, force-attack Cryocopter 1147 (300.4), return-to-airfield (305.0) |
| 05_cryocopter | 326.3–377.9 | 306.6–358.3 | Cryocopter 1147: moves, cryo beam on IFV 1087 (319.7), shrink ray on Prospector 1012 (353.9) |
| 06_ifv_move_frozen | 332.2–367.0 | 312.6–347.4 | IFV 1087: move 313.5, move+facing 315.7, frozen by Cryocopter 319.7, move 345.7 |
| 07_prospectors | 354.1–381.9 | 334.4–362.2 | Prospector 1096 move+facing 336.3; Prospector 1012 moves, move+facing 348.2/350.2, shrunk 353.9, harvest(48) 359.3 |
| 08_hydrofoil | 389.8–424.6 | 370.2–404.9 | Hydrofoil 1086: moves, force-attack Cryocopter 395.5/400.0, weapon scrambler toggle 398.4 |
| 09_destroyer | 423.6–439.5 | 404.0–419.8 | Destroyer 1150: move, attack enemy 1158 (405.9), force-fire ground 407.9, black-hole armor on 411.9 / off 415.5, moves |
| 10_dolphin | 437.5–459.4 | 417.9–439.7 | Dolphin 1090: move, force-fire ground 420.7, jump 426.1; force-attacked by Riptide 437.3 |
| 11_riptide | 448.4–468.3 | 428.8–448.6 | Riptide ACV 1095: moves, force-fire ground 431.1, force-attack Dolphin 437.3, moves, move+facing 446.6 |
| 12_carrier_emp | 466.3–482.2 | 446.7–462.5 | Carrier 1304: EMP (blackout) missile on Riptide 1095 at 454.3 |
| 13_mcv_guardian | 488.1–503.0 | 468.5–483.4 | MCV 1106 moves 469.4/470.5; Guardian 1192 force-attacks MCV 472.7, target painter on 478.7 / off 482.0, move 482.9 |
| 14_mirage | 502.0–517.9 | 482.4–498.3 | Mirage 1283: moves, force-attack MCV 486.7, mirage field on 491.9 / off 496.2, move 497.1 |
| 15_prospector_unpack | 516.9–525.9 | 497.3–506.2 | Prospector 1096: unpack (order 00, facing 3.927) at 501.3 |
| 16_engineer_ifv | 520.9–550.7 | 501.3–531.1 | Engineer 1060 moves, heal tent on 505.3/off 507.6, enters IFV 511.3; IFV repairs MCV 514.1; evacuate 521.3; PK 1146 enters 525.1; IFV force-fire ground 527.0; evacuate 529.9 |
| 17_athena | 548.7–564.6 | 529.1–545.0 | Athena 1175: force-fire ground 531.8 (orbital beam), aegis shield on 537.2 |
| 18_javelin | 562.6–584.5 | 543.0–564.8 | Javelin 1082: moves, laser lock on 548.4, force-fire ground 549.8, laser lock off 559.9, moves |
| 19_spy_ifv_pk | 583.5–608.3 | 563.8–588.6 | Spy 1145: moves, bribe 568.5, enters IFV 572.9; IFV force-attacks PK 1146 (576.9); PK 1078 riot shield 581.2; IFV force-attacks PK 1078 (584.5); evacuate 586.8 |
| 20_sell | 608.3–630.1 | 588.6–610.5 | Vindicator attacks enemy 1479 (592.9); sell naval yard 598.8, war factory 602.7, tech structure 606.9 (survivor PKs) |
| 21_chronosphere | 630.1–650.0 | 610.5–630.4 | Cryocopter/Destroyer moves; Chronosphere select 625.4 at (1280,594), spawn 627.9 at (788,918) |
| 22_ifv_spy_dog | 651.0–663.9 | 631.3–644.3 | Spy enters IFV 634.3; IFV attacks enemy 1306 635.8; evacuate 638.9; Dog 1041 move 640.1, bark 642.8 |
| 23_proton_collider | 663.9–679.8 | 644.3–660.1 | Proton collider 1105 fires at (2603,1736) 648.5 |
| 24_pk_survivor_shield | 686.7–700.6 | 667.1–681.0 | PK 1715 (sell survivor): move, riot shield on 672.1/off 675.9, force-fire ground 677.4, stop 681.7 |
| 25_vindicator_hydrofoil | 703.6–714.5 | 684.0–694.9 | Vindicator 1107 force-attacks Hydrofoil 1086 (689.9); Hydrofoil move 694.1 |
| 26_bomber_engineer_dog | 717.5–765.2 | 697.9–745.5 | Engineer 1060 enters Century bomber 1936 (710.6); Dog 1041 attacks enemy 1244 (718.3); bomber move 728.0, attacks enemy 1718 (733.0/734.8), move 740.3, eject passengers 743.3 |

## 8. 未解决与意外 Open questions and surprises

- **Player byte low bits**: they are not noise but part of the command (2: orders 00–48, 1: selection and powers F5–FF,
  0: the end-of-game 01). `ra3replay.py` now looks names up by (command, low bits) first; parsing is unchanged.
- **Argument type 5**: only seen as the target of 10 (enter) given on the minimap (68, 75); test1 sends the same 75 as a normal
  object id (type 4). Probably an object known only through the fog / minimap (a "ghost" id); the targets are map objects.
- **Game clock**: 15.106 replay frames per video second in both videos (0.7 % faster than 15/s against the recorder's clock), so a
  constant offset is wrong by up to 2–3 s at the ends; use the formula of section 2.
- **Playback camera** is the viewer's own (moved by hand), not the recorded player camera: the chronosphere's effect (target near
  (1281, 594) → (788, 918), frames 9381/9418) is off-screen in the playback; the live video has it (camera cut at L622.1/625.2).
  The large grid seen in the playback at P642–645 is not explained (no order at that moment).
- Unknown small arguments: 2C's int (2, 3, 2, 4 for single units), 05's bool (always false), 09's second int (always 1), 0C's 1,
  F5's (true, false), the (0, 1) pair in 00/01/FE/FF, 47's 0 (frame 1).
- **Spy bribe** was sent as FE (no target) and no targeted order followed; a green ring shows around P588–590.
- **Deaths**: no own-unit death was confirmed in the videos. Hits seen: IFV frozen (≈P340–346), Hydrofoil hit by the
  Vindicator (≈P712), the EMP missile flying at the Riptide (≈P476–480, impact not checked); the Dolphin (after f6560) and PK 1146 (after f8653) are never
  referenced again — check their fate in the playback if needed. The only death seen is the enemy boat 1158 (≈P426.5).
- The AI attacked the base during the test (enemy ids 1244, 1306, 1479, 1718), so some combat in the videos is not part of the test.
- Not tested: Tanya (as intended), the war factory's Riptide, attack-move / force-move, guard, stances, groups, the Carrier's drones
  (only the missile), what the Proton collider hit and which units the Chronosphere moved (not checked; the playback camera was elsewhere).

