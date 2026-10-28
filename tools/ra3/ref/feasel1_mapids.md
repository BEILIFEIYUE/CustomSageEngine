# Cabana Republic (`map_mp_2_feasel1`): how original Red Alert 3 1.12 numbers the map's objects

Found 2026-10-27 from the map file plus test1 / test2 (`outsidedata/原版测试和录像/`). Scripts and full lists:
`build/ra3ref/mapids/` (see the end).

## 1. The rule

    object id = 2 + k        k = 1, 2, ... = rank, in FILE ORDER of the ObjectsList, of the map objects the game creates

The game creates a map object when its template is a GameObject whose KindOf has **neither `OPTIMIZED_PROP` nor
`OPTIMIZED_SOUND`**. So it skips:

| skipped | count | how to tell |
|---|---:|---|
| roads (road points, flags 2/4/…) | 528 | template is a `Road` asset, not a GameObject (YucatanDirtRoad01, HavanaSidewalk03, ...) |
| `*Waypoints/Waypoint` | 2 | Player_1_Start, Player_2_Start |
| objects without a template | 5 | PALMTREE01/02/03: the map stream has only a W3DMesh of that name |
| `OPTIMIZED_PROP` | 2644 | grass, bushes, coral, small rocks, crates, planters (EditorSorting OPTIMIZED_PROPS) |
| `OPTIMIZED_SOUND` | 249 | Amb_* ambient sounds |
| **created** | **974** | 491 `SIMPLE_OBJECT_PROP` (trees, cars, signs, lamps, oil drums, fences), 440 `INERT` (cliff walls, sea-cliff walls, street segments, large rocks, sunken ships), 43 structures (civilian buildings, tech buildings, ore mines) |

It is the KindOf that counts, not EditorSorting: cliff walls and street segments are listed under OPTIMIZED_PROPS in
WorldBuilder but carry no `OPTIMIZED_PROP` flag, and they must be counted or every anchor after file index ~1089 is off by hundreds.
4402 objects in the file = 974 + 528 + 2 + 5 + 2644 + 249.

So the map objects take ids **3 … 976**. The next id, **977, is player slot 0's construction yard** (the yard at Player_1_Start).
978 is probably the AI's yard: 979 is the first building player 111 placed, in both replays. The AI's orders are not in the replay, so 978 is not checked.
The ids are given in file order (index 0 first). That is the reverse of the WorldBuilder `uniqueID` numbers:
`uniqueID` n = 4401 − file index, which has nothing to do with the game's ids.

Template KindOf comes from the map's own asset stream (`map.11.manifest` in Maps11.big, the newest one that 1.12 loads
for this map) and from `static.manifest` (OreNode). The `.map` file itself is only in MapsMultiplayer.big; no patch replaces it.

## 2. Evidence

Each reference to an id below 977 in the two replays, with the camera's view centre when the order was given. The view centre is the
camera position + 422 in y: the recorded camera always has a pitch of 37.5° and a height of 760, so it sees the ground (z 210) 422 further north.

| replay | frame | order | arg type | id | → object (rule) | position | distance from view centre |
|---|---:|---|---|---:|---|---|---:|
| test1 | 509 | 10 enter (engineer) | int5 | 68 | OilDerrick | (3805.5, 2929.9) | 2989 (off screen) |
| test1 | 679 | 10 enter (engineer) | obj | 75 | OilDerrick | (3005.3, 2926.2) | **96** (camera jumped there at f662) |
| test2 | 471 | 10 enter (engineer 1005) | int5 | 68 | OilDerrick | (3805.5, 2929.9) | 2989 (off screen) |
| test2 | 624 | 10 enter (engineer 1006) | int5 | 75 | OilDerrick | (3005.3, 2926.2) | 2361 (off screen) |
| test2 | 1476 | 10 enter (PK 1011) | obj | 925 | HV_HOTEL06 (civilian, garrison) | (3713.7, 1991.5) | **34** |
| test2 | 1534 | 10 enter (PK 1014) | obj | 927 | HV_HOTEL05 (civilian, garrison) | (3440.5, 1748.4) | 181 |
| test2 | 1554–2100 | 10 enter (7 more) | obj | 925 | HV_HOTEL06 | | 17–189 |
| test2 | 2447 | F5 select | obj | 925 | HV_HOTEL06 (portrait 民用建筑) | | 247 |
| test2 | 5390 | 48 (Prospector 1012) | obj | 973 | OreNode | (1662.3, 1456.0) | 334 |

- Every type-4 (`obj`) reference lands on the right kind of object, on screen (≤ 334 from the view centre). Every type-5
  (`int5`) reference lands on an object far off screen. So **type 5 is the same object id, for a target picked on the
  minimap / not on screen**. test1 shows this directly: the same derrick 75 is sent as type 5 from the base and as type 4 after the camera
  jumped to it.
- 973 is the ore mine next to the first refinery (placed f709 at (1535, 1583), 180 away). Prospector 1012 is that refinery's free Prospector.
  The second refinery (f1048, (1111, 1605)) sits on ore mine 975.
- 68/75 are the map's only two oil derricks (the engineers' obvious first captures). 925/927 are the two hotels of the town where the
  rally point (3906, 2018) and the dogs' move (3868, 2114) were.
- Other offsets fail (`build/ra3ref/mapids/offsets.py`, offsets −1…4). Offset 0, which "ids below 977" suggested, gives 68 = an oil drum,
  75 = an ore mine 1400–3600 away (an engineer cannot capture it), and 927 = a bungalow 1394 away (off screen, but sent as type 4). Only +2 fits all of them,
  and it also makes the last map object (976) sit right before the yard (977).
- The anchors are at ranks 66, 73, 923, 925 and 971, plus the end (974 → 976 → 977). So the count has to be right on both sides of the
  ~850 props and cliff walls between them. File order (not uniqueID order) and the KindOf filter above are both required for that.

## 3. Ids referenced by test1 / test2

| id | template | x | y | angle | file index | owner | confidence |
|---:|---|---:|---:|---:|---:|---|---|
| 68 | OilDerrick | 3805.5 | 2929.9 | −0.785 | 139 | PlyrNeutral | high |
| 75 | OilDerrick | 3005.3 | 2926.2 | 0.785 | 150 | PlyrNeutral | high (test1 view check) |
| 925 | HV_HOTEL06 | 3713.7 | 1991.5 | 0.785 | 3867 | PlyrCivilian | high |
| 927 | HV_HOTEL05 | 3440.5 | 1748.4 | 0.000 | 3897 | PlyrCivilian | high |
| 973 | OreNode | 1662.3 | 1456.0 | 2.356 | 4396 | PlyrNeutral | high |

All structures of the map (everything that is not a prop or cliff wall), for later replays:

| id | template | x | y | | id | template | x | y |
|---:|---|---:|---:|---|---:|---|---:|---:|
| 68 | OilDerrick | 3805.5 | 2929.9 | | 929 | YU_BUNGALOW02 | 2216.0 | 1631.5 |
| 75 | OilDerrick | 3005.3 | 2926.2 | | 940 | YU_BUNGALOW02 | 1394.3 | 3060.1 |
| 76 | OreNode | 3677.6 | 4404.6 | | 941 | YU_BUNGALOW02 | 1656.8 | 3320.2 |
| 77 | OreNode | 3062.4 | 4404.6 | | 942 | HV_Hotel10 | 3187.0 | 2003.9 |
| 78 | YU_TikiHut01 | 3544.9 | 156.9 | | 961 | OreNode | 5735.3 | 3513.7 |
| 79 | ObservationPostTechStructure | 3411.5 | 172.6 | | 962 | YU_BUNGALOW01 | 5252.1 | 3057.1 |
| 81 | YU_TikiHut01 | 3280.5 | 161.7 | | 963 | YU_BUNGALOW01 | 5134.7 | 3172.8 |
| 506 | ObservationPostTechStructure | 5315.6 | 3651.6 | | 964 | YU_BUNGALOW01 | 1538.4 | 3058.9 |
| 507 | ObservationPostTechStructure | 3876.1 | 3333.4 | | 965 | YU_BUNGALOW01 | 1660.5 | 3180.5 |
| 508 | ObservationPostTechStructure | 2897.7 | 3309.6 | | 966 | HospitalTechStructure | 3460.0 | 2355.0 |
| 509 | ObservationPostTechStructure | 1470.9 | 3625.7 | | 967 | YU_BUNGALOW01 | 4245.8 | 1408.9 |
| 510 | OreNode | 4335.2 | 1222.7 | | 968 | YU_BUNGALOW01 | 4567.5 | 1515.0 |
| 511 | OreNode | 2447.2 | 1222.7 | | 969 | YU_BUNGALOW01 | 4470.1 | 1419.8 |
| 674 | YU_BUNGALOW02 | 5398.8 | 3056.8 | | 970 | YU_BUNGALOW01 | 2546.2 | 1426.2 |
| 675 | YU_BUNGALOW02 | 5141.5 | 3312.6 | | 971 | YU_BUNGALOW01 | 2268.6 | 1428.1 |
| 770 | YU_TikiHut01 | 3736.4 | 1361.1 | | 972 | OreNode | 5077.7 | 1413.6 |
| 771 | YU_TikiHut01 | 3862.4 | 1434.9 | | 973 | OreNode | 1662.3 | 1456.0 |
| 901 | YU_TikiHut01 | 3246.7 | 1397.8 | | 974 | OreNode | 5756.5 | 1477.2 |
| 910 | YU_TikiHut01 | 3020.0 | 1442.4 | | 975 | OreNode | 983.5 | 1477.2 |
| 925 | HV_HOTEL06 | 3713.7 | 1991.5 | | 976 | OreNode | 1004.7 | 3556.1 |
| 926 | HV_HOTEL07 | 3612.3 | 2087.9 | | | | | |
| 927 | HV_HOTEL05 | 3440.5 | 1748.4 | | | | | |
| 928 | HV_HOTEL02 | 3306.5 | 2156.3 | | | | | |

Player_1_Start (slot 0, player 111) = (1315.4, 1278.1); Player_2_Start = (5484.1, 1276.6).
Every created map object with its id (all 974): `build/ra3ref/mapids/feasel1_ids.tsv`.

## 4. Not settled

- **What ids 1 and 2 are.** Nothing in the map takes them, and the shift is already +2 at the first anchor (rank 66, file index 139;
  the 65 created objects before it are plain trees, a rock and oil drums). So two objects are made before the map objects. They could be
  one per real player (human + AI), one per start waypoint, or a fixed reservation of the engine. With test1/test2 (same map, same
  slots) the three cannot be told apart, so a decoder for **another map or player count must not assume "+2"**. To settle it: a
  replay on a map with a different number of start positions / players, and see whether the first yard is (created map objects + 3).
- 978 = the AI's construction yard is inferred, not seen.
- The rule is shown for this map only. A map with bridges, or objects that spawn others when they are created (Generals' bridge towers), could add
  ids inside the map range.

## 5. Machine-readable (`id template x y`)

```
68 OilDerrick 3805.54 2929.94
75 OilDerrick 3005.32 2926.17
925 HV_HOTEL06 3713.67 1991.54
927 HV_HOTEL05 3440.53 1748.39
973 OreNode 1662.33 1456.01
```

## 6. Files (`build/ra3ref/mapids/`)

| file | what |
|---|---|
| `dump_objects.py` → `objects.tsv`, `objects.json` | the ObjectsList in file order (index, template, x, y, z, angle, flags, uniqueID, non-default properties) |
| `kindof.py` → `kindof.json` | KindOf / EditorSorting of every template, from the map's streams (`streams/map/`) and static (needs `schemas/`, `sagexml/`) |
| `cands.py` | the created objects (the filter of section 1) |
| `offsets.py` | the same references under offsets −1…4 |
| `lowids.py` | every id < 977 in test1/test2 → object, with the camera view centre (the table of section 2) |
| `ids.py` → `feasel1_ids.tsv` | every created map object with its id |
