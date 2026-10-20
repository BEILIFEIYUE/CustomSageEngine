# 红警 3 测试工具

- `scenarios/`：`-ra3scenario` 用的测试场景（格式见 `GeneralsMD/Code/GameEngine/Source/Common/RA3Game.cpp`）。
- `ra3crc.sh`：在设备上把一个场景无界面跑两次，比较逻辑 CRC（确定性检查）。`RA3CRC_WINDOWED=1`：第二次开窗口跑（静音），检查逻辑不受画面影响（R5.3：炮弹的发射点取自模型的静止姿势）。
- `maps.sh`：逐张地图无界面开一局遭遇战，打印地图报告。
- `units.py`、`bench.sh`（R5.1）：单位数值对照。
  - 环境变量 `RA3_UNIT_REPORT=1`（或 `=exit`，报告完直接退出）：游戏把红警 3 数据里三个阵营全部单位和建筑的数值写到 stderr，每个一行 `[ra3unit] <JSON>`（造价、生命、装甲、速度、转向和加速时间、每把武器的射程、弹夹、各段时间、能打什么、伤害），再写它们用到的装甲 `[ra3armor] <JSON>`。
  - 场景命令 `measure <单位> [vs <单位2>]` 开始记录这个单位的移动、转向、开火和单位2 受到的伤害，`measure <单位> report` 输出一行 `[ra3measure]`（速度、转向速度、开火间隔、第一发的距离、每次命中的伤害）。只读，不影响 CRC。
  - `units.py table`：应有数值表；`units.py bench`：生成测量场景（攻击一座不还手的敌方电厂 20 秒，再往北开 600 再开回来）；`units.py compare`：应有和实测逐项比较。
  - `bench.sh <单位>...`：在设备上一次做完：报告、生成场景、无界面跑（每个单位约 12 秒，`-noFPSLimit` 时逻辑不限速）、比较。
- 场景 `antimask.txt`（R5.2）：娜塔莎的狙击枪打不了建筑，守护者坦克可以（`RequiredAntiMask`）。
- 场景 `damage.txt`（R5.4）：维和步兵霰弹枪的 5° 扇形（从自己身上算起，40 伤害到 155 处降到 25）、光棱坦克的延迟伤害。`GGC_RA3_DAMAGE=1`：每次伤害效果命中写进日志（武器、目标、离命中点的距离、算出的和实际造成的伤害）。
- 场景 `effects.txt`（R5.4）：维和步兵近距离把动员兵打飞（冲击波，倒地约 4 秒，期间再中弹不会再飞）、火箭天使的锁定枪让锤子坦克瘫痪 0.2 秒、波能坦克和娜塔莎的直线伤害（目标后面的也打中，侧面和太远的不中）。场景命令 `<单位> fire <武器> <单位2>` 直接开一次火（不管射程和瞄准），用来测单位还没有的武器（技能、升级）；武器名是 `RA3_` 加武器模板名，单位武器组里暂时用不上的武器也会导入。`expect <单位> disabled [EMP|HELD|PARALYZED|...]` / `enabled` 检查瘫痪，`report` 的行尾列出瘫痪类型和剩余帧数。
- 场景 `armor.txt`（R5.5）：方向伤害。守护者正面、侧面、背面中弹受伤 60 / 63 / 66，偏离朝向 50° 算侧面（红警 3 的扇区是前后各 45°）；天启坦克自动回血（受伤 1 秒后每 0.5 秒 2 点）。
- 场景 `crush.txt`（R5.6）：碾压等级。锤子坦克（碾压 20）压死维和步兵（可被碾压 10），压不了谭雅（50）。
- 场景 `naval.txt`（R5.6）：船和潜艇。薙刀（Naginata）巡洋舰航速 85、刺鳐（Stingray）上岸后 50；船浮在水面（高度 0），阿库拉（Akula）潜艇在水下 40；只能在水里的船开往内陆时停在最近的水面，两栖的刺鳐上岸到达目标。场景命令：
  - `probe <位置>`：地面高度和水面高度；
  - `expect <单位> water|land`：在水上还是陆地上；
  - `expect <单位> height <比较> <值>`：离地面（有水处离水面）的高度；
  - `expect <单位> speed <比较> <值>`：`measure` 到目前为止的平均速度。
  - 环境变量 `RA3_REPORT_AI=1`：`report` 加上 AI 状态、当前移动方式、有没有路径。
- 场景 `veterancy.txt`（R5.7）：老兵等级。守护者坦克升老兵后伤害 ×1.25、精英满血 ×1.25、英雄自动回血；出厂老兵升级；打死锤子坦克得 1000 经验。场景命令 `<单位> level <0..3>`、`<单位> experience <点数>`、`<单位> upgrade <RA3_升级名>`，`expect <单位> level|experience <比较> <值>`。R5.7（三）：玩家级的升级（如 `RA3_Upgrade_SovietFaction`）给单位所属的玩家；`expect <单位> condition|nocondition <模型状态>` 检查单位现在显示的模型状态（如 `USER_9`、`STUNNED_STANDING_UP`），`report` 的行尾在倒地时列出 `FLAILING`（空中）、`LYING`（躺着）、`STANDING_UP`（起身）。
- 原版截图对照（R3.12）：原版截图和我们的截图放在 `build/ra3ref/`（不提交）。诊断用环境变量：
  - `GGC_RA3_WATER=1`：列出地图的水域；
  - `GGC_RA3_MAPOBJ=<名字片段|*>`：列出地图物体、路径点的位置和那里的地面高度；
  - `GGC_RA3_WATERDBG=<位>`：关掉水的某些部分（1 水下变暗、2 焦散、4 反射、16 海面、32 白沫、128 海面的光照）。
- **测试场地（R3.12）**：高度改正以后，第一出生点西边原来的空地成了海，出生点本身也在海湾里（原版就是这样，盟军建造场浮在水上）。所以测地面单位的场景开头都有 `anchor at 1520 1980`，把 `start` 定在海湾北边那片 210 高的平坦草地上；`naval.txt` 用海湾、西边的海和这片草地的绝对坐标。场景命令 `anchor <位置>`：之后 `<位置>` 里的 `start` 就是这个点。
- 场景 `stances.txt`（R5.7）：升级状态和姿态。英雄天启坦克换老兵主炮（`RA3StatusBitsUpgrade` 设 `WEAPON_UPGRADED_01`）；四辆守护者分别是停火、原地不动、警戒、攻击，对面的锤子坦克开走后：停火的不开火，原地不动的不动，警戒的追一段再回来，攻击的一直追。场景命令：
  - `<单位> stance AGGRESSIVE|GUARD|HOLD_POSITION|HOLD_FIRE`：只能设单位的 `RA3StancesBehavior` 允许的姿态；
  - 单位名 `everyone`：场景生成的所有单位（敌我都算）。测具体伤害的场景开头用 `everyone stance HOLD_FIRE`，因为单位现在会自己选目标；
  - `expect <单位> moved|displacement <比较> <值>`：测量期间走过的路程、离起点的直线距离；
  - `RA3_REPORT_AI=1` 时，报告加上姿态（`STANCE`）、AI 状态编号和当前目标（`GOAL`）。
- 场景 `sub.txt`（R5.6）：潜艇。阿库拉在水下 40，刺鳐打不了它；阿库拉攻击时浮上水面开火，停止 3 秒后下潜。
- 场景 `transport.txt`（R5.8）：运输。激流气垫船装 5 个步兵（第 6 个装不下）、载着走、放下、车毁时乘客一起死；突击运输车里的乘客从车里开火。场景命令 `<单位> enter <单位2>`、`exit`、`evacuate`、`kill`，`expect <单位> inside <单位2>|outside`、`expect <单位> passengers <比较> <数>`。
- 场景 `garrison.txt`（R5.8）：驻军。动员兵进中立的旅馆，旅馆归我方，从窗口骨骼向外开火；满员和敌人进不去；撤出后变回中立；建筑被毁时乘客活着出来；苏联碉堡始终归建造者。场景命令 `spawn ... neutral`、`expect <单位> owner me|enemy|neutral`、`expect <单位> canenter|cannotenter <单位2>`；`GGC_RA3_BONES=1` 时日志列出找到的开火点骨骼。
- 场景 `ifv.txt`（R5.8）：按乘客换武器。多功能步兵车空车时用导弹，装维和步兵换霰弹枪，装动员兵换机枪；多功能炮塔同样。场景命令 `expect <单位> noweapon <武器>`。
- 场景 `engineers.txt`（R5.8）：工程师。占领中立油井和敌方兵营，修满自己受损的兵营（用掉工程师），修满后进不去，敌方基地防御进不去。
- 场景 `toggles.txt`（R5.9）：切换类技能。维和步兵举盾、守护者开目标指示（冷却 2 秒）、锤子坦克换吸取光束、基洛夫开加速（换移动方式），再切回来。场景命令 `<单位> ability <RA3_技能> [<单位2> | at x y]`，`expect <单位> ready|notready <RA3_技能>`、`expect <单位> status|nostatus <状态>`。
- 场景 `abilities.txt`（R5.9）：开火类技能（`RA3SpecialAbilityUpdate`）。尤里子的心灵爆破、战熊的咆哮（EMP 附近的敌方步兵）、娜塔莎狙击驾驶员（先走进射程，坦克变成无人、中立）。场景命令 `expect <单位> locomotorset <SET_…>`。
- 场景 `transform.txt`（R5.9）：日本变形单位。天狗、打击者原地变形起飞（不动也会升起）、变回落地不掉血；海翼从海里升起，在陆地上空不能变回，在海上变回落入水下。
- 场景 `selfabilities.txt`（R5.9）：给自己加效果、冲锋的技能。帝国武士万岁冲锋、海啸坦克纳米装甲（回血）、忍者烟雾弹、日本工程师冲刺、鬼王冲锋、将军战舰撞击。`ability` 的目标地点可写 `at x y` 或 `near <单位> dx dy`。
- 场景 `attach.txt`（R5.9）：附着。恐怖机器人钻进敌方守护者坦克，在里面吃坦克（坦克死后出来；坦克被别人打死时一起死；一辆坦克只能进一个），爆裂无人机用技能附着到坦克上，下移动命令后脱离。诊断用环境变量：`GGC_RA3_ATTACH=1`（每次附着效果）、`GGC_RA3_ABILITY=1`（技能的走近、触发）、`GGC_RA3_EFFECTS=1`（每把运行效果的武器）、`RA3_DUMP_INI=<文字>`（导入生成的 INI 里含这段文字的块）。
- 场景 `specials.txt`（R5.9）：牛蛙人肉炮把乘客弹到 400 外，谭雅时间腰带回到之前的位置和血量，间谍贿赂身边的敌方坦克（花 1000）。
- 场景 `grapple.txt`（R5.10）：抓住目标的武器。尤里子的念力把锤子坦克举起来、每次削去最大血量的 4%；天启坦克打开鱼叉后把守护者坦克拉到跟前、碾碎；动员兵的燃烧瓶烧死驻在旅馆里的维和步兵。
- 场景 `disguise.txt`（R5.10）：伪装和隐形。间谍伪装成敌方动员兵、突击运输车伪装成敌方锤子坦克后，那些敌人不再打它们；幻影坦克停下后自己变成树，没人把它当目标，一动就变回来；幻影坦克打开力场后，175 内的己方步兵和车辆隐形，关掉后恢复；战熊（侦测 301）找出伪装的间谍和运输车。
- 场景 `sweep.txt`（R5.10）：扫过的伤害。海豚的声波从前方 20 起、以每秒 170 推进 150，扫到的敌舰各挨一次（被瞄准那艘后面的也挨），自己人不挨；海蝎的特斯拉新星（技能，展开 1 秒）一秒内扩到 175，圈内水上的敌方单位各受 200，圈外和自己人不受。
- 场景 `air.txt`（R5.6）：飞机。阿波罗、米格、双刃、辩护者、基洛夫从地面起飞，3 秒后的高度、直线飞行的速度；锤子坦克打不了飞机，米格能打。场景命令：`expect <单位> airborne|grounded`（是否空中目标）；`expect <单位> shots <比较> <值>`（`measure` 到目前为止的开火次数）。
- 场景 `modifiers.txt`（R5.4）：属性修改。守护者的目标指示器（它的另一种模式，用 `fire` 开火）让锤子坦克 1.1 秒内受到的伤害乘 1.5（60 变 90）；恐怖机器人的瘫痪武器让坦克 1.2 秒不能动。`expect <单位> modified|unmodified <AttributeModifier>` 检查，`report` 行尾列出生效的修改和剩余帧数。`RA3_ATTRIBUTE_REPORT=1`：启动时把所有 AttributeModifier 写进日志（`[ra3attribute]`，JSON）。
- 场景 `ocl.txt`（R5.4）：武器生成物体。光棱坦克打中目标后，目标处的节点再打附近最多 5 个敌人（各 25，每个一道光束），不打目标本身；雅典娜炮的光束在目标处持续 2 秒、每 1/15 秒打一次。`GGC_RA3_SCATTER=1`：每个节点打了谁。
- 场景 `projectiles.txt`、`beams.txt`（R5.3）：前者是标枪兵的导弹、守护者和锤子坦克的炮弹、V4 火箭的弧线；后者是光棱坦克、坦克杀手、鬼王的光束，动员兵和镰刀机甲的曳光弹。都在 `map_mp_2_feasel1` 的空地上，配合 `VK8_DUMP_FRAMES` 和 `RA3_HOLD_CAMERA=x,y,缩放`（例如 `1195,1882,0.55`，缩放小于 1 拉近）截图。诊断用环境变量：
  - `GGC_RA3_BONES=1`：每把武器的发射骨骼（状态、武器位、炮管、位置）写进日志；
  - `GGC_RA3_BEAMS=1`：光束和曳光弹读到的数据（贴图、宽度、`ColorEmissive`、起点骨骼、末端粒子）、每次点亮的光束、每次画的曳光弹；
  - `GGC_RA3_TRACER_TEST=1`：曳光弹飞到终点后不消失，留在那里方便截图；
  - `GGC_RA3_TEXTURE_DUMP=<目录>`：把光束用到的贴图存成 .dds。
- `shots.sh`（R3.11）：逐张地图开一局窗口遭遇战，镜头停在出生点，截图并拼成每页 8 张的总览（`build/ra3shots/`，不提交）。测试用环境变量：`RA3_HOLD_CAMERA=1` 镜头停在出生点，`RA3_HOLD_CAMERA=x,y[,缩放]` 停在某一点（不经过镜头限制），`RA3_SCROLL_CAMERA=dx,dy` 每帧按玩家滚动的方式移动镜头（经过镜头限制，用来截地图边缘）。
- 场景 `shadows.txt`（R3.10）：两辆守护者坦克和一座电厂放在 `map_mp_2_feasel1` 的空地上，截图检查阴影。`GGC_RA3_SHADOWS=0` 关掉阴影，用来对比。
- 场景 `fx.txt`、`combat.txt`（R3.9）：前者每 1.5 秒在镜头旁播放坦克开火、坦克被毁、建筑被毁的 FXList（场景命令 `fx <FXList> <位置>`）；后者是两辆守护者对两辆锤子坦克。设置 `GGC_RA3_PARTICLES=1` 时，日志每 2 秒列出所有粒子系统。
- 场景 `modelstates.txt`（R3.8）：在 `map_mp_2_feasel1` 上摆出建到一半的电厂、不同血量的守护者坦克、正在展开的建造场，配合 `VK8_DUMP_FRAMES` 截图检查模型状态。设置 `GGC_RA3_STATES=1` 时，日志里会记录每次模型状态和动画状态的切换。

例子（在绝命时刻目录里运行，R2 之前还需要绝命时刻的数据）：

```
generalszh.exe -useCwd -win -ra3game C:/personal/56134 -ra3skirmish maps\floodedplains\floodedplains.map ^
    -ra3scenario C:\personal\GeneralsGameCode\tools\ra3\scenarios\guardian.txt
```
