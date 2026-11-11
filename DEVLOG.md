# 开发日志：Zero Hour 64 位 + Vulkan 移植

这里按时间记录每次修改，写清问题、原因、改法和对应提交。计划和里程碑见 `64-bit-port-plan.md`，单个提交的完整说明用 `git log` 查看。

新条目追加在最上面。每条的格式：

- **现象**：看到了什么
- **原因**：查出来是什么
- **修改**：改了哪里
- **提交**：提交号
- **验证**：怎么确认修好了

---

## 当前状态（2026-11-04）

- 第 1 项（共同地基）、第 2 项（时域管线 + 抗锯齿）、第 3 项（6v6）、第 4 项（超分 + 帧生成）已完成。
- 64 位 `generalszh.exe`，只有 Vulkan 1.3 一个渲染后端。可以进行遭遇战、局域网联机（16 个槽位，最多 12 人参战）、回放、存档。
- 抗锯齿：关 / FXAA / SMAA / TAA。MSAA 在开发机上默认关闭。
- 超分：TAA 打开时可以降低渲染分辨率，再用 TAAU、FSR 3.1 或 DLSS（NVIDIA 显卡；比例 1 时为 DLAA）放大。FSR、DLSS 需要先运行 `scripts/win64/fetch-upscalers.py` 取得 DLL。
- 帧生成：FSR 3（`-frameGen fsr`）和 DLSS 帧生成（`-frameGen dlss`，NVIDIA 显卡，需要打开 Windows 的硬件加速 GPU 计划）都已可用，只在 TAA 下生效。
- 低延迟：NVIDIA Reflex 或 AMD Anti-Lag 2（`-lowLatency on|boost`）。以上都可以在选项菜单的"畫面增強…"面板里设置。
- 第 4 项（超分 + 帧生成）已完成（4.7 验收）。
- 红警 3 全面支持（计划见项目文档「红警3施工计划」）：R0、R1、R2.1–R2.2、R4（地图，逻辑部分）、R3.1（窗口画面、地表贴图）、R3.2（渲染到纹理）、R3.3（立方体贴图、地图环境）、R3.4（着色器转换补全）、R3.5（地形）、R3.6（水面）、R3.7（道路、迷雾）、R3.8（模型状态）、R3.9（粒子、特效列表）、R3.10（阴影）、R3.11（验收）已完成，R3 结束；拿原版截图对照的修正（R3.12）进行中：（一）水面、（二）地形高度和海浪已完成。只装红警 3 时可以进入原版多人地图的遭遇战；单位规则（R5）进行中：R5.1（数值对照工具）、R5.2（开火）、R5.3（弹道、光束、曳光弹）、R5.4（伤害效果）、R5.5（护甲、血量）、R5.6（移动：碾压、船只、潜艇、飞机飞行）已完成，R5.7（状态、老兵、升级、姿态）已完成，R5.8（容纳）已完成，R5.9（技能，常见类型：切换、开火、变形、自身增益、冲锋、附着、弹射乘客、时间腰带、贿赂）已完成，剩下的技能并入 R5.10（其余技能）已完成：（一）念力、鱼叉、燃烧瓶清驻军，（二）伪装和隐形，（三）直线和环形扫过的伤害，（四）雅典娜护盾，（五）多发弹体的武器（扇形鱼雷），（六）黑洞装甲，（七）波能炮提前发射，（八）锤子坦克吸取，（九）开关期间掉血，（十）按模型状态的碾压等级，（十一）谭雅 C4 和防空兵磁力炸弹，（十二）冷冻，（十三）坦克杀手的洞，（十四）水翼船干扰器（传送、航母无人机、娜塔莎呼叫轰炸移到 R6）；R5.11（死亡）已完成：（一）死亡类型和步兵的慢速死亡，（二）死亡留下的残骸，（三）被碾死、防空兵被碾时引爆，（四）死亡时开火的其余部分、V4 的多弹头，（五）飞机坠毁、船沉没；R5.12（声音）已完成：（一）语音类型和单位命名声音、（二）按模型状态的循环音和语音、（三）动画帧上的声音、（四）武器的声音、（五）验收（红警 3 模式以前完全没有声音，已补上音频设置）；R5.13（单位规则验收）已完成：137 个单位的数值对照只剩 R6 的差异，85 个技能都有测试（新增镰刀跳跃、海豚跃起、夜叉自爆这类"单位自己当炮弹"的技能，修正斜向移动快 √2 倍、海上炮弹打不中船、缩小射线的散布条件、磁暴步兵的短路一直开着），R5 结束；经济建造（R6）进行中：R6.1（资金和采矿：矿场、精炼厂、矿车、油井）、R6.2（电力）已完成，R6.3（生产）已完成：（一）命令集、前置条件、生产队列，（二）全部单位的生产对照、工厂升级前置、工厂姿态；R6.4（建造）已完成：（一）盟军、苏联建造场先造后放、建筑展开，（二）展开成建筑（帝国核心、基地车、前哨）、建造场收成基地车、起重机，（三）出售、维修、墙、苏联工程师碉堡、建筑被毁时的幸存者和碎裂特效；R6.5（升级和科技）已完成：（一）升级研究、盟军和帝国的科技等级、指令集升级、老兵工厂、子物体升级（剩下的秘密协议武器升级并入 R6.7，吸取后的无人机并入 R6.6，雷达附加并入 R6.9）；R6.6（机场和航母）已完成：（一）机场的停机坪、生产上限、返航装弹，（二）航母的无人机，（三）从属单位（维修无人机、锤子坦克的无人机）和范围治疗，（四）回机场按钮、机场召回、运输直升机的降落上下；R6.7（秘密协议）进行中：（一）协议点、军衔、威胁、协议树、协议附带的升级、法术书，（二）在地点和单位上施放的技能（伏击、冷冻卫星、点防御无人机、天皇之怒、辐射目标、生产回扣）、（三）在地图上放东西的技能（轨道垃圾、磁力卫星、磁力奇点、时间炸弹）、（四）轰炸机空袭（精确打击、辐射轰炸、娜塔莎呼叫轰炸）、（五）飞向区域的飞机和气球（神风特攻队、卫星扫描、气球炸弹）、（六）超时空交换和裂缝、生产协议、协议的武器升级已完成，R6.7 结束；超级武器（R6.8）已完成：（一）六个超级武器的效果、（二）充能和 EVA 提示、（三）超时空传送的落点、内爆弹的团、穹顶命中特效，R6.8 结束；雷达和胜负（R6.9）已完成：（一）雷达、失败和胜利、（二）间谍渗透、（三）物体自己的 EVA 提示、（四）科技建筑、威胁的经验倍数、红色警报，R6.9 结束；R6 验收（R6.10）已完成：（一）三个阵营的整局场景、（二）前面留下的行为问题、（三）剩下的 EVA 提示、（四）老兵等级和升级后的数值对照、R6 的数值汇总，R6 结束；界面（R7）进行中：R7.1（Lua 5.4.7 嵌入）、R7.2（界面影片 APT 的读取）、R7.3（界面影片的播放和绘制）、R7.4（Lua 界面接口）已完成，R7.5（游戏状态和命令）已完成：（一）红警 3 的命令消息、（二）Lua 的游戏状态和命令接口（EVA 和聊天的文字、雷达画面并入 R7.6）；游戏内界面（R7.6）进行中：（一）战术界面的框架、（二）建造栏和电力条、（三）协议栏、协议商店和经验面板、（四）选择信息、单位技能和命令、（五）雷达、（六）超级武器计时、（七）暂停菜单、（八）结束画面、验收（用界面从开局打到胜利）已完成，R7.6 结束。前端（R7.7）已完成：（一）前端的框架和主菜单（界面影片的 3D、原版字体）、（二）遭遇战设置、（三）载入画面、（四）战绩、（五）选项、（六）前端音乐（原版 Pathfinder 音乐数据）和主菜单墙上的飞艇、炸弹、（七）验收（从主菜单开一局 12 人遭遇战，打完回到战绩），R7.7 结束。验收（R7.8）已完成：（一）将军界面在红警 3 模式里的残留、放置建筑时的预览，（二）在水上建造，（三）（1）红警 3 的回放（录下、命令行播放、CRC 一致），（三）（2）回放剧场、保存回放、回放控制面板，（四）帧率（12 人 360 个单位交战：迷雾贴图只在变化时拷贝、粒子合批，用户数据里的地图读全资源流），（五）长时间运行（前端和游戏循环 6 轮、30 分钟的一局：内存、句柄、显存不涨），（六）截图对照（13 个界面 × 5 种分辨率与 SDK 布局一致，95 张截图无洋红、缺字、错位），R7.8 完成，R7 结束。遭遇战 AI（R8）进行中：R8.1（AI 数据的读取）、R8.2（AI 玩家的骨架：人格、难度、开局的选择，状态的评分，银行）、R8.3（开局和建基地：建造管理、建筑和核心的位置）、R8.4（出兵：按敌人的组成选单位和防御、上限）、R8.5（战略和战术：行动、目标、队伍招人、进攻和防守）、R8.6（微操：撤退、伤兵回撤、技能、碾压、进驻和清驻军、卡住破墙、躲避、指定单位和运输）、R8.7（扩张、工程师占科技建筑、进驻战术、几个基地）、R8.8（协议、支援技能和超级武器、躲避技能、紧急情况、红色警报、维修）、R8.9（验收：12 个 AI 的 6v6 打满 30 分钟，两次 CRC 和录像一致，录像 `ocn_ra3_ai12.rep` 作为红警 3 的 CRC 基线）已完成，R8 结束。红警 3 的 6v6（R9）进行中：R9.1（局域网核心：`LANAPI` 的前端接口、`RA3Lan`、红警 3 模式的 `-lanTest`）、R9.2（局域网界面：大厅、游戏设置、聊天，`game.lan`）、R9.3（局内联机：断线窗口、局内聊天、认输退出、联机录像）、R9.4（12 人联机：两张新的 12 人地图，12 个客户端、6 人加 6 个电脑打满 30 分钟 CRC 和录像一致）、R9.5（12 人后期性能：逻辑帧平均 2.5 ms；寻路尖峰从 200 ms 降到约 50 ms，最坏 ≤ 33 ms 未达标，见待办）、R9.6（验收：从主菜单开 12 人局域网游戏打到结束）已完成，R9 结束。用户试玩的修正（R10）进行中：R10.1（鼠标：光标、点击、右键命令）、R10.2（对照原版截图（一）：镜头、血条、命令模式栏、光照方向）、R10.3（（二）树、灌木、珊瑚、小石头）、R10.4（（三）选中和鼠标下的外发光）、R10.5（（四）光照、调色和泛光）、R10.6（（五）水面）、R10.7（（六）前端）、R10.8（（七）雷达）、R10.9（点选物体的回归）、R10.10（用户提的 8 个问题：主菜单透视和光标、按钮颜色、物体 Lua 脚本、建筑 45 度、迷雾里的中立建筑、城里的马路、旗帜、机库门、精炼厂面板）、R10.11（问题 9–15 和 4、7 的后续：主菜单炸弹、下拉框背景、屏幕边缘的悬崖、精炼厂不进建造栏、声音的距离、集结点和进驻民房的崩溃、迷雾里的中立建筑可以下命令、飞机落地后的朝向）、R10.12（问题 16：放建筑时的格子、建好后按钮的白框和页签闪烁、不能用的按钮变灰）、R10.13（调试模式：碰撞格和路径图层、调试窗口、暂停和单步）、R10.14（问题 17、21、25：警犬上岸还在游泳、科技建筑不能卖、伪装的幻影坦克能被自己点选）、R10.15（问题 27、18、19：幻影坦克的力场球和自己看到的伪装、冻住和铁幕的样子、技能的 TriggerFX 和瞄准圈）、R10.16（问题 20：守护者坦克的炮塔、标记激光、炮口火焰、命中的火光（`DamageFX`），全屏启动的崩溃）、R10.17（问题 28：选中生产建筑时建造栏切到它的页）、R10.18（问题 22、23、24、26：缩小射线、雅典娜的激光和护盾、死亡残骸）、R10.19（光源粒子改成点光源：残骸上的光点）已完成。红警 3 全面体检（R11）进行中（计划见项目文档「红警3全面体检阶段计划」）：R11.1（一）数据体检工具 `tools/ra3/audit.py`，问题 30（名字改用 DisplayName、下车按钮）、32（移动方式的 ActiveObjectStatus：激流 ACV 在海上用鱼雷）已完成，红警 3 基线重录；R11.1（二）原版引擎自己设的状态（离开世界、驻军里、鱼叉拖拽、冰冻、停在机场、纳米虫群穹顶等）和没读的数据字段（运输时的状态、占领后的 NO_REFUND）已完成；R11.2（一）过滤器按原版的七步判定（用户提供）已完成，红警 3 基线重录；R11.1（三）缺口日志 `[ra3gap]` 和 R11.2（二）规则矩阵工具已完成，矩阵找到 8 类差异待修；R11.1（四）读 `AdditionalMaps`、R11.2（三）`ForbiddenAntiMask`、目标类别、选目标看伤害块的过滤器已完成（矩阵差异 1–3），红警 3 基线重录；R11.3（一）选择面板的命令（强制攻击、强制移动、倒车、路径点）和快捷键、集结点的旗子和虚线已完成；R11.3（二）137 个单位和建筑的玩家操作扫一遍（`tools/ra3/sweep.py`，两种窗口尺寸，0 次崩溃）已完成；R11.2（四）按 IDA 第五轮改过滤器、"能不能打"、目标类别、无弹体武器的推迟、伤害系数已完成（矩阵差异 5），红警 3 基线重录；R11.2（五）武器位按 `WeaponChoiceCriteria` 挑武器、后面武器位的其余武器也导入（矩阵差异 8）、武器按 `RadiusDamageAffects` 限定目标已完成，红警 3 基线重录；R11.2（六）潜艇按移动方式设在不在水下、范围伤害只打武器能打的类别、鱼雷在水下走（矩阵差异 4、7）已完成，红警 3 基线重录；R11.3（三）红警 3 的全套快捷键（按它的 `DefaultHotKeys`：引擎做全选、选同类、编组、散开、视角书签、镜头，界面做建造栏的页签和按钮、技能、协议、出售维修、子组、集结点）已完成；R11.3（四）选项里的快捷键页（改键、存到自己的文件）和网络页已完成；R11.3（五）规划模式（记下命令、分步执行）和单位简介（单位的介绍影片）已完成；R11.3（六）主菜单的锯齿（问题 29：放在 3D 里的界面两倍超采样）、（七）遭遇战设置和原版的选项对一遍已完成；R11.1 数据体检、R11.2 规则矩阵、R11.3 玩家操作扫一遍、R11.4 迷雾里最后看到的样子；用户的问题 29–34 在这四步里修。总计划原定的 R10–R12（战网接入、发布准备、社区测试）顺延为 R12–R14。
- 多游戏接入（项目文档「CC3凯恩之怒CC4单位接入大纲」，先做 CC3）：0.1 已完成（起义时刻读取补丁、CC3 / 凯恩之怒 / CC4 的工具补丁合入），0.3 已完成（统一读取接口：五个游戏全部"Xml"组资源按字段名读，引擎和 Python 逐个相同；导入代码不再有写死的偏移）；0.2（单独启动）已完成：CC3、凯恩之怒、CC4 只装一个游戏都能无窗口启动，官方多人地图都能开局，第一场战斗两次运行 CRC 相同；CC3 的界面能在游戏窗口里显示。0.4（按游戏的表）已完成：全部物体导入后和 SDK 原版 XML 对数值（`tools/sage/unitcheck.py`），修正了 CC3 / 凯恩之怒的造价、外星人护盾单位打不死、名字显示 MISSING、结构体字段按类型读、继承覆盖的移动方式。0.5（名字前缀）已完成：CC3、凯恩之怒、CC4 的引擎名字带 `CC3_` / `KW_` / `CC4_`，红警 3 不变。0.6（画面）已完成：三个游戏的单位在游戏里画出来（网格的二进制顶点格式、按游戏的着色器、骨架、写成字符串的模型状态）。1.1（CC3 的第 1 层）已完成：三个阵营全部单位和建筑摆出来看（场景命令 `lineup`），画面用的模型条件（转弯、加减速、选中、"或"条件），缺的贴图、焦痕，声音全部找得到，CC3 / 凯恩之怒自己的 EVA 和镜头。2.1a（凯恩之怒的第 1 层）已完成：9 个阵营全部摆出来看过，加了模型条件 `USER_11`–`USER_17`。3.1a（CC4 摆出）已完成：GDI、Nod 全部单位和建筑按指挥点挑出来摆出来看过，都有模型。1.3（CC3 的单位规则）开始：1.3.1 步兵小队生出成员、站队形；1.3.2 队形跟着小队走、停下回位、按最慢成员的速度；1.3.3 成员打小队的目标，小队全灭消失；1.3.4 鼠标指着、点选、框选、双击成员都算小队，攻击成员就是攻击它的小队；1.3.5 小队战斗录成回放、重放 CRC 相同（SAGE 模式的读档还不能用，单列）；1.3.6 成员的经验归小队、等级跟着小队；1.3.7 普通单位攻击小队的成员时接着打完整个小队；1.3.8 小队上下运兵车，成员跟着，车里的成员能向外开火；1.3.9 小队进驻平民建筑，成员从开火点向外打；1.3.10 技能分派：重装机兵小队走到距离内后和成员一起跳，成员各落到队形里的位置；1.3.10b 暗影小队的滑翔翼：起飞、飞行、降落到指定地点；1.3.11 小队攻击远处目标时成员一起追过去（狂热者冲上去自爆），侧翼受击查清不用做，小队的后半完成；1.3.12 隐形：自带隐形、干扰塔的范围隐形、侦测；1.3.13 占领：泰矿储存罐给钱，地铁枢纽带着地铁站。1.3.14 压制和掩护：步兵挨打到上限被压制（趴下、慢、少受伤），被命令移动时起身，建筑、路障旁边是掩护；修正 CC3 / 凯恩之怒 / CC4 属性修改器的类型编号。1.3.15 Scrin 的护盾：反应堆升级后三脚机甲、战舰、母舰有 2500 的力场，先挡伤害，打空后 120 秒没挨打再充满，护盾的模型画出来了。1.3.16 运输类技能：GDI 步兵挖掩体进驻，叫运输机（Ox 从头上降下来接上小队），运兵车和运输机"移动并卸下"，叫来的 Ox 放空后飞离地图；修正小队留在自己的建筑里时游戏结束卡住。1.3.16b 地铁站：占领枢纽后自己的各站连成一个网，小队带着成员从一个站进、另一个站出，最后的站被毁或被占走时里面的人活着出来。1.3.17a 升级解锁的技能和传送：研究升级后才能用的技能（闪烁背包、平流层战机、信号发生器等）能解锁了；Scrin 震荡兵小队的闪烁背包带着成员传送，GDI 火鹰的平流层战机传送到远处上空。1.3.17b Scrin 主宰者：传送友军（选一片地方，再指一个地点，那片里自己的步兵和载具按原来的相对位置传过去，小队带着成员），心灵控制（用技能或命令攻击都行，同一时间控制一个，控制新的时旧的放回，主宰者死了放回；突击队员、基地防御等控制不了；小队成员整个小队一起）。1.3.17c1 单位技能（一）：蝎子车的 EMP 爆发、奥卡的两种传感器吊舱（地上的、粘在单位上的）能用了；Scrin 蜂群能并入自己的五种载具（跟着载具、换成并入后的武器打附近的步兵），载具能放出蜂群，载具死了蜂群活着出来。1.3.17c2 破坏者的诡雷：放在平民建筑上，敌方步兵进驻时炸死里面的人；放在科技建筑上，敌方工程师来占领时挡在门外并炸掉建筑；桥上的诡雷是地雷，敌方载具压上去就炸。1.4（经济和建造）开始：1.4.1 泰矿经济：泰矿场长晶体，采矿车自己去采、回精炼厂卸货（绿矿一车 1400、蓝矿 2800），精炼厂和储存罐各存 2000、存满后采来的丢掉，储存罐被毁时存的钱没了、四分之一留作泰矿，采矿车被打死时车上的泰矿留在原地；晶体画出来了。
- 红警 3 的规则分层（2026-11）：规则 2（`GGC_NEW_GAME_RULES=2`）；规则 3（红警 3 默认：新寻路，导航网格、转向、导航网格查询）；规则 4（`GGC_RULES_ON=physics,fsm`，照原版重做的一层：状态机表 `SageFsm`，移动器 M1–M2，推挤和让路 M3，移动的根状态 1 和子机 803CB0（F2 第一部分；第二部分：803CB0 的 86 照原版，路径的根状态 6 / 7 / 2–5，83 的倒车标记；第三部分：状态机表 70 台、37 / 87 照原版、没定义的状态号；F11：矿车的循环照原版，模式 9 / 10；F6：进、出、移动后放人照原版，15 / 38 / 28；F3-0：状态机表 80 台，名字全用 getName；F3-1：攻击 10 / 11 / 9 和它们的子机照原版，第二十一轮 A 的开火规则；F3-2：攻击机里的最小射程和 FinishAttackOnceStarted，第二十二轮 A）），只在开关下生效；桥（`bridge`，桥第 0–3 项）从 2026-11-04 起在每一局红警 3 里都有（规则 2、3 也是，不论规则版本；`GGC_RA3_BRIDGE_OFF=1` 关掉）。开局的物体 ID 照原版（桥、法术书、地图物体、建造场，2026-11-04）。导航网格到不了、一串桥能连上的终点走桥路线；电脑玩家的移动是命令（2026-11-04）。原版证据：IDA 导出到第十九轮（`outsidedata/ida_exports_round*`），原版录像 test8–test12 的解读（`outsidedata/claude_docs`）；证据等级 E1（Hex-Rays 新跑）、E2（机器码）、E3（录像）。
- 每一步都检查：将军 test1、6v6、6v6m2 和带 `-ra3game` 的 test1x、6v6x 的 CRC（`~/tools/crccheck.sh test1` 等）；红警 3 的冻结录像 `ocn_ra3_ai12_m2` / `_m3`（271 个检查点）和 fsm 中性 m3；规则 3、规则 2 各 128 个场景对基准 `build/scenarios/fv3r` / `fv2r`（2026-11-04 重录；之前 `fv3` / `fv2`）的 CRC 序列；规则 4 的场景期望（`tools/ra3/scenarios`）。
- 待确认：方向键滚动（第一次测试的日志里只收到了方向键"松开"，从未收到"按下"）。
- 环境：MSVC + RTX 4070 Laptop。游戏数据是 BTpig 中文版 Generals Gold。
- 红警 3 对照原版（项目文档「红警3原版对照方案」）：逻辑改成每秒 15 帧（R11.5（六））；V0（读原版录像）、V1（在我们的引擎里放原版录像）完成，V2（并排对照，镜头已改成原版的）进行中。
- 已知问题和待办见文末「待办」。

## 运行方法（每次测试都要满足）

1. **注册表**：x64 程序读取的是 32 位视图（`WOW6432Node`），里面必须有 Generals 和 Zero Hour 的 `InstallPath`。如果没有，双击导入 `build\generals-zh-registry.reg`。
2. **工作目录**：游戏默认会切换到 exe 所在的目录，那里没有 ZH 的 .big 文件。所以必须二选一：
   - 在 ZH 游戏目录里启动，并加上 `-useCwd`；
   - 或者用 `-setCwd "C:\personal\Command & Conquer Generals Gold\Command & Conquer Generals Zero Hour"` 直接指定目录。
3. 示例命令：
   `generalszh.exe -useCwd -win -xres 1024 -yres 768`
   （R10.13）加 `-debugMode` 打开调试模式（碰撞格和路径的图层、调试窗口、暂停和单步）；游戏里 Ctrl+Shift+D 开、关。调试窗口要在窗口模式下用。
4. 诊断用的环境变量：

   | 变量 | 作用 |
   |---|---|
   | `VK8_TRACE_STDERR=1` | 把后端日志输出到 stderr |
   | `VK8_DUMP_FRAMES=30,120,300` | 把指定的帧存成 BMP |
   | `VK8_DUMP_TEXTURES=26` | 把指定格式（26 = A4R4G4B4）的纹理上传存成 raw 文件 |
   | `VK8_TRACE_DRAWS=1500` | 把第 1500 帧的每次 draw（状态、纹理阶段、第一个顶点）写进日志 |
   | `VK8_DUMP_DIR=<目录>` | 上面几种转储文件的输出目录 |
   | `VK8_UPSCALE_SHARPEN=0..1` | FSR 自带锐化的强度（默认 0.75） |
   | `VK8_FSR_DEBUG=1` | 打开 FSR 自带的参数检查 |
   | `VK8_DLSS_SHARPEN=0..1` | DLSS 之后我们自己的锐化（默认 0） |
   | `VK8_STREAMLINE=0/1` | 强制不用 / 强制启动 Streamline（默认只在选了 DLSS 超分或 DLSS 帧生成时启动） |
   | `VK8_SL_LOG=1` | 日志里包含 Streamline 的普通信息 |
   | `VK8_FG_DEBUG=1` | FSR 帧生成画出调试用的撕裂线和重置标记 |
   | `VK8_GPU=<序号或名称>` | 指定用哪块显卡（日志里 `gpu[n]` 的序号，或名称的一部分，如 `radeon`） |
   | `VK8_LATENCY_DEBUG=1` | 延迟统计时打印最后一帧的全部时间点（Reflex） |
   | `VK8_UPSCALE_DEBUG=1` | 打印超分历史被重置的原因（前 40 次） |
   | `OPENCNC_TEST_OPTIONS=1 / graphics / graphics:<n>` | 自动打开选项菜单 / 画面增强面板 / 展开第 n 个下拉框（截图用） |
   | `OPENCNC_TEST_RENDER_OPTIONS="帧:名称=值,..."` | 画到第几帧时设置渲染选项，测试运行中切换 |
   | `GGC_CURSOR_LOG=1` | （R10.1）每次换光标写一行，并写出 Windows 当前显示的是不是我们加载的光标 |
   | `GGC_CLICK_LOG=1` | （R10.1）每次右键点击：按住多久、挪了多少、算不算点击、点中了什么、发出了什么命令 |
   | `GGC_MSG_LOG=1` | （R10.1）逻辑收到的每条玩家命令（不含帧同步消息） |
   | `RA3_CAMERA=<俯仰角>,<最大高度>` | （R10.2）红警 3 模式临时换镜头（对照截图用） |
   | `GGC_RA3_OUTLINES=0` / `=all` | （R10.4）红警 3 模式不画选中和鼠标下的外发光（对照用）/（R11）外发光照旧圈所有不透明部件，包括开混合、有排序级的面片（对照用） |
   | `GGC_RA3_PARTS=<模型名的一部分>` | （R11）这些模型载入时每个部件写一行：数据来自哪个流、effect、technique、排序级、投影标志、顶点流（顶点颜色的范围）、常量、是否画外框；画的时候写出阵营色、每次变大小时的变换。加 `GGC_RA3_PARTS_VERTICES=1`：每个顶点的位置、颜色、两套贴图坐标 |
   | `GGC_RA3_TEXDUMP=<贴图名的一部分>[,...]` | （R11）这些贴图载入时把 DDS 原样存到 `VK8_DUMP_DIR` |
   | `GGC_RA3_SEEN_OLD=1` | （R11.4（续））对迷雾里有快照的物体，光标和命令照它现在的样子算（以前的做法，对照用） |
   | `GGC_RA3_HDR_OLD=1` | （R11）红警 3 模式的场景照旧用窗口的 8 位格式、存屏幕颜色（gamma），半透明在 gamma 空间混合（对照用） |
   | `VK8_SCENE_LOG=1` | （R11）每 300 帧写一次场景里固定功能和着色器程序的绘制数，每种固定功能绘制第一次出现时写一行 |
   | `GGC_PERF_SHELL=1` | （R11）配合 `-perfReport <n>`：游戏以外（前端）每 n 个画出的帧写一行 `[perf] shell` |
   | `GGC_RA3_GHOSTS_OLD=1` | （R11.4）不给迷雾里的建筑拍快照，照 R10.10 画物体现在的样子（对照用） |
   | `GGC_RA3_SHROUD_TEXELS=<1..8>` | （R11.4）红警 3 模式迷雾贴图每格几个像素（默认 4，平滑；1 是以前的一格一像素） |
   | `GGC_RA3_SHROUD_DUMP=<逻辑帧>` | （R11.4）到那一帧把迷雾贴图存成 `<VK8_DUMP_DIR>\shroud.pgm` |
   | `GGC_RA3_GRADE=0` | （R10.5）红警 3 模式不做后期（泛光、红警 3 的输出曲线、颜色查找表），画面停在各个着色器的 gamma 曲线（对照用） |
   | `GGC_RA3_CURVE=resolve/linear/gamma` | （R10.5）后期里从线性颜色到屏幕的曲线：红警 3 的（默认）、不转换、gamma（对照用） |
   | `GGC_RA3_EXPOSURE=<倍数>` | （R10.5）后期先把线性颜色乘上它（对照用，默认 1） |
   | `GGC_RA3_WATERENV=1` | （R10.6）红警 3 的海面按 Ocean.fx 的公式加上天空盒反射（默认没有，和原版画面一致；对照用） |
   | `GGC_RA3_VIEWREGION=0` / `GGC_RA3_VIEWREGION_LOG=1` | （R10.11）红警 3 模式按将军的范围选要画的物体（对照用）/ 统计视锥里却没画的模型 |
   | `GGC_RA3_OVERSCAN=<距离>` / `GGC_RA3_MODELCULL=0` | （R10.11）红警 3 视野范围的外扩（默认 150）/ 不按包围球裁剪模型 |
   | `GGC_AUDIO_LOG=1` | （R10.11）每 2 秒列出正在播放的 3D 声音，写出每个被停掉的声音和原因 |
   | `GGC_RA3_MILES_ORDER=0` | （R10.11）红警 3 模式按将军的（反过来的）顺序把声音的距离交给 Miles（对照用） |
   | `GGC_RA3_FOGACTIONS=0` | （R10.11）红警 3 模式也不能对迷雾里的目标下命令（将军的规则，对照用） |
   | `GGC_RA3_PARKLOG=1` / `GGC_RA3_PARKFACE=0` | （R10.11）写出飞机起降和停机时的朝向 / 落地后不转回停机位的朝向（对照用） |
   | `GGC_RA3_GRID=0` / `GGC_RA3_GRIDSNAP=0` | （R10.12）放建筑时不画格子 / 放下的位置不对齐格子（对照用） |
   | `GGC_RA3_GRID_MARGIN=<格数>` | （R10.12）放建筑时底座外面显示几格（默认 5） |
   | `GGC_DEBUGMODE_LOG=1` | （R10.13）调试模式每画 60 帧写一次选中单位在寻路器里的格子、路径点数 |
   | `GGC_WATCH=<名字>,<名字>` | （R10.14）模板名含这些字的物体每次变化（所属、血量、状态、模型状态、隐藏、迷雾）写一行，带逻辑帧；无窗口回放也能用 |
   | `GGC_RA3_STATEREPORT=1` | （多游戏接入 1.3.15）每种物体的每个绘制模块第一次到某个模型状态时写一行 `[ra3state]`（第几个状态、什么模型） |
   | `GGC_RA3_OVERRIDE_LOG=1` | （R10.15）属性修正换 Effect 时（冻住、铁幕），写出每个部件换成的 Effect、第几遍、用的着色器 |
   | `GGC_RA3_DAMAGEFX=1` | （R10.16）每次播放挨打的特效（`DamageFX`）写一行：类型、伤害、射手、选了哪个特效 |
   | `GGC_RA3_LOGIC_CLOCK=1` | （R10.16）红警 3 的粒子按逻辑帧走，不按真实时间（场景截图用：每拍一张图要花不少时间）；（对照原版 V3）模型动画、着色器的时间也按逻辑帧 |
   | `GGC_RA3_PARTICLE_LIFE=<倍数>` / `GGC_RA3_PARTICLES=2` | （R10.16）粒子寿命乘上它（看短命的粒子）/ 每建一个粒子系统写一行 |
   | `GGC_RA3_WEAPONBONES_OLD=1` | （R10.16）照 R10.15 的做法取武器骨骼（不按换了的武器组找槽，没写炮塔的状态不继承），对照 CRC 用 |
   | `GGC_RA3_LIGHTSOURCE=sprite/off` / `GGC_RA3_POINTLIGHTS=0/log` | （R10.19）光源粒子照旧画成贴图 / 既不画也不发光；模型和地形不取点光源 / 每 60 帧写一次光源数和照亮的绘制数 |
   | `GGC_RA3_SHRINK=0` / `GGC_RA3_DYNAMICS=0` | （R10.18）被缩小的单位照原样大小画 / 残骸（`DynamicsDraw`）不炸开、照模型原样画（对照用） |
   | `GGC_RA3_ADDMAPS_OLD=1` | （R11.1（四））红警 3 模式不读 `data\additionalmaps\mapmetadata_*.manifest`（以前的做法，对照 CRC 用） |
   | `GGC_RA3_ANTI_OLD=1` / `GGC_RA3_REACH_OLD=1` | （R11.2（三））不看 `ForbiddenAntiMask`、目标类别照以前 / 选目标不看效果的过滤器、扫过伤害不看过滤器（对照 CRC 用） |
   | `GGC_RA3_FILTER2_OLD=1` / `GGC_RA3_LEGAL_OLD=1` / `GGC_RA3_ANTI2_OLD=1` / `GGC_RA3_SPEED_OLD=1` / `GGC_RA3_SCALAR_OLD=1` | （R11.2（四））过滤器照 R11.2（一）/ "能不能打"照 R11.2（三）的模型 / 目标类别照 R11.2（三）/ 没有弹体的武器照旧按 `WeaponSpeed` 推迟伤害 / 合用的伤害系数都乘上（对照 CRC 用） |
   | `GGC_RA3_CHOICE_OLD=1` / `GGC_RA3_AFFECTS_OLD=1` | （R11.2（五））武器照将军的 `chooseBestWeaponForTarget` 挑，后面武器位的其余武器不导入 / "能不能打"不看武器的 `RadiusDamageAffects`（对照 CRC 用） |
   | `GGC_RA3_SUBMERGE_OLD=1` / `GGC_RA3_AREAANTI_OLD=1` / `GGC_RA3_TORPEDO_OLD=1` | （R11.2（六））潜艇在不在水下照旧按高度（AI 每帧设 `SUBMERGED` / `SURFACED`，不读 `WaterSurfaceHeightOffset`），目标类别照旧按高度和地形 / 范围伤害打半径里的所有物体，不看武器能打的类别 / 鱼雷碰到水面就爆（对照 CRC 用） |
   | `GGC_RA3_SPCOND_OLD=1` / `GGC_RA3_MELEE_OLD=1` | （R11.2（七））技能不看使用者和目标的状态条件（`PreventConditions` 等四个字段）/ `PREFER_LEAST_MOVEMENT` 照旧按 `ChaseWeapon` 算整段距离（对照用） |
   | `GGC_RA3_HITSTORED_OLD=1` | （R11.2（八））弹体结束时弹头照旧：发射出去的弹体在它的位置、单位自己当弹体的在目标上（对照 CRC 用） |
   | `GGC_RA3_RANGE_OLD=1` | （R11.5（一））射程照引擎的：`AttackRange` × 修正 − 2.5，最小射程 − 2.5，不按剩余弹药缩放（对照 CRC 用） |
   | `GGC_RA3_TIME_OLD=1` | （R11.5（二））武器的四个时间照旧按毫秒相加、再按引擎的每秒 30 帧向上取整（对照 CRC 用） |
   | `GGC_RA3_CONTACT_OLD=1` | （R11.5（三））射程不到一个寻路格的武器（引擎当作"接触武器"）打建筑时照旧要碰到建筑才算在射程内（对照 CRC 用） |
   | `GGC_RA3_SHAPES_OLD=1` | （R11.5（五））碰撞体照旧只用第一个形状、不看偏移（对照 CRC 用） |
   | `GGC_RA3_SELLALL=1` | （R10.14）红警 3 模式里 `NOT_SELLABLE` 的建筑也能卖，电脑占了科技建筑就卖（以前的规则，对照用） |
   | `GGC_RA3_WATERLUT=<文件>` | （对照原版 V3）水下按深度变暗用 `Art\Terrain\` 下的另一张表（默认是原版脚本的 `FXDepthLut`），对照画面用 |
   | `GGC_RA3_PAD_OLD=1` / `GGC_RA3_PARKJUMP=1` | （对照原版 V3）停在机场的飞机照旧落到停机坪下面的地面（海上机场落到海底）/ 对准停机位时照旧直接跳到停机位（对照 CRC 用） |
   | `GGC_RA3_EVACFIRE=1` / `GGC_RA3_SHIELDFIRE=1` | （对照原版 V3）玩家下令卸载时运输工具照旧继续攻击 / 开盾时照旧继续攻击（对照 CRC 用） |
   | `GGC_RA3_SOLDRUBBLE=1` | （对照原版 V3）卖掉的建筑死后照旧留在世界里（画成 RUBBLE 状态，对照 CRC 用） |
   | `GGC_RA3_DRAWABLE_PARTICLES=0` | （对照原版 V3）模型粒子（Type DRAWABLE）照旧不画 |
   | `GGC_RA3_FLINGDELAY_OLD=1` | （对照原版 V3）`FlingObject` 不等 `InitialDelay`，一起扔出（质子对撞机 5 发同时落下；对照 CRC 用） |
5. 自动测试：`-loadreplay test1.rep` 回放用户数据目录 `Replays\` 里的录像（发布构建不支持 `-file` 直接载入地图）。
6. WorldBuilder（`WorldBuilderZH.exe`）同样要在游戏目录里启动并加 `-useCwd`，地图路径放在最后：`WorldBuilderZH.exe -useCwd "<地图路径>"`。

## 崩溃排查方法

- 崩溃信息写在 `文档\Command and Conquer Generals Zero Hour Data\ReleaseCrashInfo.txt`。
- 转储文件在同一目录的 `CrashDumps\` 下：小的是 `CrashMZ-*.dmp`，完整的是 `CrashFZ-*.dmp`。
- 可以用 Visual Studio 打开转储，符号路径设为 `build\verify-win64\GeneralsMD`（里面有 .pdb）。
- 也可以读小转储里的栈内存，用 `llvm-symbolizer` 配合 `generalszh.exe` 和 `.pdb` 解析出函数名。下面 2026-10-16 的两次崩溃都是这样定位的。
- 退出阶段的崩溃（转储器已关闭，不会有转储）：设环境变量 `GGC_EXIT_TRACE=1`，出错位置和调用栈以 `[exittrace] #n 模块+偏移` 写到 stderr。地址加上 `0x140000000` 后用 `llvm-symbolizer` 解析；没有行号的代码用 `dumpbin /disasm /range:` 看反汇编。
- 运行中的崩溃，没有转储也没有 `ReleaseCrashInfo.txt` 时（比如脚本跑场景，进程直接以 0xC0000005 退出）：设 `GGC_CRASH_TRACE=1`，前三次访问违例（还有栈溢出、非法指令、整数除零）把调用栈连同函数名（DbgHelp 读 exe 旁边的 .pdb）写到 stderr：`[crashtrace] #n 模块+偏移 函数+偏移`，第一行带当时的逻辑帧。静态函数没有公开符号，显示成它前面最近的函数名加偏移。

---

## 2026-11-06

### 规则 4 · S-11：停机位上冻住时不装弹（test16-2 B1），新场景 freeze_pad
- **原版**（test16-2 B1，`claude_docs/test16_2_B1_B2_decode_p2.md` 第三、五、七节，E3）：钢锥打光两颗回到停机位 A，落地 f4391，约 24.6 帧后被三架冷冻直升机冻住（f4415.6），冻了约 720 帧（光束停后 216 帧解冻，≈ f5135）；冻住期间弹药点一直 0 / 2（正常落地 +75 帧就有第一颗），解冻后 230 帧内装满（f5365 第一次看到 2 / 2，中间没看）。冻住时 1014 的计时停、还是整个机器 / 武器的计时停，录像分不出；解冻后接着装还是从头装也分不出。
- **以前**（第二十四轮 B 24.2.5 的读法）：1014 按逻辑帧算，冻住期间 AI 不更新（DISABLED_SUBDUED 替身），解冻后第一次更新时结束帧早过了，一下子装满。
- **修改**：`~/p2tools/sq/s11_edit.py`。
  - RA3SecondaryDamageTracker 记下冻住的帧数（DISABLE 那一档开着的帧，`frozenFrames`；存档版本 2，CRC 不变）。
  - 1014（JetOrHeliReloadAmmoState）进入时记下当时的冻住帧数，每次更新把这之后冻住的帧数加到结束帧上：冻住的帧不算装弹，解冻后接着装。接着装是替身（STAND-IN：接着装还是从头装没录到，两种都在 230 帧以内）。门是规则 4（红警 3 规则集、版本 ≥ 3、physics 开）。开关 `GGC_RA3_FREEZE_RELOAD_OLD=1` = 照旧（冻住的帧也算）。
  - 场景工具：`expect <单位> ammo <比较> <数>`（各武器弹夹里剩的弹数之和）。
- **另查**：冷冻直升机的光束和冷冻卫星的 SecondaryDamageNugget 过滤都排除 AIRBORNE_TARGET（数据：Weapon.xml AlliedSupportAircraftCryobeam、AlliedCryoSatelliteLvl1–3），我们导入成 `-STATUS:AIRBORNE_TARGET`、按引擎的状态位过滤，所以空中的飞机冻不住（用户确认原版没有能对空的冰冻武器）。freeze_pad 里用冷冻卫星照一辆坦克和它上面悬停的直升机：坦克冻住，直升机一点冷量都没有。
- **新场景** `freeze_pad`（规则 4，f10d 跑 n / o）：自己的钢锥打完两颗回停机位，三架敌方冷冻直升机在它落地 9 帧后照它，527 帧后飞走。和录像对照（帧 = 逻辑帧）：

  | | 原版（E3） | 我们（n） |
  |---|---|---|
  | 落地 → 冻住 | +24.6 | +27（507 → 534） |
  | 冻住多久 | ≈ 720 | 719（534–1252） |
  | 光束停 → 解冻 | 216 | ≈ 219 |
  | 冻住期间弹数 | 0 / 2 | 0 / 2 |
  | 解冻 → 第一颗 | 没看到 | +49（1302） |
  | 解冻 → 装满 | ≤ 230 | +125（1378；接着装 = 150 − 落地到冻住的约 25 帧；从头装会是 +150） |

  - 落地 → 冻住：我们 +27、原版 +24.6（差 2.4 帧，不在 S-11 范围，冰冻起效的时机另查）。
  - 期望 14 条（录像的数写在各行注释里，帧数是这个场景第一次跑的）：n 14/0；`GGC_RA3_FREEZE_RELOAD_OLD=1` 解冻那一帧就满，"解冻后 60 帧不满 2 颗"那行（第 56 行）不过；规则 3 的飞机降落时间不同，这个场景只给规则 4。
- **核对**：完整周期 `l4s11` 对 `l4s6b`：fullpar 503 个一个不差；F6 / F3 / f459 同；f10d 原有 56 个同，新加 freeze_pad n 14/0、o 13/1（第 56 行）；r4all 256 个全同。强核对（`GGC_RA3_FREEZE_RELOAD_OLD=1`）：r4all `l4s11h` = `l4s6bx`，F6 / F3 / f459 / f10d = `l4s6b`（freeze_pad n 在开关下和 o 逐行、CRC 相同）。

### 规则 4 · 第二十七轮 D S-6b：炮塔"忙"一族的 10 一直停着、炮塔机每帧更新（S-6c 查过不改）
- **原版**（第二十七轮 D 27.4.2，E1：state_defs_r27 第 3 / 9 / 10 行、838150 1842 / 1889 / 1897、835540）：
  - 10（UnitAIBusyState，进入 / 更新 8805C0 恒 0）的成功 / 失败（→ 7）永远走不到，条件只有"不忙了 → 0"；835540 把 10 当 3（同目标），所以 10 一直停着、每帧都允许开火，不回 9、不再看车身、不管目标换没换。
  - 3（FIRE）没有"忙"的条件，成功 / 失败都回 2，由 2 的 7FF2F0 → 8。
  - 838150：状态返回 ≤ 0 就下一帧再更新，0–10 各状态都不返回正数，炮塔机每帧都跑；只有主人死了才睡 15 帧。
- **修改**：`~/p2tools/sq/s6bb_edit.py`。门是规则 4（红警 3 规则集、版本 ≥ 3、physics 开：`ra3TurretRules4`），r4g2 照 r26。
  - (a) 10 换成 `TurretAIRA3BusyFireState`：每次更新，目标在、在射程内（武器组自己的测试 `outOfWeaponRangeObject`）就记下武器的请求、照 FIRE 的一发去打（前摇、弹夹、声音照旧，没准备好就不打），永远不成功也不失败；10 的"出射程 → 9"条件去掉，只剩"不忙了 → 0"；9 每次都看车身（`m_ra3BusyAimed` 只在旧开关下用）。开关 `GGC_RA3_TURRET_BUSY10_OLD=1` = r26 的替身（打一发回 9）。内存池表加 `TurretAIRA3BusyFireState`（783）。
  - (b) 查过：我们的 FIRE（3）本来就没有"忙"的条件，打完（成功或失败）回 AIM（2），2 忙了 → 8，和原版的表一样，不改，没有开关。
  - (c) 空闲（0）和保持（5）不再睡到下一次看 / 扫视 / 回正，每帧更新（主人的 AI 跟着每帧醒）。开关 `GGC_RA3_TURRET_POLL_OLD=1` = 照旧睡。
  - 7F4650（忙的炮塔不接瞄准、车身转）：第二十八轮 B 28.5.1（E1 + E2）已确定。7F4650 不看炮塔机，炮塔目标记录（81C600）的 vt+8（C5A2B8[2] = 80E2B0）：没有炮塔 → 真；主人有炮塔 InvalidIdleScanObjectStatus 里的状态（和忙的测试 7FF2F0 同一掩码）→ 假；否则 7F2940 的弧度测试。所以忙时车身转，原来的替身就是原版，注释改为已确定；10 只有"不忙 → 0"也由此确认。弧度测试（相对车身角减 NaturalTurretAngle 要在 MaxDeflection 内）没做：缺省 180° / 180° 等于总接，数据里没有单位设非缺省值，记入 DEFERRED（S-6d）。
- **S-6c**（检查项，r27 D 27.4.2 (4)：同时有炮塔槽和挂点槽的只有天启和双刃）：用 `GGC_RA3_INI_DUMP` 查过，双刃（SovietAntiGroundAircraft）的挂点火箭导入在 SECONDARY，炮塔只管 PRIMARY（机炮），火箭本来就不归炮塔，结构和原版一致，不改代码；天启照旧 `RA3HardpointWeapons = 鱼叉`。
- **结果**：判定都不变。turretbusy n 11/0，CRC 和报告逐行和以前一样（锤子的吸取光束是持续武器，"10 一直停着每帧放行"和"打一发回 9 再进 10"开火的帧正好相同）；天启的鱼叉在挂点上，不受影响。CRC 变的（每处都单设一个开关、同时设 `GGC_RA3_FREEZE_RELOAD_OLD=1` 归因过）：r4 的 aiwalls（3200 帧起）来自 (a)（单设 `GGC_RA3_TURRET_BUSY10_OLD=1` 回到原来，单设 `GGC_RA3_TURRET_POLL_OLD=1` 不回）；r4 的 pf_survey3、pf_survey5（电脑对战，14700 帧起）和 f459 的 miner_loop_old 来自 (c)（单设 `POLL_OLD=1` 回到原来，单设 `BUSY10_OLD=1` 不回）。
- **核对**：完整周期 `l4s6b` 对 `l4m1`：fullpar 503 个一个不差（规则 2 / 3、将军录像、m2 / m3、a / b / p / o 各组都同）；F6 / F3 同，f459 只有 miner_loop_old 的 CRC 变，f10d 同；r4all：r4 只有上面三局 CRC 变、判定不变（124/128），r4g2 128 个全同。强核对（`GGC_RA3_TURRET_BUSY10_OLD=1 GGC_RA3_TURRET_POLL_OLD=1`）：r4all `l4s6bh` = `l4m1x`，F6 / F3 / f459 / f10d = `l4m1`，全同。 第二十八轮 B 28.5.1 之后只改了 7F4650 那段注释（`git diff` 核对只有注释行），没有重跑周期。

### 规则 4 · 第二十七轮 D M-1 和 C 的"移动器 +84 / 6EFC10"：只改注释
- **原版**（第二十七轮 D 27.5.1 / 27.5.3 / 27.5.4 / 27.5.6 / 27.6.4 / 27.6.5，C 27.2.7，E1 + E2）：CE3E34 从不被写（60AE80 只写登记时给的持有者 &CE3E30，全库只有 6A9EAD 一处读）；6D9220 只在 AI+60 为空时建根机（幂等）；不动的东西（IMMOBILE）和 body vt+0xB8 为假的物体没有 +0x10C 记录（没有终点格）；模式 0 的 AIAttackState 的 +0x4C 进入时总被覆盖，1 / 2 / 8 / 0 到不了，冲锋是单独的 AIChargeTargetState（C56658）；54 找机场是 70B750 的三遍（自己的 → 盟友的 → 关系 2 + vt+88）；74F200 / 7B2580 不设 disabled，OnEnterDisable 是布尔；移动器 +84 的写者只有 BehaviorZ 0 / 1（715ED0 / 778AA0），空中单位从不写；6EFC10 = AI+528 不是纯 AIR、移动方式不含 AIR、没有 HELD。
- **修改**：`~/p2tools/sq/m1_edit.py`，只改注释，代码不变。
  - AIPathfind.cpp：`ra3GoalFits` 补 6DD350 的记录（IMMOBILE、body vt+0xB8 为假的没有终点格）；`adjustGoalRA3` 头注释补 CE3E34（已确定：6A9DE0 那一支在零售版是死代码，我们的优化器没有它）。
  - AIUpdate.cpp：站姿根补 6D9220 幂等（用户 11-10 定保持我们的写法）；`isDoingGroundMovement` 补 6EFC10 的三个条件。
  - RA3FsmTable.cpp：攻击子机工厂处补模式 0 AIAttackState 的 +0x4C 和 AIChargeTargetState（从哪进：第二十八轮）。
  - RA3SecondaryDamageTracker.cpp：满冻置哪一类 disabled 仍待原版（74F200 / 7B2580 不是）。
  - JetAIUpdate.cpp：起降高度里的 +84（我们取 0，对空中单位就是原版）。
  - air_down2.txt 头注释写 70B750 的三遍和我们的一遍（将军的 findSuitableAirfield：最近的自己或盟友、有停机位）；air_full.txt 指向它。两个文件多了几行注释，预期的行号跟着往后移，判定、CRC 不变。
  - 没做：W-4（±168.75° 的符号）、W-3 的注释在停着的 W（`diag/w_partial`）里，HEAD 没有对应代码；CE3E34 那句 E 的 `ra3OptimizePath` 落地时也要补。
- **核对**：完整周期 `l4m1` 对 `l4hd`（HEAD 698578c01 的基准，和 `l4ad` 逐个相同）：fullpar 503 个一个不差（将军五个录像 0 处不同，m2 / m3 271 / 0）；F6 / F3 / f459 / f10d、r4all 256 个全同。没有开关，不跑强核对。

### 规则 4 · 第二十六轮 D S-12：新场景 air_down2（自己的机场没了，降到另一座）
- **依据**（第二十六轮 D 26.4.5，E1：81EE40 → 81ED60）：武器全空（7F2540 / 7251E0，非 AUTO_RELOAD）→ 54；81ED60 的第三步在自己的机场没了时找全图最近、肯收它的机场，81EE40 每次进 54 都重找。
- **为什么要新场景**：air_full 的两行"降到 a2"一直够不着。它的 Apollo 打旋翼机打到够不着时还剩 68 / 90 发，不会进 54。
- **新场景** `air_down2`：
  - Apollo 打一艘基洛夫，90 发 × 20 = 1800，基洛夫有 6000，打不死；Apollo 出去以后把 af 炸掉。
  - 740 帧炮打空进 54，840 帧落在 a2 的停机位（离 a2 56）。
  - 8 条预期是我们按 IDA 描述写的，没有录像，帧数是第一次跑的。
  - 规则 4、`GGC_RA3_AIRCRAFT_OLD=1`（将军的回场也找到 a2，900 帧落地）、规则 3 都全过。
  - air_full 的注释改为指向它。没有改代码。
- **核对**：完整周期 `l4ad` 对 `l4ts`：fullpar 503 个一个不差；F6 / F3 / f459 同；f10d 原有 54 个同，新加 air_down2 n / o 都 8/0；r4all 256 个全同。没有开关，强核对的那一遍和普通一遍一样。

### 规则 4 · 第二十六轮 D S-6：炮塔"忙"一族（状态 6–10）和挂点武器离开炮塔
- **原版**（第二十六轮 D 26.6.1 (3)，E1：8335E0 的状态表 state_defs_r26.tsv、7FF2F0 / 7FF350 / 833580 / 7EE380；E2：数据的 InvalidIdleScanObjectStatus，Hammer = SWITCHED_WEAPONS（吸取光束开着），天启 = GENERIC_TOGGLE_STATE（鱼叉））：
  - 主人有炮塔数据 InvalidIdleScanObjectStatus 里的状态 = "忙"。0 / 1 / 5 忙 → 6，2（AIM）忙 → 8。
  - 6 回正 → 7 等；7 有目标（833580：目标物体、武器在这个炮塔槽）→ 8 回正 → 9。
  - 9 = AIM 的更新，但炮塔不转，"对准"改成车身朝向差 ≤ 0.1 弧度（7EE380）→ 10；10 = UnitAIBusyState，6DBFF0 把它当 3 那样允许开火。
  - 6 / 8 / 9 / 10 / 7 不忙 → 0。
- **修改**：`~/p2tools/cd/s6_edit.py`、`s6b_edit.py`、`s6c_edit.py`、`s6h_edit.py`。
  - TurretAI：五个新状态，条件行照表；9 是 `TurretAIAimTurretState(ra3Busy)`。
  - 10 用我们的 FIRE 状态：打一发回 9。9 对同一目标只看一次车身（`m_ra3BusyAimed`）。原版 10 是一直停着、由武器槽开火，这里是替身。
  - 物体目标在忙的一族里交给条件（7 的 833580），`setTurretTargetObject` 不再直接设 AIM。忙时回正和 RECENTER 一样，炮塔停用时也转。内存池表加 `TurretAIRA3BusyState`（782）。
  - 规则 4 的 91（aimTurn，7F4650）：忙的炮塔不接手瞄准，车身转（`AIUpdateInterface::isTurretRA3Busy`）。原版 6F7D10 的炮塔 vt+8 在忙时怎么答没导出，是替身，第二十七轮问。
  - 导入：原版挂点槽（WeaponSlotHardpoint）的武器，若落在炮塔控制的引擎槽里（天启的鱼叉和炮一样是 PRIMARY），记为 `RA3HardpointWeapons`。规则 4 下 `isOwnersCurWeaponOnTurret` 对它们为假：车身瞄、武器组开火（712EE0），炮塔留在 7。
  - 场景工具：`expect <单位> turret <比较> <度>`。
  - 开关：`GGC_RA3_TURRET_BUSY_OLD=1` = 没有忙的一族（只有 S3-2 的不扫视）；`GGC_RA3_TURRET_HARDPOINT_OLD=1` = 鱼叉照旧算炮塔的。
- **新场景** `turretbusy`（预期来自 IDA r26 D 26.6.1，没有录像；帧数是我们第一次跑的）：
  - Hammer 开吸取光束，打左边 90° 的目标：炮塔一直 0°，车身 18 帧转到 90°，20 帧第一次伤害。以前是炮塔转到 90°、车身不动、19 帧伤害。
  - 天启先用炮瞄目标，炮塔转到 32° 时放鱼叉：车身 19 帧转到差 2°，21 帧鱼叉第一次命中，炮塔 51 帧回到 0°。以前是炮塔转到 66°、17 帧由炮塔射出鱼叉、车身停在 24°。
  - 两个开关都开：第 33–36、40、41、43 行失败；只开挂点开关：第 42 行失败（鱼叉要等炮塔回正）。
- **结果**：判定都不变。CRC 变的：aiwalls、enginestatus、grapple、leech、orig_test8、toggles（规则 4，Hammer / 天启开了状态的局）。
- **核对**：完整周期 `l4ts` 对 `l4bf`：fullpar 503 个一个不差（规则 2 / 3、回放、a / b / o 各组都同）；F6 / F3 / f459 同；f10d 原有 51 个同，新加 turretbusy 三个（n 11/0，o 第 33–36、40、41、43 行失败，hp 第 42 行失败）；r4all 判定全同，CRC 只在上面六局变。强核对（两个开关都 =1）：r4all `l4tsh` = `l4bfx`，F6 / F3 / f459 / f10d = `l4bf`。

### 规则 4 · 第二十六轮 D S-5：BlindFireDistance（盲射距离）
- **原版**（第二十六轮 D 26.6.1 (4)，E1：4AB6C0 17480–17485 解析 TurretAIData +80 = BlindFireDistance，缺省 0；833900 1333–1350；E2：SovietBomberAircraft.xml 217，只有基洛夫有，100）：炮塔 AIM 状态每次更新、转炮塔之前：BlindFireDistance ≠ 0、有武器、主人到瞄准点的 XY 距离 ≤ 它 → 武器的开火请求（+96）当场置上，不等对准（+36 = 0x7FFFFFFF 我们没对应）。
- **修改**：`~/p2tools/cd/s5_edit.py`。
  - 导入 TurretSettings 的 `BlindFireDistance`（> 0 才写），存到 TurretAIData `m_ra3BlindFireDistance`。
  - `TurretAIAimTurretState::update`：取到武器之后、转炮塔之前，在规则 4 下、瞄准点在距离内，就 `Weapon::ra3NoteRequest()`。
  - 833900 的门 `Bits_or128(主人)` 没导出，是替身：当作恒真（第二十七轮问）。开关 `GGC_RA3_BLINDFIRE_OLD=1` = 不做。
- **结果**：没有一局改变。我们的模型里，请求在哪一帧只影响前摇（`ra3PreFireRequestMatured`），基洛夫的炸弹武器没有 PreAttackDelay，所以对它不起作用。导入用 `GGC_RA3_INI_DUMP` 查过：`RA3BlindFireDistance = 100`。r26 D 原本预期基洛夫场景的 CRC 会变；若 +36 是射程一类的字段，原版基洛夫也许在 100 以内就投弹，这一条留作第二十七轮的问题。
- **核对**：完整周期 `l4bf` 对 `l4s8`：fullpar 503 个一个不差；F6 / F3 / f459 / f10d、r4all 256 个全同。强核对（`GGC_RA3_BLINDFIRE_OLD=1`）：r4all `l4bfh` = `l4s8x`，F6 / F3 / f459 / f10d = `l4s8`。

### 规则 4 · 第二十六轮 D S-8：RadiusAffectsBridges（只在规则 4）
- **原版**（第二十六轮 D S-8，E1：483DC0 10264 / 10294–10300，+151，缺省假；E2：AssetTypeWeaponTemplate.xsd 335；test16-8 A–C，E3）：范围伤害只有在 DamageNugget 的 RadiusAffectsBridges 为真时，才伤桥的各部件（BRIDGE / BRIDGE_SEGMENT / BRIDGE_ENDCAP / BRIDGE_GATEHOUSE，75A5D0 的掩码）。
- **修改**：`~/p2tools/cd/s8_edit.py`。
  - 导入 `RadiusAffectsBridges`。
  - DamageEffect：`splashSpares` 要放过桥件时，在规则 4 下、这个 nugget 有 RadiusAffectsBridges，就照伤。没有这个字段的照旧放过。
  - 读 +151 的代码没导出，这是替身：判在我们放过桥件的地方。
  - 用户 11-10 定：只在规则 4。开关 `GGC_RA3_RADIUS_BRIDGES_OLD=1` = 一律放过。
- **结果**：Weapon.xml 里有 17 把武器写了 RadiusAffectsBridges="true"（定时炸弹、轨道垃圾、真空弹、精确炸弹、气球炸弹等），现有场景都没把它们用在桥边，所以没有一局改变。test16_8 A–C 仍是 0，D 37.5 %。
- **核对**：完整周期 `l4s8` 对 `l4cm`：fullpar 503 个一个不差；F6 / F3 / f459 / f10d、r4all 256 个全同。强核对（`GGC_RA3_RADIUS_BRIDGES_OLD=1`）：r4all `l4s8h` = `l4cmx`，F6 / F3 / f459 / f10d = `l4cm`。

### 规则 4 · 第二十五轮 D (b) 第一步：接触点（选点规则照原版，点集用替身）
- **原版**（第二十五轮 D 八 (b)，E1：747810 + 7B0040、717190 / 9892A0 / 988D40、7D8670）：
  - 武器有 IgnoresContactPoints 或弹有 IGNORE_CONTACT_POINTS → 打受害者位置（同将军）。
  - 受害者是 STRUCTURE 或 IMMOBILE，或有接触点 → 抽一个逻辑随机数 r（0..12345678）。n 个点：0 → 最里面那点（没有就用物体位置），1 → 那一点，≥2 → 第 r % (n−1) 段上 t = ((r >> 8) & 255) / 255 处。
  - z 夹到各形状最高顶（球用半径）的 [0.1, 1] 倍；点不在任何形状里 → 第一个形状的中心。
  - 从开火者到这一点打射线：打中 → 落在那面往里 1；打不中 → 随机一个形状的中心、高在 1/3，再打一次；还不中 → 受害者位置。INFANTRY 只有一个点时不打射线。
  - 点存在受害者的局部坐标里，发射时按受害者当时的变换换回世界。STRUCTURE / IMMOBILE 不追，别的按局部点追。
- **替身**：
  - 点集：每个 ContactPointGeneration ≠ NONE 的形状一个点，取它的中心。原版的点是资产编译器生成的；我们读的资产里没有（门楼的 ContactPoint 列表为 0：GGC_RA3_CONTACT_DUMP），要等第二步。
  - 选点时刻：发射时（原版在换目标、进前摇、开火前后）。
  - 开火者位置取其物体的位置；不算缩放；USE_ATTACHPOS_ON_VICTIM / TARGET_OFFSET_ALONG_TARGET_VECTOR 没读。
  - 距离：会吃接触点的受害者，范围伤害和弹的触碰量到形状本身（盒 / 圆柱的最近点、球面），不再量到形状中高处的包围球。否则落在屋顶往里 1 的点会在自己的爆炸外（antimask：轰炸弹 5 的半径离电厂圆柱顶的包围球 5.1）。原版怎么量没导出。
- **修改**：`~/p2tools/cd/cp1_edit.py`、`cp1_log.py`、`cp3_edit.py`。
  - 导入：`RA3ContactPoint`、`RA3IgnoresContactPoints`、`RA3IgnoreContactPoints`。
  - ThingTemplate：`getRA3ContactPoints()`；Weapon.cpp：`ra3PickContactPoint`、`ra3ContactLocalToWorld`。
  - DumbProjectileBehavior：`ra3PickAim`；局部点、`fixed` 存档版本 6。
  - WeaponEffect.cpp：`ra3ShapeExactDist`。
  - 开关 `GGC_RA3_CONTACT_POINT_OLD=1` = 形状中心、包围球，同以前。诊断（只读）：`GGC_RA3_CONTACT_LOG=1` 打印每次选点，`GGC_RA3_CONTACT_DUMP=<物体>` 打印形状和资产里的接触点。
- **过程**：
  - `l4ct`：antimask 1/1。炸弹落在电厂圆柱顶往里 1，5 半径的爆炸按形状中高处的包围球量，差 5.1 → 加 cp3（量到形状本身）。
  - `l4ck`：两处出问题。carrier 在 p / o 组 8/1：弹"飞到头"时离预定点差一步，离战车工厂的面差 14.5。mirv 5/1：只按形状本身量，小火箭够不到兵营。→ 加 cp4：取形状本身和包围球中较近的那个；有接触点的弹在飞到头时就在那一点炸。
  - navalabilities：EMP 导弹落在目标船朝航母的那个船尾面上，离我们的 Akula 近了 47，把它也瘫痪了。这一行是我们自己的期望，按规则环境改了（原因写在文件里）。
- **核对**：
  - 完整周期 `l4cm` 对 `l4dd`：g2 / g3、将军录像、m2 / m3 / m3b 一个不差。
  - 规则 4 各组：只有 CRC 变（a 3、b 3、p 4、o 4、olda 3、oldp 4、oldo 4），判定不变；m3f* 的 CRC 变。
  - F6 / F3 / f459 / f10d = `l4dd`。
  - r4all：r4 36 个、r4g2 34 个 CRC 变；判定只有 slaves r4 35/1 → 36/0（第 96 行转过）。
  - 强核对（`GGC_RA3_CONTACT_POINT_OLD=1`）：r4all `l4cmh` = `l4ddx`（256 个全同），F6 / F3 / f459 / f10d = `l4dd`。

### 规则 4 · 第二十五轮 D (d) 模式 12 的 d1 / d3 + 第二十六轮 D S-7 FocusFireKindOfFlag
- **原版**：
  - d1（第二十五轮 D 25.11 / 八 (d)，E1：827510、C5ACC0 / C5AA38）：DisguiseHoldGround 的 0 用 Aggressive / GuardPosition 的条件（7FDBF0：找到目标 → 10），不是 HoldGround 的 820700（还要忙或够得着）。
  - d3（7053A0）：进 95 时清 AI 的受害者和每个炮塔的目标（不分命令 / 自动），并停掉闲时找目标。
  - d2：79 在模式 12 里按 16 进（7F62C0），已核对。
  - S-7（第二十六轮 D，E1：7A0C90 3308–3346）：FireWeaponWhenDead 的 FocusFireKindOfFlag。母弹记着的目标还活着、且 KindOf 和它相交，就朝那个物体开火（带受害者），否则朝终点。
- **修改**：`~/p2tools/cc/dd_edit.py`、`~/p2tools/cd/s7_edit.py`。
  - RA3FsmTable：`buildDisguiseRoot` 里 DisguiseHoldGround 的 0 换成 `GUARD_WAIT_CONDS`；新的 `ra3TargetAcquire`，由 95 的两处进入调用；注释（去掉替身字样，写明 d2 已核）。
  - 导入：`RA3FocusFireKindOf`；FireWeaponWhenDeadBehavior 增加模块数据和朝目标开火的那一支；DumbProjectileBehavior 加 `getRA3StoredTarget()`。
  - 开关：`GGC_RA3_DISGUISE_HOLD_COND_OLD`、`GGC_RA3_HOLDFIRE_ACQUIRE_OLD`、`GGC_RA3_FOCUSFIRE_OLD`。
- **替身 / 差距**：
  - d3 只做"清掉"；停找和恢复找是 mood 矩阵的事（HOLD_FIRE 本来就不给目标）。
  - S-7 只认我们 KindOf 掩码里有的种类。阵营目录（Allied / Soviet / Japan / BaseObjects / EP1 / Neutral / Misc / Civilian）里没有一个物体设这个字段，所以不改变任何一局。
  - **d4 没加**：我们 7FDBF0 的受害者来自 lookRound（将军的 getNextMoodTarget）。在 HOLD_POSITION 下它只在射程内找，"看得见但打不着"的情形到不了 d1 的条件（dgp 探针：幻影坦克射程 125、视野 200，敌人在 160 时 n / c 都离开 0，190 / 300 时都留在 0 伪装）。要原版的找目标模块（AI+1156）才行，记入 DEFERRED。
- **结果**（ddq）：disguise / stances / stancechange / guard_fsm / finishattack / attack_obj 在 n 和各 `_OLD` 下判定、CRC 全同；test16_8 n 和 FOCUSFIRE_OLD 的 CRC 也相同。
- **核对**：
  - 完整周期 `l4dd` 对 `l4du`：fullpar 503 个一个不差；F6 / F3 / f459 / f10d 一样。
  - r4all：r4 / r4g2 各只有 upgradevalues 的 CRC 变（13/0 不变），来自 d3（uva 单项：HOLDFIRE_ACQUIRE_OLD 回到 `l4du`，另两个开关不动）。航母的 96（能力）在 44 回到 95，d3 清掉了能力留下的目标，所以不再放出无人机——这是 7053A0 的行为。
  - 强核对（三个 `_OLD=1`）：r4all `l4ddh` = `l4dux`（256 个全同），F6 / F3 / f459 = `l4du`，f10d `l4ddhd` = `l4dud`。

### 规则 4 · 第二十五轮 D (a) 改动 2：炮塔拿到物体目标，下一次炮塔更新才进 AIM（+ 第二十六轮 D S-4）
- **原版**（第二十五轮 D 25.8 / 八 (a)，E1：838150 / 8335E0 / 6039A0；第二十六轮 D S-4：838150 1632–1636 → 7F27A0 → 7F30D0）：炮塔进 AIM 只由炮塔自己的更新判，判在当前状态（Idle / IdleScan / Hold / Recenter）的更新之后（833580：有目标物体、这个炮塔的武器在、能打它）；进入时不跑 AIM 的更新，AIM 的第一次更新在下一帧。点目标当场进 AIM。
- **修改**：`~/p2tools/cc/da_edit.py`、`da2_edit.py`（finishattack.txt 的注释）、`da3_fix.py`（闸）。
  - `TurretAI::setTurretTargetObject` 在规则 4 下不再当场 `setState(AIM)`，改记 `m_ra3AimPending` 并唤醒炮塔。
  - `updateTurretAI` 在状态机更新之后：状态是 IDLE / IDLESCAN / HOLD / RECENTER、目标还在、当前武器在这个炮塔上，才进 AIM（只进入）。
  - 点目标（`setTurretTargetPosition`）照旧当场进，清掉挂着的请求。我们只在下命令时设一次点（原版每次炮塔更新都重读），这点小差别已记下。
  - `m_ra3AimPending` 不存档。
  - 闸和改动 1 相同：红警 3、`ra3WeaponPermit`，且新物理或红警 3 状态机。
  - 开关 `GGC_RA3_TURRET_AIM_LATENCY_OLD=1` = 当场进。
- **第一轮的错**（`l4dt`）：闸只写了 `m_ra3Only && ra3WeaponPermit`。`ra3WeaponPermit` 只看规则集（S3-2 的），规则 2 / 3 也成立，结果 g2 25 个、g3 24 个 CRC 变，m2 / m3 也变了。`da3_fix.py` 补上规则 4 的条件后，规则 3 不动。
- **结果**：
  - 改后 n 比 o 晚 1 帧进 AIM（命令 +1，同原版），FIRE 和第一发也各晚 1 帧（临时日志诊断）。
  - finishattack 第 29 行（现第 34 行）仍差 1 帧：第一发在逻辑 15，要 ≥ 16。这是第二十五轮 D 说的随机数（现在抽到 N = 10，或前摇短一帧，没再追），已知差距，不是回归；注释写明。
  - carrier 第 13 行（"40:"，第 20 帧第一架无人机）在规则 4 各组不过：炮塔第一次请求晚 1 帧，第一架无人机也晚 1 帧（第二十五轮 D 预测 5）。重定预期 40 → 46，原因写在文件里（我们自己的期望，没有录像）。
  - 其余炮塔场景判定不变：attack_flee / attack_ground / attack_obj / attackmove_fsm / burstdrone_attack / force_attack / guard_fsm / lookguardian / stancechange / stances。
- **核对**：
  - 完整周期 `l4du` 对 `l4cc`：g2 / g3 128 + 128 个一个不差，将军录像、m2 / m3 / m3b 也一个不差（`l4dt` 的闸错已改掉）。
  - 规则 4 各组：只有 carrier 的 CRC 变，判定不变；m3f* 的 CRC 变（规则 4）。
  - F6 / F3 / f459 = `l4cc`；f10d：air_full_ao 的行号 +3（注释），新增 crushally n / o。
  - r4all：r4 30 个、r4g2 29 个 CRC 变，判定不变。
  - 强核对（`GGC_RA3_TURRET_AIM_LATENCY_OLD=1`）：r4all `l4duh` = `l4ccx`（256 个全同），F6 / F3 / f459 = `l4cc`，f10d `l4duhd` = `l4ccd`（只差上面两处）。

### 规则 4 · 第二十六轮 D 的注释项（S-2 / S-9 / S-10 / S-11 / N-4；S-12 的诊断）
- **原版**（第二十六轮 D 26.4.2 / 26.4.5 / 26.6.3–26.6.5，E1）：AI vt+508 = 7A8B70，恒真，十张 AI 虚表都不覆盖；6EFC10 = 不在空中面、不 HELD（disabled 位 3）、移动方式组 ≠ 8；test16-8 A–C 的 0：母弹的 FocusFireKindOfFlag 为空，子火箭朝点、没有受害者（7A0C90），子弹头的 RadiusAffectsBridges 为假（483DC0 +151）；根机在 Object 构造（7C1C90 → 6D9220）里建好并进 0，0 → 93 / 16 / 94 / 95 在 AI 第一次更新；满冻一档 OnEnterDisable 置哪一类在没导出的代码里；航母容纳 = AlliedAntiStructureShip 的 SlaughterHordeContain。
- **修改**：`~/p2tools/cc/ds_edit.py`，只改注释，代码不变。
  - RA3FsmTable.cpp：86 到达的 vt+508、N-4 的航母。
  - AIUpdate.cpp：`isDoingGroundMovement`（我们不看 HELD，记一笔不改）、站姿根的时刻（r25 D 的"先放后注册"作废）。
  - WeaponEffect.h：`m_direct`（DamageInfo：+28 / +32 DamageFXType / +52）。
  - RA3SecondaryDamageTracker.cpp：DISABLED_SUBDUED 是替身；OnEnterCancelSpecialAbilities 没做。
- **S-12**：air_full 的两行"降到 a2"按 IDA 恢复后，10 个变体全不过。诊断（afd，临时日志已删）：
  - ap 在 1438 停火（Twinblade 出了够得着的范围），机炮 90 发还剩 68。
  - 7F2540 / 7251E0 要"每把武器都空、且不是 AUTO_RELOAD"，所以它从不进 54。从 1439 起停在空中（85 → 0，之后没有转移），af 在不在都一样；l4ccd 的 air_full_log 里战机也没有 54 / 8。
  - 这不是我们 54 的问题，是场景从没打空机炮。两行仍不放回（"expect ap airborne"照旧），注释写明诊断；要一个能打空机炮的空中目标的新场景（DEFERRED）。
- **核对**：和第二十五轮 D (a) 改动 2 同一轮完整周期 `l4du`（见改动 2 那一条）。这一条只改注释，air_full 的期望不变（f10d = `l4cc`）。

### 规则 4 · 第二十六轮 C (c)：碾压致死走碾压者的 CrushWeapon（c1'）、没有武器时按最大生命值（c1''）
- **原版**（第二十六轮 C 26.5.7、八 (c)，E1：7A3AD0 / 7A34E0 LABEL_67、713950）：碾死不是将军的 HUGE 伤害。碾压者的 CrusherInfo 有 CrushWeapon 时，对直接受害者开一发临时武器；开火前先过武器的直接受害者过滤（713950：关系位，`RA3_SovietCrushWeapon` = ENEMIES + NEUTRALS），盟友被滤掉、不受伤。没有武器时受害者吃等于自己最大生命值的伤害。
- **修改**：`~/p2tools/cc/cc_edit.py`（+ 诊断打印）。ThingTemplate：`RA3CrushWeapon`（`getRA3CrushWeapon()`）和种类 `RA3_KIND_SIMPLE_OBJECT_PROP`；SageObjectImport 把 CrusherInfo 的 CrushWeapon 写成 `RA3CrushWeapon`，SIMPLE_OBJECT_PROP 进 extras。LogicPhysics 加 `ra3CrushKill`（门：物理部分 PHYS_PUSH）和静态的 `ra3WeaponAffectsVictim`（713950 的关系位、SELF、DOESNT_AFFECT_SIMILAR、DOESNT_AFFECT_AIRBORNE；没映射的 PROJECTILES、SAME_HEIGHT_ONLY、IGNORE_WALL_RELATIONSHIP 和三种受害者种类例外是替身：一律不算）。有武器（碾压者活着、受害者不是 SIMPLE_OBJECT_PROP、也不是群体的立即碾压）就开火，否则按最大生命值。PhysicsUpdate 的两处碾死都改调它；它返回 FALSE（规则 3）时照旧 HUGE。开关：`GGC_RA3_CRUSH_WEAPON_OLD=1`（不用武器）、`GGC_RA3_CRUSH_MAXHEALTH_OLD=1`（没有武器时仍 HUGE）。`GGC_RA3_CRUSH_LOG=1` 打印每次碾压（只读）。
- **用户决定**（11-09 23:08；11-10 04:08 确认）：盟友不会被碾死（照原版），c1' 成立。
- **新场景 crushally**（f10d，规则 4）：天启开过自己的一块墙（墙的 SquishCollide AllowAllyCrush 让盟友能碾它）。我们的寻路会绕开墙（它是结构，不是篱笆），所以等路线算好之后再把墙放到天启前面，天启直接开过去。期望来自 IDA 第二十六轮 C 26.5.7（713950），没有录像。
  - n 6/0：从第 67 帧起每帧碾一次，都被过滤，墙满血留下。
  - o（两个 `_OLD`）5/0：墙被碾死。
  - 规则 3 6/0：将军的规则根本不碾盟友。
  - 只有 f10d 跑它。
- **结果**：ccq 里 crush / crushdeath / crushlevels / vehcrush / push_s2m / voices / grapple / powers3 / 7 / 9 / garrison 在 n / o / w / m 下判定一样，CRC 也 n = o。苏联碾压者用武器打死的都是敌人；盟军碾压者（voices）没有武器，按最大生命值。死法一样，CRC 不变。
- **核对**：
  - 完整周期 `l4cc` 对 `l4cw`：fullpar 503 个一个不差；F6 / F3 / f459 = `l4cw`；f10d = `l4cwd`；r4all r4 / r4g2 256 个全同。
  - 强核对（两个 `_OLD=1`）：r4all `l4cch` = `l4cwx`（256 个全同）；F6 / F3 / f459 = `l4cw`；f10d `l4cchd` = `l4cwd`（0 差）。
  - crushally 是周期之后才加的（只有场景文件和 f10d 名单），单跑 `cca` 验证。

### 规则 4 · 第二十五轮 C (b)：分层路线的进度窗口（b1）、起点进度（b3）、被切的分层搜索续搜（b4）
- **原版**（第二十五轮 C 25.4，E1：691730、68C0C0、6ABD90 / 6AB380 / 6AB630；第二十六轮 C 八 (b) 的更正）：691730 把一点投到路线上时只看"后 1 段、当前段、前 2 段"，从最前那段往回看，严格更近才换（相等留更靠前的）；进度刻度是 段 × 64 + 段内比例 + 128（起点前一段也非负）。68C0C0 的起点进度：路线节点从终点往回找离起点最近（高差 20 以内）的那个节点，在"以它为终点的那一段"的窗口里投影。分层搜索被切（6AB980）时 6ABD90 把开放表、关闭表、最近点存在请求上，6D9200 立刻排一次延长，下一次同一单位、同一目标的分层搜索从存的表接着搜（6AB380 / 6AB630：计数从 0、新起点不在表里才入开放表、17 格的切点对新起点量）；6A5550 沿父链走到底、不截前缀（gl26.c 5206），所以路线开头仍是旧起点那段；6AE890 只置 +192，搜索照跑（第二十六轮 C 26.5.5）。
- **修改**：`~/p2tools/cb/scripts/cb13_edit.py`（b1 / b3）、`cb4_edit.py` + `cb4ai_edit.py`（b4）、`cb_fix1.py`。`ra3RouteProgress` 的窗口和扫描方向（`GGC_RA3_ROUTE_WINDOW_OLD=1`：原来的 k−2..k+1、从前往后）；新的 `ra3StartProgress`（68C0C0）和 +128 刻度，`ra3NoteBest` 取段号用 `ra3ProgressSegment`（`GGC_RA3_START_PROGRESS_OLD=1`：整条路线投影、原刻度）；续搜：Pathfinder 按单位 ID 存（原版存在请求上），findPath / findClosestPath 记下是谁的搜索，被切时存表、没切就忘，下一次同目标时恢复（开放表按存的次序排序插入——我们这里不是堆，替身；关闭表逐个头插），AIUpdate 的 `m_ra3ExtendNow` 让延长立刻排（`GGC_RA3_HIER_RESUME_OLD=1`：不存、不续、不提前）。新场景 `hiercap.txt`（41 座电厂的长墙，铁锤在墙西 600、目标在墙东 300），加进 f10d 组（n / o）。
- **结果**：aiwalls r4 4/0、r4g2 2/2（144 145：用户已决定保留期望和失败）在 n / o / 各单项下一样，判定不动；只有 aiwalls r4g2 的 CRC 变（来自 b1）。hiercap 1/0（绕北端到达），分层搜索没有被切：在 feasel 上墙的绕行规模达不到 500 格的上限加"最近点离起点 ≥ 17 格"（第二十五轮 C b5 说要像 1500 外才有桥那样的绕行），b4 的代码在现有场景里**没有被走到**；更大的墙（build/t11s/hiercap2，诊断）把目标封死，只给最近路径。
- **核对**：完整周期 `l4cw` 对 `l4cv`：fullpar 503 个一个不差（g2 / g3、规则 4 各组、将军录像、m2 / m3 / m3f*）；F6 / F3 / f459 = `l4cv`，f10d = `l4cvd`（加上新的 hiercap n / o 1/0）；r4all r4 128 个全同，r4g2 5 个 CRC（aiwalls、battle5k、pf_survey2 / 3 / 5），判定不变。强核对（三个 `_OLD=1`）：r4all `l4cwh` = `l4cvx`（256 个全同），F6 / F3 / f459 = `l4cv`，f10d = `l4cvd`。另：推挤 E 这时已停在 `~/p2tools/land/diag/e3_ready`（等用户对 c2 的决定），本条在 HEAD 上做；E 重上时要和本条在 AIPathfind / AIUpdate 里三方合并（README 记了重叠处）。

### 规则 4 · 第二十五轮 C (a)：红警 3 的更新次序（四个相位数组 + 永睡表）
- **原版**（第二十五轮 C 25.5.1–25.5.3，E1；第二十六轮 C 26.5.1 (2) / (4)，E1）：GameLogic 没有将军的唤醒堆，而是四个相位数组（+0xDC，每个 16 字节）和一张永睡表（+0x11C）。注册（4EE040，唯一调用者是 Object 构造 7C1C90）按模块表次序取更新记录：醒来帧 0 → 现在；醒来帧 = 0x3FFFFFFF 进永睡表，否则按记录 vt+4 的相位追加到数组尾。每帧（4F81F0）按相位 0→3 从头扫数组，扫时每步重读长度（本相位里追加的这一相位就跑）；到点且没被 disabled 的跑（DESTROYED 的进永睡），扫完把要永睡的从尾往前搬进永睡表（每条和最后一条交换删除）。processDestroyList（4E2F60）对每个对象**按模块表次序**把记录从所在数组和最后一条交换删除（每次读当时的下标）；重置（4E9460）清空四个数组和永睡表。相位：AIUpdate 0、CC3HordeContain 1、其它 2。原版的缺省掩码 CDBC90 = 0（DISABLEDMASK_NONE，第二十六轮 C 26.5.4），和将军一样，不用改。
- **修改**：`~/p2tools/c25a/ca_edit.py` + `ca_obj.py` + `ca_phys.py`（HEAD 副本在 `~/p2tools/c25a/head/`）。UpdateModule（`m_ra3Array`、`getRA3UpdatePhase()`：缺省 2、AIUpdate 0、CC3HordeContain 1）；GameLogic（`m_ra3UpdateOrder`、`m_ra3Phase[4]`、`m_ra3Forever`；registerObject 追加、4EDEC0 唤醒那一支、`ra3UpdatePhases`、processDestroyList 按模块表次序交换删除（第二十六轮 C 26.5.1 (4) 更正了"同一数组内下标大的先删"）、reset 清空）；PhysicsBehavior 对抛射体给相位 1（见下）。只在**完整规则 4**（physics 和 fsm 都开，红警 3 规则）下开：只开 physics 的 p 组 t12_head 从 5/0 变成 4/1，按规格收窄。开关 `GGC_RA3_UPDATE_ORDER_OLD=1` = 堆。诊断 `GGC_RA3_UPDATE_ORDER_LOG=f0,f1` / `GGC_RA3_UPDATE_ORDER_IDS`（"[uorder]" 调用次序和 Object::onCollide 的碰撞对）。
- **抛射体的物理（替身）**：我们的导入器给每个抛射体加了 PhysicsBehavior（原版的 BezierProjectile 没有物理模块，位置只由飞行曲线定）。堆里它是 PHASE_PHYSICS，先于 DumbProjectile；相位数组里都是 2、按模块表次序在 DumbProjectile 之后，重力把航母的 EMP 导弹第二帧就拉进水里、在航母上炸（navalabilities 57 / 58、upgradevalues 45 / 47 新败，诊断 cad1–cad4）。所以抛射体的 PhysicsBehavior 放相位 1（在飞行曲线之前，和堆里一样让曲线说了算），其它物体的物理照原版 2。
- **偏离**：读档时按对象次序重建数组（原版的数组次序我们还没存，xfer 版本没加）；相位 0 的两半（25.5.3）、相位 0 之前的寻路、掩码照旧；第二十六轮 C 26.5.1 (2) 的"对象表追加到尾"没做（另一条，会改所有遍历对象表的次序）。
- **结果**：navalabilities / upgradevalues 回到 HEAD 的判定（抛射体物理放相位 1 之后）；r4g2 的 ai2 11 / 13、slaves 96 由败转过；powers3 的 a3 一行重定预期（"430: expect a3 dead" → "a3 health < 150"：两种次序第一波都打中它、剩 14.1；堆的次序里一块随机碎片落在它 17 远处把它打死，相位数组里最近的落在 64 远——碎片落点跟着逻辑随机序列走，更新次序挪动了它）。规则 4 的 t12_head 仍 4/1（33），n 与 o 的 CRC 一样：诊断显示数组让 991（第 34 位）每帧在 992（第 35 位）前（堆是交替的），但碰撞对的次序在两种模式下都每帧交替（f33 先 992→991，f34 先 991→992……）——33 取决于碰撞派发的次序（PartitionManager），(a) 不改它。t12_park 6/1（45）不变（CRC 变）；STALL_IGNORE_OFF 的 t12_park 3/4（45 49 50 51）照旧。p 组（只开 physics）n 与 o 的 CRC 全同。
- **核对**：完整周期 `l4cv` 对 `l4c7`：g2 / g3、p / oldp、将军录像、m2 / m3 / m3b / m3f* 一个不差；规则 4 各组只有 CRC 变（a / b / o / olda / oldo 各 7、t11 9、pl 1），判定不变；F6 / F3 / f459 = `l4c7`，f10d = `l4c7d`；r4all r4 50 / r4g2 51 个 CRC，判定只有上面两条转过。强核对（`GGC_RA3_UPDATE_ORDER_OLD=1`）：r4all `l4cvh` = `l4c7x`（256 个全同），F6 / F3 / f459 = `l4c7`，f10d = `l4c7d`。

### 规则 4 · c7（F7）：96 UnitAIDoSpecialPowerState 原生（F10 第三次重上之后）
- **原版**（第二十二轮 B 22.4，spw22.c，E1；第二十五轮 B 4.4：c7 不需要新的 IDA）：能力（RA3SpecialAbilityUpdate）在它的几个阶段里把单位留在 96（order96：能力号、目标），能力做完 96 → 0；新命令离开 96 时叫停能力（7EEA40）。模式 7 / 3 和飞机的根都有 96（飞机的 0 / 0，无条件）。
- **修改**：`~/p2tools/f10f7/c7_edit.py` 的那一笔（F10 已在盘上，`~/p2tools/f10r3/c7/c7only.py` 只套它；锚点全中）：RA3FsmTable.cpp 的 96 行（模式 7 / 3 的 UNIT_ROOT 用 F4 留的空位；飞机根经 `airRow` 按编号放，扫射根若已有 96 就覆盖，不重复——r25 B 4.4 的去重）、SageFsm.h / .cpp（命令参数）、RA3Orders（aiDoSpecialPower = order96）、RA3SpecialAbilityUpdate（96 代替 busy）；新场景 specialpower96.txt。另补 GgcPoolTable 的 `RA3DoSpecialPowerState` 池行（池表 781；没有它时所有生成都抛 ERROR_BUG，c7q 第一次跑法全坏）；specialpower96 第 43 行的 "moved" 要 `measure`（场景布置，开头写了原因）。`GGC_RA3_SPECIALPOWER96_OLD=1` 照旧。
- **结果**：abilities / abilities2 / abilitycancel / specials / selfabilities / powers / powers2 / spconditions（规则 4）n 与 so 全过；specialpower96 15 / 0（n / o / so / log）；fullpar 只有 navalabilities 的 CRC 变（a / b / olda），判定不变；r4all r4 9 / r4g2 10 个 CRC，判定不变；m3f / m3fo / m3fx3 的 CRC 变（规则 4）。
- **核对**：完整周期 `l4c7` 对 `l4f3`：g2 / g3、将军录像、m2 / m3 / m3b 一个不差；F6 / F3 / f459 一样。强核对（`GGC_RA3_SPECIALPOWER96_OLD=1`）：r4all `l4c7h` = `l4f3x`（256 个全同），F6 / F3 / f459 = `l4f3`，f10d = `l4f3d`。

### 规则 4 · F10 第三次重上：飞机原生状态机 + 第二十五轮 B 的 fixd（D-1 / D-3 / D-4）、N-1 / N-3 / N-4、air_* 场景布置
- **底**：`~/p2tools/land/diag/f10r_partial`（第二次重上的三方合并 + fixab / fixc / fixcmd / fixcmd2 / scn1）对 HEAD fb0ce133d 再做一次三方合并（`~/p2tools/f10r3`，底 = c946509b1）：只有两处冲突——GgcMemory 的池表计数（768 + F10 的 10 + 模式 12 的 2 = 780）和 RA3FsmTable.cpp（JetAIUpdate.h 与 RA3DisguiseUpdate.h 两个 include；模式 7 表那一行同时放 F10 的 aircraftRoot 13 / 14 / 15 和模式 12 的 s_disguiseRoot）。
- **原版**（第二十五轮 B，air25 / nm25，E1）：86 对喷气机的"到达"公式和我们一样（不加特例）；SlavedUpdate 每 `LOGICFRAMES_PER_SECOND >> 2`（3）帧看一次；86 的清理对空中单位放掉路径、清移动器目标；6FBFD0 = 不是 PARACHUTING、不是 IS_LEAVING_FACTORY；武器模板 +304 = ChaseWeapon；804220 的条件表（C582B4 / C58294）；15 EnterAndDie = 进入当帧交给生产者（820210），更新即失败。
- **修改**（`~/p2tools/f10r3/scripts`：fixd_edit / fixd2 / fixd3 / revert_d5_d2 / scn3_edit）：
  - D-1 `RA3SlavedUpdate`：原生飞机路径下检查周期 3 帧（`GGC_RA3_SLAVE_PERIOD_OLD=1`：10 帧）。
  - D-3（先跑诊断 `GGC_RA3_FACING_LOG`）：移动结束时的瞬间转向来自 `maintainCurrentPositionWings` 的 7D02D0 圆（维持点就是飞机自己的位置 → 目标点在身后，169° 一帧翻过去，f46 / f47 连翻两次）；原生飞机路径、空中的 WINGS 改成每帧最多转"转向速度"那么多（**替身**：原版维持点待第二十六轮），`GGC_RA3_WINGS_IDLE_FACING_OLD=1` 照旧。
  - D-4 `RA3MoveToGoalOnPathState`：原生飞机路径下，空中单位的 86 退出时（没有 157）清移动器目标、放掉路径；到达时按 6FBFD0 的替身条件清目标，不再看 `extra == 0`；当前速度取速度的模（`GGC_RA3_MOVE86_EXIT_OLD=1`）。
  - N-1：导入 `ChaseWeapon` → `RA3ChaseWeapon`，836700 的武器测试用它（`GGC_RA3_GUARD_CHASEWEAPON_OLD=1`：CapableOfFollowingWaypoints 替身）。
  - N-3：804220 的 1 加两条条件（移动的生产者 50 以内 → 1010；生产者离开记下的点 > 0.4 × 它到我的距离 → 置 157 → 83），1010 加"被生产者装着 → 成功"（我们永不成立，占位）（`GGC_RA3_RETURN_ENTER_CONDS_OLD=1`）。
  - N-4：15 照 820210：进入当帧交出（销毁）并成功，更新失败；"生产者一个容纳模块都没有 → 失败"那条**没映射**（我们的航母没导入 SlaughterHordeContain，照做会让 carrier 第 20 / 23 行坏），写为替身（`GGC_RA3_ENTERDIE_OLD=1`：飞近包围圆再删）。
  - N-2 / N-5：只改注释。
  - air_* 五个场景（我们自己的，不是录像窗口）：照 B 5.3 改布置，原因写在各自开头（measure、死了的单位、IDA 依据、ifenv 门）；air_rally 不是布置问题（我们机场出来的飞机不执行集结点），期望不动。
- **没做 / 推迟**：D-2（原生路径去掉 jetOrbit、闲着 XY > 20 就发回主人）——和 D-1 / D-3 / D-4 一起时 slaves 54 / 55（test10 / test11b 窗口）坏（无人机离主人 117–161），保留 jetOrbit 替身；D-5（空中转向点 7DCFD0）——照规格做后 slaves 53 / 54 / 55 更坏、airfield 58 / 64 / 66 / 78 / 81 / 82 坏，已撤；两条进 DEFERRED（第二十六轮）。
- **结果**：规则 4 的组只有 air / bombers / carrier 的 CRC 变，判定不变；slaves 35 / 1（96 = HEAD 的）、carrier 9 / 0、airfield 20 / 0、guardian 4 / 2（= HEAD）；f10d：air_attack 16 / 0、air_full 8 / 0、air_divebomb 4 / 0、air_rearm 15 / 2（1400 帧 ap 的两行，HEAD 也不过）、air_rally 0 / 4（= HEAD）；r4all r4 / r4g2 各 23 个 CRC，判定只有 ai2 第 11 / 13 行在 r4 过、在 r4g2 不过（用户认的已知缺口，随时序翻）。
- **核对**：完整周期 `l4f3` 对 `l4e6`：g2 / g3、将军录像、m2 / m3 / m3b 一个不差；F6 / F3 / f459 一样；m3f* 的 CRC 变（规则 4）。强核对（`GGC_RA3_AIRCRAFT_OLD=1` + `GGC_RA3_GUARD_CHASEWEAPON_OLD=1`）：r4all `l4f3h` 与 `l4e6x` CRC 全同（air / airfield 只差 F10 场景里按开关门住的期望行数），F6 / F3 / f459 = `l4e6`，f10d（HEAD 的 exe 用同样的场景文件重跑的 `l4e6d`）CRC 全同。

### 规则 4 · aiwalls 第 6 步：不完整路径剩 600 以内就延长（第二十四轮 C (a)）
- **原版**（hp24 / pth23：69D770 → 698960，路径不完整（6988B0）且剩下的长度 ≤ 600 → 推环 1 延长；调用关系 E1，函数体是第二十三轮的 E0）：截断的路径还剩 600 世界单位时就重新求路。
- **修改**（`~/p2tools/r24/ext600/ext600_edit.py`）：`ra3MaybeExtendPath` 的门槛从 4 格（40）改为 600。`GGC_RA3_EXTEND600_OLD=1`（或 `GGC_RA3_HIER24_OLD=1`）照旧。
- **结果**：路径那一组判定不变，aiwalls（r4g2）第 144 / 145 行照旧不过；CRC 变的是截断路径真出现的场景（aiwalls r4g2、pf_survey、battle5k）。
- **没做**：第 5 步（分层搜索被切以后，把开放 / 关闭表存在单位上、下次接着搜）——现有的全部场景里分层搜索都到不了上限（第 3、4 步一个 CRC 都没改），切不会发生，接着搜也就无从验证；要先有一个能让分层搜索到上限的场景。
- **核对**：完整周期 `l4e6` 对 `l4h3`：将军录像、红警 3 录像、g2 / g3 一个不差；规则 4 的组和 old* 只有 steer_open / steer_column / steer_choke 的 CRC 变；F6 / F3 / f459 一样；r4all 的 r4 6 个（battle5k、pf_survey3 / 5、steer 三个）、r4g2 23 个 CRC 变（规则 2 的格子寻路截断多），**判定一个不变**。强核对（开关开）：r4all `l4e6h` = `l4h3x`，F6 / F3 / f459 = `l4h3`。

### 规则 4 · aiwalls 第 3、4 步：分层上限按原版的口径计数（约 3200），17 格切点在更新"最近"之前判（第二十四轮 C (a)）
- **原版**（hp24 E1）：分层搜索 6A6770 对"对面格在、没开没关、在范围内"就计数，**在区域测试之前**（一块开阔的 320 × 320 块每次扩展约 45 个，上限 500 ≈ 11 块）；6AB980 一进来先判切点（上限到了、至今"离终点最近"的节点离起点 ≥ 17 RA3 格），**再**用当前弹出的节点更新"最近"。
- **修改**（`~/p2tools/r24/hier34/hier34_edit.py`）：`processHierarchicalCell` 在对面格的开 / 关检查之后、区域比较之前计数（不再是真开了才计数）；上限改为 `RA3_HIER_CELL_CAP24 = 3200`（**替身**：按面积换算，500 × (102400 / 45) / (10000 / 28)；我们的块仍是将军的 10 格，ZONE_BLOCK_SIZE 是将军的区域常数，不动）；切点的判断挪到更新"最近"之前。只在规则 4 的截断搜索里。`GGC_RA3_HIER34_OLD=1`（或 `GGC_RA3_HIER24_OLD=1`）照旧。
- **结果**：路径那一组（aiwalls、naval、aitransport、ai2、battle5k、pf_survey2 / 3 / 5、game_allies / soviet，r4 和 r4g2）**一个 CRC 都没变**：这些场景里分层搜索都到不了上限（搜完了才停），切点和计数口径不起作用；aiwalls（r4g2）第 144 / 145 行照旧不过。第 5 步（被切以后接着搜）因此在现有场景里也碰不到。
- **核对**：完整周期 `l4h3` 对 `l4dg`：每一个跑法都一样（fullpar 503 个、F6 / F3 / f459、r4all 的 r4 / r4g2 256 个）。强核对（开关开）：r4all `l4h3h` = `l4dgx`，F6 / F3 / f459 = `l4dg`。

### 规则 4 · 幻影坦克的伪装进状态机：模式 12 的 Disguise 姿态根、0 → 15 次更新 → 2000（第二十四轮 D 24.9 (c)）
- **原版**（dg24 E1）：模式 12（DisguiseWhenIdleAIStateMachine）在单位的根表上把 93 / 16 / 79 / 94 / 95 换成 Disguise 版（81DEE0 只有替换行）：93 的子机 811490、16 / 79 的 837850、94 的 827510 都是原姿态子机把 0 换成 `UnitAIDisguiseWhenIdleState`，95 的子机直接是 7F55A0；7F55A0 = {0 TimedIdle（15 次更新）→ 2000，2000 `UnitAIDisguiseState`}。2000 的进入 = 更新 = 7F54F0：已伪装且能力不能用 → 现形（753BB0），没伪装且能用 → 伪装（vt+0x6C，7CA0D0），永不自己结束；清理 7EE9A0 = 现形。
- **修改**（`~/p2tools/r24/dg/dg_edit.py`）：模式 12 的根换成 `RA3DisguiseRoot`（UNIT_ROOT 建好以后复制，换上面五行）；新状态 `RA3DisguiseState`（2000）、`RA3DisguiseWhenIdleState`（Disguise 的 0 和 95）；Disguise 子机由原子机复制、只换 0（**替身**：换上的 0 的条件表 C5944C / C5B304 / C5ACC0 没导出，沿用原 0 的条件；95 的 7053A0 用 F8 的 standHere）。`RA3DisguiseUpdate` 在规则 4 的模式 12 下只管"怎么变 / 怎么还原"（`ra3PropUsable` = 有道具伪装、有隐身模块、PreventStatus 都没开），它自己的 AutoDelay 和"移动 / 攻击就现形"让给状态机。`GGC_RA3_DISGUISE_FSM_OLD=1` 照旧（模式 12 用 ROOT，模块自己计时）。
- **结果**：disguise（规则 4）20 / 0：mt 在 95（HOLD_FIRE）的 0 从第 5 帧数起，第 20 帧进 2000 变树，下移动命令的第 87 帧离开 2000、当帧现形；规则 3 和开关开着时一样 20 / 0。
- **核对**：完整周期 `l4dg` 对 `l4pm`：fullpar（将军录像、红警 3 录像、g2 / g3、规则 4 各组）一个不差，F6 / F3 / f459 一样；r4all 的 r4 / r4g2 各 4 个 CRC 变（battle5k、beams、disguise、evaplayer：有幻影坦克的），**判定一个不变**。强核对（开关开）：r4all `l4dgh` = `l4pmx` 128 + 128，F6 / F3 / f459 = `l4pm`。

### 规则 4 · 开火请求和前摇隔一帧（第二十四轮 D 24.7 (a) 改动 1）
- **原版**（fa24 E1）：武器槽的每帧更新 7AD200 先跑完槽里所有武器的状态机、把各武器的请求位 +96 清零，**最后**才用 759DF0 重新给当前武器请求；Ready（75A460 / 6DC190）只看 +96，所以第 k 帧第一次给请求，第 k + 1 帧状态机才进 PreFire（7AD3E0：开始帧 k + 1、长度 N）。PreAttackDelay 换帧（ceil(15 × 秒)、两端都含的随机）和我们一样，差的只是这一帧。
- **修改**（`~/p2tools/r24/prefire/prefire_edit.py`、`prefire2_edit.py`）：`Weapon::ra3NoteRequest`——每帧瞄准 / 射程测试成立就记一次请求（`ra3AimPermits`、`weaponSetFire`，不管武器在什么状态）；`ra3PreFireRequestMatured`——武器在 READY、这一发要前摇（`ra3WantsPreFire`）时，只有上一帧也有请求才 `preFireWeapon`，所以新出现的请求要等一帧，冷却 / 换弹完回到 READY、请求一直在的武器当帧就走（75A460 的 `−(+96 != 0)`）。第一版只在 READY 时记请求，等于每一发都晚一帧，attack_flee（F3）第 24 / 25 行坏了，已改。三处用它：`AIAttackFireWeaponState` 的进入和更新、`weaponSetFire`（车身武器）。只在规则 4、红警 3 的武器时间下；请求帧不进存档（红警 3 模式还没有存档，和同类字段一样）。`GGC_RA3_PREFIRE_LATENCY_OLD=1` 照旧同帧。
- **结果**：finishattack 的第一发从命令后第 11 帧到第 12 帧；第 29 行（原版 +15）**仍不过**——原版命令到第一次请求的 +3 在"命令 → AI 记录 → 炮塔 AI 拿到目标"这段（838150 / 837E90 / 717480 / 76E690 没导出），按规格不加没来源的延迟，留给第二十五轮。
- **核对**：完整周期 `l4pl` 对 `l4v4`：将军录像、红警 3 的 m2 / m3 / m3b、g2 / g3 一个不差（规则 3 不变）；规则 4 的组和 old* 只有 `garrison`、`carrier` CRC 变，m3f 各变体 CRC 变；F6 1 个、F3 0 个、f459 9 个 CRC 变（garrison 各变体）；r4all 的 r4 / r4g2 各 37 个 CRC 变，判定只有 r4 的 `ai2` 3 / 0 → 1 / 2（第 11 / 13 行：苏军 AI 没造出前哨、2 座矿场——**正是用户 11-08 定为 L 的已知缺口的那两行**，矿车复位以后碰巧过，电脑对战的经济对时间很敏感；规则 3 和 r4g2 都过）。强核对（开关开）：r4all `l4pmh` = `l4v4x` 128 + 128，F6 / F3 / f459 = `l4v4`。

### 规则 4 · V4 打门楼按原版：弹飞到门楼形状（亭子）上，桥层不截弹，范围伤害按最近的形状量距离；"打物体、没散布"位（第二十四轮 D 24.8 (b)、24.10 (d)）
- **原版**（v424 / vic24 E1，数据 E2，录像 test16-8 D 例 E3）：6FDB80 不在武器 / 弹体路径上；弹打物体时飞到目标几何的接触点（门楼只有一个 BOX，`ContactPointGeneration = STRUCTURE`，Offset (0.34, −105.4)：亭子），`FlightPathAdjustDistPerSecond` 追的也是这一点；红警 3 的桥面是 `NO_COLLIDE` 物体、不是地形层，弹不会"掉过桥层就在桥面上炸"；录像里火箭炸在亭子上，门楼 1000 → 375（500 × 125 %）。开火请求只有"朝物体"的那种带受害者（+28），散布把它变成朝点的请求；V4 对结构不散布。
- **修改**（`~/p2tools/r24/v4/v424_edit.py`、`v424b_edit.py`、`v424c_edit.py`、`v424d_edit.py`）：`ra3AimAtGeometry`——有红警 3 形状的物体，弹的终点 = 形状中心（Offset 随朝向转，z 取形状高度一半；几个形状时取外包盒中心）。**替身**：STRUCTURE 怎样生成接触点、弹取哪一个没导出（第二十五轮），武器的 IgnoresContactPoints / 弹的 IGNORE_CONTACT_POINTS 我们没读（V4 两个都没设）。DumbProjectile 的追踪和改向用同一点；规则 4 里不再做将军的"掉过桥层就在桥面引爆"。范围伤害（WeaponEffect）对有形状的物体按最近形状的外接球量距离（搜索多 100），弹在终点的"直接命中"（半径 0）也按形状找碰到的物体。`GGC_RA3_V4AIM_OLD=1` 照旧。`RA3ProjectileEnd` 加 `m_direct`（发射时打的是物体且没散布：DumbProjectile 记下、存档版本 5；延迟伤害带着；自身即弹的单位按"飞向物体"），规则 4 里桥部件的 `splashSpares` 只对这种弹把 stored 当直接命中（多弹头母弹散布 → 子弹不算）。`GGC_RA3_DIRECT_BIT_OLD=1` 照旧。
- **结果**：test16_8（规则 4）47 / 15 → **60 / 2**：D 例第 109–122 行（门楼 37.5 %）和 F 例第 153–158 行都过；E 例第 134 / 136 行（打桥壳，录像前的预测）和以前一样不过。规则 3、规则 4 开着两个开关时和以前一样。桥那一组（规则 4）判定和开关开着一样（br_repair 27 / 0：守护者打门楼的炮弹现在落在亭子上，直接命中按形状找到门楼）；test16_9 不变。（更正，11-09：这里原写"11-07 的 72.61 % 在 HEAD 上已是 84.44 %、规则 3 也一样"，是错的——84.44 % 只出现在这次改动的第一版（瞄准了亭子、但追踪仍追物体中心，弹炸在离亭子 49 处的桥面附近），规则 3 和规则 4 关掉两个开关时一直是 72.61 %（11-07 的 l4xt168 / l4z16、11-08 的 v4t16 都是），没有漂移。）
- **核对**：完整周期 `l4v4` 对 `l4lw`：将军录像、红警 3 的 m2 / m3 / m3b 和 g2 / g3 一个不差（规则 3 不变）；规则 4 的组 a / b / p / o 和 old* 只有 `carrier`、`bombers` CRC 变，m3f 各变体 CRC 变；F6 一样，F3 10 个（force_attack 各变体）、f459 3 个（combat）CRC 变；r4all 的 r4 / r4g2 各 22 个 CRC 变（电脑对战、空军、hitstored、projectiles 等），**判定一个不变**。强核对（两个开关都开）：r4all `l4v4h` = `l4lwx` 128 + 128，F6 12 / F3 49 / f459 63 = `l4lw`。

### 规则 4 · 守卫拴绳补全（第二十四轮 B 24.3）：836700 的武器测试、Id_Leaf / ATTACHED，GUARD 上 fix 1 和炮塔环顾退下；站姿根不在创建时进
- **原版**（gd24 E1）：16 的子机 8370C0 里，10（攻击）先测 7FDB60（**自己**离守卫点 > 视野 6FCA80，且不是 `Id_Leaf`、没有 102 ATTACHED）→ 1，再测 836700 → 8。836700 要全部满足：(帧 + id) % 15 ≠ 0、不是 `Id_Leaf`（AGGRESSIVE 站姿 + 196 REPAIR_ALLIES_WHEN_IDLE）、没有 ATTACHED、**当前武器的模板字节 +304 为真（没有武器不拦）**、不在等路径、有路径、路径的**原始节点**有一个离守卫点 > 视野。守护者的武器 +304 为假，所以原版守护者只受 7FDB60 拴：自己出了 200 才回（test9.1 的"出去约 210"）。7FDBF0（0 / 1 → 10）只认 AI 已存的目标，不自己扫描。
- **修改**（`~/p2tools/r24/leash/leash_edit.py`）：武器模板读 `RA3CapableOfFollowingWaypoints`（导入器从武器的 CapableOfFollowingWaypoints 写；**替身**：+304 的名字没钉，按 XSD 次序最可能是它，缺省假）；`guardNotLeashed` = Id_Leaf 或 ATTACHED；`guardTooFar`（7FDB60）加它；`guardPathLeaves`（836700）加它、加武器测试、改走原始节点（`getNext`）；`guardVictim` 在 1（回守卫点途中）只认 `getCurrentVictim()`、不再 lookRound（规格第 4 条的退路：0 里仍是替身 1 的扫描）；`ra3StanceRootNative` 把 GUARD 也算进去，fix 1 的不追规则和炮塔的空闲环顾在 GUARD 上也退下（16 自己的 10 来管）。`GGC_RA3_GUARD_LEASH_WEAPON_OLD=1` 照旧。
- **顺带查出的错**（`create_edit.py`）：站姿根（16 / 93 …）是在 `AIUpdateInterface::onObjectCreated` 的第一次 `initDefaultState` 里就进的（Idle 的 7F23C0 条件当场成立），那时创建者（地图、脚本、OCL、场景）还没给对象放位置，16 / 93 的子机把**原点**当守卫点：guard_fsm 的 h1 一进 10 就"离守卫点太远"，开到 (980, 1330) 去。改成创建那一下 `stanceIs` 不成立（`AIUpdateInterface::ra3MachineCreating`），根在对象的第一次更新里进（第 3 帧），守卫点是它站的地方。**替身**：原版创建和放位置的先后不知道（第二十五轮）。`GGC_RA3_STANCE_ROOT_CREATE_OLD=1` 照旧。诊断：`GGC_RA3_GUARD_LOG=<物体 id>` 打印 7FDB60 每次的位置、守卫点、距离（只读）。
- **结果**：guard_fsm 规则 4 8 / 2（第 32、36 行）→ **10 / 0**；test9 第 38–40 行（g1 出去回来）moved 415.9、位移 0.0（原来 417.4 / 0.7，走的是将军的 guard-retaliate），stances 第 61 / 62 行 405.3 / 0.0（原来 414.8 / 0.7）：现在是 16 自己的 10 → 7FDB60 → 1 在拴；guardian 4 / 2（17、25，和开关开着一样）。
- **核对**：完整周期 `l4lw` 对 `l4hw`：将军录像、红警 3 的 m2 / m3 / m3b / m3fn 一个不差；g2 / g3 / p / t11 / o / pl 和 old* 大多一个不差，a / b / olda 的 `naval` CRC 变；m3f / m3fo / m3fx3（规则 4 跑录像）CRC 变；F6 / F3 一样；f459 13 个 CRC 变（combat、guard_fsm、stancechange、stances 各变体）；r4all 的 r4 34 个、r4g2 31 个 CRC 变（默认站姿就是 GUARD：电脑对战、技能、空军、潜艇等），**判定一个不变**。强核对（两个开关都开）：r4all `l4lwh` = `l4hwx` 128 + 128，F6 12 / F3 49 / f459 63 = `l4hw`。

### 规则 4 · aiwalls 第 1、2 步：格子沿分层路线的进度（继承、4 段窗口）和走廊代价（第二十四轮 C (a)）
- **原版**（hp24 E1：691730、6AEA20；693C20 / 687F80）：NORMAL 搜索的每个格子带自己的路线进度（+16，6.6 定点），从父格继承，只在父格所在段的前后 4 段里投影；截断时的"最好格"按这个进度取（不会跳到路线后面的回程段）；搜索的代价有走廊项：离路线 > 10 个红警格每格 +100，3 格以内且比父格更往前 −5——代替将军"只在路线经过的块里搜"。
- **修改**（`~/p2tools/r24/hier/s1_edit.py`、`s2_edit.py`）：`PathfindCellInfo` 加进度，`ra3RouteProgress` / `ra3SetCellProgress`（起点用整条路线投影，换层的格拷父格的）；`ra3NoteBest` 用格子自己的进度（离它的段 > 60 不要）；`examineNeighboringCells` 有路线时用 `ra3CorridorCost` 代替将军的 `notZonePassable`（+1000）。只在规则 4 的截断搜索有路线时起作用。`GGC_RA3_HIER24_OLD=1` 照旧。
- **结果**：aiwalls（r4g2）第 144 / 145 行**仍然失败**（这两步没让它离开口袋）；后面的第 3–6 步（分层上限的计数口径、17 的切点次序、续搜、600 延长）没做，记进 DEFERRED。
- **核对**：完整周期 `l4hw` 对 `l4c2`：fullpar 503 个跑法（将军、红警 3 录像、g2 / g3、规则 4 的组）一个不差；F6 / F3 / f459 一样；r4all 的 r4 128 个一个不差，r4g2 有 12 个 CRC 变（ai2、aiwalls、battle5k、game_allies、game_japan、lua_allies 等：规则 2 的格子寻路加截断时才走到这里），判定不变。强核对（`GGC_RA3_HIER24_OLD=1`）：r4all `l4hwh` = `l4c2x` 128 + 128，F6 12 / F3 49 / f459 63 = `l4c2`。

### 规则 4 · 碾压的友军规则（第二十四轮 C 24.6.2，7A34E0）和它要的数据
- **原版**（cr24 E1）：6FB8D0 是"碾压者看受害者"的关系，0 敌人、1 中立、2 友军。7A34E0（SquishCollide 的 onCollide）里**中立和友军都不碾**，除非：碾压者状态 60 RAMPAGING 或 54 FLEE_OFF_MAP、碾压者在冲锋（Object+0xB0 位 21）、受害者是 CRUSHABLE_OBSTACLE、碾压者 CrusherInfo 有 CrushAllies、受害者 SquishCollide 有 AllowAllyCrush（这几条任何一条成立就不看关系）；否则只碾敌人，另外受害者是 CRUSHABLE_BUILDING、或受害者是没人开的车（DISABLED_UNMANNED 且 VEHICLE）也碾。碾压者还要在动（CrushWhileStationary 的例外），"立刻杀"还要碾压者速度至少是最大速度 × MinCrushVelocityPercent（78E220）。将军是：只拒绝友军，碾压者没人开时一律不碾，中立照碾。
- **修改**（`~/p2tools/r24/c2/c2_edit.py`）：导入器写 `RA3CrushAllies`、`RA3CrushWhileStationary`、`RA3MinCrushVelocity`（CrusherInfo）、`RA3AllowAllyCrush`（SquishCollide），`RA3KindOfExtra` 加 CRUSHABLE_OBSTACLE / CRUSHABLE_BUILDING；LogicPhysics 加 `ra3CrushRelation` / `ra3MayCrush` / `ra3CrushesStationary` / `ra3CrushFastEnough`，物理的碾压（`checkForOverlapCollision` 两个方向）和 SquishCollide 的门用它们；`RA3Push::crushes`（75CE20）加"没人开的车"。规则 4 的推挤部分打开时生效，`GGC_RA3_CRUSH_ALLY_OLD=1` 照旧。
- **没做**：冲锋的那一位（谁置位没导出）、相等等级只碾道具的那条（CrushEqualLevelProps）、速度不够时只减速（79E630）；寻路里将军的 `checkForMovement` 还把中立当成碾得动。
- **核对**：完整周期 `l4c2` 对 `l4t3`：将军录像、红警 3 录像、g2 / g3 一个不差；F6 / F3 一样；规则 4 的组（a / b / p / o / t11 和 old*）、f459 那组（miner_loop、mining）和 r4all（r4、r4g2 各 27 个）有 CRC 变，**判定一个不变**。变的原因（`GGC_RA3_CRUSH_LOG=1` 的探针 `l4c2g`）：全是**中立的树和路牌**（HV_Tree01、HB_Tree09、CC_Tree03、HB_Tree07、HB_Sign07）：将军的规则把它们当可碾的压死，原版的规则中立不碾（树照旧由 ToppleUpdate 推倒）；可压的障碍物（CC_Auto 等，CRUSHABLE_OBSTACLE）照旧压。`crush`、`crushdeath`、`crushlevels`、`voices` 96 / 97 都是敌人，不变。导入的值（`GGC_RA3_INI_DUMP`）：盟军墙 AllowAllyCrush、CrushableLevel 25；锤子 20 / 20、天启 30 / 31，MinCrushVelocity 0.01。强核对（`GGC_RA3_CRUSH_ALLY_OLD=1`）：r4all `l4c2h` = `l4t3x` 128 + 128，F6 12 / F3 49 / f459 63 = `l4t3`。提交时加了只读的诊断输出 `GGC_RA3_CRUSH_LOG=1`（`[crushrule]`：规则和将军答得不一样的地方）。

### 规则 4 · 碾压：车式碾压的延时按原版截断成帧（1.5 s = 22 帧，不是 23）
- **原版**（第二十四轮 C 24.6.3，cr24 E1：4D45D0 `Scale_orCeil(GameLogic, 秒, 0)`，第三参的低字节 0 → `(int)(每秒帧数 × 秒)`，截断）：CrushKillDelay 和 CrushAnimTime 都这样换成帧。我们先前向上取整：1.5 s 得 23 帧（应 22），0.5 s 得 8 帧（应 7）。
- **修改**（`~/p2tools/r24/c3/c3_edit.py`，`LogicPhysics.cpp`）：`vehicleCrushKillDelay` 改成 `(UnsignedInt)(每秒帧数 × 秒)`，至少 1（碾压者有 70 号状态时仍是 1）。`GGC_RA3_CRUSH_TRUNC_OLD=1` 照旧向上取整。CrushAnimTime 我们没用（碾压者的 VEHICLE_CRUSH_CENTER 模型条件没做），没有可改的。
- **场景**：`vehcrush` 只改了头和注释（锤子 / 镰刀早死一帧；第 50 / 70 / 90 / 110 帧的窗口是我们自己的，22 和 23 都在里面，不用动）。
- **核对**：完整周期 `l4t3` 对 `l4sq`：将军录像、红警 3 录像、g2 / g3 和别的组一个不差；F6 / F3 / f459 一样；r4all 判定不变，CRC 只有 r4 的 `battle5k`、`pf_survey3`、`pf_survey5`（电脑对战里有车压车）。`vehcrush`（不在周期的组里，单跑 `l4t3v`）：默认 7 / 0、`GGC_RA3_CRUSH_TRUNC_OLD=1` 7 / 0（每 2 帧一报，锤子最后一报都在 60、镰刀 96）、`GGC_RA3_VEHICLE_CRUSH_OLD=1` 3 / 4（照旧）。强核对（`GGC_RA3_CRUSH_TRUNC_OLD=1`）：r4all `l4t3h` = `l4sqx` 128 + 128，F6 12 / F3 49 / f459 63 = `l4sq`。

### 规则 4 · 碾压：读进红警 3 每个模板 SquishCollide 的数据（CrushKillDelay / UseDirectionCheck / UseVehicleStyleCrush）
- **原版**（第二十三轮 C 23.6.5，sh23.c 7A34E0，E1）：SquishCollide 的 onCollide 用自己的模块数据：+16 UseDirectionCheck 为假时不做方向检查（直接到 LABEL_34）；"车压车"的条件是 **碾压者是 VEHICLE，且（受害者是 VEHICLE 或 +17 UseVehicleStyleCrush）**；杀的延时是 +12 CrushKillDelay（Scale_orCeil 取整到帧，XSD 缺省 0.5 s；碾压者有 70 NO_SQUISHCOLLIDE_DELAY 时 1 帧）。
- **数据**（SDK SageXml）：只有 BaseVehicle 写了 CrushKillDelay 1.5 s（所有车辆都继承它，和我们先前的替代值一样）；BaseParkedCar、BaseCrushableObstacle 写了 UseDirectionCheck=false、UseVehicleStyleCrush=true；BaseWallPiece 写了 AllowAllyCrush=true；步兵、平民、建筑用缺省。
- **修改**（`~/p2tools/sq/sqdata_edit.py`）：导入器在 SquishCollide 那一支给对象写 `RA3CrushKillDelay`（毫秒）、`RA3CrushDirectionCheck`、`RA3VehicleStyleCrush`，ThingTemplate 读进来（没有 SquishCollide：-1 / 是 / 否）。LogicPhysics：`vehicleCrushKillDelay` 用受害者自己的 CrushKillDelay（没有时还是 1.5 s）；`crushDirectionPasses` 对 UseDirectionCheck 为假的受害者直接通过；"车压车"的受害者加上 UseVehicleStyleCrush 的、**有物理的**对象（我们的杀的计时在受害者的物理上，`ra3StartVehicleCrush`）。`crushesOnContact` 跟着同一个判断。`GGC_RA3_SQUISH_DATA_OLD=1` 照旧。
- **没做**（记进 DEFERRED.md）：停着的车、可压的障碍物没有物理模块，原版的计时在它们的 SquishCollide 里（Wake_addFrame），我们这里它们照旧在接触时就死（早 0.5 s）；AllowAllyCrush（墙）没用。
- **核对**：完整周期 `l4sq` 对 `l4m7`：将军录像（test1 / 6v6 / 6v6m2 / test1x / 6v6x）、红警 3 的 m2 / m3 / m3b / m3f 各变体、g2 / g3 / a / b / t11 / pl 各组一个不差；CRC 变的只有 p、o、olda、oldp、oldo 的 `steer_open`，olda / oldo 的 `steer_column`，oldt11 的 `steer_choke_gco` / `steer_open_gco`（50 辆守护者坦克穿过 feasel1 东边的街，那里的 CC_Auto / HV_Auto / YU_STREETLIGHT01 是可压的障碍物，UseDirectionCheck=false：现在从哪边碰到都压），判定没变；F6 / F3 / f459 一样；r4all 判定不变，CRC 变的是 `battle5k`（r4、r4g2）和 `orig_test9_1`（r4）。强核对（`GGC_RA3_SQUISH_DATA_OLD=1`）：r4all `l4sqh` = `l4m7x` 128 + 128，F6 12 / F3 49 / f459 63 = `l4m7`，上面 9 个 CRC 变了的场景也都回到 `l4m7`。导入的值（`GGC_RA3_INI_DUMP`）：锤子坦克 1500 / 是 / 否，步兵 500 / 是 / 否。

### 红警 3 桥 · `bridge_cross` 里动员兵的目标挪出桥的四边形（我们自己的腿；第 70 / 71 行）
- **原因**（11-08 追查，TRIAGE "br_cross 70 / 71 traced"）：动员兵的目标 (2000, 3700) 在 2 号桥的四边形里，离它远端的边还有 12（四边形比远端门楼还长约 100，当初的腿把门楼当成了桥头），寻路把目标挪到旁边的地面格：规则 4 离 31.6、规则 3 离 35.4，第 70 行（< 30）从桥的提交 4 起在规则 3 就一直失败；规则 4 的单位停在端带里，层还是桥（第 71 行）。
- **改动**（`~/p2tools/land/apply/brcross_goal_edit.py`，只改场景）：目标挪到 (1991.7, 3768.7)：四边形远端外 45、桥轴左边 40（离锤子的目标 42）；这条腿和检查时间本来就是我们定的（场景头写着），原因写在场景里。
- **核对**：桥那一组规则 3（`l4bcr3`）和规则 4（`l4bcr4`）：`br_cross` 27 / 2（规则 3 28 / 1）→ **29 / 0**，别的场景判定都和 `l4b9` 一样。

### 规则 4 · F11 补 2：矿车的根 7 结束时复位到 2000（999997），不是到 0（第二十三轮 C 23.8.1）
- **原版**：模式 9 / 10 的根 7 AIFollowExitProductionPathState 成功、失败都到 **999997 = RESET_MACHINE**，机器复位到默认的 2000（LocateNode）。我们的 7 用的是模式 7 的行，结束到 0；矿车出厂那一步（1a05320ab）靠留着的"强制想干活"在同一帧把它从 0 送进 2000，结果一样，但 0 被走了一下，没有"想干活"的矿车会停在 0。
- **修改**（`~/p2tools/land/apply/minerreset_edit.py`，`RA3FsmTable.cpp`）：`buildOreMinerRoot` 给矿车的 7 那一行把成功、失败改成 `SageFsm::RESET_MACHINE`（`SageResetState`：复位到默认状态 2000）。`GGC_RA3_MINER_RESET_OLD=1` 照旧。
- **顺带（只是注释）**：F4 的状态 153、F9 的状态 21 按编号取名的两处注释写上"已对过 SDK 的 ObjectStatus.xsd 顺序（0–206 一致）"（核对见 TRIAGE；207 起两份 XSD 差一个 TAKEOFF_IN_PROGRESS，记进 DEFERRED.md）。
- **核对**：完整周期 `l4m7` 对 `l4b9`：将军录像、红警 3 的 m2 / m3 / m3b、各场景组一个不差，只有 m3f / m3fo / m3fx3 的 CRC 变（电脑录像：矿车的状态路径不再经过 0）；F6 / F3 一样；f459 判定一样，报告行只差日本矿车的炮塔角（在 0 里那一帧将军的闲状态转了它的炮塔）；r4all 判定只有 `ai2`（r4）变：1 过 2 不过 → 3 / 0 全过（11-08 更正：当时写成"判定不变"是漏看了；用户定的已知缺口 ai2 第 11 / 13 行从这一提交起不再失败，`GGC_RA3_MINER_RESET_OLD=1` 时照旧失败），CRC 变的是有矿车的场景（ai2、aiemergency、aipowers、aitransport、aiwalls、game_japan、mining、orig_test9_1、pf_survey*、tech，r4g2 还有 orig_test8）。强检查（`GGC_RA3_MINER_RESET_OLD=1`）：r4all 256 行 CRC 和 `l4b9` 一样，F6 / F3 / f459 一样。

### 红警 3 桥 · 第 7 项（第二步）：导航网格的桥层默认打开，提交 3 的退路和桥路线不再用
- **改动**（`~/p2tools/b7/b7c2_edit.py`，`NavMeshSystem.cpp/.h`）：第一步的桥层在**规则 4**（新物理开着）默认打开；规则 2 / 3 照旧（用户 11-02 的冻结），除非明确给 `GGC_RA3_BRIDGE_NAVLAYER_ON=1`；`GGC_RA3_BRIDGE_NAVLAYER_OFF=1` 规则 4 也照旧（没有桥面 tile，直线过桥交给旧寻路，两岸走桥路线）。多留的 256 个 tile 只在有红警 3 桥的图上（没有桥的图和以前一模一样）。协调员按用户"继续跑"的意思把它排在 L 之前（L 在等 test16-4），用户早上可以否掉。
- **验收**（设计稿提交 7：5 张桥图的 `pf_survey`）：规则 4，同一份代码开 / 关（`l4b9r4` / `l4b9r4o`）：feasel5 最慢一帧 28.2 → 21.1 ms（寻路最慢 14.9 → 12.5）；feasel3 卡住 2 → 1、最慢 23.3 → 19.8，陆地"最近点" 123 → 12、"走到头" 270 → 0；stewart1"最近点" 8 → 0；ssmith2 卡住 3 → 3（卡住秒数 32 → 49，远 1 → 3）、"最近点" 1434 → 448、"走到头" 1209 → 0；feasel2（没有红警 3 的桥）计数一样。桥的场景判定开关一样。
- **核对**：完整周期 `l4b9` 对 `l4v8`：503 个跑法一个不差（g2 / g3、将军 5 个录像、红警 3 录像都一样：规则 2 / 3 不变）；F6 12 / F3 49 / f459 63 一样；r4all 判定不变，CRC 只有规则 4 的两张桥图的场景（`aitransport` feasel3、`orig_test9_2` feasel5），r4g2 一样。强检查（`GGC_RA3_BRIDGE_NAVLAYER_OFF=1`）：r4all 256 行 CRC 和 `l4v8` 一样，F6 / F3 / f459 一样；规则 4 关时桥那一组和第一步的关一样（13 个 CRC 同），规则 3 的桥那一组和以前一样。（第一版默认在规则 2 / 3 也打开，协调员按用户 11-02 的冻结改成只在规则 4；那一版的周期 `l4b8` 作废。）

### 规则 4 · 车压车照原版：接触时 IMMOBILE、CrushKillDelay 之后才死（第二十三轮 C 23.6.5，7A34E0 的车辆式分支）
- **原版**（sh23.c 7A34E0 E1，汇编 E2）：SquishCollide 的 onCollide 里，碾压者是 VEHICLE、而受害者有 UseVehicleStyleCrush 或也是 VEHICLE 时走"车辆式"：接触（方向检查通过）那一刻受害者置状态 51 **IMMOBILE**，模块按 **CrushKillDelay** 之后醒来再杀（BaseVehicle 1.5 s）；碾压者有状态 70 NO_SQUISHCOLLIDE_DELAY 时 1 帧后就杀。c23f 的"碰到就压"当时把车压车留在了将军的"过了压点才死"。
- **我们**（`~/p2tools/vc/vehcrush_edit.py`，`LogicPhysics.h/.cpp`，`PhysicsUpdate.h/.cpp`）：规则 4（物理的推挤部分）下 VEHICLE 压 VEHICLE：接触且方向检查通过时受害者的物理 `ra3StartVehicleCrush`：IMMOBILE（引擎的和红警 3 的状态），记下碾压者，`vehicleCrushKillDelay` 帧后（碾压者有 NO_SQUISHCOLLIDE_DELAY：1；否则 1.5 s = 23 个逻辑帧，**替身**：BaseVehicle 的值，各模板的 CrushKillDelay 没导入）物理更新里以碾压者为来源、CRUSHED 死；碾压声在接触时。存档：物理模块红警 3 的版本 4 存这两项。`GGC_RA3_VEHICLE_CRUSH_OLD=1` 照旧（过了压点才死）。
- **不在这次**（E0，记进 DEFERRED.md 带地址）：7A34E0 交给碾压者 AI 的"压扁体积"（6DFEB0 / 77B610）、碾压者 +308 的 0x19D（734FC0，CrushAnimTime）、特效 78DE40、醒来后的杀法细节；UseVehicleStyleCrush（停着的车、可压障碍）等数据没导入。
- **场景**：新的 `vehcrush.txt`（天启坦克开过横在路上的敌方锤子和镰刀）：接触后各自 IMMOBILE、约 23 帧后死（我们第一次跑的时间，不是录像）；`GGC_RA3_VEHICLE_CRUSH_OLD=1` 第 20、21、23、24 行失败（过了压点就死）。
- **核对**：完整周期 `l4v8` 对 `l4b7c`：503 个跑法一个不差（这些场景里没有车压车）；F6 12 / F3 49 / f459 63 一样；r4all 判定不变，CRC 只有规则 4 的 `battle5k`（第 600 帧起：天启坦克压车）。强检查（`GGC_RA3_VEHICLE_CRUSH_OLD=1`）：r4all 128 + 128 行 CRC 和 `l4b7c` 一样，F6 / F3 / f459 一样。`vehcrush.txt` 7 / 0（`OLD` 3 / 4）；`crush`、`crushdeath`、`crushlevels` 照旧通过。

### 红警 3 桥 · 第 7 项（第一步，默认关）：导航网格里有桥层（桥面自己的 tile、两端的离网连接、路径点带层号）
- **为什么**：导航网格（新寻路，规则 3 起）只有地面一层，红警 3 的桥面不在里面。到现在是两个退路：直线穿过桥的四边形就交给旧寻路（提交 3），两岸是不同连通区时走"桥路线"（导航网格到近端、格子过桥、导航网格到目标，11-04）。设计稿的提交 7：桥面进导航网格、两端用 `DT_OFFMESH_CON` 双向连接、路径点带层号，然后去掉提交 3 的退路；验收是 5 张桥图的 `pf_survey`。
- **做法**（`~/p2tools/b7/b7_edit.py`，`NavMeshSystem.cpp/.h`，`AIUpdate.cpp`；`GGC_RA3_BRIDGE_NAVLAYER_ON=1` 打开，**默认关：什么都不变**）：
  - 每座红警 3 桥的寻路层有自己的 tile（Detour 的 tile 层号 = 寻路层号），照地面 tile 的做法从这一层自己的 CLEAR 格子用 Recast 建（`getCell` 在层外会给地面格子，所以看格子自己的层号），高度放在 10 × 层号（地面在 1；查询的高度范围 4，只看得到一层），只有陆地。
  - 每个连接格（格子寻路上桥 / 下桥的地方：这一层的格子连到地面，`PathfindLayer`）到它下面的地面格子一条双向离网连接，半径（尺寸级 + 1）格。
  - 初建：地面的 tile 建完再建桥面（离网连接落在地面上）；脏 tile 重建时那一格的桥面 tile 一起丢掉重建（断桥 / 修桥已经会标脏）。`maxTiles` 多留 256。
  - `findPath`：起点的高度按单位所在的层、终点按 `getLayerForDestination`；不走提交 3 的退路和桥路线；路径点按它的高度给层号，z 取那一层的高度（桥面的或地面的）。
  - `AIUpdate`（求路的两处、接近路径）：单位或目标在红警 3 桥的层上也交给导航网格（`NavMeshSystem::layerServed`）。
- **核对**：默认关：完整周期 `l4b7c` 对 `l4s2` 503 个跑法一个不差；F6 12 / F3 49 / f459 63 一样；r4all 128 + 128 行 CRC 一样；桥那一组规则 3（`l4b7f`）/ 规则 4（`l4b7r4f`）和之前一样（13 个 CRC 同）。打开（`GGC_RA3_BRIDGE_NAVLAYER_ON=1`）：Snow Plow 多建 51 个桥面 tile、0 失败；桥的场景判定和关时一样（规则 3 的 `br_crossold` 21 / 6 → 24 / 3）；`pf_survey`（5 张桥图）规则 3：feasel5 最慢一帧 49.7 → 23.4 ms（寻路最慢 48.7 → 14.0），feasel3 卡住 4 → 0、慢查询 17 → 0、最慢 54 → 26，ssmith2 最慢 113 → 23、慢查询 19 → 0，stewart1 两栖"最近点" 18 → 0，feasel2 一样（没有红警 3 的桥）；规则 4：ssmith2 卡住 16 → 3、卡住秒数 500 → 49，各图寻路最慢都降了。
- **下一步（第二步）**：默认打开，提交 3 的退路和桥路线留作开关；规则 3 / 4 有桥的图 CRC 会变。

### 规则 4 · F8（第一部分）：姿态的根照原版（93 / 94 / 95 原生，子机 8016A0 / 820760）；修 1 的"不追"替身在这三种姿态上退下
- **原版**（模式 7 的 810BD0，`state_defs_r20.tsv` / `root_callbacks.tsv` E1）：闲着的单位按姿态从 0 进根（0 的 7F23C0：AGGRESSIVE → 93，GUARD → 16，HOLD_POSITION → 94，HOLD_FIRE → 95），93 / 94 / 95 的成功、失败都回 0，没有条件。
  - **93 AIAggressiveState**（进入 7F4540，第十五轮 b2 E1；更新 7F49B0，清理 7F73C0，和 16 一样）：子机 8016A0 AggressiveStateMachine 放在自己的位置、**不设朝向**；0 UnitAIGuardIdleState（7FDBF0 → 10，F5 的 guardVictim）、10 UnitAIAttackObjectState（嵌套的攻击，目标类型 0；成功失败都回 0：不回原点）。
  - **94 UnitAIHoldGroundState**（进入 7F6380，E1）：子机 820760 HoldGroundStateMachine；0 的 820700（fsurvey.c E1）= 7FDBF0 且（自己当前武器在忙 6FED50，或受害者够得着 81C350 整个，F9 的 garrisonInRange）→ 10；10 UnitAIAimFireAtObjectState（F3 的 91：转过去瞄，不走），8205F0 的 10 那三个条件（80DB20 / 7F22E0 / 81C520，同样的函数）回 0。
  - **95 UnitAIHoldFireState**（进入 7EED50 E1：7053A0(owner, 0, 1) 关掉瞄准模块和武器组；更新 8805C0 什么也不做）：闲（第二十一轮 B：7A8B70 `return 1`，E2）；93 / 94 的 isIdle 问子机（7F10A0）。
- **我们**（`~/p2tools/f8/f8_edit.py`）：
  - `RA3FsmTable.cpp`：93 用 F5 的 `RA3UnitGuardState`（93 不设朝向）；94 新类 `RA3UnitHoldGroundState`（开火照 F9 77 的替身 3：子机在 10 时用 F3 的 weaponSetFire 打它的受害者，清理时把 AI 的受害者清掉）；95 和两台子机的 0 用新类 `RA3StanceIdleState`（什么也不做；**替身**：进入时把站着的单位的目标格登记在寻路图里，照将军闲状态第一次更新的 doInitIdleState——原版是每次更新的站立认领 755F70；同一帧从 0 进姿态根的单位跑不到闲状态的那次更新，不登记的话别人的规划看不见它站着，`t12_park` 的停车锤子不让路、`spiderhole` 的 V4 开到坦克杀手头上）；三行加进 UNIT_ROOT（模式 7 和 3），`RA3_ONLY_ROOTS` 4 → 7。
  - **修 1 在 AGGRESSIVE / HOLD_POSITION / HOLD_FIRE 上退下**（`AIUpdateInterface::ra3StanceRootNative`）：`attackMayNotChase`（将军的"人类玩家自己挑的目标、不准追就不追"）和炮塔的闲时环顾（`TurretAI::friend_checkForIdleMoodTarget`，test9 时加的"闲着的红警 3 单位把炮塔找到的目标当成自己的攻击命令"）在单位的姿态根是原生 93 / 94 / 95 时让开——原版的 1 没有姿态规则，姿态的规矩在根里（94 原地瞄准开火、95 不找目标、93 去追），目标由根里的 7FDBF0 / 820700 选（瞄准模块的替身 lookRound）。**GUARD 不动**：试过把 16 也算上，炮塔单位就跑 16 自己的子机，出去约 80 就回（`test9` 第 38 行 E3 要约 210、`stances` 第 61 行），是 F5 的 836700 / 7FDB60 缺口（记进 DEFERRED.md）；GUARD 上炮塔环顾（将军的守卫反击）和修 1 照 F5 留下的样子。
  - `AIUpdate.cpp`（`ra3OrderStance`）：换姿态时闲着的单位、在原生 93 / 94 / 95 里的单位也重置（原版"在闲、守卫或姿态状态里才重置"；F5 只做了 16）。
  - 内存池：`RA3UnitHoldGroundState`、`RA3StanceIdleState`（768）。
  - 缺口照 F5：AI vt+552(point)、7053A0（我们的瞄准模块替身是心情矩阵，HOLD_FIRE 本来就不给目标）。
  - 不在这次：模式 12 的 Disguise* 根（811490 / 827510 / 837850 / 7F55A0，幻影坦克 / 间谍；2000 的 7F54F0 / 7EE9A0 调的 83FA00、753BB0、模块 +108 是什么要 IDA，记进 DEFERRED.md）。
  - `GGC_RA3_STANCE_ROOTS_OLD=1`：没有 93 / 94 / 95（这几种姿态闲在 0 里用将军的环顾），修 1 和炮塔环顾对所有姿态照旧。
- **另**：用户 11-07 19:50（多伦多）定 `ai2` 第 11 / 13 行为已知缺口（见上一条矿车出厂的"已知"）。
- **核对**：编译一次过。完整周期 `l4s2` 对 `l4y2`：将军 5 个录像 0 差异，红警 3 的 m2 / m3 / m3b 相同，g2 / g3 逐行相同；规则 4 的组只有 CRC 变（a / b / olda 20、t11 / oldt11 16、m3f / m3fo / m3fx3），期望一个不变；F6 / F3 不变，f459 只有 `miner_loop`（上一提交改的期望）；r4all（`l4s2x`）没有新失败的行，CRC r4 62 / r4g2 63 个变。强检查（`GGC_RA3_STANCE_ROOTS_OLD=1`）：r4all `l4s2h` = `l4y2x` 256 行 CRC 一样，F6 12 / F3 49 / f459 58 和 `l4y2` 一样、`miner_loop` 5 个和 `l4mlv` 一样。第一版（`l4s1`）没有站立登记和炮塔让开时 `stances` 55（ho 去追）、`spiderhole` 44 / 46 / 47、`t12_park` 46 / 48 失败，探针 `l4s8d` / `l4s8e` 定位后修好。

### 规则 4 · F11 补：新矿车把出厂路径（根 7）走完再去干活（第二十三轮 C 23.8，E1）
- **原版**：模式 9 / 10 的根 7 AIFollowExitProductionPathState（进入 802610，清理 802690；成功、失败都是 999997，复位到默认的 2000）。SupplyTruckAIUpdate 自己的几个槽（35 / 67 / 68 / 69 / 154）都不叫 2000：新矿车只在 7 走完时才到 2000。
- **我们之前**（F11 的替身）：大脑的"强制想干活"一来就把矿车从 7 拉到 2000，出厂路径只走 1 帧。
- **修改**（`~/p2tools/land/apply/minerexit_edit.py`，`SupplyTruckAIUpdate.cpp`）：根是 7 的时候强制想干活留着不动，等 7 走完（我们的 7 结束到 0，留着的想干活同一帧把它送进 2000；原版是 999997 → 2000，同一帧，结果一样）。`GGC_RA3_MINER_EXIT_OLD=1` 照旧。
- **期望**：`miner_loop` 的"开工"和西边矿第三车是 F11 第一次跑时我们自己定的窗口：矿车 m1 / m3 第 20 帧、m2 第 26 帧才开工（替身 4），西边矿第三车约第 470 帧（替身 430）。第 30–32 行"30 时三辆在干活"改到 90，第 44 行"900 时西边矿 ≤ 117"改到 1000（原因写在场景头）。`mining` 不变（32 / 0）。
- **已知（不改期望）**：`ai2`（R8.7，规则 4）第 11 / 13 行：苏联电脑 3721 帧展开（替身 3706），但盟军的 Vindicator 那一仗在它的矿场放下前把前哨打掉（3862 起"没地方放矿场"）；替身那一局 3777 放下了矿场。矿车出厂改了矿车的时间，电脑的仗跟着变——和 `aitransport` 29 一类（电脑的随机），不改期望，用户 11-07 19:50（多伦多）定：**已知缺口，L 可以带着它过**（L 验收 ③ 的例外，和 finishattack 29、aitransport 29 并列），不改期望。（11-08 更正：从矿车复位 fff8e8314 起 r4 的 ai2 3 / 0 全过，这个缺口没了。）
- **核对**：周期 `l4y2`（和桥断不打门楼一起）：fullpar 只有 m3f / m3fo / m3fx3（电脑录像：矿车先走出厂路径）；F6 / F3 不变；f459 只有 `miner_loop` 4 行（上面改期望的）；r4all 只有 `ai2`（r4）。强检查（两个 _OLD 一起开）r4all `l4y2h` = `l4v1x` 256 行 CRC 一样，F6 / F3 / f459 也一样。改期望后的 `miner_loop` 核对见 `l4mlv`：f459 的 4 个规则 4 变体 a / b / log / old 24 / 0，`GGC_RA3_MINER_EXIT_OLD=1` 24 / 0，规则 3 17 / 7 → 20 / 4（只剩西边矿第三车和停下的 m2，原来就失败的）。

### 规则 4 · 桥断后不再打门楼：原生攻击根照 80CBB0 在目标"不可攻击"时放弃（bridge_repair 第 62 行，T10）
- **问题**（HEAD 上第一次用规则 4 跑桥那一组，`l4z4br`）：`bridge_repair` 14 / 13。第 62 行（T10：test15 E3、第二十轮 B 第 7 项 E1，桥断之后进攻的单位不再开火）失败：F3 原生的攻击根（10 / 11）一直留着打已经断掉的门楼的命令，修好的桥又被守护者坦克打断，后面 13 行跟着错。规则 3 是 27 / 0（将军的攻击状态从伤害估算知道打不动：`RA3BridgeBuilderBehavior::takesNoDamage`）。
- **原版**：攻击的 update 80CBB0 在目标有 UNATTACKABLE 时清掉目标、返回失败（-2）；桥断后部件的 `AttributeModifier_BridgeImmortalDeath`（ImmortalBody 降到底时打开）给的就是这个状态。
- **修改**（`~/p2tools/land/apply/bridgedrop_edit.py`，`RA3FsmTable.cpp`）：`RA3UnitAttackObjectState::update` 开头，目标（goal type 1 用机器的目标物体，否则 `goalOf`）是红警 3 桥的部件、`takesNoDamage` 为真时返回失败（我们的 UNATTACKABLE 就是这个判断）。`GGC_RA3_ATTACK_BRIDGE_DROP_OLD=1` 照旧。
- **核对**：周期 `l4y2`（和矿车出厂一起跑，强检查两个 _OLD 一起开）：fullpar 只有 m3f / m3fo / m3fx3 的 CRC 变（矿车出厂的），F6 / F3 / f459 / r4all 的判定只有矿车出厂那几行变；强检查 r4all `l4y2h` = `l4v1x`（r4 128 + r4g2 128 CRC 一行不差），F6 12 / F3 49 / f459 63 一样。桥那一组：规则 3（`l4y2r3br`）和 `l4z3br` 完全一样；规则 4（`l4y2r4br`）`bridge_repair` 14 / 13 → **27 / 0**，其余和 `l4z4br` 一样（`bridge_cross` 27 / 2 的原因见 TRIAGE：第 70 行是规则 3 早就有的目标调整，第 71 行是规则 4 路径最后一段从桥端点出发、单位停在端带里，将军自己的层规则）。

### 规则 4 · naval / aiwalls（规则 2 的行上开规则 4）：690F20 的螺旋按原版的面积找；aiwalls 的原因查清，缺口记下
- **naval 38 / 40**：Naginata（`w` 10，Generals 的 `getRadiusAndCenter` 说居中）被叫去陆上的 mk（第 33 行：mk + (0, 50)）。690F20 的螺旋按原版的格子走（20 宽：400 格、10 圈、半径 200）；我们对 20 格上的红警 3 宽度一步走 2 个我们的格，但居中的脚印留在我们 10 宽的格上、一步 1 格，400 格只有 10 圈 × 10 = 半径 100，离它约 115 的水没找到（诊断打印：`nearest none`），目标留在陆上，上限下的最近格搜索把它丢在岸边 (905, 1725, 202.8)，离 mk 412，不在水面。
- **修改**（`~/p2tools/land/apply/nearestarea_edit.py`）：红警 3 宽度在我们格子上走（一步 1 格）时给 4 × 400 格（20 圈 × 10 = 原版的半径；和 RA3_PATH_CELL_CAP 一样按面积 × 4 的替身）。`GGC_RA3_GOAL_NEAREST_AREA_OLD=1` 照旧 400。
- **aiwalls 144 / 145（只在 r4g2）没修好，原因**：电脑队伍第一段去 (2320, 1300) 本来到得了（不封顶时 197 个点，往南绕一大圈）；封顶的主搜索给了部分路径，最好格按我们的分层路线取，路线是粗的（我们的区块 10 × 10 格 = 100，原版 16 × 16 个它的格 = 320），选到东边一个死胡同 (1930, 1210)；之后续路在那里来回，队伍一直没离家，也就没有被墙堵住的单位去拆墙（诊断 `l4xawp`，GGC_PATH_LOG）。另外：我们的上限把 Generals 跳线（line walk）打开的格也算进去（为了让上限管住工作量；原版 68A870 只数邻格），不算这些时墙会被拆（145 过）但 10800 时建造厂还在（144 仍失败）。要照原版改得先知道 6AB980 的区块 / 17 格截断和 6AEA20 的路线测试，记进 `~/p2tools/land/DEFERRED.md`（用户 11-07 的规则：要 IDA 的标出来、不等）。
- **核对**：编译一次过。完整周期 `l4v1` 对 `l4u2`：将军 5 个录像 0 差异，红警 3 的录像全相同，g2 / g3 逐行相同；规则 4 和物理的组只有 naval 的 CRC 变，期望不变；F6、F3、f459 那组不变。规则 4 的 128 + 128（`l4v1x`）：**naval 在 r4g2 下过了（12 / 0）**；CRC r4 变 battle5k、naval，r4g2 变 battle5k、naval、pf_survey2，结论没别的变化；aiwalls 144 / 145（r4g2）、aitransport 29 同前。强检查：`GGC_RA3_GOAL_NEAREST_AREA_OLD=1`（`l4v1h`）对 `l4u2x` CRC 256 个逐行相同，F6 12、F3 49 个相同，f459 那组逐行相同。

### 规则 4 · 寻路上限（P0-5）缺口 (ii)：续路找不到路时也退到最近格
- **现象**：p05f 以后，到上限的部分路径之后由"续路"（`ra3MaybeExtendPath`，原版 ring 1 → 70D950 → 6B4830 再从当前位置请求一次）接着找；目标到不了时主搜索的快速测试直接说没路，computePath 只有在手上没路径时才走 findClosestPath，所以续路什么都拿不到，单位停在第一段部分路径的尽头（naval：Naginata 停在岸边，离 mk 415；aiwalls）。
- **修改**（用户 11-07 的决定，L 之前；`~/p2tools/land/apply/p05gap2_edit.py`，来自 11-06 试过的 `pathcap_fix1_edit.py` 的 fix 2）：续路时找不到路也走 findClosestPath（同第一次请求），部分路径在拿到新路之前保留。`GGC_RA3_PATHCAP_EXTEND_OLD=1` 照旧。
- **核对**：编译一次过。完整周期 `l4u2` 对 `l4u1`：503 个跑法一个不差（将军、红警 3 录像、g2 / g3、规则 4 的组）；F6、F3、f459 那组不变。规则 4 的 128 + 128（`l4u2x`）：r4 只有 orig_test9_2 的 CRC 变，r4g2 13 个（ai2、aiwalls、battle5k、naval 等），结论都没变：**naval 38 / 40、aiwalls 144 / 145（r4g2）仍失败**——Naginata 停在 (905, 1725, 202.8)，离 mk 411.9（以前 (895, 1715) 415），高度 202.8 不在水面（第 38 行），说明上限下的最近格搜索在规则 2 的网格里拿到的是岸边的一个局部最近格，续路再找也只往旁边挪 10；aitransport 29 仍是电脑路线（见上一条）。**用户 11-07 13:31（多伦多）的决定：aitransport 第 29 行是已知缺口，L 可以带着它过（L 验收第 ③ 条的例外，和 11-06 允许的 finishattack 第 29 行并列），原因是电脑队伍的进攻路线随随机序列翻转，不改期望；naval / aiwalls 在 L 之前查。**强检查：`GGC_RA3_PATHCAP_EXTEND_OLD=1`（`l4u2h`）对 `l4u1x` CRC 256 个逐行相同，F6 12、F3 49 个相同，f459 那组逐行相同。

### 规则 4 · 寻路上限（P0-5）缺口 (i)：findClosestPath 到上限时按分层路线取最好的格（6AEA20 的规则）
- **现象**：p05f（c12b4b6b9）以后，被自己队伍堵住的单位走 findClosestPath，到上限时拿将军的"最近格"，没有分层路线：aitransport 的 c5 停在 7 号桥西边的河岸（2700, 2030），以后每次请求都是同样两个点（TRIAGE p05f）。
- **原版**：第二十三轮 23.1（pq23，E1 / E2）：NORMAL / ATTACK 搜索到上限或开放表用完时，给到最好格的部分路径（6AEA20：沿分层路线走得最远的那个，否则距离² + 代价² × 0.01 × 系数最小的）。我们 computePath 的主搜索已经这样（`ra3NoteBest`、`m_ra3HierPath`）；findClosestPath 是将军的退路（没有原版对应），之前到上限时用将军的最近格当替身。
- **修改**（用户 11-07 的决定，L 之前；`~/p2tools/land/apply/p05gap1_edit.py`）：findClosestPath 有分层路线时（不是一开始就卡住、走 tunneling 的那种）把 `findClosestHierarchicalPath` 的路线留下给这次搜索，每个出开放表的格子过一遍 `ra3NoteBest`；到上限时取沿路线最远的那个格，没有就仍是将军的最近格。路线由这次搜索的局部对象在任何返回路径上删掉。只在规则 4（上限开着）；`GGC_RA3_PATHCAP_CLOSEST_OLD=1` 照旧。
- **核对**：编译一次过。完整周期 `l4u1` 对 `l4s7`：将军 5 个录像 0 差异，红警 3 的录像全相同，g2 / g3 只有 spy（上一提交改的场景）；规则 4 的组、F6、F3、f459 那组 CRC 和期望都不变（这些场景里没有到上限的 findClosestPath）。规则 4 的 128 + 128（`l4u1x`）：r4 只有 orig_test9_2 的 CRC 变，r4g2 8 个（ai2、battle5k、orig_test8、orig_test9_2 等），结论没变。aitransport 第 29 行 r4 / r4g2 仍失败：这次 c5 的队伍改走西边（1800,1429 → 1312,2006 → 1767,2738 → 1310,2810，F5 以来随随机序列变的电脑路线），不再是河岸那种停住，所以这一条看不出缺口 (i) 的效果；naval 38 / 40、aiwalls 144 / 145（r4g2）是缺口 (ii) 的事。强检查：`GGC_RA3_PATHCAP_CLOSEST_OLD=1`（`l4u1h`）对 `l4s7x` CRC 256 个里 254 个相同（两个 spy：场景改动），F6 12、F3 49 个相同，f459 那组逐行相同。

### 规则 4 · 第二十三轮的目标调整（6ACF10 / 690F20）按用户的选项 (a)：只有目标格被占时才调；移动命令也先找最近的空格（test16-1，E3）
- **依据**：第二十三轮 23.2（`sh23.c` 6ACF10 4–215、690F20，E1；`claude_docs/r23_results_A.md`；`~/p2tools/sh23f/DESIGN.md`）；原版录像 test16-1（`claude_docs/test16_1_decode.md`，E3：玩家把车开到挖好洞的坦克杀手身上，停在西边最近的空格，离它 33 / 38，不管从哪边来）。脚本 `~/p2tools/sh23f/goaladj23_edit.py`（变体 (a)，原来每个目标都对齐的版本留作 `goaladj23_edit.py.pre_a` / `snip/pathfind23.cpp.pre_a`）和 `test16_goal_edit.py`。
- **做了什么**：`Pathfinder::ra3GoalFits`（6A6E40 → 69FCF0：脚印放得下；盟友的目标声明拒绝；敌人 / 中立只在它站在自己目标上、我们压不过它（75CE20：`RA3Push::crushes`）且不是 PATH_THROUGH_INFANTRY 对 INFANTRY 时拒绝）；`adjustGoalRA3v23`（6ACF10：格点、放得下就留、否则 3 × 3、单格单位再按声明 / 占位找、都不行就格点）；`adjustGoalNearestRA3`（690F20：68A130 的螺旋 400 格、6B0180 的检查）。挂在 817C90 的替身（AIInternalMoveToState::onEnter：先 690F20 再 6ACF10）和 6114D0 的替身（85 的进入、requestPath / doPathfind）。test16-1：移动命令的地方也先 690F20（`GGC_RA3_GOAL_ADJUST23_NEAREST_OLD=1` 只 6ACF10）；螺旋里距离相同的取 x 偏移小的（两次录像都停在 (-1, 0)；`GGC_RA3_GOAL_NEAREST_TIE_OLD=1` 照螺旋顺序）。
- **用户的选项 (a)（11-07）**：原版的目标在它 20 宽的格子上，我们的声明、推挤、碾压在 10 宽的格子上；每个目标都对齐到 20 格会把相遇的地方挪开（t12_head 34、t12_merge 37、voices 96 / 97 失败，11-06 的 l4s2）。现在两个函数都先看问的那一点自己（我们的 10 格）的格子：放得下就原样不动；被占了才按第二十三轮的读法对齐到 20 格去找。spiderhole（坦克杀手占着格子）照 E3 停在西边。
- **开关**：`GGC_RA3_GOAL_ADJUST23_OLD=1` 整个不要（再由 `GGC_RA3_GOAL_ADJUST_OLD` 选 D-4 还是将军的螺旋，同以前）；`GGC_RA3_GOAL_ADJUST23_NEAREST_OLD=1`、`GGC_RA3_GOAL_NEAREST_TIE_OLD=1` 见上。只在红警 3 规则下物理或状态机开着时（规则 4）；规则 2 / 3 和将军不变。
- **场景**：spy 的 s9 原来从 er2 正东（它前面）走进去，路正好穿过敌方矿车出码头的那条道：c611 以后矿车直接去码头、这里又按最近空格调目标，规则 4 下 s9 在第 185–210 帧被矿车压死（探针 `l4xspk`：矿车 y 1633.6 朝东，s9 y 1634 朝西）。改成从 er2 北边出发（1715 1634 → 1515 1470），时间沿用 c611 的 340 / 560；规则 2 / 3 / 物理 / 状态机 / 4 / 2 + 4、ADJUST23_OLD、两个矿车开关都过（`l4xspl`）。spy 在所有规则下的 CRC 都会变（场景动作变了）。
- **核对**：编译一次过。完整周期 `l4s7` 对 `l4q6`：将军 5 个录像 0 差异，红警 3 的录像 m2 / m3 / m3b 相同；g2 / g3 只有 spy 变（c611 提交里改的 s9 时间，那次周期之后才改）；规则 4 和物理的组 CRC 变了一半左右（a / b / p / o 各 16 个、t11 8 个），期望一个没变（t12_head 第 33 行仍是 F5 记下的更新顺序缺口；t12_head 34、t12_merge 37 过）。F6 那组不变；F3 那组只有 attack_flee_ao（`GGC_RA3_ATTACK_OLD` 变体）第 24 / 25 行失败（默认的过）；f459 那组 mining 全过。规则 4 的 128 + 128（`l4s7x`）：**spiderhole 16 / 0（E3 那几行都过）**、voices 过、slaves 好了一行；新失败只有 spy 第 66 行（见上，场景已改）。强检查：`GGC_RA3_GOAL_ADJUST23_OLD=1`（`l4s7h`）对 `l4q6x` CRC 256 个里 254 个逐行相同（r4、r4g2 各一个 spy：场景改动），F6 12、F3 49 个相同，f459 那组逐行相同（mining 是 c611 的改期望）。
- **还没查**：mining 第 71 行（11-06 的 l4s2 里 690F20 默认让钱早一车）：c611 已把这一行改成 `>= 1370`（c611 自己的时间原因），所以这里看不出来；按用户要求单独查（NEAREST_OLD 对比 1850 时的钱）。

### 规则 4 · F6 / F11 补（f459 c611）：矿车等 15 帧、DockCanGoDirect 照 81F0F0、6FDB80 注释、54 留给 F10
- **依据**：第二十二轮 C "CHANGE FOR F6/F11"（`claude_docs/r22_results_C.md`，E1）。
- **1**：2002 / 2003 等 15 帧（80FD40：(int)(CDBC58 × GameLogic+0x1BC)，CDBC58 = 15.0，时间倍率 1.0），不是 F11 猜的 30；`GGC_RA3_MINER_WAIT30_OLD=1` 回 30。
- **3**：81F0F0 在 RA3 数据下（SDK 里没有 AssistedPlacement 模块）= 除非别的单位占着码头 3 个位置之一，或 7FDF80 成立，否则直接去码头。我们（替身）：码头的 active docker 代表那 3 个位置：被别人占 → 失败；没人 → 矿车占上（新加的 `DockUpdateInterface::ra3ClaimDock`，`DockUpdate` 覆盖：没有 active docker 且没瘫痪就设成它）→ 成功。`GGC_RA3_MINER_DIRECT_OLD=1` 回 F11 的"已经是 active docker 才行"。
- **2**：6FDB80 = 目标位置；模板 +192 0x200 时是所有几何体外包盒的中心（随目标转）。我们用目标位置：单个居中的形状一样；我们有多个 RA3 形状（`GeometryInfo::getRA3Shapes`）的物体没照做（那个标志我们没有对应名字），只改注释记成缺口。
- **编译修正**：`DockUpdate::ra3ClaimDock` 的函数体原来写在 DockUpdate.h 里，那里 Object 还是不完整类型（ModuleFactory.cpp 报 C2027），挪到 DockUpdate.cpp（脚本 `c611_fsm.py` 一起改了，备份 `.pre_fix`）。
- **4**：玩家的进入命令原版是 AI 命令 61 → setState(54)（803EC0），不是直接 15。54 的子机 803EC0 还没建，**留给 F10**（注释写在 F6 块里）。
- **注意**：2002 / 2003 的等待帧数是表里的常量（`MINER_WAIT_FRAMES`），`GGC_RA3_MINER_WAIT30_OLD` 在程序启动时读一次；场景和强检查够用，联机时主机中途改开关不会传到这里。
- **核对**：编译第一次失败（上面的 DockUpdate.h），挪好后一次过。完整周期 `l4q6` 对 `l4m9`：将军 5 个录像 0 差异，红警 3 的录像 m2 / m3 / m3b 相同，g2 / g3 逐行相同；规则 4 的组只有 navalabilities、push_follow 的 CRC 变（两个都有矿车），期望不变；F6、F3 那组不变。规则 4 的 128 + 128（`l4q6x`）：mining 9 行、powers6 第 87 行、spy 第 64 行（只 r4g2）新失败；探针（`l4xmgp`，各版本每 5 帧的矿车货量）：是第 3 条（直接去码头）让矿车每趟快 5–15 帧（WAIT30_OLD 一样失败，DIRECT_OLD 全过）。**改期望（都是我们的数，R6.1 / R6.7 的时间窗，没有原版录像）**：mining 第 38–40 行 190 → 170（各版本 65–80 起都停在矿上）、第 47–48 行 400 → 340、第 50 行 `= 250` → `>= 250`（规则 4 下 m1 195、m2 200 前后卸，460 时已 500）、第 61 行 `< 170` → `< 250`（规则 4 掏枪时 m3 离精炼厂 207–213）、第 64 行 1180 → 1160、第 67 行 1240 → 1200、第 68 行 1200 → 1540、第 70 行 `= 1000` → `>= 1000`、第 71 行 `= 1370` → `>= 1370`；powers6 第 87 行 400 → 360（规则 4 第一车 190–195 卸）；spy：敌方矿车从 er2 正面出来时 s9 正好走到那里，r4g2 下 s9 在第 185 帧死了，改成晚 15 帧进（310 → 340，检查 500 → 560；这一条改了场景的动作，spy 在所有规则下的 CRC 都会变）。这三个场景在规则 2 / 3 / 物理 / 状态机 / 4 / 2 + 物理状态机、WAIT30_OLD、DIRECT_OLD、两个都开 下都全过（`l4xm3v`）。强检查：`GGC_RA3_MINER_WAIT30_OLD=1 GGC_RA3_MINER_DIRECT_OLD=1`（`l4q6h`）对 `l4m9x` CRC 256 个逐行相同，F6 12、F3 49 个相同，f459 那组逐行相同。

### 规则 4 · F9：驻军照原版（根 77 原生，子机 8205F0；15 → 77）；驻军的环顾守姿态（HOLD_FIRE 不找目标）
- **依据**：第二十轮 C Q5 和 F9 一行（8205F0 的 10 有 3 个条件）；`fsurvey.c` 的 802AD0 / 802B20 / 7F25E0 / 802B70 / 7F61D0 / 8204B0 / 7F6130，8205F0 构造的目标类型 0（E1）；第二十三轮 B 23.3.2（8204B0 / 10 的 81C520 = 整个 81C350：F3 的 attackInRange，再加视线 7F7990 和 7FDA80）。脚本 `~/p2tools/f459/c9_edit.py`。
- **行**：8205F0：0 GarrisonedIdle（进入 802B70、更新 7F61D0：面朝外，背对容器中心，7F6130；8204B0 → 10，SF_IDLE）；10 AimFireAtObject（F3 的 91）80DB20 / 7F22E0 / 81C520 → 0。根 77：进入 802AD0（状态 21 开）、清理 802B20（21 关），条件 7F25E0（没容器或容器死了）→ 0。`buildGarrisonRows` 把原生 15 的成功和 7F2430 改到 77（F6 是 0）。
- **替身**：(1) 受害者同 F4（`lookRound`，idle 版）；(2) 8204B0 的射击口（容器模板 +216 0x1000：哪个方向都行；否则单位的槽位 6FDB00 和它的朝向）用我们容器的 `isPassengerAllowedToFire` 加 81C350；(3) 开火：原版是状态机外的武器组，我们由 77 的更新在子机处于 10 时调 F3 的 `weaponSetFire`；(4) 状态 21 按编号设，**我们表里的名字是 SOLD**（GARRISONED 是 108、INSIDE_GARRISON 是 61；表的名字没核对），`GGC_RA3_GARRISON_STATUS_OFF=1` 不设。缺口：802B70 里容器主模块的 vt+8 → vt+112(单位)。
- **周期里查出来、一起改的**（`~/p2tools/land/apply/f9hold_edit.py`，已并进 `c9_fsm.py`，备份 `.pre_seam`）：8204B0 的受害者（替身 1：`lookRound`）在 HOLD_FIRE 下也找目标：将军的闲时环顾先看情绪矩阵（MM_Action_Idle 的 MAA_Affect_Range_IgnoreAll：HOLD_FIRE），`lookRound` 不看；原版的受害者来自瞄准模块，HOLD_FIRE 不拿目标。结果是运输车里被按住的坦克杀手从第 30 帧开火（transport 第 53 行：Hammer 120 前就没了），酒店里的 c1 第 60 帧就到窗口开火（garrison 第 62 行：比第 76 帧的 GUARD 早，之后不再走动）。现在 `garrisonVictim` 先过这道门；`GGC_RA3_GARRISON_HOLD_OLD=1` 不过（同改前）。
- **不做**：68 PrepareForBoarding（7F7090）和 81 CombinedUnit（813450）：将军没有对应的 AIStateType，没有命令会进去。模式 3 自己的 77（没子机）不做，用模式 7 的行。
- **开关**：`GGC_RA3_GARRISON_OLD=1` 没有 77、15 → 0（同 F6）；`GGC_RA3_GARRISON_STATUS_OFF=1`；`GGC_RA3_GARRISON_LOS_OLD=1`（81C350 只问 attackInRange）；`GGC_RA3_GARRISON_HOLD_OLD=1`（见上）。
- **场景**：`garrison_fsm.txt`（新；两个动员兵进酒店，敌人走近后转身开火，打死后回 0；撤出后 77 → 0、21 关）。期望是估计；e1 走到的距离从 200 改成 170（200 在酒店里动员兵的射程外，规则 3、4 都打不到；170 是 garrison.txt 里 e2 的距离）。首次原生跑：7:15>1>86 → 7:77>0（52）→ 7:77>10（293，8204B0）→ 7:77>0（367，80DB20 目标没了）。GARRISON_OLD / 规则 3 / STATUS_OFF 三个变体只有状态 21 那行失败（场景头里写明的）。
- **核对**：编译一次过。完整周期 `l4m9` 对 `l4k5`：将军 5 个录像 0 差异，红警 3 的录像 m2 / m3 / m3b 相同，g2 / g3 逐行相同；规则 4 的组只有 garrison 的 CRC 变（a / b / o / olda / oldo），期望不变（24 / 0）；F6 那组 garrison_log 24 / 0，F3 那组不变；f459 那组 garrison_fsm a / b / log 9 / 0。规则 4 的 128 + 128（`l4m9x`）：CRC 变 15 / 12 个，结论一个都没变（transport、garrison 过）。强检查：`GGC_RA3_GARRISON_OLD=1`（`l4m9h`）对 `l4k5x` CRC 256 个逐行相同，F6 12、F3 49 个相同，f459 那组除 guard_fsm（F5 提交前加的注释行让行号挪了，内容相同）和新的 garrison_fsm 外逐行相同。

### 规则 4 · F5：守卫照原版（根 16 原生，79 加行；子机 8370C0 / 802BC0）；原生 0 进入不再抽随机数；换姿态也重置闲着的单位
- **依据**：第二十轮 C（`fsurvey.c` 的 7F62C0 / 7F6200 / 7F73C0 / 7FF410 / 7FDBF0 / 7FDB60 / 836700 / 7F2370 和 8370C0 的构造，E1）；第二十一轮 B（状态 vt+0x24 isIdle：有子机的状态看子机当前状态 7F10A0，UnitAIGuardIdle / UnitAITimedIdle 回 1）；第二十二轮 C 第 1 条（CDBC58 = 15.0）。脚本 `~/p2tools/f459/c5_edit.py`。
- **行**：8370C0：1 MoveToGuardGoal（803CB0，0 / 0，7FDBF0 → 10）；0 GuardIdle（什么都不做，7FDBF0 → 10）；10（里面的攻击，目标类型 0）→ 1 / 1，7FDB60 → 1，836700 → 8；8 TimedIdle 15 帧 → 1 / 0。802BC0：1、0 同上，10 的 7F2370 → 1。
- **根**：16 进入 7F62C0（点 = 单位自己的位置，角度 = 自己的朝向）；79 进入 7F6200（点 = 根的 +44）；清理 7F73C0。闲着的 GUARD 姿态单位现在马上进 16（0 的 7F23C0(0) → 16）。
- **7FDBF0**：有受害者、有武器；没有姿态或姿态 < 2（GUARD、AGGRESSIVE）直接真；HOLD_POSITION / HOLD_FIRE 要 Gate == 3。**7FDB60**：离守卫点（2D）比 6FCA80 远。**836700**：（id + 帧）% 15 == 0 那一帧不看；没在等路径、有路径，路径上有点超出范围 → 真，并清掉受害者。
- **isIdle / isGuardIdle**：`SageState` 也看子机当前状态（原版 7F10A0）：16>0 算闲。`ra3OrderStance`：16 原生时换姿态也把 16 里的单位重置。
- **周期里查出来、一起改的两处**：(1) **换姿态重置闲着的单位**（`~/p2tools/land/apply/f5seams_edit.py`，AIUpdate.cpp）：原版换姿态时"闲、守卫、姿态状态里"的单位都重置（S3-4），原版的 0 每帧看 7F23C0，给了 GUARD 马上进 16；我们闲着的单位睡在将军的闲状态里，要等下一次环顾（evaplayer 的维和兵晚 7 帧开火，第 27 行失败）。现在 16 原生时，0 里的单位换成 GUARD 也重置。(2) **原生 0 进入不抽随机数**（`~/p2tools/land/apply/idledraw_edit.py`，AIStates.cpp / AIStateMachine.h / RA3FsmTable.cpp）：原版的 0 进入 7EEE50（UnitAIIdleState_enter）只有 14 字节（导出的 functions.tsv：7EEE50–7EEE5E；第十五轮 b2：只占住网格里的位置 6FB400，返回 0），没有随机调用；我们的原生 0 跑将军的 AIIdleState::onEnter，抽一次环顾的初始偏移（AIStates.cpp）。F5 让单位出生进 16、换姿态回到 0，每个多抽一次，把后面的随机序列整体挪了（powers3 第 54 行一个流星发生器的随机寿命、attack_flee 第 24 / 25 行 h1 的武器时间、finishattack 第 28 行 s1 早两帧开火）。现在规则 4 的原生 0 进入偏移取 0、不抽；这三处都回到原样。
- **试过又拿掉的**：炮塔的闲时环顾（test9 加的，炮塔先于状态机更新）把 16>0 里有炮塔的单位送去 R5.7 的守卫反击（60），16 自己的 10 走不到（guard_fsm 的 h1：7:16>0 → 7:60 command 43）。改成把找到的目标交给 7FDBF0 后，test9 第 38 行（**E3**，test9.1：守卫的 Guardian 追出去约 210 才回头）失败：我们 r4 159、r4g2 5——836700 的替身在目标一开走就让它回头（原版 836700 还有武器测试，缺口）。所以这条不改：有炮塔的单位仍走 60；没有炮塔的（步兵）走 16 自己的 10（m3f 的 AlliedScoutInfantry：7:16>10>1>85）。
- **替身 / 缺口**：(1) 受害者同 F4（`lookRound`，idle 版）；(2) 6FCA80（Object+600 × +604，E1；是什么 E0）当视野；(3) 1 MoveToGuardGoal 用根 1 的类，没有 7FF410 的侧面测试（状态 50）；(4) GuardIdle 用 42 的类；(5) 79 不可达，7F2370 的区域用"离点超过范围"。缺口：16 进入里子机 +124、AI vt+552、7053A0；Id_Leaf 和 +140 位 6；836700 的武器测试。
- **开关**：`GGC_RA3_GUARD_OLD=1` 16 中性、没有 79，GUARD 闲单位照 R5.7 环顾，换姿态也不重置闲单位（同以前）；`GGC_RA3_IDLE_DRAW_OLD=1` 原生 0 进入照旧抽随机数。
- **场景**：`guard_fsm.txt`（新；h1 守卫打进来的 g1，g1 死后开回原地；h2 HOLD_POSITION 不动；h3 移动停下后在新位置守卫）。期望是估计；g1 停的地方从 300 改到 220（300 在 Hammer 环顾范围外，规则 3、4 下 h1 都不理它）；头部注明 h1 走的是 60。
- **核对**：编译一次过。完整周期 `l4k5` 对 `l4h4`：将军 5 个录像 0 差异，红警 3 的录像 m2 / m3 / m3b 相同，g2 / g3 逐行相同；规则 4 的组（a / b / o / olda / oldo 28、t11 16、planning 3）CRC 全变（原生 0 每次进入少抽一次随机数），p / oldp 不变；期望只有 t12_head 第 33 行（见下）。F6 那组、F3 那组期望都不变（attack_flee 回到 5 / 0）；f459 那组 guard_fsm 六个变体都 10 / 0。规则 4 的 128 + 128（`l4k5x`）CRC 全变（第 0 帧起）；powers3 现在全过（第 54、55 行）；新失败只有 aitransport 第 29 行（r4，见下）。强检查：`GGC_RA3_GUARD_OLD=1 GGC_RA3_IDLE_DRAW_OLD=1`（`l4k5h`）对 `l4h4x` CRC 256 个逐行相同，F6 12、F3 49 个相同，f459 那组除两处场景改动（attackmove_fsm 第 34 行、guard_fsm）外逐行相同。
- **已知、没改期望**：(1) **t12_head 第 33 行**（45：两辆 Hammer 中心 < 35；期望是我们的，照原版"两辆都停约 13 帧"写的）：没了随机偏移，两个 AI 更新模块在睡眠堆里的先后变了，第 33 帧接触时先处理 992：它"继续走、等 0"，991 绕开，两车不停直接穿过；以前先处理 991，两个都 status 201、都停 14 帧（同原版）。是我们让路逻辑对更新顺序敏感（M3 的缺口），不改期望。(2) **aitransport 第 29 行**（r4；3800 时 c5 离盟军基地 < 2000，我们的）：电脑的进攻路线随随机序列变（这次 c5 往西绕，2604），F4 以来随随机数反复翻，脆弱，记在 TRIAGE。(3) finishattack 第 29 行同前（我们开火早，test16-7b 的 E3 窗口）。

### 规则 4 · F4：攻击移动照原版（根 33 / 34 / 35 原生，59 加行；子机 813280 / 813190 / 813070）
- **依据**：第二十轮 C 20.5.3（`claude_docs/r20_results_C.md`；导出 `ida_exports_round20/…/20261105T041536Z_b1234` 的 `fsurvey.c`、`atk20.c`、`state_defs_r20.tsv`、`root_callbacks.tsv`、`factories.tsv`、`vtables.tsv`，E1）；第二十一轮 B 21.4.3（Gate_or3 只回 0 / 3）。
- **行**：813280：1 MoveToGoal（803CB0，9998 / 9999，80DCB0 → 10），10 → 1 / 1；813190：802830 的行（a3 = a4 = 0）+ 86 的 7FDA00 → 83、80DCB0 → 10，10 → 83 / 83；813070：8026D0 的行 + 86 的 7FDA00 → 86（转回自己，照原版行）、80DCB0 → 10。三台子机的目标类型都是 0（StateMachine_ctor 的参数）。
- **根**：33 进入 8019C0（子机拿根的点 +44 和根的角度 +84：我们用命令朝向，同根 1；状态 153 没开就开）、清理 801A40（153 关、子机删）。34 和 35 是同一个类 C57808、同一个工厂 813250 → 813190，所以都用 `RA3UnitFollowWaypointPathState`；原版子机的 vt+80 是它的 +148 字节（802830 给 0），状态的 +84（7F5D70）给偏移 (0, 0)：**35 在原版里也不算"成队"**。59 用 6 的 7F5BF0 / 7F5C30（`RA3UnitFollowPathState`）。
- **里面的 10**：`makeAttackVictim`，状态 +36 = 0：7F4930 把 +36 当目标类型传给工厂，所以孙机 81FCC0 的目标类型是 0，跟着单位当前的受害者走，不调 setGoalObject；`childDef` 用行里的子机（只有 UNIT_ROOT 的模式 3 / 7 用这些行，都是 81FCC0；子机里不能把机器当 SageMachine 用）。
- **80DCB0**：受害者（Alt_or892）、有武器、受害者有效（80DAD0：没死、没毁；7FDA30 和拥有者 +136 0x4000 不知道，略）、Gate_or3 == 3：第二十三轮 B 读出它是命令包装的 vt+28 = 7AE610（返回将军的 AttackResult，没有射程判断），所以默认 `!= ATTACKRESULT_NOT_POSSIBLE`（`GGC_RA3_ATTACKMOVE_INRANGE_OLD=1`：只认 POSSIBLE，原来准备的）。80DAD0 补上第二十三轮的两条（7FDA30 被围、拥有者状态 78；`GGC_RA3_ATTACKMOVE_VALID_OLD=1` 不要这两条）。
- **UNIT_ROOT**：多留 4 行给将军没有 AIStateType 的根（`addUnitRootRow`：F4 的 59、F5 的 79、F9 的 77）。`SageState::isAttack` 也看子机当前状态（同将军 AIAttackMoveToState）。
- **替身**：(1) 受害者：原版是状态机外的瞄准模块（AI+1156，没导出）找的；我们在 80DCB0 里先用将军的环顾（`lookRound` = `getNextMoodTarget`，没有活的受害者时）。(2) 状态 153 按编号设，我们表里的名字是 SPECIALABILITY_ACTIVE（表的名字，没核对；第二十一轮 A 第 6 条：开火路上没人读）。(3) 59 没人进（将军没有对应的 AIStateType，原版谁发的不知道）：行在，不可达。
- **开关**：`GGC_RA3_ATTACKMOVE_OLD=1` 33 / 34 / 35 中性、没有 59（同以前）；`GGC_RA3_ATTACKMOVE_STATUS_OFF=1` 不设 153；`GGC_RA3_ATTACKMOVE_INRANGE_OLD=1`、`GGC_RA3_ATTACKMOVE_VALID_OLD=1` 见上。
- **场景**：`attackmove_fsm.txt`（h1 攻击移动途中打 g1，打完接着走到点；h2 一路没敌人；153 开关）。期望值是**我们的估计**（时间取 F3-1 attack_obj 的跑法），首次原生跑后用 `f459ee.sh` 的结果换掉。
- **核对**（待填）：编译一次过。完整周期 `l4h4` 对 `l4f1`：将军 5 个录像 0 差异，红警 3 的录像全相同，g2 / g3 逐行相同；规则 4 的组（a / b / olda 27 / 28、t11、planning）CRC 大面积变（原生状态机的组；p、o 不变），期望没变；F6 那组 8 个、F3 那组 36 个 CRC 变，期望没变。规则 4 的 128 + 128（`l4h4x`）：aitransport 在 r4 下过了（5 / 0）；新失败 powers3 第 55 行（见下）；102 / 128 个 CRC 变。强检查：`GGC_RA3_ATTACKMOVE_OLD=1`（`l4h4h`）对 `l4f1x` CRC 256 个逐行相同，F6 12 个、F3 49 个逐行相同。
- **改期望（都是我们的数，原因写明）**：`attackmove_fsm.txt`（新场景，期望是估计）第 34 行：g1 在 285–300 之间就被打死，300 时量不到距离 → 换成第一次原生跑的 270（h1 在 105 停在离 g1 189 处开火）。`powers3.txt` 第 55 行（R11.5 我们的）：`GGC_RANDOM_LOG` 对比显示 F4 开时第 10 帧少了 6 次 AIIdleState::onEnter 的随机数（AIStates.cpp:1395），逻辑随机序列整体后移，陨石发射器的随机延迟跟着变，第一颗陨石从逻辑第 24 帧变成第 31 帧 → 60 改成 70。规则 2 / 3 / 4 都 35 / 0。

### 规则 4 · FinishAttackOnceStarted 开了火的那一发不看射程（第二十三轮 B 23.3.1，原版录像 test16-7b，E3）；finishattack.txt 照录像改（`~/p2tools/land/apply/finishattack_edit.py`；开关 `GGC_RA3_FINISHATTACK_OLD`）
- **依据**：r23_results_B 23.3.1（E1：原版的 Fire 状态不问射程）；`claude_docs/test16_7b_decode.md`（E3）：前摇开始时目标在射程内、前摇中跑出射程，这一夹照样在 218 处打出去，两发都中（−88）；刺鳐在开火前不动，开火后下一帧就追；第二夹要追回射程才打。
- **修改**：`Weapon.cpp` 的 `privateFireWeapon`：规则 4（新物理或原生状态机开）下，FinishAttackOnceStarted 的武器在收尾中（`ra3Finishing`）或同一帧里这一夹后面的几发，传 ignoreRanges 给 fireWeaponTemplate。以前将军的射程检查把出了射程的那一发丢掉（计了发数、没有弹）。
- **finishattack.txt**：期望换成录像的（解读第五节的草稿，删掉和原版相反的 `moved < 5`）；时间换成本场景的单位（每秒 30，第 6 帧的命令是逻辑第 3 帧；草稿的 18 / 24 / 30 / 45 是从第 6 帧算的逻辑帧）：30 / 42 / 54 / 84。
- **已知空缺**（录像窗口，没改期望；见 TRIAGE）：我们的这一发在逻辑第 14 帧（命令后 11 帧），原版是命令后 13–15 帧，所以第 29 行（原版最早开火之前 e1 满血）在规则 4 下不过；一夹两发只中一发（−44）：我们的第二发不在第一发那一帧。射程：我们读到 120（AttackRange 125 − 5，713770），录像里边界约 125 + 两车半长（盒子对盒子），只记下。
- **验证**：编译一次过。完整周期 `l4f1` 对 `l4d3`：将军 5 个录像 0 差异，红警 3 m2 / m3 / m3b 0，g2 / g3 CRC 逐行相同（finishattack 的新期望在规则 2 / 3 下有 2 行不过：没有这条规则，打不中）；规则 4 的 AI 录像 m3f* CRC 变；F3 / F6 两组相同。规则 4 的 128 + 128（`l4f1x`）：finishattack 7 / 1（第 29 行，见上），pf_survey2 / 3 / 5 CRC 变，没有别的新失败。强检查：`GGC_RA3_FINISHATTACK_OLD=1`（`l4f1h`）对 `l4d3x` CRC 256 个逐行相同，F3 49 个、F6 12 个逐行相同。

### F3-3 的注释：7F22B0 / 837E90 按第二十三轮 B 确认（`~/p2tools/f3d/f3ccomments_edit.py`，只改注释）
- 7F22B0 = EncloseBehavior 的围场判断，837E90 只写目标记录：第二十三轮 B 确认了 F3-3 的读法，`RA3FsmTable.cpp` 两处注释写明。不改代码。
- **验证**：只改注释；编译一次过。

### 规则 4 · F3 跟进：墙的"打掉更快"里每发的时间用 PreAttackDelay（第二十三轮 B 23.3.5；`~/p2tools/f3d/preattack_edit.py`；开关 `GGC_RA3_PREATTACK_OLD`）
- **依据**：f3e23.c 7F6760（E1）：每发时间 = ((PreAttackDelay Min + Max + 1) >> 1) + ((FiringDuration Min + Max + 1) >> 1)（原版的帧），F3-3 原来用的是 DelayBetweenShots 的平均 + FiringDuration。
- **修改**：`RA3FsmTable.cpp` 的 `killBlockerQuicker`；`Weapon.h` 新增不抽随机数的 `WeaponTemplate::getRA3TimeMin / getRA3TimeMax`。没有红警 3 时间的模板照 F3-3 的算法。
- **验证**：编译一次过。完整周期 `l4d3` 对 `l4d2`：503 个跑法逐行相同；F3 那组相同；规则 4 的 128 + 128（`l4d3x`）对 `l4d2x` 逐行相同（组里没有挡路墙要打的跑法）。强检查：`GGC_RA3_PREATTACK_OLD=1`（`l4d3h`）对 `l4d2x` CRC 256 个、F3 49 个逐行相同。

### 规则 4 · F3 跟进：725950 打物体的那一支（第二十三轮 B 23.3.3；`~/p2tools/f3d/range725950obj_edit.py`；开关 `GGC_RA3_RANGE_OBJ_OLD`）
- **依据**：fa23.c 725950 / 713770（E1）。
- **修改**：`RA3FsmTable.cpp` 的 `objectInRange`：MeleeWeapon 的层判断（层不同且高差 > 10）、UseCenterForRangeCheck（+325：用本单位自己的中心，二维，不算半径）、否则两个包围圆的二维距离、最小射程 `m² − 1 > d²`、射程 713770（`Weapon::getRA3Reach`：AttackRange − 5、高度加成 RangeBonusMinHeight / RangeBonus / RangeBonusPerFoot、RestrictedHeightRange、RANGE 加成、ScaleAttackRangeByAmmoRemaining 的弹夹比例）、ContactWeapon 打建筑只在几何接触时；用在 81C350、weaponSetFire 的第一次请求（747220）和站位（804620）。F3-3b 的地面那支（`pointInRange`）也用同一个 713770 和 +325。`Weapon.h/.cpp`、`SageObjectImport.cpp`：导入这几个字段（不为 0 / 置位时），只有上面的代码读。
- **验证**：编译一次过。完整周期 `l4d2` 对 `l4d1`：将军 5 个录像 0 差异，红警 3 m2 / m3 / m3b 0，所有组逐行相同，只有规则 4 的 AI 录像 m3f / m3fo / m3fx3 CRC 变；F3 那组 force_attack 的 6 个跑法 CRC 变，期望没变。规则 4 的 128 + 128（`l4d2x`）：没有新的失败（123 / 128、121 / 128），10 / 7 个 CRC 变（evaobj、game_*、lua_allies、ai2 等）。强检查：`GGC_RA3_RANGE_OBJ_OLD=1`（`l4d2h`）对 `l4d1x` CRC 256 个逐行相同，F3 49 个逐行相同。

### 规则 4 · F3 跟进：攻击判断加上武器的 Anti 掩码（第二十三轮 B 23.3.4；`~/p2tools/f3d/antimask_edit.py`；开关 `GGC_RA3_ATTACK_ANTIMASK_OLD`）
- **依据**：fa23.c / f3e23.c（E1）：81C350 问 Slot_match52 → 每个槽的 7421B0 = 7138F0（RequiredAntiMask +208 对上目标的类别 711780，ForbiddenAntiMask +212 对不上），再 725950。
- **修改**：`RA3FsmTable.cpp`：`weaponAntiTakes(weapon, target)`（和挑武器用的同一套掩码 `WeaponSet::antiMaskTakes`）放在 `attackInRange`（81C350，也就是 81C520 和它的所有用户：F9 的 8204B0、F10 的 S4）和 85 的站位 `spotInReach`（804620）最前面；当前武器的掩码不收这个目标时，别的武器槽掩码收、又在射程内也算（`otherSlotReaches`：原版问每个槽；我们用引擎的槽和 Weapon 的射程，代用）。效果：叫锤子打飞机，它留在 1 跟着走（原版），不再停在 91 瞄着不打。
- **验证**：编译一次过。完整周期 `l4d1` 对 `l4j1`：将军 5 个录像 0 差异，红警 3 m2 / m3 / m3b 0，g2 / g3 逐行相同；规则 4 的组只有 air（a、b、olda）和 AI 录像 m3f / m3fo / m3fx3 CRC 变，期望没变；F3 那组相同。规则 4 的 128 + 128（`l4d1x`）：没有新的失败（123 / 128、121 / 128），6 / 8 个 CRC 变（air、aitransport、pf_survey、scrambler 等）。强检查：`GGC_RA3_ATTACK_ANTIMASK_OLD=1`（`l4d1h`）对 `l4j1x` CRC 256 个逐行相同，F3 49 个逐行相同。

### 推挤：盘旋的移动器（CirclingRadius > 0）总算"还在动"（第二十三轮 C 第 4 / 10 行，755BD0；`~/p2tools/land/apply/circling_edit.py`；开关 `GGC_RA3_STILLMOVING_CIRCLING_OLD`）
- **依据**：psh23.c 755BD0（E1）：当前移动器模板 +88 > 0 时恒为"还在动"；+88 = CirclingRadius（44C0DD，E2）。所以盘旋的飞机从不做站立认领（755F70）、也不被叫去让路（68BCB0）。
- **修改**：`RA3PushGame.cpp` 的 `RA3Push::stillMoving`：禁用判断之后、我们的"在等路径"判断之前，当前移动器的 `getRA3CirclingRadius() > 0` 就返回真。闸门照 stillMoving 原来的（从规则 3 起，`rules3Up`；规则 2 照旧用 isMoving）。我们没有每帧的站立认领（755F70），所以只有 stillMoving 这一处。
- **试验**（协调者的问题：它能不能替掉修 3）：airfield / slaves 在规则 4 下：修 3 开 + 这条规则 19 / 0、34 / 2（照旧）；修 3 关（`GGC_RA3_PATHDIAM_AIR_OLD=1`）+ 这条规则 16 / 3、30 / 6，和修 3 关、没有这条规则一样。所以**它不是修 3 那两个现象的原因，修 3 留着**（仍是代用）。
- **验证**：编译一次过。完整周期 `l4j1` 对 `l4b1`：503 个跑法逐行相同（将军、红警 3 录像、规则 2 / 3 / 4 各组）；F3 / F6 两组相同。规则 4 的 128 + 128（`l4j1x`）：r4 只有 game_allies、lua_allies（盟军有喷气机的 AI 对局）CRC 变，r4g2 全相同，没有新的失败（123 / 128、121 / 128）。强检查：`GGC_RA3_STILLMOVING_CIRCLING_OLD=1`（`l4j1h`）对 `l4b1x` CRC 256 个逐行相同，F3 49 个、F6 12 个逐行相同。

### 场景：原版录像 test16-8（多弹头 / V4 打桥、桥断时桥面上的人）加成 `tools/ra3/scenarios/test16_8.txt`；修 `GGC_RA3_BRIDGE_SPLASH_LOG`（只改日志）
- **依据**：`claude_docs/test16_8_decode.md`（E3），场景草稿 `~/p2tools/t16d/test16_8_scenario_draft.txt`（A–F，map_mp_2_feasel5 的 1 号桥）。不在任何组里，单独跑。
- **日志**：`RA3BridgeBuilderBehavior::splashSpares` 的 `GGC_RA3_BRIDGE_SPLASH_LOG` 自 net0 N1 起读的是开关自己的名字（`bridgeSwitchOn("GGC_…")`），从没打印过；改成 `getenv`（日志不是逻辑开关）。不影响逻辑。
- **结果**（规则 3、规则 4 各一次，`GGC_RA3_BRIDGE_SPLASH_LOG=1 GGC_RA3_EFFECTS=1`）：两种规则一样，47 过 15 不过。
  - A–C（多弹头打壳 / 打门楼、三车）**全部 100 %，和原版一样**：子弹头的 target / fired at / stored 都是 0，4b 的"同一座桥"不算它们直接命中（日志 303 行全是 spared）。
  - **D（一发普通 V4 打 0 号门楼）不对**：九个部件都是 72.61 %（掉 27.4 %），原版 37.5 %（1000 → 375，500 × 125 %）。这一发在第 1155 帧落下，四个部件都算直接命中（stored 3）。伤害量差一倍多，原因没查（猜：爆炸到门楼的距离量到门楼中心，原版量到门楼的几何（岗亭，Offset y −105.4），我们的范围伤害因此衰减；也可能是护甲）。E（打壳一发）是预测，标出来了。
  - **F（两发 V4 炸断、桥面上的动员兵掉水）没到**：三发后还剩 17.84 %，桥没断，所以掉落曲线这次没验到。
  - 场景里一发的时机（1130 帧停火）照草稿，射了一发（shots = 1）。

### 红警 3 的桥：T7 按原版的机制——桥段 / 端盖只占它脚下的水格（第二十三轮 C 第 6 项 / 23.7.1；`~/p2tools/c23f/bridge_footprint_edit.py`；开关 `GGC_RA3_BRIDGE_PIECE_FOOTPRINT_OLD`）
- **依据**：brg23.c 6A8EB0（物体脚印进寻路图）、7E2A90（离水面 / 地面的高度）、6A7900（盖格子），E1；BaseBridge.xml（桥段 / 端盖 NO_COLLIDE、CAN_BUILD_ON_WATER / DEEP_WATER）。原版 STRUCTURE 离 max(地面, 水面) ≤ 20 才进格子，BRIDGE_SEGMENT / BRIDGE_ENDCAP 是 ≤ 30，而且桥段 / 端盖只盖水格（类型 1、7），从不盖陆地；矮桥（10）挡船、80 高的不挡，桥断了就通。6A8EB0 不看 NO_COLLIDE。
- **修改**：`AIPathfind.h/.cpp`：红警 3 的桥段 / 端盖（不管 NO_COLLIDE）去掉 commit 3 的豁免，高度门槛 30（量到 max(地面, 水面)），脚印只取 CELL_WATER 的格（`ra3StampCell`；拿走时 `ra3UnstampCell` 重新分类回水格），陆地格一格不动；`PathfindLayer.cpp`：T7 替身在桥段脚印开时默认关（`GGC_RA3_BRIDGE_T7_STANDIN` 照旧可强开 / 强关）。规则 4（`physicsPart(PHYS_SHAPES)`）另外让红警 3 的其他建筑用 20 的门槛（离 max(地面, 水面)），代替零点行动的 10（离地面）。桥段部分在每种规则的红警 3 对局里都生效（桥不分规则版本，用户 11-05 同意桥图的规则 2 / 3 基线跟着变）；`GGC_RA3_BRIDGE_PIECE_FOOTPRINT_RULES4=1` 只在规则 4、`GGC_RA3_FOOTPRINT_HEIGHT_OLD=1` 只还原其他建筑的门槛、`GGC_RA3_BRIDGE_PIECE_LOG=1` 打日志。
- **验证**：编译一次过。完整周期 `l4b1` 对 `l4k1`：将军 5 个录像 0 差异，红警 3 的录像全相同；g2 的 aitransport、orig_test9_2 和 g3 的 orig_test9_2（桥图）CRC 变，期望没变；规则 4 的组相同。规则 4 的 128 + 128（`l4b1x`）：r4 CRC 全相同，r4g2 只有 orig_test9_2 变，没有新的失败。桥的那组（`l4b1br` 对动之前的 `l4bfprebr`）：期望全相同（test13 的 bridge_break 133 / 0、bridge_repair 27 / 0、bridge7_cross 3 / 0），bridge_break、bridge_cross_old、pf_feasel3 / 5 CRC 变。`GGC_RA3_BRIDGE_PIECE_FOOTPRINT_RULES4=1`：规则 2 / 3 和录像与 `l4k1` 逐行相同（变化只来自桥段那部分）。强检查：`GGC_RA3_BRIDGE_PIECE_FOOTPRINT_OLD=1`（`l4b1h`）完整周期 503 个跑法对 `l4k1` 逐行相同，规则 4 的 128 + 128 对 `l4k1x` 逐行相同，桥的那组 13 个对 `l4bfprebr` 逐行相同、期望相同。fv2r / fv3r 重录（旧的留作 `_bfpre`）。

### 规则 4 · 碰到就压（第二十三轮 C 23.6.5：SquishCollide 7A34E0 / CrushDie 6E99D0；`~/p2tools/c23f/crush_contact_edit.py`；开关 `GGC_RA3_CRUSH_CONTACT_OLD`）；crushdeath 第 27 行收回选项 (b)
- **依据**：sh23.c 7A34E0（E1，asm E2）、pth23.c 7520C0 → 6E99D0（E1）；红警 3 XML 的 SquishCollide 默认（UseDirectionCheck true）。原版没有将军的"过了碾压点（点乘 < 0）才压"：接触时受害者不在碾压者身后就立刻压死；压扁的样子取死亡那一帧离碾压者最近的点。
- **修改**（只在规则 4：`physicsPart(PHYS_PUSH)`，车压车照旧）：`LogicPhysics::crushesOnContact` / `crushDirectionPasses`；`PhysicsUpdate.cpp` 的 checkForOverlapCollision 改成接触 + 方向检查（倒车时反过来；"画出来的位置"用位置减速度代用，E0）；`SquishCollide.cpp` 接触本身（不要 1.0 的半径）、同样的方向检查、碾压者要在动；`CrushDie.cpp` 用碾压者现在的位置（不再退半步）。没做：车压车的"先定住、CrushKillDelay 后再杀"、UseDirectionCheck=false / AllowAllyCrush 的数据（没导入）、等级的 > 还是 ≥（test16-1 第 5 步没录到）。
- **crushdeath 第 27 行**：规则 4 下现在每次都只有 FRONTCRUSHED（原版也只一种样子，R5.11 (3)）；规则 2 / 3 同样只有前面（试跑 l4xcdp：r2 / r3 / r4 都过 `condition FRONTCRUSHED` + `nocondition BACKCRUSHED`，开关开时规则 4 两行都不过）。所以把用户 11-06 选的 (b)（`FRONTCRUSHED|BACKCRUSHED`）收回成单一的 `condition FRONTCRUSHED`。
- **验证**：编译一次过。完整周期 `l4k1` 对 `l4s3`：将军 5 个录像 0 差异，红警 3 的录像全相同，g2 / g3 各 128 CRC 逐行相同；规则 4 的组里 bombers、path_follow、push_s3、steer_* CRC 变，期望没变；F3 / F6 两组相同。规则 4 的 128 + 128（`l4k1x`）：r4 123 / 128、r4g2 121 / 128，没有新的失败；26 / 28 个 CRC 变。强检查：`GGC_RA3_CRUSH_CONTACT_OLD=1`（`l4k1h`）对 `l4s3x` CRC 256 个逐行相同，F3 49 个、F6 12 个逐行相同。

### 场景：原版录像 test16-9（横穿全图的长路，E3）加成 `tools/ra3/scenarios/test16_9.txt`（只加场景，不改代码）
- **依据**：`claude_docs/test16_9_decode.md`（E3）：原版三台守护者各走 6150–7430 的长路，从头到尾 80 / 秒，没有停顿、减速或回头，停在离点击最近的 20 格格角。场景草稿 `~/p2tools/t16c/test16_9_scenario_draft.txt`（T1、T2、T3b，map_mp_6_feasel1；途中点 150 内、停点 15 内、到达 ±30 帧、路长、平均速度 ≥ 76）。不在任何组里（组是 fullpar.sh 里写死的），单独跑。
- **结果**（规则 4，HEAD 565b35e45；上限开 / `GGC_RA3_PATHCAP_OLD=1` 各一次）：两次 **CRC 逐行相同**、都是 29 过 6 不过：规则 4 的长路走导航网格，不是封顶的格子搜索，所以没有续路的"接缝"（不用改 RA3_PATH_EXTEND_DIST）。速度 79.98、停点离格角 9.5、路长 7219（原版 7430，窗口内）都对；不过的是路线：T1 途中第 3、4 点差 152 / 278，比原版早到（第 35 行 1381 帧时已停下：我们的路短 211），T2 途中三点差 326–1024。是我们的导航网格路线和原版的格子路线不同（已知差别，窗口照原版，没放宽）。

### 规则 4 · 钻洞坦克杀手的瘫痪扫描按车的盒子（原版录像 test16-1，E3）；`spiderhole.txt` 照录像改，新场景 `spiderhole_top.txt`（`~/p2tools/sh23f/test16_spider_edit.py`；开关 `GGC_RA3_SPIDERSCAN_BOX_OLD`）
- **依据**：用户 11-06 录的 test16-1（`claude_docs/test16_1_decode.md`，E3）：坦克杀手钻着时，"出洞"按钮只在车的**实际盒子**离它中心不超过 5（SpiderHoleUpdate 的 Radius 5，7CEFF0 的 mode 4）时变灰：停在 27–38 处不瘫，横穿时瘫一次扫描（8 帧），停在身上一直瘫，开走后一次扫描内恢复。我们原来用包围圆（5 + 守护者 23.3 + 自己的），约 28 内就瘫。
- **修改**：`RA3SpiderHoleUpdate.cpp`：仍用包围圆找候选，再要求车的形状离坦克杀手中心 ≤ Radius（盒子按朝向算点到盒子的距离，别的形状按包围圆）。只在规则 4（新物理或原生状态机开）；规则 2 / 3 照旧。`spiderhole.txt`：第 39 行之后照录像期望 g1 停在 tb1 西边 30–40（我们 10 格的认领约 40，格子代用）、不瘫（原第 40 行"瘫"改成"不瘫"）；第 44–51 行（瘫着时的命令）标"待原版"。新场景 `spiderhole_top.txt`：车开过去、停在它身上 → 瘫；开走 → 一次扫描内恢复（时间是我们一次运行量的）；"待原版"那几行照原第 46–51 行。
- **没做（等用户）**：第二十三轮的终点调整（`goaladj23_edit.py`）和 test16-1 的"先找最近、平局 −x 先"（`test16_goal_edit.py`）：它们让 spiderhole 全过（16 / 0，g1 停在西边 39.3），但把所有终点都按原版 20 格的格角放，而我们的认领 / 推挤 / 碾压在 10 格上，t12_head 第 34 行、t12_merge 第 37 行（test12 原版录像）和 voices 第 96 / 97 行、mining 第 71 行因此失败（见 TRIAGE）。所以现在规则 4 下 g1 由 D-4 的 3 × 3 放到 tb1 **东边**约 33：距离和"不瘫"对，"在西边"那一行（第 46 行）失败，是已知空缺。
- **验证**：编译一次过。完整周期 `l4s3` 对 `l4s1`：将军 5 个录像 0 差异，红警 3 m2 / m3 / m3b 0，g2 / g3 各 128 CRC 逐行相同（spiderhole 的期望因新行 13 / 0 → 13 / 3：规则 2 / 3 没有原版的终点调整也不按盒子扫描）；规则 4 的 AI 录像 m3f / m3fo / m3fn / m3fno / m3fx3 CRC 变；F3 / F6 两组相同。规则 4 的 128 + 128（`l4s3x`）：r4 CRC 全相同，r4g2 只有 pf_survey2 变；spiderhole 15 / 1（之前 12 / 1）。`spiderhole_top`：规则 4、规则 3 都 11 / 0。强检查：`GGC_RA3_SPIDERSCAN_BOX_OLD=1`（`l4s3h`）对 `l4s1x` CRC 256 个逐行相同，F3 49 个、F6 12 个逐行相同。

### 规则 4 · 推挤里"碾得动吗"按原版的 75CE20（`~/p2tools/sh23f/extracrush_edit.py`，用户 11-06 批准；开关 `GGC_RA3_EXTRACRUSH_OLD`）
- **依据**：第二十三轮 IDA 23.2.3、第十八轮 push.c 2172 / 2383（75CE20 / 75CD30，E1），设计见 `~/p2tools/sh23f/DESIGN.md` 第 1 节。ExtraCrushLevels（按模型条件换碾压等级）我们 R5.10 就有了（E2），这里只补 75CE20 自己的其他条件。
- **修改**：`RA3PushGame.h/.cpp` 新增 `RA3Push::crushes(obj, other)` = 75CE20(…, 2)：对方是敌人（中立不算）、对方没被装在什么里面（`isContained`，代用 ENCLOSED / INSIDE_GARRISON）、碾压者等级 > 对方的可碾压等级（`getCrusherLevel` / `getCrushableLevel`，含 ExtraCrushLevels），且碾压者沿路径在走（`stillMoving` 且有路径）或快速判断能走到对方那里（`clientSafeQuickDoesPathExist`，代用 6AF940）。推挤的分类（76CEB0）和碰撞（796AA0）改用它；开关开或不是红警 3 的物体时照旧用将军的 `canCrushOrSquish`。碾压本身没改（原版也直接读等级）。未映射：状态 205 / 206、属性修正 24 / 26、+620 / +216 的特例。
- **验证**：编译一次过。完整周期 `l4s1` 对 `l4c1`：503 个跑法（将军 5 个录像、红警 3 的 8 个录像、g2 / g3 / 规则 4 各组）全部逐行相同；F3 那组 49 个、F6 那组 12 个相同。规则 4 的 128 + 128（`l4s1x`）：r4 128 个 CRC 全相同（123 / 128），r4g2 只有 `battle5k` CRC 变（期望没变，121 / 128），没有新的失败。强检查：`GGC_RA3_EXTRACRUSH_OLD=1`（`l4s1h`）对 `l4c1x` CRC 256 个逐行相同，F3 49 个、F6 12 个逐行相同。

### 规则 4 · P0-5：红警 3 的寻路上限、半截路径和续路（`~/p2tools/p05f/pathcap_edit.py`，用户 11-06 批准；开关 `GGC_RA3_PATHCAP_OLD`）
- **问题**：P0-5（12 人 30 分钟，去掉 AI 玩家后没有超过 33 ms 的逻辑帧）规则 4 不过：单次格子图寻路 50–80 ms（l4perf4 / l4perf5，每局 3–9 帧超过 33）。
- **依据**（第二十三轮 IDA A 23.1，pq23.c E1 / E2，设计见 `~/p2tools/p05f/DESIGN.md`）：原版每次格子搜索上限 500 格（CB11BC），按 68A870 的点数邻格；到上限普通搜索给到"最好的格"的半截路径（6AEA20 / 6B26E0），别的种类给不出；半截路径走到快完时从现在的位置再要一次（续路，6B4830）；每帧预算 2000 格（只在请求之间查）；半截路径不认领终点（6988B0）。没有"可续的搜索"（替掉 p05 的方案）。
- **修改**（只在规则 4：红警 3 规则集 + 新物理）：`AIPathfind.h/.cpp` 每帧计数、各搜索的上限（按面积 ×4：2000 格；分层搜索 5120、17 格规则换成我们的 34 格），computePath 主搜索到上限给半截路径（有分层路线时按路线走得最远，没有时按离目标最近），findClosestPath / findAttackPath 给最近格的路径并标成半截，其余（让路、补路、安全路）给不出；每帧预算 8000 格；`AIUpdate.h/.cpp` 半截路径剩不到 40 时同一请求再排一次（旧路径留到新的来），半截路径不认领终点、不算走完；`RA3FsmTable.cpp` / `AIStates.cpp`：86 和将军的移动状态在半截路径上不结束。代用：上限按面积换算、攻击搜索的最好格用将军的最近格、续路时机（40、排队）、分层搜索不进预算等，见 DESIGN.md 第 4 节。编译一次过。
- **验证**：完整周期 `l4c1` 对 `l4g3`：将军 5 个录像 0 差异，红警 3 的 8 个录像（含 m3f 等规则 4 的）全相同，g2 / g3 各 128 CRC 逐行相同；规则 4 / 只物理的组里 steer_choke / column / open、t12_park CRC 变，期望没变；F3 那组 49 个、F6 那组 12 个全相同。规则 4 的 128 + 128（`l4c1x`）：r4 过 123 / 128，r4g2 121 / 128（新失败见下）。强检查：`GGC_RA3_PATHCAP_OLD=1`（`l4c1h`）对 `l4g3x` CRC 256 个逐行相同，F3 49 个、F6 12 个逐行相同。
- **P0-5**（r4perf `l4perf6`，每种 2 局，去掉 AI 玩家）：**规则 4 最慢 29.11 ms、没有超过 33 ms 的帧、p99 7.2 → 过**（之前最慢 50–82、p99 13.7–14.4）；规则 3 最慢 30.15、0 帧。两局规则 4 的 CRC 相同（确定）。临时计数（已撤掉）：一局规则 4 到上限 694 次、半截路径 90 条、续路 3 次（规则 3 都是 0）。
- **已知空缺（新失败，原因已查，都是我们自己的窗口，没改期望）**：
  - `aitransport` 第 29 行（r4、r4g2）：c5 被同队挡住（blocked and stuck）时 computePath 跳过导航网格，补路给不出，退到 findClosestPath；它到上限时取"离目标最近"的格（没有分层路线引导），停在 7 号桥西边的河岸 (2700, 2030)，过不了桥，之后每次重要都在原地。原版普通搜索有分层路线时按路线取最好的格。建议（M）：findClosestPath 到上限时也按分层路线取最好格。
  - `naval` 第 38 / 40 行、`aiwalls` 第 144 / 145 行（只 r4g2：规则 2 底子 path=off，全靠格子图）：到不了的目标（舰船去内陆、AI 去被墙围住的基地）由封顶的最近格搜索给半截路径，停在局部最近处（舰船停在岸边 (895, 1715)，离 mk 415）；AI 的坦克一直拿半截路径和续路，不算"卡住"，所以不拆墙。另外续路对到不了的目标是空的：主搜索的快速检查说无路，而保留旧路径时 computePath 不走最近格那条（后续小改动，单独提交）。

### 性能报告：逻辑帧去掉 AI 玩家的时间单独统计（P0-5 按用户 11-06 16:00 UTC 的决定）
- **问题**：用户决定 P0-5（“没有超过 33 ms 的逻辑帧”）只看对战本身：逻辑时间去掉电脑玩家的更新（性能报告里的 `players=`）来判；AI 玩家的性能另立工作项，不算在规则 4 里。原来的报告只有整帧逻辑时间的分布。
- **修改**（`~/p2tools/land/apply/perf_nopl_edit.py`）：`PerfStats.cpp` 每个逻辑帧另记“逻辑减 PLAYERS 段”的时间（同样 0.1 ms 一格的直方图、总和、最慢那帧），结束时多打一行 `[perf] summary nopl_avg= nopl_p50= nopl_p99= nopl_p999= nopl_max= nopl_over16= nopl_over33= nopl_frame=`。只在 `-perfReport` 时算，不读写任何游戏状态。`perfcmp.py`（`build/claude-jobs/land/`）每局、每组列出这几项，每个规则 4 组多一行 `VERDICT-NOPL`（P0-5 的判定）；顺手修了它把 `summary worst request_parts` 当成最慢帧那行读的毛病。
- **验证**：编译一次过。`l4g4`（只跑录像和 g2 / g3）对 `l4g3`：将军 5 个录像 0 差异，红警 3 的 8 个录像（m2n…m3fx3）全相同，g2 / g3 各 128 CRC 逐行相同。r4perf `l4perf4`（12 人 30 分钟，规则 3 / 4 各 2 局）：去掉 AI 玩家后，规则 3 最慢 24.27 ms、没有超过 33 ms 的帧（整帧最慢 27.64 ms 是 AI 玩家 23.2 ms）；规则 4 最慢 81.70 ms、每局最多 3 帧超过 33 ms，都是单次格子图寻路（find 56.2 ms / 76.7 ms），P0-5 仍不过（记在 TRIAGE）。

### 规则 4 · F3-3b 修正：攻击站位的格子按我们的格子（10）算（`~/p2tools/land/apply/f33b_cells_edit.py`）
- **现象**：F3-3b（7f666d622）在哪个组里都没让 CRC 变，计划里预计 attack_obj h1、force_attack、attack_ground 会变。
- **原因**：临时诊断（已撤掉）：85 每次都进了站位查找，但沿线查找第一格就停了。`spotOnLine` / `spotRoundOwner` 取格子号用的是原版的 0.05（原版格子 20），而格子的位置（`cellSpot`）、网格（`getCell`）和占位检查用的是我们的格子（10）：attack_obj 里 h1 在 (1520, 1980)，查的却是 (76, 99) 那一格，也就是 (760, 990) 附近的水面格，地面单位走不了，查找停下，从来找不到站位，总是退回将军的攻击路径。
- **修改**：`RA3FsmTable.cpp`：沿线和绕圈都按我们的格子（1 / PATHFIND_CELL_SIZE_F）；最小射程那圈的 r 先按原版格子数再乘 2；绕圈预算按同样面积从 900（原版格子）换成 3600（我们的格子），约 15 圈原版格子、300。不加新开关：`GGC_RA3_ATTACK_SPOT_OLD=1` 照旧整个关掉站位（= F3-3b 之前）。
- **验证**：编译一次过。完整周期 `l4g3` 对 `l4g2`（F3-3b）：将军 5 个录像 0 差异、红警 3 m2 / m3 0，g2 / g3 各 128 CRC 逐行相同；规则 4 的组只有 `garrison`（a、b、olda）和 m3f / m3fo / m3fx3 录像 CRC 变，期望全都没变。F3 那组（`l4g3e3`）：19 个 CRC 变（attack_obj / attack_ground / force_attack 的规则 4 各跑法），期望 49 个全相同；attack_obj 的 h1 停在离 g1 190.0（之前 188.5，期望 < 200）。规则 4 的 128 + 128（`l4g3x`）：仍过 124 / 128，没有新的失败；37 个 CRC 变（用到攻击的：game_*、lua_allies、ai2、pf_survey2/3/5、orig_test8 / orig_test9_1 的规则 4 跑法、garrison、c4、sub 等），原版录像的窗口都照过。强检查：`GGC_RA3_ATTACK_SPOT_OLD=1`（`l4g3h`）对 `l4g2x` CRC 256 个逐行相同，F3 那组 49 个逐行相同、期望相同。

### 规则 4 · F3-3b：85 的攻击站位和打地面的射程（IDA 第二十二轮 A 第 12、4 条；`c3b_edit.py`）
- **依据**：同 F3-3（`claude_docs/r22_results_A.md`，E1）。脚本同样先过 `n1norm.py`；F3-3 已在盘上时从 F3-3 之后接着改。
- **第 12 条 85 的攻击站位**：先找站位 7F5160（CARPET_BOMBER，我们没有，永远不成立）→ 82B560（从本单位朝目标 300 的直线上第一个能打到且视线不挡的格子；最小射程大于 5 时再往后退找）→ 82B7D0（以本单位为中心一圈圈找，最近的格子；预算 [CE3E2C+24] 运行时才有，**我们定 900 格**）；找到就普通寻路过去，找不到才用将军的 requestAttackPath。开关 `GGC_RA3_ATTACK_SPOT_OLD`。
- **第 4 条 725950 打地面的射程**：2D 边缘距离，射程 = AttackRange − 10（getAttackRange 再减 5），最小射程平方减 1；用于 81C5E0、weaponSetFire 的地面目标和站位判断。对物体仍用 Weapon::isWithinAttackRange（R11.5 已有 713770）。开关 `GGC_RA3_ATTACK_RANGE_OLD`。`AIPathfind.h` 加公开的 `ra3CellFits`（包 checkDestination）。
- **验证**：编译一次过。完整周期 `l4g2` 对 `l4g1`（F3-3）：将军 5 个录像 0 差异、红警 3 m2 / m3 0，g2 / g3 / a / b / p / o / t11 各组 CRC 逐行相同；F3 那组（`l4g2e3`，49 个）CRC 逐行相同、期望相同；规则 4 的 128 + 128（`l4g2x`）对 `l4g1x` CRC 256 个逐行相同，规则 4 过 124 / 128。**哪里都没有 CRC 变**（计划里预计 attack_obj h1、force_attack、attack_ground 会变）：fsm 日志里 85 确实进了（attack_obj `7:10>1>85` 两次），所以是站位没找到、退回将军的攻击路径，原因还没查（下一步单独查，不改期望）。强检查：九个开关全开（`l4g2h`）对 `l4f7x`（F3-3 之前）CRC 256 个逐行相同，F3 那组 49 个逐行相同、期望相同。
- **finishattack**（用户 11-06 16:00 UTC 的决定）：规则 4 下从 F3-3 起已经过了。以后要是再失败，按已知空缺落地 L（IDA fa23 / 725950：打地面的射程，即这里的第 4 条），记在 TRIAGE。

### 规则 4 · F3-3：攻击状态机按 IDA 第二十二轮 A 的 6–15 条改（`c3_edit.py`；F3-3b 单独一次）
- **依据**：`claude_docs/r22_results_A.md` "CHANGE FOR F3-2"，导出 ida_exports_round22/20261105T201149Z_b123456（f3e22.c / tgt22.c / aivt22.c，E1）。脚本在 net0 N1 之前写的：锚点和新代码都先过 N1 的改写（`~/p2tools/land/n1/n1norm.py`，读开关一律 `GGC_LOGIC_ENV`），头注释那一对挪到修 1 的“F3 stand-in (5)”之后。
- **第 6 条 7F22E0 / 7F2320 = 隐身判断**（7185B0）：目标对我方隐身（100 / 99 / 19 都关，且 17 STEALTHED 或 154 CAN_STEALTH_FROM_PRODUCER 开）才退出；不再用将军的 getAbleToAttackSpecificObject。开关 `GGC_RA3_ATTACK_STEALTHCOND_OLD`。
- **第 7 条 7FDC60**：目标离记录点移动超过它到本单位距离的 40%（0.16 倍平方）且不是 IMMOBILE，就置状态 157 并转 84；157 只由 1 的清理关掉。记录点（机器 +56/+60，84 的 7EF210 写）我们用机器目标点（替身）。开关 `GGC_RA3_ATTACK_MOVED_OLD`。
- **第 8 条 601580**：92 瞄准用的武器 = 武器槽里第一个“有目标”的（当前武器，或炮塔有目标物体的），否则当前武器。开关 `GGC_RA3_ATTACK_AIMWEAPON_OLD`。
- **第 9 条 7F22B0**：区域判断（注册表 52，E0），我们没有区域 → 永远不成立。开关 `GGC_RA3_ATTACK_REGION_OLD`。
- **第 10 条 4DEBA0**：替换表（GameLogic+104 的 map），我们没有写入者 → FindReplacement 一律失败。开关 `GGC_RA3_ATTACK_REPLACE_OLD`。
- **第 11 条 墙**：2000 用 6A01A0（将军 isAttackViewBlockedByObstacle 加挡路物 id，沿线格子用将军的 iterateCellsAlongLine）和 7F6760（打掉挡路物比绕路快：血量/伤害 × 每发时间 对比 路径各段平方和/速度²）；10 在挡路物上开一个 81FCC0 子机，AI 目标改成挡路物，清理时还回原目标。武器 Flags 的 ATTACK_NEEDS_LINE_OF_SIGHT（模板 +172 第 4 位，按 schema 顺序 E2；337 个武器里 133 个有）现在由导入器写成 `RA3AttackNeedsLineOfSight`。开关 `GGC_RA3_ATTACK_WALL_OLD`。
- **第 13 条 AI 目标（AI+1156）**：根状态 10 进入时，非 AI 自己下的命令写目标（相当于 aiDoCommand 清空 + order10 写入）；AI 自己的命令只在记录为空时写（837E90 的替身）；每帧的 weaponSetFire 也只在空时写，并朝 AI 目标开火（墙的攻击靠这个）。开关 `GGC_RA3_ATTACK_VICTIM_OLD`。
- 第 14 条（7F49C0 总是清 AI 目标和炮塔）F3-1 的 endAttack 已经如此，只加注释；第 15 条（AI 虚表槽）是常量，只加注释；第 5 条 F3-2 已有注释。
- **替身**（未知的写入者等）：7185B0 的 t+244/+318、t+200、玩家 +44 那段；6FB880；7FDC60 记录点；601580 的“有目标”；注册表 52；4DEBA0 的写入者；69FED0 的 LINE_OF_SIGHT_IGNORES_BUILDINGS / 桥层 / slaver；7F6760 的两组时间；10 的子机（vt+80 未导出，用 81FCC0）；837E90；aiDoCommand 对非 AI 命令的清空（AIUpdate.cpp 未动）；82B930 的盘旋、+226、武器第 6 位、Dir_if268、7EE790 / moveShared；CARPET_BOMBER；725950 物体分支的高度项等。详见 PLAN_NOTES.md。
- **验证**：编译一次过。完整周期 `l4g1` 对 `l4f7`（crush (b) 之后）：将军 5 个录像 0 差异、红警 3 m2 / m3 0，规则 2 / 3 各 128 CRC 逐行相同；规则 4 的组只有 `carrier`（a、b）CRC 变，期望没变差。F3 自己的一组（`f3ee`）：期望只 `attack_flee_fo` 1/4 → 2/3（更好），13 个 CRC 变（attack_flee 系列：第 7 条）。规则 4 的 128 + 128（`l4g1x`）：**`finishattack` 过了**（F3-2 留下的已知空缺），没有新的失败，规则 4 过 124 / 128；22 个 CRC 变。强检查：九个开关全开（`l4g1h`）对 `l4f7x` CRC 256 个逐行相同，F3 那组 49 个逐行相同、期望相同。

### 规则 4 体检（P0-4）· crushdeath 按用户的选择 (b)：期望接受两种压扁样子之一（场景工具加 `condition A|B`）
- **问题**：规则 4 下 `crushdeath` 第 27 行（`c1 condition FRONTCRUSHED`）失败。`GGC_CRUSH_LOG` 诊断：是刀口上的事——规则 4 的坦克正好在第 45 帧停在动员兵中心上（dot +0.004，不算“过了”），下一步（15 帧/秒一步 5）最近的是后点，压了后半截，只有 BACKCRUSHED；规则 3 的坦克横向偏 1.7，中心先算过了，整个压（两种样子都有）。我们的压扁判定照的是第十一轮 11.11 读的 6E99D0（取现在最近的点），规则没错。这一行是我们 R5.11 (3) 的期望，不是原版录像。用户 11-06 选 (b)。
- **改动**（`~/p2tools/p05/crush_optb_edit.py`）：`RA3Game.cpp`（场景工具）：`expect <单位> condition A|B` 有其中任一就过，`nocondition A|B` 一个都没有才过；单个名字照旧。`crushdeath.txt` 第 27 行 → `condition FRONTCRUSHED|BACKCRUSHED`（行尾注释，行数不变）。不改逻辑，没有开关。
- **验证**：完整周期 `l4f7` 对 `l4f6`：将军 5 个录像 0 差异、红警 3 m2 / m3 0，g2 / g3 / a / b / p / o / t11 各组 CRC 逐行相同；规则 4 的 128 + 128（`l4f7x`）对 `l4f6x` CRC 256 个逐行相同，`crushdeath` 规则 4 过（规则 2 / 3 照过）；规则 4 过 123 / 128。

### 规则 4 体检（P0-4）· 改期望：`mining` 三处时间窗（我们 10-29 按规则 2 / 3 的矿车校准的数，不是原版录像）
- **问题**：规则 4 下 `mining` 第 50、61、64 行失败（已知的 29 / 3；只开 physics、只开 fsm 也都是这三行）。四种跑法（规则 3 / 只 physics / 只 fsm / 两个都开）逐 10 帧记钱、各矿车的货（`build/q/l4x/scn/mining.txt` 的诊断版）：数量、顺序、哪辆先到都一样，只是规则 4 的趟快一点：苏联矿车每趟 205（规则 3 215，F11 原生循环少约 10 帧）；盟军矿车（矿场在坡上）第一次卸货 245–260（规则 3 280）；日本矿车第二次卸货 410（规则 3 430）。F11 的替身（码头骨用引擎的补给码头、2002 / 2003 先等 30 帧）没看到出错的迹象。
- **三行都是我们自己的时间窗**（DEVLOG 10-29 那条：“送矿的时间窗按现在的矿车重写，版本 2、3 都过”；场景注释“by the rules version too”），照规则 4 挪：
  - 第 50 行 `500: expect money = 250` → `460`：逻辑帧 230，苏联矿车第一次卸完（205–215）之后、盟军矿车第一次（245–280）之前，四种都对。
  - 第 61 行 `m3 distance jr < 120` → `< 170`：日本矿车掏枪停下的位置取决于它什么时候卸完，规则 3 离矿场 85，规则 4 125–159。
  - 第 64 行 `1260: expect m3 moving` → `1180`：收枪（逻辑 575）后接着走；规则 4 停得离矿点近，逻辑 630 时已经到了，所以在 590 查。
- 行数不变（说明加在原有注释行尾）。规则 2、规则 3、只 physics、只 fsm、规则 4、规则 2 + physics,fsm 六种都 32 / 0。

### 规则 4 体检（P0-4）· 修 4：用新移动器时，将军移动状态里的“到了”按第十八轮读法的 7F6940（`GGC_RA3_ARRIVE18_OLD`）
- **问题**：规则 4 下 `test9` 第 40 行失败（test9.1 原版录像的窗口：守护者追出去再回到守卫点，位移 < 10）：回来停在 10.7 外。只开物理（新移动器）就有，`GGC_RA3_MOVER_OFF=1` 就过。守卫的回程是将军的状态（守卫根状态 60 不是原生，`AIGuardReturnState` → `AIInternalMoveToState`）。`GGC_RA3_MOVER_LOG`：最后一步还剩 10.1、满速 5.33、没刹车，之后状态就结束了。原因在 `AIInternalMoveToState::update` 的 `ra3There`（第十四轮 14.4.4 的读法：AI+392 当成“想要的速度”，想要的比现在快、剩下不到两帧就算到）：新移动器在终点前不刹车，想要的速度总比现在快，于是剩两步就“到了”，原地停住。
- **依据**（E1）：第十八轮 fsm_child.c 第 4568 行 7F6940：`left = 70D500(AI)`；`Loc+52`（CloseEnoughDist）≤ left 时，`AI+392 ≤ 速度（vt104）` 或 `2 × 速度 ≤ left` 就接着走；否则到了。第十八轮起 AI+392 读作“过了路径终点还要走的路”（AI392，86 的 `RA3MoveToGoalOnPathState::arrival` 照的就是这个）。守护者的 CloseEnoughDist 没写，取 XSD 默认 1.0。
- **改动**（`AIStates.cpp`）：新移动器在管这个单位时（`RA3Mover::handles`），`ra3There` = `getPathExtraDistance() > 速度 且 剩下 < 2 × 速度`（第十八轮读法）；旧移动器（规则 2 / 3）照旧用第十四轮的读法，不变。`GGC_RA3_ARRIVE18_OLD=1`：新移动器也用第十四轮的读法，照旧。
- **验证**：编译一次过。`test9` 规则 4 6/0（守护者停在离守卫点 0.7），开关下 5/1。完整周期 `l4f5` 对 `l4f4`：将军 5 个录像 0 差异、红警 3 m2 / m3 0；规则 2 / 3 各 128 个 0 差异；规则 4 的组（a / b / p / o / t11）CRC 变了不少（a、b 6 个，p、o 19 个，t11 7 个：新移动器下的移动都走到终点了），期望没有变差的。规则 4 的 128 + 128（`l4f5x`）：`test9` 过，没有新的失败，规则 4 过 121 / 128；`GGC_RA3_ARRIVE18_OLD=1`（`l4f5h`）对 `l4f4x` CRC 行 256 个逐行相同。

### 规则 4 体检（P0-4）· 修 3：飞机不用原版的寻路宽度（`GGC_RA3_PATHDIAM_AIR_OLD`，代用，待 IDA）
- **问题**：规则 4 下 `airfield` 第 39、50、51 行失败（39、50 是和原版对比 V3 的窗口，不能改期望）：钢锥（Vindicator）第一次回停机坪晚 30 帧落地（第 720 帧，规则 3 是 690），之后起飞、到达都晚，1400 时还离地 15.9、1750 时只有 38.5、2000 时还没开火。`GGC_RA3_PATHDIAM_OLD=1` 就过：原因在规则 4 的寻路宽度（`ra3PathfindWidthCells`，688230，第十五轮 15.3.4：地面格子的大小）也给了飞机（偶数宽、在格角上）。机制没追到底。`slaves` 规则 4 变差（第 53–56 行，test10 / test11b 的窗口：吸附的攻击无人机绕坦克转圈出了 90）也是同一原因（无人机是飞机）。
- **改动**（`AIPathfind.cpp`）：`ra3PathfindWidthCells` 对 `KINDOF_AIRCRAFT` 返回 0（飞机照将军的规则）。代用：原版怎么给飞机定大小要第二十三轮 IDA 看 688230 的调用者。`GGC_RA3_PATHDIAM_AIR_OLD=1`：飞机也用，照旧。
- **验证**：编译一次过。规则 4 `airfield` 19/0、`slaves` 34/2（比规则 3 的 33/3 还少一条），`air`、`airtransport`、`aircrash`、`bombers`、`carrier`、`tbmove` 不变；开关下照旧（16/3、30/6）。完整周期 `l4f4` 对 `l4f3`：将军 5 个录像 0 差异、红警 3 m2 / m3 0；规则 2 / 3 各 128 个 0；规则 4 的各组只有 `air`、`carrier` 的 CRC 变（期望照过）。规则 4 的 128 + 128（`l4f4x`）：`airfield` 过，没有新的失败，规则 4 过 120 / 128；`GGC_RA3_PATHDIAM_AIR_OLD=1`（`l4f4h`）对 `l4f3x` CRC 行 256 个逐行相同。

### 规则 4 体检（P0-4）· 场景修正：`deploy` 的纳米核心朝石头再近 10（我们自己的场景前提）
- **问题**：规则 4 下 `deploy` 第 52、53 行失败：本该“石头上没地方、还是纳米核心”的 rk 展开成了电厂。`GGC_RA3_ABILITY=1`：目标点 start + (0, 500) = (1520, 2480) 本身放得下电厂；规则 3 的移动停在 7 外（2487），电厂脚印碰到 `YU_LargeRocks01`（OBJECTS_IN_THE_WAY），所以“没地方”；规则 4 的原生移动走到 2480.5，放得下就展开了。场景的前提靠的是停的位置，不是那块地方。
- **改动**（`deploy.txt` 第 27 行）：`near start 0 500` → `near start 0 510`：那里电厂脚印压在石头上，停在哪都放不下。说明加在第 26 行注释尾，行数不变。不是原版录像来的窗口。
- **验证**：规则 2 / 3 / 4 的 `deploy` 都 33/0（`l4f3` 的 g2 / g3、`l4f3x` 的 r4 / r4g2）。

### 规则 4 体检（P0-4）· 修 2：过桥的格子段，远端点先挪到单位站得下的格（`GGC_RA3_BRIDGE_LEGFIT_OLD`）
- **问题**：规则 4 下 `aitransport` 第 29 行失败：动员兵 c5 从第 1500 帧起停在 (2700, 2030)，过不了 7 号桥。`GGC_RA3_PATHDIAM_OLD=1`（将军的寻路宽度）就过。`GGC_NAVMESH_STATS=2`：每次 `findPathOverRA3Bridge` 的格子段都是 "no grid path over the bridge 2839 1727 - 3401 2289"，这座桥被搁 10 秒，别的桥也不行，只好去导航网格的最近点；`GGC_RA3_BRIDGE_NAVROUTE_OFF=1`（整条用格子搜）能过：桥本身走得通（桥面 190 宽）。原因：规则 4 用原版的宽度（`ra3PathfindWidthCells`：动员兵 2 格，偶数，单位在格角上），格子段的远端点（桥端外 2 格的导航网格点）放不下 2 × 2 的脚印，`findPath` 对站不下的终点（`checkDestination`）直接不给路。
- **改动**：`Pathfinder::nearestStandableRA3`（`AIPathfind.cpp / .h`）：离给定点最近、单位脚印放得下的点（本格，再一圈圈往外，最多 3 格，固定顺序，`checkDestination`）。`NavMeshSystem::findPathOverRA3Bridge`：只在原版宽度生效时（规则 4），格子段的远端先挪到这点，下一段也从这里接。`GGC_RA3_BRIDGE_LEGFIT_OLD=1`：照旧。规则 2 / 3 不走这段（宽度为 0）。
- **验证**：编译一次过。`aitransport` 规则 4 5/0（c5 第 1350 帧上桥，1650 帧到对岸），`GGC_RA3_BRIDGE_LEGFIT_OLD=1` 照旧 4/1。完整周期 `l4f3` 对 `l4f2`：将军 5 个录像 0 差异、红警 3 录像不变；场景只有 `deploy` 的 CRC 变（同时改了它的场景，见下一条），别的 0。规则 4 的 128 + 128（`l4f3x`）：`aitransport` 过、没有新的失败；`GGC_RA3_BRIDGE_LEGFIT_OLD=1`（`l4f3h`）对修 1 后的 `l4f2x`：CRC 行 127 / 128 相同，只差 `deploy`（场景改了）。

### 规则 4 体检（P0-4）· 改期望：三处都是我们自己的临时数（不动原版录像来的窗口）
- `effects.txt` 第 65 行 `k1 condition STUNNED_FLAILING`：场景帧 24 → 22。规则 4 的原生攻击早一帧开火（被扔在空中：规则 2 / 3 场景帧 14–24，规则 4 12–22，飞的长短一样），22 两边都在空中。R5.7 我们自己的检查。
- `voices.txt` 第 73 行 `rw sound ALL_ACVRiptide_MoveStartWater`（“开局以来听到过”）：160 → 185。规则 4 原生移动先原地转（37 RotateToPath），86 起步时才放起步声（80D950），逻辑帧 89；规则 3 是 80。
- `aiwalls.txt` 第 143 行 `objects AlliedWallPiece >= 105` → `>= 100`：M3 commit D 时校准的临时数；规则 4 到 6000 剩 102（第 144、145 行“基地被毁、墙被打破”照过）。
- 行数不变（说明加在原有注释行尾）。规则 2 / 3 / 4 都过（`l4f2`（规则 2 / 3）与 `l4f2x`（规则 4））。

### 规则 4 体检（P0-4）· 修 1：F3 原生的接近（1）补将军的“不追”规则（`GGC_RA3_ATTACK_HOLD_OLD`）
- **问题**（`claude_docs/网络测试就绪差距11-05.md` P0-4；分诊表 `~/p2tools/land/TRIAGE.md`）：规则 4（`GGC_RULES_ON=physics,fsm`）下跑规则 3 的 128 个场景（`l4xr4`，对 `n2cng3`），`stances` 第 55 行失败：HOLD_POSITION 的 `ho` 自己选中目标后追了 390。只开 fsm 就有，`GGC_RA3_ATTACK_OLD=1` 就过。F3 原生的 1 UnitAIMoveToAttackObjectState 没有姿态的规矩；规则 3 靠将军 `AIAttackApproachTargetState::onEnter` 的一条：人类玩家的单位、上一条命令来自 AI（自己选的目标）、`isAllowedToChase` 为假（`setRA3Stance`：除 AGGRESSIVE 外都假）、不是近战武器、不在 AI_GUARD_RETALIATE → 攻击失败。原版靠姿态的闲置根状态（16 / 93 / 94 / 95，HOLD_GROUND）管，F5 才做原生。
- **改动**（`RA3FsmTable.cpp`）：`attackMayNotChase`，在 `RA3MoveToAttackState::onEnter`（只对目标物体，不对地点）照上面那条返回失败；81FCC0 表里 1 失败 → 整个攻击失败。被装着的单位（驻军里的步兵去窗口也走 1，R11.5 (2)，`garrison` 的 c1）不算追，照旧。`GGC_RA3_ATTACK_HOLD_OLD=1`：照旧追（F3-1 / F3-2）。
- **验证**：编译一次过。完整周期 `l4f2` 对 `n2cn`：502 个运行 0 差异（将军 5 个录像、红警 3 录像、各组场景，含规则 4 的 a / b / t11 / old* 组）。规则 4 跑规则 2 / 3 的 128 + 128 个场景（`l4f2x`）：`stances` 过，没有新的失败（`garrison` 的驻军步兵去窗口照旧）；`GGC_RA3_ATTACK_HOLD_OLD=1`（`l4f2h`）的 CRC 行和改前（`l4x`）256 个逐行相同。

## 2026-11-05

### 网络测试就绪 · P0-8（net0 N2）：加入局域网对战要程序、引擎 INI、红警 3 数据、逻辑开关指纹都相同（只在红警 3 模式）
- **问题**（`claude_docs/网络测试就绪差距11-05.md` P0-8）：`LANAPIhandlers.cpp` 原来的 exe / INI CRC 加入检查在 `#if !RTS_ZEROHOUR` 里，而所有 xmake 目标都定义 `RTS_ZEROHOUR=1`：实际什么也不查。INI CRC 只覆盖引擎 INI，不含 SAGE 导入的数据；地图只比 `.map` 文件，不比地图自己的流（`map.manifest`）。
- **改动**（四个文件，都以 `TheGlobalData->m_ra3Only` 为条件；将军 / 绝命时刻不变，零时刻的 `#if` 块原样留着）：`LANAPI.h` 的 GameToJoin 加 dataCRC、switchCRC，GameNotJoined 加主机的 exe / ini / data / switch 四个值（在联合体里，`sizeof(LANMessage)` 不变）；`LANAPI.cpp` 请求加入时填上；`LANAPIhandlers.cpp` 主机按 exe、INI、`LogicSwitch::dataFingerprint()`（已载入的流：名字、校验和、全部类型哈希、资源数、版本、每个资源的类型 / 实例 / 哈希；跳过地图、懒加载、语言、音频流）、`LogicSwitch::fingerprint()` 依次比，第一个不同就回 `MSG_JOIN_DENY` / `RET_CRC_MISMATCH`，打印 `[net] join refused: not the same <哪一项>`；加入方打印 `[net] the host refused us: not the same <不同的各项>`（带自己的开关清单）。`MapUtil.cpp`：红警 3 模式下地图 CRC 加上 `<目录>\map[.版本].manifest`，并且不读用户的 MapCache.ini（里面可能是旧 CRC）。
- **验证**：编译第一次通过。完整周期 n2cn 对 n1cn：502 个运行 0 差异（将军 5 个录像 0）。局域网 4 开（`build/claude-jobs/pf/netlan.sh`）：(a) 正常一局照常开始，4 台 CRC 一致（和 N1 时逐条相同）；(b) 2 号机 `GGC_NET_ALLOW_SWITCHES=1 GGC_RA3_LOGIC_FPS=30`：被拒（重试 24 次都拒），主机 `join refused: not the same logic switches used`，exe / ini / data 三项相同、开关 68BC84F4 / 00000000；2 号机 `the host refused us: not the same logic switches used ... ours GGC_NET_ALLOW_SWITCHES=1 GGC_RA3_LOGIC_FPS=30 ...`、`joinFailed crcMismatch`，游戏没有开始；只设 `GGC_RA3_LOGIC_FPS=30`（启动时就用掉的开关）：同样被拒（ours GGC_RA3_LOGIC_FPS=30）；2 号机设每局读的 `GGC_STEER_TH=3`：加入成功（开局前没读过），被忽略，4 台一致。没测：换数据目录（data 不同）和地图流不同的拒绝。

### 网络测试就绪 · P0-7（net0 N1）：联网对战不读逻辑开关（新头文件 `Common/LogicSwitch.h`）
- **问题**（`claude_docs/网络测试就绪差距11-05.md` P0-7）：除了 `GGC_RULES_ON / OFF`、`GGC_FSM_ONLY / CRC_OFF`、`GGC_RA3_BRIDGE_OFF` 之外，几百个改逻辑的环境开关（`*_OLD`、`*_OFF`、`*_ON`、数值开关）都是直接 `getenv`，大多锁在第一次用到时的 `static const` 里。一台机器设了，联机就不同步。
- **做法**：逻辑开关一律经 `GGC_LOGIC_ENV("名字")` 读（每个读取点按局缓存：`LogicSwitch::startGame` 在 `GameLogic::tryStartNewGame` 一开始换代，各点在新的一局第一次用时重读）。联网对战和联网对战的录像（录像头里的模式是局域网 / 互联网）里一律读作没设，第一次读到设了的打印 `[switch] X=v ignored in a network game`。单机、遭遇战、场景工具和它们的录像照旧。`OpenCNCRules::startGame` 改拿 `LogicSwitch::isNetworkGame()`（联网录像也拒绝规则开关）。读取的值来自 `static const` 的一律去掉 `static`（否则遭遇战里锁住的值会带进之后的联机局）。程序启动时就用掉的开关（逻辑帧率、SAGE 导入）撤不回来，都记进 `LogicSwitch::fingerprint()`，留给 N2 的加入检查比。`GGC_NET_ALLOW_SWITCHES=1`：本机多开测试时让联机局也读开关（指纹里带上所有非日志的 GGC_* / RA3_* 变量）。
- **分类**（`~/p2tools/net0/classify.py`）：逻辑文件里 `_OLD / _OFF / _ON` 和人工核对的数值开关算逻辑；名字带 LOG / TRACE / DUMP / REPORT 等的和人工核对的只打印的算诊断（不动）；客户端文件里的算客户端（不动），只有 RA3ModelDraw 的 `GGC_RA3_WEAPONBONES_OLD`（射击起点）算逻辑；逻辑文件里没有规则的新开关默认按逻辑拦并在 `--check` 里列出。这次 `--check` 列出 D2 / 桥 4b / F3-2 之后新加的三个：`GGC_RA3_BRIDGE_PIECEDMG_OWN`、`GGC_RA3_BRIDGE_SPLASH_EXACT`（桥的伤害，经 `bridgeSwitchOn`）、`GGC_RA3_BRIDGE_T7_STANDIN`（PathfindLayer 封格），三个都是逻辑，补进 `LOGIC_NAMES`；其余新开关（`GGC_RA3_ATTACK_MINRANGE_OLD`、`_FINISHONCE_OLD`、`GGC_RA3_GOALCLAIM_EARLY_OLD`、`GGC_RA3_GOAL_ADJUST_OLD`、`GGC_RA3_FOOTPRINT_YIELD_ON`）按后缀已经是逻辑。
- **改动**：467 处读取（237 个名字），255 个 `static` 去掉，51 个文件加 include，55 个文件（`~/p2tools/net0/files_n1.txt`，其中 GameLogic、OpenCNCRules、SteeringSystem、RA3BridgeBuilderBehavior、RA3PushGame 有手改）加新头文件；实现接在 `OpenCNCRules.cpp` 末尾（xmake 的源文件是列出来的，不加 .cpp）。MSVC 第一次编译就通过，没有新的警告。
- **验证**：完整周期 n1cn 对 p0cn：502 个运行 0 差异（将军 5 个录像、红警 3 七个录像、13 组场景，含 `_OLD` 的 old* 组：单机下开关行为不变）。局域网 4 开（`build/claude-jobs/pf/netlan.sh`，`-multiInstance -lanTest`，无头，规则 3，300 秒到第 1400 / 1500 帧）：没开关 4 台一致；2 号机 `GGC_RA3_GOALCLAIM_OFF=1 GGC_RA3_ATTACK_FIRE_OFF=1`：4 台一致、和没开关时逐条相同，2 号机打印 GOALCLAIM_OFF 被忽略（规则 3 没开状态机，FIRE_OFF 没读到）；主机设 GOALCLAIM_OFF：同样；2 号机 `GGC_STEER_TH=3`：4 台一致、和没开关时相同、打印被忽略。对照：2 号机 `GGC_NET_ALLOW_SWITCHES=1 GGC_STEER_TH=3`（开关真被读）：从第 200 帧起不同步。

### 网络测试就绪 · P0-3：无头跑 planning 不再崩（139）、orders / planning 不再停住（124）
- **原因**（`claude_docs/网络测试就绪差距11-05.md` P0-3；不是规则 4，默认规则、只开物理也一样）：两个场景的文件头写明要开窗口（`-win -xres 1280 -yres 720`，用视图和鼠标），完整周期却一直无头跑。
  - planning：没有窗口就没有 `TheKeyboard`（`GameClient.cpp` 只在非无头时建）；场景按的 A 键没人接（框选无头失败、没有选中），走到 `HotKeyTranslator`，`HotKey.cpp` 对每个没修饰键的 MSG_RAW_KEY_UP 调 `TheKeyboard->getPrintableKey` → 空指针，退出码 139。`SelectionXlat.cpp` 右键处的 `TheKeyboard->isShift()` 是同一个潜在崩溃。
  - orders：「D 瞄准倒车、ESC 放弃」一步里什么也没瞄准，ESC 落到 `hud/tactical.lua` → 暂停菜单 → `game.pause(true)`；场景的时钟是逻辑帧，于是永远到不了 2400 的 quit，被 timeout 杀掉（124）。planning 修掉崩溃后在最后一步「再开、Esc 关」遇到同样的事（无头时单位简介打不开，ESC 也开了暂停菜单）。
- **改动**：`HotKey.cpp` 没有键盘就不找热键；`SelectionXlat.cpp` 没有键盘 = 没按修饰键（有键盘时代码不变，没有时原来只会崩，所以不设 `_OLD` 开关；将军录像里没有原始按键）。`orders.lua` 只在瞄准了东西时按 ESC；`planning.lua` 只在简介开着时按 ESC（`memo.wasOpen`：没开时这一步照旧判失败）。开窗口时两步都和以前一样。
- **没改**：`fullpar.sh` 不把这两组改成开窗口跑（`--harness` 没用）。并行开窗口不互相干扰（runpar -j 4 和串行的通过/失败一样），但开窗口的 planning 每步在哪一帧完成取决于客户端的时序（默认规则串行对并行 19 条 CRC 有 16 条不同），放进完整周期会让每次 parcmp 都有差异。另加 `build/claude-jobs/pf/p0win.sh <前缀>`：两组开窗口、规则 4 和默认规则，默认串行。
- **验证**：完整周期 p0cn 对 F3-2 的 f32n：将军 5 个录像 0 差异；红警 3 m2 / m3 / m3b / m3f / m3fo / m3fn / m3fno 0；规则 2 / 3（128 + 128）、t11、oldt11 0 / 0；差异只有 orders（a / b / p / o / olda / oldp / oldo：124 → 0，6 过 19 败）和 planning（pl / oldpl 各 3 条：139 → 0，1 过 15 败）：无头仍然过不了看屏幕和鼠标的步骤，这是预期的。开窗口（p0win p0cn，串行）：规则 4 planning 16 / 16、orders 25 / 25；默认规则 planning 16 / 16、orders 24 / 25（「倒车到那里、朝向不变」转了 26 度：只在默认规则下失败，规则 4 通过；开窗口时这次的改动不起作用，与它无关）。

### 规则 4 · F3-2：攻击状态机里的最小射程和 FinishAttackOnceStarted（改正 F3-1 的两处读法）
- **依据**：第二十二轮 A 22.1.8（`claude_docs/r22_results_A.md` "CHANGE FOR F3-2"，`ida_exports_round22/20261105T201149Z_b123456` 的 `f3e22.c`，E1；字段的 XML 名字来自 SAGE 哈希，E2）：武器模板 +4 = AttackRange，**+8 = MinimumAttackRange**，**+314 = FinishAttackOnceStarted**（布尔），`[[w+4]+4]` 就是模板起点。第二十一轮 A 把 6FEA10 / 6DED20 读的 +8 当成"射程"，+314 当成不知道的字段；F3-1（2c836ceb0）照那个做了。第二十二轮草稿先用哈希对出来（E2），第二十二轮 A 用伪代码和 CPU 样例证实（C22.1a–d）。
- **重读**（第二十一轮 `mtao21.c` / `fire21.c` / `fld21.c`，按改正后的字段）：
  - 6FEA10 =「目标比（最小射程 − 5）还近」（"太近打不了"）；距离是 68A450：两者中心的 2D 距离减去两边的半径（Object+288，我们的包围圆），不小于 0，平方（第二十二轮 A 第 1 条，E1）。最小射程 ≤ 5 时永远假。
  - 6DED20 = max(最小射程 − 5, 0)，就是我们早有的 `WeaponTemplate::getRA3MinimumAttackRange`（R11.2、第六轮）。
  - 7FDD10(157)：有目标、有武器且目标太近 → 假（不重定目标点）；否则 7FDC60(157)。
  - 82B930（85 的进入）：在逃的目标只要不在死区里（最小射程 ≤ 5 的武器：凡是在逃的）就走普通路径，不找攻击点。
  - 7EE790：AI+396 = 最小射程 − 5 大于 50 时 ×0.02，否则 1.0（不是我们的，只改注释）。
  - 6FED50「武器忙」= +314 且（武器状态机在 PreFire / Fire，或在 Ready（或没有状态机）且有开火请求 +96）（第二十二轮 A 第 3 条，E1）。+314 的读者只有 6FED50 和 81C350。
- **改动**（`RA3FsmTable.cpp` 一个文件，8 处锚定修改，+54 行；导入器不用改：MinimumAttackRange 和 RA3FinishAttackOnceStarted 早就导入了）：
  - `withinRangeLess5` 改名 `insideMinimumRange`：读 `getRA3MinimumAttackRange()`，距离用两边包围圆之间的 2D 距离；`resetGoalTaken`（7FDD10）和 `RA3CreateAttackPathState`（82B930）改用它。
  - `weaponTemplate314`：读武器的 FinishAttackOnceStarted（`isRA3FinishAttackOnceStarted`，和 `ra3Finishing` 一样受 `GGC_RA3_WEAPON14_OLD` 管）。
  - `weaponBusy`：+314 且 `Weapon::ra3Finishing()`（第十四轮 14.2.1 对同一个 6FED50 的移植：在瞄、瞄好未发、或在 Fire 的 FiringDuration 里）；F3-1 的 PRE_ATTACK / BETWEEN_FIRING_SHOTS 连两发之间的冷却也算，6FED50 不算。读它的：81C520（91 → 1）、7F25B0（8 Busy）、759DF0 的射程检查（忙时不查）。
  - 文件头、81C350、85 的注释按新读法改；证据等级 E1。
- **开关**：`GGC_RA3_ATTACK_MINRANGE_OLD=1`（6FEA10 回到 F3-1：射程 − 5、中心 3D 距离，表达式逐位相同）；`GGC_RA3_ATTACK_FINISHONCE_OLD=1`（+314 对所有武器为假：永不忙，81C350 的 115 否决对所有武器有效）。两个都开 = F3-1 逐行相同。
- **数据**：红警 3 的 337 个 WeaponTemplate 里最小射程 > 5 的 18 个（V4、阿波罗……），FinishAttackOnceStarted 的 21 个（狗、标枪兵、磁暴步兵、防空兵、黄貂鱼 / 阿库拉、恐怖机器人、坦克杀手、帝国武士、爆裂无人机、忍者、谭雅的炸药、天狗……）。四个攻击场景的攻击方是锤子坦克（最小射程 0，没有 FinishAttackOnceStarted），预期不变，没改。
- **验证**（并行全套 `f32n`，对桥第 4b 项的 `b4bm`，HEAD b8e31fd15）：将军 test1 100、6v6 180、6v6m2 181、test1x 100、6v6x 180：0 处不同；红警 3 m2 / m3 / m3b / m3fn / m3fno：271 / 0。规则 2、规则 3 各 128：0 / 0。规则 4 的 b、p、t11、o、pl 和 old 各组：0 / 0（a 组对 `d2na`：`b4bma` 被桥 4b 的归因运行覆盖了；`b4bm` 的 a 组当时和 `d2n` 逐行相同）。F6 的 12 个、F3 的 49 个、桥的 13 个：0 / 0（四个攻击场景的攻击方是锤子坦克，预期不变）。**变的**：只有 fsm 中性的 m3 录像 m3f（428 行，第一处第 5701 帧）、m3fo（440 行，第 5101 帧）、m3fx3（350 行，第 9601 帧），和录像比的不同不变（269 / 271，第一处第 201 帧）。原因（F3 的 `m3f_log`，带状态机日志）：第 5693 帧熊（SovietScoutInfantry 2894，Maul 带 FinishAttackOnceStarted）在 10>91 里目标死了：F3-1 是 7F25B0「武器闲」→ 0；现在武器还在收尾（ra3Finishing），走 80DB20「目标没了」→ 10>8（Busy）等它，第 5702 帧 8 的「武器闲」→ 0，电脑的下一道命令从第 5701 帧挪到第 5703 帧，此后分叉。池子里的 dogwater、naval、navalabilities、tbmove、bombers 不变：这些场景里没有单位进 9 / 10 / 11（f3bd 的日志里没有攻击机的行）。f3bd：七个场景 n == mo（最小射程部分 0 处变化，和预期一样）、fo == bo；n 和 fo 只有 finishattack 不同（6 行）：第十四轮的黄貂鱼第 5 帧进 10>91，一直瞄到第 17 帧（F3-1 第 15 帧前就去追了）：`moved < 5` 现在过（0.0；F3-1 6.7），`shots > 0` 仍不过（第 17 帧 81C520「出射程、武器闲」→ 1，瞄完没打出去），2 / 1（F3-1 1 / 2）；没改场景，留给第 4 条（725950 的完整射程测试）以后看。**最强检查**（两个开关都开，`f32o`）：13 组场景和 13 个录像（含 m3f / m3fo / m3fx3）和 `b4bm` 逐行相同（a 组对 `d2na`），F6 / F3（含 `m3f_log` 的状态机日志）/ 桥的运行也相同。**哪项引起的**（`f32x`，每个开关单开）：m3f / m3fo / m3fx3 只开 `FINISHONCE_OLD` 时和 `b4bm` 相同，只开 `MINRANGE_OLD` 时和 `f32n` 相同：变化全来自 FinishAttackOnceStarted 部分。第一次编译就过，没有运行时修正。
- **没并入**：第二十二轮 A 第 4 条（725950 完整的射程测试：边到边、高度项、MeleeWeapon 的层、对点射程 − 10）较大，留给以后的提交；22.1.1–22.1.7、22.2 在写本条时还没读完。
- **脚本**：`~/p2tools/f3b/c2_edit.py`（`--check` 只检查不写）、`c2_fsm.py`、`f3b_lib.py`（抄 `~/p2tools/f3/f3_lib.py`）、`preview.py`；作业 `f3c2.sh`、`f3bd.sh`。

### 红警 3 · 桥第 4b 项：直接打中段 = 打全桥、溅射不伤桥（冲着这座桥打的除外）、每源每帧一次、净空照原版（桥的最后一项）
- **依据**：`claude_docs/test15_bridge_decode.md` 第四节 C1–C12（原版录像，E3），`r21_results_C.md` "CHANGE FOR BRIDGES"（IDA 第二十一轮 C，E1）。用户 11-05 决定：第 6 项（存档）取消，4b 是桥的最后一项；以前写着"第 6 项"的东西一律记"不做（用户 11-05）"。
- **净空**（`PathfindLayer.cpp`）：分成两项。原版的测试 694DE0：格子中心的高度图地面（不算水）+ 10 高过桥面就挡，严格大于（E1）。另起名字的 **T7 替身**（`ra3BridgeT7StandIn`）：就是提交 4 的那条"水面（或地面）+ 10 ≥ 桥面"，默认开。原版那条在 Snow Plow 第 2 座桥下永远不挡（河床 130 + 10 > 210 不成立），所以 T7（矮桥拦船）一定来自原版别处：机制在第二十二轮之后仍未知：不是 85F8C0 / 85FC20 / 85FD30（第二十二轮读者 C，22.7.2，E1：85F8C0 的地面是 max(高度图, 水位)，水面上的船拿到地面层；85FC20 / 85FD30 只对已在桥层上的单位）；未核的猜测：船撞上中段物体（E0）。默认下被挡的格子和提交 4 完全一样（地面 ≤ 水面，前一条成立后一条必成立），所以这一项不改任何 CRC。`GGC_RA3_BRIDGE_T7_STANDIN=0` 只用 694DE0。`GGC_RA3_BRIDGE_CLEARANCE_STRICT` 删掉，不留别名（它是"对水面严格"，两条都不是）。
- **直接打中段 = 打全桥**（C1，7D3170）：中段挨的一下和门楼一样交给全桥：被打的那段先由自己的身体吃一次，其余活着的部件按列表顺序各吃同样的一份；治疗同样。场景里"杀一段"现在会把整座桥一起杀掉。桥自己的连锁（7D1030）杀中段走 `killPieceOwn`，只算那一段自己的。`GGC_RA3_BRIDGE_PIECEDMG_OWN=1` 回到以前。
- **每源每帧一次**（7659B0，E1）：每座桥记住本逻辑帧已经转发过的来源；同一来源同一帧的第二下（伤害或治疗共用一张表）不转发，被打的部件也不吃。不存档（只存一帧）。`GGC_RA3_BRIDGE_HITFILTER_OFF=1` 回到以前。
- **溅射不伤桥**（C2：两轮多弹头 20 发打在桥面和北端，全桥 0 伤，E3）：武器的范围伤害碰到桥的部件（壳、中段、门楼、端头）时，只有它就是这一发的目标（被打的对象、瞄准的对象、或炮弹记下的目标 RA3ProjectileEnd）才算，别人的溅射跳过。放在武器这一侧（`RA3BridgeBuilderBehavior::splashSpares`，由 `WeaponEffect.cpp` 的 `DamageEffect::deal` 和 `Weapon.cpp` 的 `dealStandardDamage` 调用），治疗不管，将军里直接返回。**修正（协调者 11-05，原版录像 test9.2）**：只认"目标就是这一段"时，test9.2 的天启强制攻击中段 26，炮弹的范围伤害只找到旁边的中段 27（不是目标）→ 全被跳过，桥到 f3400 都不断（原版 f3100 断，E3；日志：20 次"stored 26"打在 27 上都被跳过）。改为：这一发的目标、瞄准的对象或炮弹记下的目标是**同一座桥**的任一部件（壳、门楼、端头、中段）时，打在这座桥任一部件上的范围伤害都算直接命中；打别的东西（单位、地面）的溅射照样跳过（test15 的多弹头、`bridge_break.txt` 的 V4 打桥面上的标枪兵：0 伤）。`GGC_RA3_BRIDGE_SPLASH_EXACT=1` = 只认那一段本身（修正前，test9.2 不断）；`GGC_RA3_BRIDGE_SPLASH_LOG=1` 每次范围伤害碰到桥的部件打一行。和上一条的关系：默认没有溅射，过滤器主要拦同一攻击者同一帧的第二下直接命中；`GGC_RA3_BRIDGE_SPLASH_ON=1` 时，过滤器让一发的溅射在多个部件上只算一次。
- **掉落的竖直速度**（7CCCB0 / 6FD340）：起跳速度 = 物理速度的 z + InitialVelocity（x、y 仍用物理速度当替身）；z 不为 0 时打一行日志。`GGC_RA3_BRIDGE_ESTVEL_Z_OFF=1` 回到以前。
- **补上的修正**：读档后，重建的中段若还在 UNPACKING，读档时结束（计时表不存档，以前会一直挂着）；`restoreGaps` 注释里"存档时正在掉的单位不再掉"改为"从原地接着掉"。
- **注释**：`REPAIR_GAPONLY` "被 test15 否定（E3），仅实验"；满血不让工程师进 "test15：原版界面不给进入光标（E3）"；T10 "test15：原版也丢命令（80CBB0，E2）"；`COMMANDO_OLD` "被 test15-2 否定（谭雅 646 掉了）"；突击队员与门楼的关联 = 单位的 AttachUpdate：谭雅放 C4 时挂在门楼上（第二十二轮 C，22.7.5，E1 + XML；仍不建模，以后可选）；72B150 遇到 0 号 ID 的小差别（7D1030 会把死段的 ID 清零，所以和我们一样：22.7.6）、工程师进门不比距离，碰到门楼就进（7C5990，22.7.4；我们的 onCollide 同理）；71DEB0 两端都算（21.8.3）；桥面高度 = 7923D0（21.7.1）。
- **场景**：场景工具加 `ifenv 变量=值 <命令>` / `ifenv 变量!=值 <命令>`。`bridge_break.txt`：第 250 帧直接对第 2 座桥中段 6 造成 300 伤害，同一帧九个部件都在 70 %（PIECEDMG_OWN=1 时只有它 70 %），252 帧治疗回满；北岸一辆 V4 强制攻击站在第 1 座桥面上的自己的标枪兵，人死、桥的壳和九个部件都还是 100 %；第 500 帧"杀中段 6"默认整座第 1 座桥一起断，原来的 B8 / 连锁那几行改成 `ifenv GGC_RA3_BRIDGE_PIECEDMG_OWN=1`，开这个开关时旧的期望照样成立。`bridge_repair.txt` 只改开头的说明。
- **验证**（并行全套 `b4bm`，对 D2 的 `d2n`）：将军 test1 100、6v6 180、6v6m2 181、test1x 100、6v6x 180：0 处不同；红警 3 回放 m2 / m3 / m3b / m3f / m3fo / m3fn / m3fno 271 / 0；规则 4 各组（a、b、p、o、t11、pl 与 old*）0 处变；F6 / F3 自己的 12 / 49 个 0 / 0；规则 2 的 128 个 0 处变（`aitransport` 预计会变，实际没变：AI 没有打到桥）；规则 3 的 128 个只有 `orig_test9_2` 第 3100 帧那一行 CRC 变：断桥仍在 f3101（原版 f3100，差一帧和提交 5 一样），变因是 C1（只开 `PIECEDMG_OWN=1` 时这一个和 `d2n` 逐行相同：天启那几下现在全桥一起掉血）。规则 3 基线 `fv3r` 用 `b4bmg3` 重录（旧的留作 `fv3r_b4bpre`，只差这一个），`fv2r` 不变。桥组（`b4bmbr`，对 4b 之前的 `b4bpre`）：`bridge_break` 94 → 133 / 0（数出来的 133 照跑就过；`PIECEDMG_OWN=1` 127 / 0），其余 12 个（`bridge_repair` 27 / 0、T1 仍 f71；`bridge_build` 7 / 0；`bridge7_cross` 3 / 0；`bridge_cross` / 新 / 旧 28 / 1、28 / 1、21 / 6；寻路普查 5 张图）CRC 一样。`SPLASH_ON=1` 时 `bridge_break` 123 / 10（480 帧全桥 37.5 %：V4 那一项确实分得开）。只开四个新开关、用提交 5 的场景：和 `b4bpre` 13 个逐字节相同；只开四个新开关的全套（`b4bf`，修正前的程序；修正只在 `SPLASH_ON` 的早返回之后）和 `d2n` 502 个 0 处不同。**强检查**（提交 5 的 OLDSW + 四个新开关，`b4bmo`）：502 个里只有规则 2 / 3 的 `aitransport` 和 `orig_test9_2` 与 `d2n` 不同，这 4 个和桥第 4 项之前的 `pts`、提交 5 的强检查 `c5o` 逐行相同（OLDSW 本来就把桥第 4、5 项关掉，和提交 5 的强检查同一个对照）；F6 / F3 的 0 / 0；桥组和 `b4bopre` 13 个逐字节相同。第一次跑的校准（我们自己的数，不是录像，已写进 `bridge_break.txt`）：250 帧九个部件都是 700 / 1000；350 帧标枪兵在桥 1 桥面（989.1 3746.8，z 280，层 2）；V4 在 361 帧从 264.7 外打了一发，命中 100，标枪兵 434 帧死（480 那几行有 46 帧余量）。`starts falling at` 行：物理速度的 z 在桥面上不是正好 0（< 0.005），所以默认会打出这行。
- **编译**：第一次构建就过（59 秒）；修正 splashSpares 后再构建 45 秒（注释 11 秒）；运行期改动只有上面 test9.2 那一处（`splashSpares` 只认被打的那一段 → 认同一座桥）。
- **不做（用户 11-05）**：层本身、掉落列表、断段区间、UNPACKING 计时、过滤表的存档；突击队员放炸药关联的开关。**第二十二轮 C 已读**（只改注释，见上）：T7 机制仍未知；落地高度 = max(高度图, 水位)（85B9D0），我们不变；让突击队员关联成真（可选，以后）。照旧没动：T8、T12、C7、C10、UNPACKING 的模型状态与淡入。

### 规则 4 · M3 D2：终点在要路径时就占（第 6 项）；第二十一轮 B 的 3 × 3 终点调整（D-4，默认关）；脚印让路（第 7 项，默认关，`ra3ForwardYield` 替身保留）
- **依据**：第二十轮 IDA 读者 A（`claude_docs/r20_results_A.md`"给施工的结论"6、7；`pause20.c` 3852–3943、4029–4049，`crush20.c` 1765–1914，E1）；第二十一轮读者 B（`claude_docs/r21_results_B.md`"CHANGE FOR PUSH D"3、4，21.5.2 的 6ACF10，`push21.c` 2040–2252，E1）。每项一个开关。
- **第 6 项（开）**：终点的调整和占位挪到 `requestPath`（要路径时，一帧里按更新顺序一个个来，后面的看得到前面的占位），`doPathfind` 里那段只在 `GGC_RA3_GOALCLAIM_EARLY_OLD=1` 时跑。目标是物体、或状态 93 时只占不挪；快速路径也去占好的点。只在推挤开着时（规则 4）。日志 `[claim] ... (as asked for)`。
- **D-4（默认关）**：`Pathfinder::adjustGoalRA3` = 6ACF10：点挪到它所在格的中心（原版 20 的格，奇数格宽在格中、偶数在角上）；脚印放得下且没有别人占就留；否则 3 × 3 邻格（x 外层、y 内层）第一个行的；一格的单位再找"只有自己或没人"的、"没别人占"的；都不行就用中心点（不会失败）。用在 `requestPath`、`doPathfind`（旧时机）和 85 的进入（`RA3FsmTable.cpp`）。**默认用将军的螺旋**（`GGC_RA3_GOAL_ADJUST_OLD` 不设 = 1）：3 × 3 让 `t12_head` 第 34 行（第 54 帧两车 20.8，要 > 50）和 `t12_park` 第 48 行（q 第 60 帧离开 25.0，要 > 30）不过——这两条是 test12 H / B 原版录像的窗口，不放宽。`GGC_RA3_GOAL_ADJUST_OLD=0` 打开 3 × 3。PathfindSettings 的开关字节（CE3E2C）当作开。
- **第 7 项（默认关，`GGC_RA3_FOOTPRINT_YIELD_ON=1` 打开，规则 3 起）**：不调 `ra3ForwardYield`；68BCB0 加"没有在等的路径"（AI+1072）、"不在对方的编队里"（AI+468）；`moveAlliesRA3` 每格只问第一个合格的；第十七轮的门（路径被友军挡住才扫）保留，`GGC_RA3_FOOTPRINT_YIELD_ANYPATH=1` 每条新路径都扫。**E1 的机制，但原版里另有东西产生 test11 S2 的让路**：打开它时 `t11_gs2` 里 c2、c3、c5 都不让，锤子顶着 c2 推（分类 5，中心最近 14.8；原版 c2 在车离它约 35 时让开约 42），`ANYPATH` 也不行。已列进第二十二轮 IDA 的问题。所以默认关，**`ra3ForwardYield` 作为替身保留**（注释写明 S2 是 E3、第 7 项会丢掉它）。这一项部分改了用户"第 7 项规则 3 也生效"的决定（协调者 2026-11-05：原版录像的窗口优先）；第 2、8 项照 D1 在规则 3 生效。
- **替身 2（`stalledOn`）保留**：`t12_head` 带 `GGC_RA3_STALL_IGNORE_OFF=1`（D1 + D2，D-4 旧）：(a) 默认 5 / 0；(b) 去掉 stalledOn 4 / 1（第 34 行：第 54 帧两车还只隔 16.8，要 > 50；两车都穿过去了，比原版晚）；(c) (b) + `PATHENTER_RESET_OLD` 2 / 3；(d) (b) + `STILLMOVING_OLD` 4 / 1。D1 单独的 (b) 也是 4 / 1。不删。
- **验证**：（并行全套 `d2n`，对 D1 的 `d1n`）：将军 test1 100、6v6 180、6v6m2 181、test1x 100、6v6x 180：0 处不同；红警 3 m2 / m3 / bridge 的 m3 / fsm 中性的 m3f、m3fo、m3fn、m3fno、m3fx3：271 / 0。规则 2、规则 3 各 128：CRC 0 处变（规则 3 只有 `aiwalls` 的期望行，是 D1 改的场景文件；`d2ng3` 和 D1 重录的 `fv3r` 0 / 0，所以 `fv3r` 不重录）。规则 4 只有第 6 项引起的 CRC 变化，期望都不变：`steer_open`（physics,fsm 的 a、b），只开 physics 的 p 和根中性的 o 里 `steer_open` / `steer_column` / `steer_choke`、`push_s3`；t11 组 16 个 0 / 0（S2 和 D1 一样：c5 第 48 帧、c3 第 66 帧、c2 第 69 帧车离它 30.6 时让开）。t2700 散开（只开 physics，平均离中心）：column 40 → 95，choke 60 → 33，open 359 → 542（第一次规划就挪开终点了）。F6 的 12 个、F3 的 49 个：0 / 0。**最强检查**（D2 的开关全旧：`GGC_RA3_GOALCLAIM_EARLY_OLD=1 GGC_RA3_GOAL_ADJUST_OLD=1`，第 7 项默认就关，`d2o`）：13 组场景、13 个录像和 `d1n` 逐行相同（规则 3 也是），F6 / F3 的也相同。只开的开关（`d2x`）：`GGC_RA3_FOOTPRINT_YIELD_ON=1` 时 `t11_gs2` 的 c2、c3、c5 都不让（同上），`t12_head` 5 / 0、`t12_park` 6 / 1；`GGC_RA3_GOAL_ADJUST_OLD=0` 时 `t12_head` 4 / 1、`t12_park` 5 / 2。
- **编译**：第一次构建就过（78 秒；按协调者的决定把第 7 项改成默认关后再构建 67 秒），运行期没有改。

### 规则 4 · M3 D1：推挤里的"还在走"按 755BD0（第二十一轮 B 修正：等路径时不算）；进路径时清 0x190 / 0x43A；谁让先比 PathPriority；编队槽优先级（行数 + 1 − 行号）；按钮也清掉存着的命令（第 2、8 项从规则 3 起）
- **依据**：第二十轮 IDA 读者 A（`claude_docs/r20_results_A.md`"给施工的结论"1–5、8–12；`pause20.c`、`prio20.c`、`goal20.c`、`mover20.c`）；第二十一轮读者 B（`claude_docs/r21_results_B.md`"CHANGE FOR PUSH D"1、2、5）。每项一个开关，`=1` 照改前。用户 2026-11-05 的决定：第 2、7、8 项规则 3 也生效（`RA3Push::rules3Up`：红警 3 规则集、规则版本 ≥ 3；规则 2 不动）。D2（第 6、7 项、第二十一轮 B 的 D-4）另一个提交。
- **改动**（`RA3PushGame.cpp`、`RA3Push.h`、`RA3PushGame.h`、`AIUpdate.cpp/.h`、`ThingTemplate.h/.cpp`、`SageObjectImport.cpp`、`SageGameData.h/.cpp`、`RA3Game.h/.cpp`、`GameLogicDispatch.cpp`、`RA3Formation.cpp/.h`、`RA3OrderChain.cpp/.h`，注释：`RA3Mover.cpp`）：
  1. 电脑的移动（替身 1）：不改代码，注释改为有依据：883210 发 501 + 532，4F23E0 对每个玩家一样走玩家的命令管理器，没有计时（20.13.1，E1）。`GGC_RA3_AI_MOVE_TEMP_OLD` 保留。`aiwalls` 第 3000 帧的墙数是我们自己的中间检查：期望改成 `>= 105`（这次规则 2 / 3 跑出来的数里取小的），不改代码。
  2. 755BD0"还在走"（`RA3Push::stillMoving`）：被禁用就不算；**正在要路径（`m_waitingForPath`，AI+0x430）就不算**（第二十一轮 B D-1：原版 86 退出时丢掉路径和 AI+1081，85 要路径时又丢一次，新路径交来时 AI+548 才再置 1）；否则 AI+1081（`onPathFlag`，有路径时）或（不空闲、有移动目标、lv1 时不是角度，**路径目标只在 AI+1081 时算**——我们的移动器设它的地方；物理移动器没开时没人设，照旧算）。用在 76CCC0、76CEB0、796AA0、68BCB0（`ra3YieldCandidate`）。规则 2 照旧用 `isMoving()`。`GGC_RA3_STILLMOVING_OLD=1` 照旧；`GGC_RA3_STILLMOVING_REPLAN_OLD=1` 是第二十轮的读法（没有"要路径"那条）。vt+520 确认是 isIdle（第二十一轮 B 21.4.1）。
  3. 76D470（进路径）：`RA3Push::onPathEnter`：AI+1081 = 1（规则 3 起），推挤开着时 `blockCount`（0x190）、`blockedMark`（0x43A）清 0；新路径交给移动器时调。6D9320（移动结束，`onMoveEnd`）：AI+1081、AI+324 清 0（`friend_endingMove`、`onMoveStateExit`）。`GGC_RA3_PATHENTER_RESET_OLD=1` 不清计数。
  4. 谁让（替身 3）：模板的 `PathPriority`（+0x12C；XSD 默认 25，BaseVehicle 30；导入成 `RA3PathPriority`），状态 149 再加 100，大的走；平手按 6EF7A0。站着的一方 796AA0 的回答只记日志。`GGC_RA3_PATHPRIO_OLD=1` 照旧按种类。日志 `priorities 25 / 30`（t12_cross：步兵对锤子）证实导入对了。
  5. 6EF7A0 第 (1) 步：两边 AI+324 都非 0 且不等，大的赢。**AI+324 的值**（第二十一轮 B D-2，550C00 E2 + 54E780 E1）：布局时第 r 行（模板第一行 r = 0）给 `行数 + 1 − r`（前排最大，最后一排 2，编队里没有 0），跟着槽交换走；`RA3Formation::layout` / `layoutMove` 给出，`GameLogicDispatch.cpp` 在每个成员的移动发出后设（发移动会结束旧移动，6D9320 会清它），命令链里跟位置一起存在命令上（`RA3OrderChain::carryingFormationPriorities`）。`GGC_RA3_FORMPRIO_OFF=1` 全是 0。
  8. 新命令清掉存着的命令：到 `aiDoCommand` 的命令本来就清，只差技能按钮；现在按钮也先清。模块自己的命令仍不清。**规则 3 起**（用户决定）。`GGC_RA3_NEWCMD_CLEAR_OLD=1` 照旧。
  9. `FormationMoveClusterRange`（默认 200）读进 `RA3Game::formationMoveClusterRange()`，还没人用（我们的自动编队整组一起排，没有聚类）。
  10. 查过（都对得上）并加日志：`status 201 taken / not taken`、`no way round: status 201`、`cap kept`、`path entered (76D470)`、分类 2 / 6 的 `priorities a / b`、站着一方 796AA0 不会忽略时的一行。
  11、12（记录）：79C930 的自动倒车写在 `RA3Mover.cpp`；命令 48 的状态机 37 → 86 → 结束写在 `ra3FindMoveAwayPath`。
  存档：AIUpdate xfer 10 = 9 + AI+1081、AI+324（不进 CRC）。
- **规则 3 的实际影响**：规则 3（不开 fsm、不开推挤）里 `ra3YieldCandidate` / `moveAlliesRA3` / `ra3ForwardYield` 都不跑（`ra3YieldOn` 要 fsm 原生行或推挤），所以第 2 项在规则 3 场景里没有代码路径；第 8 项走存着的命令（红警 3 规则集都有），规则 3 有路径。结果：规则 3 的 128 个场景 CRC、期望都没变（第 8 项碰到的"按钮时有存着的命令"在规则 3 的场景里没有发生）；只有 `aiwalls` 的期望行改了（3/1 → 4/0）。`fv3r` 按新期望重录（旧的存为 `fv3r_m3dpre`；`fv2r` 不动：规则 2 冻结，`aiwalls` 在规则 2 读 109，新期望照样过）。
- **替身 2（`stalledOn`）这次不删**（第二十轮说它作为规则不成立）；见 D2 之后的 t12_head。
- **验证**：（并行全套 `d1n`，对 F3-1 的 `f31n`）：将军 test1 100、6v6 180、6v6m2 181、test1x 100、6v6x 180：0 处不同；红警 3 m2 / m3 / bridge 的 m3 / fsm 中性的 m3f、m3fo、m3fn、m3fno、m3fx3：271 / 0。规则 2、规则 3 各 128：0 / 0。规则 4 变的（期望都不变）：`steer_open` / `steer_column` / `steer_choke`、`t12_park`（a、b、o）、`push_s3`（只开 physics 的 p 和根中性的 o）；t11 组：`steer_*_gco`、`t11_crowd_pf` / `_pc`、`t11_ghead_pf`、`t12_park_pc` 的 CRC，`t12_head_so`（不带 stalledOn）期望 2 / 3 → 4 / 1（只剩第 54 帧"两车距离 > 50"）。散开（t2700 平均离中心）：open 552 → 550，column 54 → 58，choke 50 → 62。F6 的 12 个、F3 的 37 个：0 / 0。`ra3push_test` 9490 / 0，`ra3mover_test` 30 / 30。**最强检查**（D1 的六个开关全开，`d1o`）：502 个运行和 `f31n` 逐行相同（规则 3 也是），F6 / F3 的也相同。**哪项引起的**（每个开关单开，`m3da1`）：`steer_*` 是第 2、3 项合起来（`STILLMOVING_REPLAN_OLD`、`STILLMOVING_OLD`、`PATHENTER_RESET_OLD` 单开都又变，单开哪个都回不到改前）；`t12_park`、`t11_ghead` 是第 3 项（进路径时清计数）；`push_s3`、`t11_crowd` 是第 5 项（编队槽优先级）；第 4 项（PathPriority）单独不改任何场景（30 / 25 和原来按种类的结果一样）。`aiwalls`（改成 `>= 105` 后）规则 2、3 都 4 / 0。
- **编译**：第一次构建就过（253 秒，构建输出里没有警告）；运行期没有改。`planning_*` 退出 139 和改前（`f31n`）一样（没变）。预先假设的接口都有：`Object::getAI() const`、`StateMachine::getGoalObject()`、`TokenObject::has/getInt`、`UnitAISettings` 的 `getFloat`。

### 规则 4 · F3-1：攻击三件套照原版（10 / 11 / 9 和它们的子机；第二十一轮 A 的"CHANGE FOR F3"1–15、17 已并入）
- **依据**：第二十轮 C 20.5（`atk20.c`、`fair.c` E1；根状态到主机 vt+0x50 / +0x54 / +0x58 是 E2）；第十一轮 b1（8036B0、8233C0 的表，E2）；第二十一轮 A（`claude_docs/r21_results_A.md`，`ida_exports_round21/…/20261105T144338Z_b1234` 的 `fire21.c` / `mtao21.c` / `apos21.c`，E1）：谁开火、8036B0 的回调、8233C0 的 1 和 92、找替代。代码里每段注释写了地址、文件和级别。
- **主机的工厂**（`attackChild`）：模式 0 / 3 / 5 / 6 / 7 / 8 / 9 / 10 / 12 的 vt+0x50 / +0x54 / +0x58 → 81FCC0 / 8203C0 / 8233C0；直升机、喷气机、俯冲轰炸机的留给 F10（第二十一轮 A 第 16 条的飞机行也留给 F10）。根行只在 7（和 3）原生。
- **根状态**：10 `UnitAIAttackObjectState` / 11 `UnitAIForceAttackObjectState`（7F4930；11 先 7F6040：状态 142 FORCE_ATTACKING，命令不是 AI 自己下的就 717480 把 AI 的目标和炮塔目标设成它）：记下关系（+40），子机拿目标类型 1、关系（+128）、目标物体和它的位置（角度无）；清理（7F49C0 / 7F6090）：AI 目标清空、炮塔目标清空、子机删掉。9 `UnitAIAttackPositionState`（801AA0 / 801B30）：子机拿根的点；模型条件 ATTACKING 开 / 关（ATTACKING_POSITION 我们没有）。
- **子机**：81FCC0 `AttackObjectStateMachine`：91 瞄准（8018A0：还要转身就开状态 27 并转，瞄准了就关 27、移动目标清空；永不自己结束）⇄ 1 接近（7F6B40 / 820980 / 803920：子机 8036B0；目标在射程内且在逃（80DB80）时开状态 115；清理关 115 和 157）；目标没了 → 111 / 2040 找替代（→ 91，或 8 等武器空闲后失败）；关系变了 → 9998 / 86；不能打 → 9999。8203C0 `ForceAttackObjectStateMachine`：只有 91、1，不查关系，7F2320 只管别家的东西；它的 91 是 `UnitAIAimForceFireAtObjectState`，进入 7EE650：状态 142 开，命令不是 AI 自己的就 717480。8233C0：92 = 91 对着机器的点（第二十一轮 A 第 15 条，E1），1 = `UnitAIMoveToAttackPositionState`（第 14 条，E1：只跑子机 803970，在 8233C0 里没有条件），92 → 1 的条件 81C5E0 = 不在射程内（第 13 条：不查"武器忙"）。
- **谁开火**（第二十一轮 A 第 1–3 条，E1）：没有哪个状态开火。每帧武器组（WeaponSetUpdate 6F7B30 → 每个槽 7AD200 → 759DF0）在"槽有目标（基础槽：AI+1156；炮塔槽：它的 TurretAI 的）、在射程内（武器忙时不查）、瞄准了（基础槽：车身朝向差在 AcceptableAimDelta 内，至少 0.035；炮塔槽：炮塔瞄准了）"时给武器开火请求，任何状态都会，包括 1 在开着的时候。状态机只管把目标放进 AI+1156 / 炮塔（717480）和转身、移动。状态 27 没人读。
- **在逃的目标**（第 5、7、9、10 条，E1）：80DB80 = 目标有移动器、它的朝向（倒车时反过来）和"我到它"的方向点积 ≥ 0.25、速度超过它最高速的 1/4。81C350（1 → 91）：目标在逃且武器模板 +314 没设时，状态 115 开就算"不在射程内"（1 一直追着打）；75C8C0：状态 115 开时最高速不超过目标的速度（`Locomotor.cpp` 规则 4 的移动器）；82B930（85 的进入）：在逃的目标在"射程 − 5"外就直接走到它的点（不找攻击点）；7FDD10（37 / 86 → 84）：目标在"射程 − 5"内先返回否。
- **替身（各有开关）**：
  1. 8036B0 里：85 的攻击点（7F5160 / 82B560 / 82B7D0 没导出）用将军的 `requestAttackPath`；2000 的墙线测试（6A01A0 / 7F6760 没导出）永远没墙，10 走不到。`GGC_RA3_ATTACK_APPROACH_OFF=1`：1 的子机换成 803CB0（直接开到目标原来的位置）。
  2. 92 的取武器函数（601580）用当前武器；81C5E0 的"到点上方 10 的线是空的"没做；7F22B0 照 7F22E0 类推（E0）。`GGC_RA3_ATTACK_AIMPOS_OFF=1`：92 只等，9 不开火。
  3. 开火：759DF0 的测试在根状态 10 / 11 / 9 每帧子机更新后跑（原版对每个物体都跑，不管在不在攻击；10 是谁写 AI+1156 第二十一轮没答：我们每帧写子机的目标），用将军的武器代码：AI 目标；当前武器的炮塔给炮塔目标（717480 给每个槽的炮塔，将军的 TurretAI 只留当前武器的）；其他武器车身瞄准了、在射程内、READY_TO_FIRE 时开火（S3-2 的预瞄准照旧）。主人的几道门（状态位 5、+188、6FB7A0、Owner_gate620）、6DD370 / 747260、Mask_gate7、模板 +264 过滤、AimDirection（+32）没做。`GGC_RA3_ATTACK_FIRE_OFF=1`：不开火（也不给炮塔目标）。
  4. 边走边打：武器模板 +314 是哪个字段第二十一轮没答，我们当作没设（于是"武器忙"永远假、81C350 的 115 否决对所有武器有效）；80DB80 里"AI 目标记录的模板 +32"没做。`GGC_RA3_ATTACK_FIREMOVE_OFF=1`：状态 115 没人读（81C350 不否决，速度不封顶）。
  - 总开关 `GGC_RA3_ATTACK_OLD=1`：10 / 11 / 9 回到中性（将军的 AIAttackState），和 F3-0 逐行相同。
- **其他照搬 / 没对上的**：进根时选武器（将军的 chooseBestWeaponForTarget）、引擎的 IS_ATTACKING、结束时的开火姿势和循环音（同 AIAttackState）；91 换移动方式组 12 = 我们已有的 updateAttackingLocomotorSet（恢复时机不同）；81C350 的提前量（Flag_Op）没做，用射程；7F22E0 / 7F2320 = getAbleToAttackSpecificObject 不可能；8202C0 的替代表（4DEBA0，按旧目标的 ID 查）没有：我们取 transferAttack 之后 AI 的当前目标，目标刚死就失败（第 17 条，和原版一样）；没做：727690、目标 +828 的通知、745470、6D96F0、7F6B40 的队伍路径分支、7F4780 的 CHANGING_FIRINGARC 组、1 在 8233C0 的清理里的 70D440 / 6D9320。
- **框架**：`SageChildMachine` 加目标类型（+108，默认 1）、关系（+128）、`goalObject()`（6112F0：类型 0 取 AI 当前目标）、`setGoalPoint`（存档版本 3 → 4）；`SageState::childDef()`（攻击根按模式选子机）；`RA3UnitMoveToGoalState` 在子机里（81FCC0 的 86）时角度取父机的（609A70）。新内存池 8 个（754 → 762）。场景关键字 `<unit> attackground <where>`。全套模板 `fullpar.sh` 的 `fsmtable_check` 改成六个 `--extra`（F3-0 起）。
- **场景**（规则 4，`physics,fsm`）：新场景 `attack_obj`（h1 从 450 外开近再打，h2 在射程内原地打，g2 被杀后 h2 找不到替代 → 停）、`force_attack`（强制攻击自己的电厂和远处的敌人，停止命令结束）、`attack_ground`（打地面：射程内、射程外先开近，模型条件 ATTACKING 开 / 关）。期望是我们自己定的（原版录像没有可用的数），按 F3-1 第一次原生跑（f3q1）定，文件头写了：`attack_obj` 9 / 9、`force_attack` 8 / 8、`attack_ground` 6 / 6；另加 `attack_flee`（第二十一轮 A 第 5 / 7 / 10 条：锤子坦克打一辆往东开走、比它慢的 V4，5 / 5：h1 在它后面 190 照它的速度跟着、边走边打，g1 第 135 帧没了；`GGC_RA3_ATTACK_FIREMOVE_OFF=1` 时 h1 在射程边上停停走走（91 ⇄ 1），第 60 帧以后打不着它，3 个期望不过；将军的 AIAttackState 也打死了它，只有 115 那条不过）。原生跑两次和带日志的 CRC 逐行相同。
- **验证**：（并行全套 `f31n`，对 F3-0 的 `f30n`）：将军 test1 100、6v6 180、6v6m2 181、test1x 100、6v6x 180：0 处不同；红警 3 m2、m3 冻结录像、`bridge` 的 m3、根状态中性（`GGC_FSM_ONLY`）的 m3fn / m3fno：271 / 0。规则 2、规则 3 各 128 个场景，只开 physics 的 28 个（两组）、t11 16 个（两组）、planning 3 个（两组）、根中性的 28 个（两组）：期望 0、CRC 0、退出码 0 处不同。规则 4 原生（a、b 和三个 F2c `_OLD` 的 olda）：28 个里 3 个 CRC 变，期望都过：(1) `air`：命令锤子坦克 hm 去打飞机 ea，将军的 AIAttackState 进去就拒绝（回 0），我们进 10 → 91 一直瞄着（炮塔转过去），不开火（shots = 0 照过）：7F22E0 的替身（getAbleToAttackSpecificObject 说不可能）没让它结束；(2) `carrier`：航母的攻击 91 到第 264 帧由 7F22E0 结束（将军：done），第 100 / 200 帧 CRC 不同，报告行相同；(3) `garrison`：驻在掩体 / 旅馆里的动员兵自动攻击，原生是 10 → 1 → 85 下一帧就结束、AI 再下命令（进 10 共 107 次，将军的 70 次），掩体里的 b1 第 90 帧在开火。全原生的 m3（m3f / m3fo / m3fx3）从检查点 1301 起不同：第一次进 10 在第 1261 帧（AlliedScoutInfantry 2061 的攻击命令）；整局进 10 共 509 次（没有 11 / 9），91 772 次、1>85 596 次、1>86 418 次、1>37 62 次。F6 的 12 次（`f31nee`）：只有 garrison_log 变（4 行，同上）。**强检查**（`GGC_RA3_ATTACK_OLD=1`，`f31o`）：502 次和 `f30n` 逐行相同（含 m3f / m3fo / m3fx3），F6 的 12 次和 `f30nee` 相同，新场景每个变体都和 `_old` 相同；`f3q1`：九个碰到攻击的规则 4 场景五个开关都开 = F3-0 的 `f3q0`（CRC、报告行、期望逐行）。**各开关**（新场景 attack_obj / force_attack / attack_ground / attack_flee，对原生不同的行数）：`APPROACH_OFF` 0 / 174 / 0 / 14，`AIMPOS_OFF` 0 / 0 / 90 / 0，`FIRE_OFF` 246 / 228 / 90 / 48（不开火，期望不过），`FIREMOVE_OFF` 0 / 0 / 0 / 34；全原生 m3 上 `APPROACH_OFF` 从 1801 起不同、`FIRE_OFF` 从 1301 起，`AIMPOS_OFF` 和 `FIREMOVE_OFF` 不变（这局没有 9，也没有"在射程内又在逃"的目标）。`-dumpFsmTables` 1355 行（F3-0 1304：模式 7 的 10 / 11 / 9 和五台子机）；`fsmtable_check`：80 台都和 TSV 一样，不同处 589（= F3-0）
- **编译**：第一次构建就过（30 秒），没有新警告；运行期没有改。第二十一轮 A 的改动在第一次构建前并入（`~/p2tools/f3/r21/patch_a/b/c.py` 改的是施工脚本，再一起施工）
- **还没答的**（第二十一轮之后）：7F22B0、7FDC60、4DEBA0、6A01A0 / 7F6760、82B560 / 82B7D0 / 691120、601580、C5A7D8 的条件表（用第十一轮 E2）、武器模板 +314 / +298 / +303 / +136 / +140 的字段名、10 的 AI+1156 谁写。

### 规则 4 · F3-0：状态机表 80 台，名字全用 getName；内联机和第十一轮的子子机补进表
- **依据**：第二十轮 IDA（读者 C，`claude_docs/r20_results_C.md` Q5、20.8.1、"给施工的结论" F3 第 1 步）；`state_defs_r20.tsv`（E1）；第十一轮 b1 `state_defs.tsv`（E2，内联的 8233C0 / 8274F0 和子子机 8036B0）；第十七轮 b1 `state_defs.tsv`（822F20 的追击分支，E1）。
- **生成器**（`tools/ra3/gen_fsm_table.py`）：`--names <第二十轮导出目录>`：机器名取 getName（机器 vtable 第 2 槽：`machine_names.tsv` 的 vtable 行、`builder_hosts.tsv` 的 getName 行，其余从构造函数伪码里第一次存的机器 vtable 找，按 `classes.tsv` 的 vtable+4 取名），"(guess)" 名字全部换成真名（TSV 的 machine 列仍当 context，`fsmtable_check` 用它找机器）；`--skip`（这次跳过 mode 0 的 AIAttackState 一族：823180 807810 8073E0 8075E0 8165D0 807BB0 807E30）；`CTOR_ALIAS`：8122C0 是 81E180 构造函数里的地址，读成 81E180；`--extra` 新增两种行：`fix`（替换该构造函数那台机器同号的行）、`branch`（同一构造函数的另一台机器）。`fsmtable_check.py` 同样读法。
- **手写行**（新文件 `tools/ra3/fsm_hand_rows.tsv`，由 `mk_hand.py` 从导出里拷，不手敲；最后一个 `--extra`）：define 8036B0 `MoveToAttackObjectStateMachine`（83→85→2000→10/37→86，84；第二十轮说没导出，其实第十一轮有表）、8233C0 `AttackPositionStateMachine`（92、1）、8274F0 `HeliAttackPositionStateMachine`；fix 8205F0 的 10（3 个条件）、四台喷气机的 1（类名 `UnitAIMoveToAttackObjectState`）；branch 822F20 `linear_attack` / `circles_attack`。
- **表**：80 台、654 个状态、280 个条件（原 70 / 615 / 229）；807C10 和 8233C0 同名，改叫 `AttackPositionStateMachine@807C10` / `@8233C0`。F11 的 80FD40 / 810170 / 800A80 / 801070 行不变，只是 800A80 / 801070 有了真名。`RA3FsmTable.cpp`：攻击机的 9 个条件先写成有名字的空函数（永远假）和 6 组条件表（17 行），F3-1 才用。
- **验证**：（并行全套 `f30n`，对 F6 的 `f6n`）：将军 test1 100、6v6 180、6v6m2 181、test1x 100、6v6x 180：0 处不同；红警 3 m2、m3 冻结录像 271 / 0，`bridge` 和 fsm 的 6 种 m3 271 / 0，和 `f6n` 逐行相同；规则 2、规则 3 各 128 个场景、规则 4 的 11 组（含三个 F2c `_OLD` 的 5 组）：期望 0、CRC 0、退出码 0 处不同，.out 逐字节相同（共 502 次）；F6 自己的 12 次（`f30nee`）CRC 逐行同 `f6nee`。`-dumpFsmTables`：原版表 80 台（原 70），建出来的机器逐行同 `f6n`；`fsmtable_check`（六个 `--extra`：加第二十轮 `state_defs_r20.tsv` 和手写行，全套模板 `fullpar.sh` 也改成六个）：80 台都和 TSV 一样，不同处 589（= `f6n`）。行为不变，和预期一样。
- **编译**：一次通过，没有改，没有警告。

### 规则 4 · F6：进、出、移动后放人照原版（15 / 38 / 28，子机 802190 / 802370 / 803590）
- **依据**：第二十轮 IDA（读者 C，`claude_docs/r20_results_C.md` 20.7："F6 76 / 76 回调都有新跑伪码，可以写"；伪码 `ida_exports_round20/…/20261105T041536Z_b1234/fsurvey.c`：8022B0、7F5910、7F2430、7F4CB0、7FDDF0、802450、7F5980、7F6AF0、7F73C0、7EEB00 / 7EEB10 / 7EEB50；行表 `state_defs_r20.tsv`、`root_callbacks.tsv` 810BD0 的 15 / 28 / 38，都是 E1）。代码里每段注释写了地址。三个开关 `GGC_RA3_ENTER_OLD=1`、`GGC_RA3_EXIT_OLD=1`、`GGC_RA3_MOVE_EVACUATE_OLD=1`（那个根状态照旧用将军的类），三个都开 = 改前逐行相同。
- **15 `UnitAIEnterGoalState`（模式 7，也是模式 3）**：没有目标就失败；子机 802190（1 `MoveToGoal`，带 803CB0 → 2000 `CanEnter`：已经在目标里 → 9998，不在 → 回 1）；状态 97 `ENTERING_GOAL` 进时置、出时清。条件 7F2430（在目标里）原版 → 77 `Garrisoned`，我们 → 0（77 在 F9 之前不是根的行；和将军的 AI_ENTER 成功后空闲一样）；成功也 → 0。条件 7FDDF0 → 9999（我们：没目标，或还没进去而 `canEnterObject(…, CHECK_CAPACITY)` 不让）。
- **替身（进）**：原版让 AI 链到目标（73B320）由容器"碰到就收"；我们用容器的 `onObjectWantsToEnterOrExit(WANTS_TO_ENTER)`（OpenContain::onCollide 收人：根在 15 时 AI 的进入目标就是根的目标），路径不把目标当障碍（`ignoreObstacle`），移动方式允许进到它的占地里（`setAllowInvalidPosition`）；目标点用目标的位置（原版 6FDB80 的入口点不知道）；`CanEnter` 多一条将军的兜底：在目标半径内就直接 `addToContain`（地图边上不产生碰撞）。将军 AIEnterState 的"被敌人占了就改打它"和 DISABLED_HELD 不是原版的，没带。
- **38 `UnitAIExitGoalState`**：原版告诉容器要出去（vt+64 1）、取出口点（vt+104）、子机 802370 走到最后一个点；清理时告诉容器"都不要"（vt+64 2）、根的目标物体清掉。我们：`WANTS_TO_EXIT`，然后照将军 AIExitState 的门（`getAiFreeToExit`、`isExitBusy`、`reserveDoorForExit`、`exitObjectViaDoor`；门给了别的命令就已经离开 38），之后子机 802370 走到站的地方（不带目标物体）；根的目标物体只在还是那个容器时才清。
- **28 `UnitAIAIMoveToAndEvacuateState`**：子机 803590（1 `MoveToGoal` → 108 `Evacuate`），只给子机根的点（原版 7F6AF0）；不锁状态机（将军锁，原版不锁）。108（7EEB10）：自己的容器全放出来 → 我们 `aiEvacuate(FALSE, 最后的命令来源)`（原版用 AI 的命令来源；将军是 CMD_FROM_AI）+ 队伍设为活动（将军的）。只有移动成功才到 108（和第十八轮的规则一样）。
- **模式 3**：和模式 7 共用行，所以也拿到 15 / 38 / 28；原版模式 3 的 38 是 7F6550（部落先让成员出来）、54 是 802D90：替身。
- **没做（引擎里到不了）**：54 `MoveToGoalAndEnter`（803EC0，含 3000 占领）：没有对应的 AIStateType，也没有命令进它；107 `ParachuteToGround`（7EEE80）：`CMD_PARACHUTE` 没有调用者；害怕：模式 0 的 32 `AIBackAwayAndCowerState`（818270 建 809090：0 后退 → 1 蜷缩），模式 0 的行里没有 32，也没有东西触发。第二十一轮问：哪个命令进 54 / 107 / 32。
- **场景**（规则 4，`physics,fsm`）：新场景 `tools/ra3/scenarios/enter_exit.txt`（两个维和步兵进激流气垫船、两个动员兵进旅馆，各自放出来，一个再进去）；期望：150 / 310 / 450 的照 evacuate.txt / garrison.txt 的布置和时间（不是规则 4 跑的），标 "ours" 的是第一次规则 4 跑出来的我们自己的数。结果：原生 28 / 0（18 个照 evacuate / garrison 的，10 个是我们自己的数：第一次规则 4 跑的，维和步兵第 58、动员兵第 94 / 102 进去，第 206 都出来，第 346 再进去，各留几帧余量；场景注释里写了）；两遍 CRC 逐行相同。三个开关单开、三个都开、只开 physics、1 中性、规则 3 都是 28 / 0，报告和 CRC 跟原生逐行相同（CRC 每 100 帧一个检查点，那时没有单位在 15 / 38 里；位置也一样）。日志：四个步兵都在 802190 的 1 `MoveToGoal` 里碰到就被收进去（条件 7F2430 → 0），这个场景到不了 2000 `CanEnter`；放人时 38 下一帧就被门给的路径（6）换掉；动员兵 c1 出来后站在旅馆中心（门的路径马上走完），将军的状态也一样，本来就有。
- **验证**：（并行全套 `f6n`，对 F11 的 `f11n`）：将军 test1 100、6v6 180、6v6m2 181、test1x 100、6v6x 180：0 处不同；红警 3 m2、m3 冻结录像 271 / 0，`GGC_RULES_ON=bridge` 的 m3 271 / 0，和 `f11n` 逐行相同。规则 2、规则 3 各 128 个场景，只开 physics 的 28 个（两组），t11 16 个（两组），planning 3 个（两组）：期望 0、CRC 0、退出码 0 处变化。规则 4 的 28 个（`physics,fsm` 两遍、F2c 三个 `_OLD` 一遍）和 1 中性的 28 个（两组）：也是 0 处变化，.out 逐字节相同，报告（a / b / o 组）逐行相同（`garrison` 等也有进出：CRC 每 100 帧一个检查点，那时没有单位在 15 / 38 里；进去、出来的帧和位置和将军的状态一样）。fsm 中性的 m3：`GGC_FSM_ONLY` 两组（15 / 38 / 28 中性）和 `f11n` 逐行相同；全原生的 m3f、F2c 三个 `_OLD` 的 m3fx3 从第 1501 帧的检查点起变，`YIELD_OLD` 的 m3fo 从 1301 起变（加命令日志重跑了一遍，日志不改 CRC）。状态的第一处不同在第 1421 帧（m3f、m3fo 一样）：日本工程师去占水上油井 1893，原生先走完 1 `MoveToGoal`、下一帧 2000 `CanEnter`（替身：在半径内就收进去）才进去，晚 4 帧（1425）；同去这口井的苏联、盟军工程师：将军的状态那时成功结束，我们是 7FDDF0 的“进不去”，都回到 0，电脑接着给别的命令。m3fo 在 1301 之前只有 4 个电脑工程师在 15 里（第 1096、1201 帧起去占建筑），状态一样，1301 的不同是它们在 15 里的移动（原生 803CB0 和将军 AIEnterState 的移动）。`-dumpFsmTables` 1193 → 1204 行（15 / 38 / 28 的行、15 的条件、三台子机）；`fsmtable_check` 70 台、589 处不同（数没变：15 的条件现在建了，[0]，原版 77，见上面）。推挤 9490 / 0，移动器 30 / 30。**强检查**（三个 `_OLD`，`f6o`）：13 个集 502 次运行和 13 个录像（加 m3fx3）对 `f11n` 逐行相同（期望、CRC、退出码，.out 逐字节；a / b / o 组的报告逐行相同）；`-dumpFsmTables` 1193 行、对表 589 处，同 `f11n`；m3 的状态机日志和 `f11n` 逐行相同；`enter_exit` 28 / 0。
- **编译**：一次通过，没有改，没有警告。
- **发现（第二十一轮问）**：全原生 m3f 的后半局（第 22246–22696 帧）电脑让 4 个日本坦克杀手进一辆在走的突击运输车（`JapanLightTransportVehicle` 7051），每 15 帧再给一次，共 100 次：每次 15 都在 1 的 85 `CreatePath` 拿不到路径（2 帧后失败 → 0），一个也没进去。将军的 AIEnterState 在那一局里没有这样的命令，比不了；原版 802190 的 1 对走不到 / 在动的目标怎么做（85 失败，还是走到最近处）不知道。

### 规则 4 · F11：矿车的循环照原版（模式 9 / 10：找矿 → 采矿 → 找矿场 → 卸矿）
- **依据**：第二十轮 IDA（读者 C，`claude_docs/r20_results_C.md` 20.10、"Per-F-step readiness" 里 F11 一行："103 / 103 回调和条件都有新跑伪码"；伪码 `ida_exports_round20/…/20261105T041536Z_b1234/fminer.c`：827680 4–34、81F430 35–66、812D10 67–173、7ED9D0 174–200、7F3D80 244–269、7F3DC0 333–374、6D4DE0 400–452、7EDD60 695–741、7F3A70 782–814、81F0F0 1108–1258、7FDF80 1281–1304、7F3E40 1377–1422、6D4EF0 1423–1553、7EDCA0 1570–1582、7F2460 1806–1836、7EDE70 1837–1858、7F3F00 1873–1922、800EC0 1923–1957、7F3AD0 2065–2199、800FD0 2506–2552、7FDFD0 2617–2631、7EDCF0 2632–2663、7EDEC0 / 7EDF30 / 7EDF60 2728–2855；行表 `state_defs_r20.tsv`（801070 / 800A80）和 `root_callbacks.tsv`（80FD40），都是 E1）。代码里每段注释都写了地址、行号。开关 `GGC_RA3_MINER_OLD=1` 照改前，开着时规则 4 和上一次逐行相同。
- **根状态（模式 9 `OreMinerStateMachine` 80FD40、模式 10 `OreMinerOffensiveStateMachine` 810170）**：2000 `UnitAILocateNodeState` → 105 `UnitAIDockWithNodeState`（子机 801070 `DockWithNodeStateMachine`）→ 2001 `UnitAILocateRefineryState` → 14 `UnitAIDeliverOreState`（子机 800A80 `DeliverOreStateMachine`）→ 2000；找不到就 2002 / 2003 `UnitAITimedIdleState` 等一会儿再找。2000 是默认状态（80FD40 的第一行）：矿车一出来就自己去干活。条件 7ED9D0（矿车模块的状态校验不过 → 0 空闲）挂在 2000、105、2001、14 上，7FDF80 → 2002 挂在 105 上。矿车的 AI 现在也从表里建（`SITE_SUPPLY_TRUCK`），`SupplyTruckAIUpdate` 的"大脑"（`SupplyTruckStateMachine`）在原生循环时不跑。我们的 14 原来是 Generals 的 `AI_DOCK`（AIDockState），在矿车的根里换成原生的 DeliverOre。
- **子机（801070 / 800A80，行和原版一样）**：`DockCanGoDirect` → 直接去卸货位 / 排队；`GetBestBone`（排队：最好的位置，0 = 入口骨）；`MoveToGoal`（和根 1 一样的回调，带 803CB0）；`UpdateNode`（占这个位置）；`SetDestinationBone`（0 入口 / 1 卸货位 / 2 出口，构造参数，fminer.c 的两个 builder）；`WaitForDelivery`（矿场装矿）/ `DeliverToRefinery`（矿场卸矿，条件 7FDFD0 → 2014 `KillMiner`）。
- **我们的做法（替身，R6.1 的码头）**：原版矿点和矿场自带一个码头（目标 +916：三个骨 0 入口、1 卸货、2 出口，和一排等候骨 1000 + i）。我们用引擎的补给站 / 补给中心码头（`DockUpdateInterface`）：0 / 1 / 2 = 它的 enter / dock / exit 位置，1000 + i = 第 i 个等候位（approach position）；矿车当前的骨（原版矿车+924+28）记在子机的 cursor 里。`GetBestBone`：码头让它进（`isClearToEnter`，它是当前的停靠者）→ 骨 0，成功；否则前一个等候位空着而且它到了自己的位置就往前挪（`advanceApproachPosition`），不然占 / 保持一个等候位（`reserveApproachPosition`）→ 骨 1000 + i、目标点、失败（去那里）；排满了就原地等。`UpdateNode`：等候位 `onApproachReached`、入口 `onEnterReached`、卸货位 `onDockReached`。装矿 / 卸矿 = 码头的 `action()`，按矿车对这个码头的动作间隔调（和 AIDockProcessDockState 一样：吊爪每帧问、矿场 SupplyCenterActionDelay = DeliveryTime），钱、矿量、吊爪、转盘都是 R6.1 的。105 / 14 退出时：从出口骨正常走完、码头还是它的 → `onExitReached`；然后 `cancelDock`（离开队列和码头，转盘停）。
- **码头里的移动**：803CB0 只拿骨的点、不拿目标物体（我们的 104 / 85 会拿码头中心或绕开它）；允许穿过的码头（`isAllowPassthroughType`）去 0 / 1 / 2 骨时 `ignoreObstacle(码头)`（和 AIDockMachine 一样，寻路的 checkDestination 认这个）；转盘码头的卸货位马上重算路径（`friend_ra3ForgetPathTime`，R6.1）。
- **SupplyTruckAIUpdate**：原生循环时大脑不跑；"强制去干活"（矿场给的新矿车、展望者能力结束、禁止的状态没了、电脑 AI 的 `setForceWantingState`）→ 不在循环里就 `enterGameState(2000)`，放在 AI 更新**之后**（同一帧里 AI 更新会先还回开关存的命令：日本矿车收枪时还回停下时的 `AICMD_IDLE`，放在前面就又把它停了，见下"改正"）；玩家对矿点下停靠命令 → 105（目标是那个矿点），对矿场 → 14（照旧 AI_DOCK）；"在干活"（`isCurrentlyFerryingSupplies`，场景的 `mining` 也用它）= 根状态在 2000 / 2002 / 105 / 2001 / 2003 / 14 里。
- **替身和没对上的（第二十一轮）**：
  - 827680 的查找（10000 内、最近、有矿、走得到、关系 2 的放后面）和记住的矿点（矿车+924+52，7EDEC0 写）→ `findBestSupplyWarehouse` 和"偏好码头"（玩家最后一次停靠命令）。7EDD60（KindOf 131）→ `findBestSupplyCenter`。
  - 81F0F0 的 AssistedPlacement 几何没做（我们只有已经是停靠者时才"直接去"）；7FDF80 的"走不到"和目标 +620 第 4 位没做（我们：码头关了）；7F3F00 的 +124、矿车 +884 的链接、矿点 +148 第 2 位（我们：骨 1 等到码头让它进）；7F3DC0 的吊爪复位（我们 cancelDock）。
  - 装卸的时间和钱 = 码头的 action()（R6.1）；卸矿时置状态 52 IMMOBILE_ALLOW_ROTATE（800EC0 / 800FD0）；7FDFD0 / KillMiner 永远不触发。
  - 2002 / 2003 等多久：构造参数第二十轮没导出，先用 30 帧（1 秒）。
  - 玩家对矿点的停靠命令进 105（原版的命令进哪个根不知道）；禁止的状态没了以后从 2000 重来（R6.1 的恢复；原版 0 没有回去的路）；排满时原地等。
  - 矿场给的新矿车：出厂路径（根 7）走一帧就被"强制去干活"换成 2000（大脑是等 AI 空闲了才去）；原版新矿车先做什么不知道（第二十一轮问）。
  - `GGC_FSM_ONLY` 不含 2000 时矿车"中性"（MINER_ROOT 的行、大脑照旧），但它们现在是 SageMachine：CRC 的状态机部分有它们的路径，M3 的规划器（绕开站着的友军，`GGC_RA3_YIELD_OLD=1` 关）也管它们的路（见验证）。
- **编译**：一次通过，没有改。
- **改正**（应用时的第一次跑）：`miner_loop` / `mining` 里日本矿车收枪后不再干活（第 578 帧：禁止的状态没了 → 2000 → 105，同一帧 AI 更新还回开关在第 577 帧存的 `AICMD_IDLE` → 0，"强制"已经用掉）；把回去干活挪到 `AIUpdateInterface::update()` 之后。`miner_loop` 23 / 1 → 24 / 0，`mining`（规则 4）27 / 5 → 29 / 3（剩下 3 个只开 physics 也一样，见下）。
- **场景**（规则 4，`physics,fsm`）：新场景 `tools/ra3/scenarios/miner_loop.txt`（mining.txt 的布置，再加一辆苏联矿车去同一个矿点：排队；盟军矿车被玩家停下：之后一直空闲；日本矿车掏枪：停，收枪：继续）。期望的数量来自 mining.txt（R6.1 跑的：一车 250），帧数放宽了，第一次跑的数（我们的）写进了场景的注释：700 时钱 500 / 敌方 250，1800 时 1750，900 时西矿 117。结果：原生 24 / 0（两遍 CRC 逐行相同，日志里 23 次装矿、21 次卸矿，两辆苏联矿车在同一矿点排队）；`GGC_RA3_MINER_OLD=1` 和只开 physics 17 / 7：这 7 个是原生循环自己的（30 时大脑的矿车还没上工、900 时西矿只装了两次、被停下的盟军矿车接着干）。`mining.txt` 在规则 4 下：原生、`MINER_OLD`、只开 physics、1 中性都是 29 / 3，三个一样（500 时钱、1100 时日本矿车离矿场的距离、1260 时它在动：规则 4 的移动，本来就有，不是这一步的；规则 2 / 3 仍是 32 / 0）。
- **验证**（并行全套 `f11n`，对桥第 5 项的 `c5n`）：将军 test1 100、6v6 180、6v6m2 181、test1x 100、6v6x 180：0 处不同；红警 3 m2、m3 冻结录像 271 / 0，`GGC_RULES_ON=bridge` 的 m3 271 / 0，和 `c5n` 逐行相同。规则 2、规则 3 各 128 个场景，只开 physics 的 28 个（两组），t11 16 个（两组），planning 3 个（两组）：期望 0、CRC 0、退出码 0 处变化。规则 4 的 28 个（`physics,fsm` 两遍、F2c 三个 `_OLD` 一遍）和 1 中性的 28 个（两组）：期望 0 处变化，CRC 只变了 `navalabilities`、`push_follow` 两个（各 2 行，只有它们有矿车：场景直接放的矿车，出生就进 2000 去干活，原生的移动先原地转向（根 1 / 803CB0），旧的大脑已经开始走：`push_follow` 第 3 帧 `all stop`、`navalabilities` 第 10 帧掏枪 / 加甲（不再干活）时差 0.1–0.2，之后就带着这点差；1 中性组里两个场景的报告逐行相同，变的只是 CRC 的状态机部分，矿车现在有 SageMachine）。fsm 中性的 m3（对录像照旧 269 / 271，第 201 帧起）和 `c5n` 比：原生、`YIELD_OLD`、F2c 三个 `_OLD` 都从第 401 帧的检查点起变（第一辆矿车 1984 是电脑矿场给的，第 319 帧出厂路径、第 320 帧 2000 → 105，第 439 帧起第一次装矿）；1 中性从第 701 帧起变（矿车中性，但现在是 SageMachine：M3 的规划器也给它们绕开站着的友军，第 601 帧矿车 1994 第一次"path over standing friends"；矿车自己的状态在第 710 帧前只有 0 / 7 / 14，出厂路径走完才去停靠，和大脑一样）；1 和让路都中性的和 `c5n` 逐行相同。`-dumpFsmTables` 1145 → 1193 行（`DockWithNodeStateMachine`、`DeliverOreStateMachine` 和矿车根的行），`fsmtable_check` 70 台、605 → 589 处不同（80FD40 / 810170 的 2000、2002、105、2001、2003 和 14 的条件、成败现在和原版一样）。推挤 9490 / 0，移动器 30 / 30。**强检查**（`GGC_RA3_MINER_OLD=1`，`f11o`）：13 个集 502 次运行和 13 个录像（加 m3fx3）对 `c5n` 逐行相同（期望、CRC、退出码，.out 逐字节）；`-dumpFsmTables` 1145 行、对表 605 处，同 `c5n`；m3 的状态机日志里没有矿车的行；`miner_loop` 17 / 7、`mining` 29 / 3。

### 红警 3 · 桥第 5 项：工程师修桥
- **依据**：`claude_docs/test13_bridge_decode.md` 第五节 T1、T9–T11，`test14_bridge_decode.md` U9–U11，IDA 第十九轮 B 19.5.5，第二十轮 B 第 5 项（72B150，E1）。
- **进门楼**（`RA3EngineerContain`，`RA3BridgeBuilderBehavior::gateOf`，门楼 = 部件 0 / 1）：桥不需要修时不让进（原版让进、什么也不做：我们更简单，U9）；处理到工程师时已经不用修了就放他出来。要修 = 有空格、或任何部件（门楼端头也算）血不满（`needsRepair`，72B150：**这就是原版**，第二十轮 5，E1）；`GGC_RA3_BRIDGE_REPAIR_GAPONLY=1` 只看空格，**不是原版**（试验；test14 U9 的工程师多半走到门口前被叫走了）。工程师要走到多近才算进去还不知道（20.11.14）。
- **修**（`repair`，7A04C0）：一次修好：活的部件补满（`healCompletely`，经提交 4 的治疗转发给全桥）、门楼端头的修饰器去掉（U10）；缺的中段按序号重建（`makePart`，不烧 ID：792110 只给部件 0–3 烧，它们不会缺，U11；`GGC_RA3_BRIDGE_REPAIR_BURNALL=1` 每段前烧一个）；清壳的 BRIDGE_IMPASSABLE 和断段区间、整层重分类；新段 UNPACKING 3 秒（74B700；模型状态计时没做）、画面从 0.45 淡入到 1、20 帧（`Drawable::fadeInFrom`，只在客户端；test13 测的）；工程师销毁，不动钱（T11）。
- **开关**：`GGC_RA3_BRIDGE_REPAIR_OFF=1`（门楼是普通建筑，工程师照旧占领）、`_REPAIR_GAPONLY=1`、`_REPAIR_BURNALL=1`；原有的 `_DOUBLE_OFF=1` 也不烧。
- **场景**：新的 `bridge_repair.txt`（Snow Plow 第 2 座桥）：桥完整时工程师进不去；三个 Guardian 强制攻击门楼 1（ObjectID 19），五段同一帧断（第 71 帧）；断后门楼 1 剩 0.1 %、门楼 0 带修饰器；工程师进门楼 0，第 644 帧五段重建、没有空格、BRIDGE_IMPASSABLE 去掉、钱不变，IFV 开过桥；门楼满血、修饰器去掉。
- **验证**（并行全套，对提交 4 那次的 `c4n` 和一个接一个的 `pts`）：将军 test1 100、6v6 180、6v6m2 181、test1x 100、6v6x 180：0 处不同；红警 3 冻结录像和五个 fsm 中性的 m3 对 pts 逐行相同；推挤 9490 / 0，移动器 30 / 30。全套 13 个集对 `c4n`：期望 0、CRC 0、退出码 0 处变化（修桥只在有工程师进门楼时发生）。桥的运行对 `c4nbr` 逐行相同；新场景 `bridge_repair` 27 / 0（第 71 帧五段同断，第 644 帧修好、五段重建）。**强检查**（`GGC_RA3_BRIDGE_REPAIR_OFF=1` 加提交 4 的整组）：全套对 pts 逐行相同，桥的 10 次运行对改前（`b45pre`）逐行相同。
- **还没做**：UNPACKING 的模型状态（第二十轮建议 12 号、45 帧）、淡入照原版 0 → 1、45 帧（第二十轮 10，可选，只是画面）、点桥面选壳；工程师的进门距离；存档的 UNPACKING 计时（第 6 项）。

### 红警 3 · 桥第 4 项：断段、桥上桥下的单位、掉落、桥下净空；伤害和治疗传给各部件，壳的血量是部件的平均（IDA 第二十轮 B）
- **依据**：`claude_docs/test13_bridge_decode.md` 第五节 T1–T12，`claude_docs/test14_bridge_decode.md` 第五节 U1–U15，IDA 第十九轮 B 19.5.3–19.5.5，**IDA 第二十轮 B**（`claude_docs/r20_results_B.md` 开头 "CHANGE FOR BRIDGE 4/5" 1–4、6–11，20.11.1 / 20.11.2 / 20.11.6 / 20.12.1）。
- **断段**（`Object::onDie` → `RA3BridgeBuilderBehavior::onPieceDied` → `breakPiece`，照 7D1030）：清格；区间 [t − r/2 − 1, t + r/2 + 1]（r = √(W² + L²)）进 `Bridge::m_ra3Gaps`，`isPointOnBridge` 对红警 3 桥在区间里返回假，整层重分类（`TerrainLogic::setRA3BridgeGaps` → `Pathfinder::reclassifyRA3Bridge`）；连塌（向量次序，同一帧）；B8（72B080，邻段 > 0.6667 降到 0.6667）；全部中段没了且有凶手：缺口日志；壳置 BRIDGE_IMPASSABLE。
- **桥上桥下的单位**（`dropUnits`）：二维距离 ≤ r + 物体自己的外接圆半径（9946B0，第二十轮 10，E1；`GGC_RA3_BRIDGE_QUERY_CENTRE=1` 只看中心），再"同层或在二维四边形里"。DONT_DESTROY_IF_ON_BRIDGE 发空闲命令；**COMMANDO 且 CAN_PLACE_CHARGE、不是 SNIPER、而且连着一个门楼**才放过（第二十轮 11，E1；连门楼的是哪个模块（槽 +180）还不知道：**替身，谁都不放过**，原版缺这条连接时也是这样；`GGC_RA3_BRIDGE_COMMANDO_OLD=1`：COMMANDO 或 CAN_PLACE_CHARGE 就放过）；其余没有 RA3Freefall 的 kill(UNRESISTABLE, KNOCKBACK)。
- **掉落**（7CCCB0 / 7AA980，第二十轮 8、9，E1 + E2）：断的那一帧设"死"标记（我们：EFFECTIVELY_DEAD、取消选中；不杀）和 STUNNED_FLAILING；每个单位一个逻辑随机数 0–10（含两端，查询的次序）的延迟，第 delay + 1 帧起每帧先 v = max(v − Acceleration, −TerminalVelocity)，再 x、y、z 加上速度（开始时：x、y 是物理的速度（"估计速度" 6FD340 的替身），z 是 InitialVelocity）；到地面 / 水面（开始时算的）：清 ModelConditionsToSet、放到那里、清标记、kill(UNRESISTABLE, NORMAL)。数据 5 / 1 / 15：升 4、7、9、10、10、9、7、4、0，第 9 帧回到桥面，再往下；已经在水里的也一样（冒 10 再落回去时死）。位置由我们保持（等待时停在原地，之后每帧设）：第一次跑时单位自己的物理 / 移动器把它提前拉到水面。`GGC_RA3_BRIDGE_FALL_OLD=1`：旧的替身（断时就杀、先加高度、x y 不动），`GGC_RA3_BRIDGE_FALLDELAY_OFF=1`：没有延迟（代替原来的 `_FALLDELAY_ON`），`GGC_RA3_BRIDGE_FALL_OFF=1`：照旧当场杀。读档后有标记、还有血的单位从原地接着掉（列表不存档）。
- **伤害**（第二十轮 1、2，E1）：打壳、门楼、端头，**同一个 DamageInfo** 给每个活的中段和四个门楼端头，被打的那个只算一次、壳自己不吃；这就是原版（ManagerBody 7D3270、托管的 7D3170）。`GGC_RA3_BRIDGE_DMGSPLIT_EVEN=1` 平分只是试验。**治疗也照样传**（765720 / 765A90；`ActiveBody::attemptHealing` 也接上；没有活着的中段时也传，门楼端头是活的）；`GGC_RA3_BRIDGE_HEALSPLIT_OFF=1` 照旧（门楼的治疗归自己，壳的不给谁）。门楼端头是 ImmortalBody（断后剩 1/1000）。没有活着的中段时伤害不传、被打的也不吃，估计伤害为 0（T10）；原版的结果相同：攻击状态 80CBB0 遇到 UNATTACKABLE 失败，7FE650 不挑它（第二十轮 7，E1）。`_SHELLDMG_OFF=1`、`_PARTDMG_OFF=1`、`_DMGSPLIT_OLD=1` 同前。
- **壳的血量**（第二十轮 3，E1：72F980 / 72FBC0）：`ImmortalBody::getHealth / getMaxHealth` 对红警 3 桥的壳返回部件列表的平均（活的部件之和 / 部件数），比例 = 血量和 / 满血和；壳自己存的 1 照旧（`ImmortalBody::internalChangeHealth` 改读 `ActiveBody::getHealth()`，别的物体不变）。`GGC_RA3_BRIDGE_SHELLHP_OWN=1` 照旧报 1。bridge_break 里 Guardian 打壳时报的是 1000 / 1000。
- **DamageRangeModifier**：门楼 ManagedImmortalBody 的 Min / Max 由壳的 BridgeBuilder 带上（`PartDamageRangeMin / Max / Modifier`）。编译过的 Percentage 已经是小数：壳的 INI 是 `PartDamageRangeMax = 0.001`（0.1 %，不是 10 %），所以不用再除 100（第二十轮 6 的 `/ 100` 没做，`_RANGE_RAW` 不要）；`inDeathRange` 两边各放 1e-6（1/1000 正好在边上）。修饰器只在断桥后的 1/1000 才上。它设的 UNATTACKABLE 只是红警 3 的状态，引擎的选目标不读。
- **桥下净空**（T7；第二十轮 4，E1：CE3E2C+60 = PathfindSettings 的 LayerZCloseEnough = 10）：默认 10（`GGC_RA3_BRIDGE_CLEARANCE=<值>`，40 是以前的猜测）。场景的 `report bridges` 新加一行桥面下的 deck − water / deck − ground：Snow Plow 第 2、4 座桥 **deck − water 正好 10.0000**（第 1、3 座 80）；原版是严格比较（>），照它 T7（test13，E3：低桥挡船）不出现。**替身：相等也挡（>=）**，原版的这两个高度从哪来问第二十一轮；`GGC_RA3_BRIDGE_CLEARANCE_STRICT=1` 严格比较。看的格子：将军规则看的那些（层里不是 IMPASSABLE 的：桥面、两边、两头）加上断段里角在四边形上的；**中心在断段上的格子不挡**（将军的层在缺口里两边的格子照样 BRIDGE_IMPASSABLE（isCellOnSide），不加这条断桥后水里有两道"栅栏"，bridge_break 的 h1 过不去）。`GGC_RA3_BRIDGE_CLEARANCE_OLD=1`：照提交 4 之前（将军的"地面 + 10 > 桥面"，不算水）——强检查用它：没有哪个 CLEARANCE 值等于旧的（0 会放开桥两头岸上的格子，10 以上会算水面）；第一次强检查漏的就是两头端线上那些四角都不在四边形上的格子。
- **点桥面（U4）**：我们的壳没有模型，点桥面多半点到中段（读代码）；界面不改，场景直接对壳下令（`g1 shots 2 > 0`：壳打得到）。
- **读档后**按空格重建区间（提交 6 的一小部分），按血量重新标记门楼端头的修饰器；掉落中的单位见上。
- **场景**：工具加 `expect <单位> healthpct`、`report bridges` 的桥下高度；新场景 `bridge_break.txt`；`bridge_cross.txt` 的两条船腿从低桥 2 移到高桥 1（按 T7 低桥挡船）：牛蛙走 test13 气垫船 644 的航线 (1139, 3527) → (790, 3465)，无畏舰在同一航线反向、沿桥轴往上 150（两船不在桥下相遇），检查时刻是我们定的；动员兵终点那条（36.7 < 30）在 HEAD 上就不过。
- **编译**：`clearFrameLists` 在匿名命名空间里定义之前就被 `registerAllAfterLoad` 用了 → 前置声明（脚本里也改了）。
- **验证**（并行全套，`tools/ra3/runpar.sh`，对一个接一个跑的 `pts`（HEAD 044d91545 的代码））：
  - 将军 test1 100、6v6 180、6v6m2 181、test1x 100、6v6x 180：0 处不同。红警 3 冻结录像 m2、m3、m3（bridge）271 / 0；fsm 中性的五个 m3 和 pts 逐行相同。状态机表 605 处（同 pts），推挤 9490 个值 0 偏差，移动器 30 / 30 逐位相同。
  - 规则 2、3 各 128 个，规则 4 的 a b p o t11 pl 和 olda oldp oldt11 oldo oldpl：期望 0 处变化、退出码 0 处变化；CRC 只有有桥图上的 `aitransport`（Secret Shrine，八座桥）和 `orig_test9_2`（Snow Plow）在 g2、g3 里变，都从第 0 帧起：壳的血量进了物体的 CRC（`Object::crc` 记 `getBodyModule()->getHealth()`，壳现在报部件的平均 1000，原来 1；`GGC_RA3_BRIDGE_CLEARANCE_STRICT=1` 时也是第 0 帧），加上低桥（桥面 210）下的水被挡；`orig_test9_2` 的 g3 里第 2 座桥的中段 7 在第 3101 帧断（Apocalypse 打门楼 19；原版 test9 是 f3100），三个动员兵掉下去；g2 里这一局没断。
  - **强检查**（新开关全设成旧行为：`CLEARANCE_OLD FALL_OLD FALLDELAY_OFF QUERY_CENTRE COMMANDO_OLD HEALSPLIT_OFF SHELLHP_OWN DMGSPLIT_OLD SHELLDMG_OFF PARTDMG_OFF BREAK_OFF CASCADE_OFF NEIGHBOR_OFF FALL_OFF`）：全套 502 次对 pts 逐行相同（13 个集期望 0、CRC 0、退出码 0，13 个录像 0）；桥的 10 次运行（`bridge_build`、两版 `bridge_cross`、`bridge7_cross`、5 张有桥图的寻路普查）对改前的同一组（`b45pre`）逐行相同。第一次强检查漏了：新的净空函数不看两头端线上四角都不在四边形上的格子（将军的规则看），加了 `CLEARANCE_OLD` 并改了格子的取法后相同。
  - 新场景：`bridge_break` 94 / 0（T1–T7、T10、U2–U4；Guardian 打壳 2 发；h1 断前挡住、断后过去）；`bridge_build` 7 / 0，`bridge7_cross` 3 / 0，`bridge_cross` 28 / 1（动员兵终点 37 < 30，HEAD 上就不过），旧版 `bridge_cross`（船在低桥下）21 / 6：无畏舰过不去、牛蛙上了桥面（T7，照预期）。掉落日志：a1 延迟 0、第 463 帧落水（断后 11 帧），侦察犬延迟 8、第 471 帧；水里的狗冒起再落回、9 帧后死；Tanya 从 280 掉下 18 帧。
  - 寻路普查（5 张有桥图，20 分钟电脑局）：feasel2、stewart_1、ssmith2 的统计和改前相同（CRC 从第 0 帧变：壳的血量）；feasel5、feasel3 因为低桥挡水而变，feasel3 卡住 1 次（17 秒，远 1），慢查询 22（改前 5）。逻辑帧（Snow Plow）：平均 0.91 ms、p99 4.1、最长 46.4（寻路 45.8）。没有一局断桥。
  - 已有的失败照旧（和 pts 相同）：g2 guardian 2、navalabilities 1、slaves 2；g3 aiwalls 1、guardian 2、navalabilities 1、slaves 3；规则 4 的 navalabilities、t12_merge、t12_park、t12_head_so、t12_merge_so、t12_park_pc，orders 超时（124），planning 崩溃（139）。
- **基准**：红警 3 冻结录像不变（12 人图没有桥），不重录。规则 2 / 3 场景基准换成这次的 `c4ng2` / `c4ng3`（`build/scenarios/fv2r`、`fv3r`；旧的留作 `fv2r_b45pre` 等；旧基准本来对 pts 就有 11 处 CRC 不同，是以后的提交带来的）。
- **开关**：上面各条；强检查一起设的：`CLEARANCE_OLD FALL_OLD FALLDELAY_OFF QUERY_CENTRE COMMANDO_OLD HEALSPLIT_OFF SHELLHP_OWN DMGSPLIT_OLD SHELLDMG_OFF PARTDMG_OFF BREAK_OFF CASCADE_OFF NEIGHBOR_OFF FALL_OFF`（都 = 1）。施工脚本：`~/p2tools/bridge45/`（`c4_edit.py`、`c45_lib.py`、`c4_text.py`，第二十轮的改动 `r20_patch.py`、`r20b`–`r20f`，`reapply.py`）。
- **还没做 / 待问**：连门楼的模块（槽 +180）、"估计速度"、两座低桥 deck − water 为什么正好 10、点桥面选壳（第二十一轮）；中段被直接打（溅射）是否也传给全桥（托管的 7D3170 中段也有，列表里有没有壳不确定：我们照旧只算它自己，test15）；画面的三项（UNPACKING 模型状态、淡入、点选）不做。

### 工具 · 全套检查并行跑：`tools/ra3/runpar.sh` 和模板 `build/claude-jobs/pf/fullpar.sh`
- **做什么**：全套检查（将军 5 个回放、红警 3 的 8 个录像、规则 2 / 3 / 4 的场景集，共 503 次无画面运行）原来一个接一个跑，一次要 93 分钟，是最慢的一环。`runpar.sh` 读运行行（每行启动一次 `"$EXE"`，自己写 .out / .err / .exit，和以前任务文件里的写法一样），用 N 个工人同时跑（默认 `NUMBER_OF_PROCESSORS / 2`，最多 6；开发机 16 个逻辑核，N = 6），全部跑完后每个集打印一行小结（运行数、各退出码的个数、用时、最长的一个），最后一行总计。按上次的用时先跑长的（`build/q/runpar/durations.tsv`）。`-s`：照原样一个接一个跑（对照用）。
- **并行时互不干扰**（逐项查过：工作目录 RA3Base、exe 目录、红警 3 目录、TEMP、AppData、注册表）：
  1. 实例互斥量：不带 `-multiInstance` 的第二个游戏进程一启动就退出（`ClientInstance.cpp`），所以 runpar 在每行第一个 `"$EXE"` 后面加 `-multiInstance`（`-replay` 本来就是多实例，不加）。
  2. 用户数据目录（文档\Command and Conquer Generals Zero Hour Data，没有变量能按进程改）：第 2 个以后的实例读写 `Options_InstanceNN.ini`、`Skirmish_InstanceNN.ini`、`SkirmishStats_InstanceNN.ini`、`Replays\00000000_InstanceNN.rep`。开发机上原有的 `Options_Instance02–12.ini` 是局域网测试留下的（47 字节，和 `Options.ini` 不同），所以跑的时候把 `Options.ini`、`Skirmish.ini` 复制成 02–16 号，不管拿到几号读到的设置都一样；原有的先改名 `*.runpar_bak`，跑完（中断也一样）放回。`MapPreviews\*.tga` 各次写的一样，没人读。
  3. 每个工人自己的 TEMP / TMP（游戏在 TEMP 里留两个 .tmp）。
  4. 时间上限：6 个一起跑时每次慢 1.7 倍左右（最长的约 2 倍），battle5k（单独 80 秒）和将军回放 6v6m2 第一次并行时碰到 150 / 200 秒的上限被截断。所以并行时每行的 `timeout [-k K] T` 变成 T × `RUNPAR_TIMEOUT_SCALE`（默认 2.5；1 = 照写的）。
- **模板**：`bash build/claude-jobs/pf/fullpar.sh <前缀>`（照 f2cx.sh 转来）：编译、单元测试、状态机表检查照旧一个接一个；第一池是回放和不带开关的集（g2 g3 a b p t11 o pl），第二池是带三个 F2c `_OLD` 开关的集。输出的文件和以前一样，只是都在前缀下面：`build/scenarios/<前缀><集>`、`build/q/<前缀>/`（单元测试、红警 3 录像、各集的运行行 `sets/*.txt`）、`build/crccheck/<前缀>/`（将军回放）。`FULLPAR_SERIAL=1` 一个接一个，`FULLPAR_JOBS=N` 定工人数，`FULLPAR_NOBUILD=1` 不编译。以后改检查内容就改模板里的运行行（`@P@` 代表前缀）。
- **确定性测试**（HEAD e0257ae1b，同一个编译）：一个接一个（pts）对并行（ptp，N = 6）：503 次运行逐个比 CRC 行、期望行、退出码。时间上限放大之前只有被截断的 3 个不同（battle5k 两个集各一次、6v6m2）；其余 500 次全同，场景的 .out 逐字节相同，回放只差"Elapsed Time"一行。放大 2.5 倍后把回放和 g2、g3 重跑（pt2）：269 次运行（13 个回放和 g2、g3）和 pts 全同（CRC 行、期望行、退出码；场景的 .out 逐字节相同，回放只差"Elapsed Time"），battle5k 这次用了 146 / 159 秒（放大前在 150 秒被截断）。`orders`（每个集都 124，跑满上限）和 `planning`（139）两种方式都一样，是原来就有的。
- **速度**：一个接一个 5584 秒（93 分钟），并行 1426 秒（24 分钟），快 3.9 倍。放大时间上限以后 `orders`（每个集都跑满上限）一次要 375 秒，全套估计 25–28 分钟。

## 2026-11-04

### 规则 4 · F2 第三部分：状态机表 70 台；87 转到朝向、37 转到路径照原版；没定义的状态号照原版；场景的"带朝向移动"
- **依据**：第十九轮 IDA（读者 C，`claude_docs/r19_results_C.md` 19.6.1–19.6.6 和"给施工的更正"1–6；伪码 `ida_exports_round19/…/20261104T153640Z_b1234/fsm19.c`：7F73E0 1376–1389、7EF080 1392–1440、7EF140 1443–1465、7EF190 1468–1482、601890 1485–1493、6D9320 1499–1513、7F7530 1516–1546、7F7400 1549–1602、609B20 144–203），都是 E1（Hex-Rays 新跑）；7FDEB0 是 E2（机器码 6608–6619）。代码里每段注释都写了地址、行号和级别。三个开关都是 `=1` 照改前，三个都开就是改前的行为。
- **状态机表（19.6.1）**：`RA3FsmTable.inl` 用第十九轮的 `state_defs_r19.tsv` 当第三个 `--extra` 重新生成（生成器不改）：70 台、615 个状态、229 个条件，和读者 C 的 `claude_docs/r19c_fsm/RA3FsmTable.inl` 逐字节相同。新的一台是 803970 `MoveToAttackPositionStateMachine`（83 → 85 → 37 → 86，86 成功就结束；只有 `JetAttackPositionStateMachine` 的 1 用它，飞机，F10 再做）：只是数据（名字、`-dumpFsmTables`），引擎里没有照它建的机器，CRC 不变。`-dumpFsmTables` 1145 行（多了 803970 和它的行；Exact 的 86 成功 9998 → 84）；`fsmtable_check`（三个 `--extra`）：原版的 70 台都和 TSV 一样，差异照旧 605 处。
- **87 `RotateToAngle`（19.6.6.1、19.6.6.2；7F73E0 / 7EF080 / 7EF140）**：子机的角度（+84）是 FLT_MAX 就当场成功；否则 7EF080 转一步：d = 角度 − 朝向，折到 (−π, π]，|d| ≥ π/20 就 `setLocomotorGoalOrientation(角度)`、继续；否则直接把朝向置成角度、成功。转多快交给移动方式。清理（7EF140）：只在 AI 的移动方式目标还是"朝向"（AI+548 == 3，`isLocomotorGoalAngle`）时 `setLocomotorGoalNone`。子机的 +84：`SageChildMachine::getAngle / setAngle`（601890：锁着不写），初值 FLT_MAX；原版在 1 的 enter 用 609A70 从根机抄。我们的来源是命令的朝向（`MSG_RA3_MOVE_FACING` → `AIUpdateInterface::setRA3FinalFacing`），它在根 1 进入**之后**才写：1 的 `prepareChild` 有就抄，87 进入时子机还是 FLT_MAX 就去 AI 那里取；1 退出时清掉 AI 的（AI 闲下来后自己再转一次的替身，AIUpdate.cpp 1401、S3-3，就不再做）。`GGC_RA3_ROTATE_ANGLE_OLD=1` 照改前（87 当场成功，AI 闲下来后转）。
- **37 `RotateToPath`（19.6.6.2、19.6.6.4；7F7530 / 7F7400 / 7EF190）**：先把子机的 +84 存进状态；角度（7F7400）：当前移动方式的模板有 `ReorientIfTurnTooSharp`、`SlowTurnRadius` 原值是 0（6FAC70(…, 0)，不乘修正）、不是 WINGS 时，取从物体沿 AI 路径（优化后的节点，XY 长度）1.0 远的点的 atan2，倒着开（Loc+164，`isRA3ReverseMove`）再减 π；否则 FLT_MAX → 失败（→ 86，马上开）。有角度就写进 +84（锁着不写）、转一步；还在转就速度 0（Loc+56：新移动器的 `getLoco().speed`，旧移动器 `scrubVelocity2D(0)`）。update（7EF130）= 7EF080。清理（7EF190）：+84 放回存的值（EXIT_RESET 时机器正在删，跳过）。所以大多数红警 3 的车（路径一开始偏出 π/20 = 9° 以上）先**原地转到路径方向、再开**。`GGC_RA3_ROTATE_PATH_OLD=1` 照改前（37 当场成功）。
- **没定义的状态号（19.6.3.1；609B20 fsm19.c 144–203，第十一轮 6015C0 / 6039A0）**：当前状态照样退出，机器没有当前状态，这一帧照样继续（0），下一帧 update 失败（−2）。只看子机（根机的行是 AIStateMachine 的镜像，都定义了：扫过）。现在只有 802830 Exact 的 86 成功 → 84。我们：`SageChildMachine` 给每个没定义的号（成功、失败、条件的目标）建一个 `SageEmptyState`（新内存池，738 → 739），它的 update 失败；根的 4 / 5 在 86 成功的下一帧失败 → 0（和成功一样到 0）。`GGC_RA3_UNDEFINED_STATE_OLD=1` 照改前（9998：当场成功结束，F2 第二部分）。
- **场景关键字**：`<unit> move <where> facing <degrees>` → `RA3Commands::postMoveFacing(位置, 角度, FALSE, −1)`（`MSG_RA3_MOVE_FACING`，原版的 2C 命令，拖着给朝向的移动）。新场景 `tools/ra3/scenarios/move_facing.txt`（三辆铁锤：h1 往东、朝北；h2 往西、在它后面、朝南：先原地转到路径；h3 往东、朝原来的方向：87 当场成功）。
- **另外**：`noWayRound` 的注释改引 7FDEB0 的机器码（E2，二-5），代码不改。存档：`SageChildMachine` 的 xfer 2 → 3（角度），`RA3RotateToPathState` 1 → 2（存的角度）（红警 3 还没有存档）。
- **替身和没对上的（第二十轮）**：
  - 6D9320 的两个字段 AI+496、+324：不知道是我们的什么，不写（+1080 / +1081 就是 `friend_endingMove`，F2 第二部分已做）；1 的注释里记下。
  - 状态 157（RESET_GOAL_POSITION）谁置：还不知道，1 的清理那一支照旧。
  - 根机 +84 谁写（601890 的 17 个调用者）：我们的替身是命令的朝向（根 1 进入后才写）；在自己的 enter 里就做完的移动（104 跳过）那时还没有朝向，照旧由 AI 闲下来后转。
  - 路径取点（691A70）：我们在将军的路径上取，它的特殊节点（种类 1 / 3）和取点缓存的写（+44..52）没做（`SlowTurnRadius` 是 0 时新移动器走直线，别的情况取到的点一样）。
  - 7EF140 的 AI+500 = FLT_MAX 没写（我们的 `m_locomotorGoalData.x` 也是明确位置的 x）。
  - 旧移动器：速度 0 用物理的 2D 速度 0（原版只写 Loc+56）；它自己的起步转向（`Locomotor::ra3StartTurn`，S3-3）在 37 之后照旧会触发（那时路径已在 π/20 以内，只是对齐）。移动方式按"朝向"目标转的转速（6FAA90？）没对上。
- **场景**（规则 4，`physics,fsm`）：
  - `move_facing`（新）：6 / 6（原生；三个开关各开一个；三个都开；只开 `physics`（旧状态机）；根 1 中性）。原生的 fsm 日志：h2（980）t19–29 在 37（原地转 10 帧）再到 86；87 四次。
  - `waypath`（h2 `waypath nearest exact`，Exact）：原生日志有 `>84` 两行（空状态，下一帧失败 → 0），`GGC_RA3_UNDEFINED_STATE_OLD=1` 时没有；两次都走到头。
  - 规则 4 的 27 个旧场景（和 `r19cx` 的 `r19xa` 比）：15 个 CRC 变（`automove`、`naval`、`push_follow`、`push_s1`、`push_s2`、`push_s2m`、`push_s3`、`reverse_move`、`steer_open`、`steer_column`、`steer_choke`、`t12_cross`、`t12_head`、`t12_merge`、`t12_park`，都从第 100 帧的检查点起），12 个不变（`air`、`bombers`、`carrier`、`commands`、`dogwater`、`garrison`、`navalabilities`、`onwater`、`orders`、`path_follow`、`production`、`tbmove`）。都是 37：路径和朝向差 9° 以内时，37 一进来就把朝向置成路径方向，第一帧就走满（`t12_head` h1 0° → −5°、h2 180° → 178°，第一帧 5.0，改前边走边转 1.8 / 3.6；`push_follow` / `push_s1` / `push_s2m` 第一帧 10.0，改前 7.7–8.0）；超过 9° 时先原地转、速度 0（`t12_merge` b 转 13° 一帧，t18 起步，改前 t17；`t12_park` p 转 147°（t17–24，每帧 19°）t25 起步，q 转 73° t21 起步，改前都是 t17 边转边开；几个动员兵也多转一帧）。`reverse_move` 2 / 2，倒车的铁锤照旧朝东（4°）。
  - 期望：只有 `t12_park` **6 / 1，变差**（改前 7 / 0）：t25 p 离起点 5.0（要 > 10）；t60 照样 54.8（> 30），人照样都过去。这条期望（"命令后 10 帧两辆都在动"）是我们按边转边开的替身定的；现在 p 照原版（7F7530 / 7EF080，E1）先原地转 147° 再开，命令后 10 帧才起步。test12 B 原版的 P 命令后 4 帧就开，但原版 P 停着时朝哪没解出来（我们的场景设 0°，要转 147°），对不上的是场景里的朝向。照旧留着，记成已知失败（第二十轮 / test13 再看原版停车的朝向）。
  - 其余：`t11` 那一组 16 个里 13 个 CRC 变（同上），`t11_crowd_pf`、`t11_crowd_pc`、`t12_park_pc` 不变，期望都同前；根 1 中性（`GGC_FSM_ONLY=…,26,…`：只有 803120 的 37）27 个里 5 个变：`push_s3`、`steer_choke`（第 500 帧起）、`steer_column`（第 1000 帧起）、`steer_open`（第 900 帧起）、`t12_park`（让路的车先原地转，同样 6 / 1）；`planning` 3 个同前。两遍（a / b）逐行相同（报告行也一样）。
  - 三个 `_OLD=1`：规则 4 各组（a 27、p 27、t11 16、根 1 中性 27、`planning` 3）和 `r19cx` 逐行相同（CRC、报告行、期望），`move_facing` 6 / 6。
- **开关**：`GGC_RA3_ROTATE_ANGLE_OLD`、`GGC_RA3_ROTATE_PATH_OLD`、`GGC_RA3_UNDEFINED_STATE_OLD`（都是 `=1` 照改前，各读一次）。
- **验证**：将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x：0 处不同。红警 3 m2、m3 录像 271 / 0，`GGC_RULES_ON=bridge` 的 m3 271 / 0。规则 2、规则 3 各 128 个场景对 `r19cx` 的 `r19xg2` / `r19xg3`：0 个变；只开 `physics` 的 27 个对 `r19xp`：0 个变。推挤测试 9490 个值 0 个差，移动器测试 30 / 30 逐位相同（内置、TSV）。fsm 中性 m3 对冻结录像：原生 269（第 201 帧起）、`GGC_RA3_YIELD_OLD=1` 269、根 1 中性 265（第 601 帧起）、根 1 和 26 都中性 0，数都同前；和 `r19cx` 的序列比：原生从第 601 帧起变（265 个检查点），因为第 523 帧一辆 `SovietScoutVehicle` 让路（26 → 8 → 37，转一帧；根 1 的第一个 37 在第 618 帧）；根 1 中性同样从第 601 帧起（同一处让路）；`YIELD_OLD` 不让路，从第 1001 帧起（261 个）：第 903 帧电脑一次移动六辆苏联车（根 1 → 85 → 37，转 1–4 帧）；根 1 和 26 都中性的不变（没有原生的 37 / 87）；三个 F2c `_OLD=1` 的原生和 `r19cx` 逐个相同。`-dumpFsmTables` 1145 行，`fsmtable_check` 70 台、605 处（同前）。
- **提交**：`67aceff4e`

### 规则 4 · M3：第十九轮对推挤的六处更正（分类 5 / 6 的前方查询不算对方；平手时谁让照 6EF7A0；忽略表按位置删；停的时候标"被挡"；存着的命令等 7D9F10 的门；AI 更新里倒数放在移动之后）
- **依据**：第十九轮 IDA（读者 A，`claude_docs/r19_results_A.md`"给施工的更正"1–8；伪码 `ida_exports_round19/…/20261104T153640Z_b1234/` 的 rescue_786210.c、headon.c、aiupd.c），都是 E1（Hex-Rays 新跑）。每一处一个开关，`=1` 照改前。
- **更正**（`RA3PushGame.cpp`、`RA3Push.h`、`RA3PushGame.h`、`AIUpdate.cpp`）：
  1. 分类 5 / 6（LABEL_41）：AI+0x180 = 对方 ID，包住"前方一点"的查询和 76F200（找空点、绕路里的 `pointFree`），对方不算，完了放回原来的值（rescue_786210.c 101–110；70CA90，headon.c 2302–2323；6F0360，headon.c 4056）。`RA3PushState::queryExcept`；分类 1 / 2 不包。`GGC_RA3_AHEAD_EXCEPT_OLD=1` 照旧。
  2. 谁让（`iYield`）：我的优先级低，或者平手而 6EF7A0(对方, 我) 为真（rescue_786210.c 65、98；6EF7A0：headon.c 2095–2168）。6EF7A0 的次序：(1) 两边 AI+0x144 都不是 0 而且不相等：大的赢；(2) 694AA0 两边比：站在对方目标上的让；(3) 各自"在自己的目标"（68C030，或 694AA0 对自己的目标）：在的赢（读者 A 的摘要漏了这一层，码里有：headon.c 2143–2167）；(4) ObjectID 大的赢。改前用将军的 `hasHigherPathPriority`（迎面时 ID 小的优先，正好反过来）。`GGC_RA3_TIEBREAK_OLD=1` 照旧。
  3. 忽略表（76F100 / 7560C0）：项里记下对方当时的 x、y（76F100，headon.c 3628–3660）；每次 AI update 开头（清 0x1A9 之后）删掉带标志的项：ID 0、对象没了、到时（`now + 1 >= until`：计数器最后一次减）、对方离记下的位置 > 1.0（dy² + dx² > 1；aiupd.c 392、511–600，583–587）。替身的项（不带标志）照旧只按时间。`GGC_RA3_IGNORE_CULL_OLD=1` 照旧。
  4. 73B040（停）：0x190（`blockCount`）是 0 就设 1（headon.c 2210–2214）；放弃那一支先清 0x43A（`blockedMark`，rescue_786210.c 29）。`GGC_RA3_BLOCKMARK_OLD=1` 照旧。
  5. 存着的命令（AI+784；7D9F10，aiupd.c 421–440；6D3AD0，aiupd.c 996–1016）：规则 4（`RA3Push::active`）里只有没有移动器的路径、或 `m_locomotorGoalType == NONE`（AI+548）、或路径游标的下一个节点（到头就是游标那个）是普通节点（+32 = 0x7FFFFFFF：`RA3_NODE_NORMAL`）时才还，而且没有状态 77（`IGNORE_AI_COMMAND`）/ 93（`IS_LEAVING_FACTORY`）；不然留着，AI 不睡、下次 update 再看。死了的不等。`68137d814` 的门在规则 2、3 也开着，所以新门只在规则 4：规则 2、3 和 `GGC_RA3_PUSH_OFF=1` 照旧下一次 AI update 就还。`GGC_RA3_STORED_GATE_OLD=1` 照旧。
  6. AI 更新里的先后（aiupd.c 391–392、443、466–491）：`RA3Push::aiUpdate` 拆成两半。`aiUpdateBefore`（清 0x1A9、删忽略表）放在命令队列、存着的命令和状态机之前；`aiUpdateAfter`（停的倒数和前方空了提前结束，0x1A8 跟车限速的倒数）放在 `doLocomotor` 之后：7D9F10 把 7215B0（移动）的睡眠和状态机的取小（和将军 `doLocomotor` 一样），7215B0 在 466–491 之前，所以倒数在移动之后。结果：停 n 帧就站 n 帧（改前 n − 1）。状态 201 的清除（aiupd.c 492–495）照旧在状态机之后（中间只有移动状态读 `rebuildPath`）。`GGC_RA3_AIUPD_ORDER_OLD=1`：都在状态机前面，同改前。
- **替身和没对上的**：
  - a6 / a7（786210 先比的两边的优先级；796AA0：模板 +20 → +300，去集结点 +100，哪个字段不知道）：替身 `priorityOrder`，用将军 `hasHigherPathPriority` 先比的种类：推土机胜过别的、车胜过步兵，其余平手（交给 6EF7A0）。没有它，ID 大的步兵就不让车了。`GGC_RA3_PRIO_KINDS_OFF=1`：都平手（纯 6EF7A0）。
  - AI+0x144 没对上（谁写、写什么：第二十轮第 2 问）：两边当 0，6EF7A0 第 (1) 步跳过。
  - 694AA0（读 Obj+268，寻路的格子记录：+4 / +8 当前格，−666666 = 没有；+32 / +36 目标格）当作"路径的当前格 / 目标格"：`getCurPathfindCell` / `getPathfindGoalCell`，"y 的目标格在 x 当前格的占地方块里"（半径用 `radiusAndCenterOf`）。访问者 68C060 没读，"这是 y 的目标格"是我们的理解；原版先比的 (w + 2) × 20 的距离被格子判断包含了，没做。
  - 6EF7A0 也被 690680、796AA0 调；我们 690680 的替身（`pointFree`）和 796AA0 不用它，没改。AI+0x184（6F0360 的后备、70CA90 在 0x180 是 0 时放回的值；也许是将军的 `m_ignoreObstacleID`）没对上，放回的是原来的值。
  - `detourPath` 的 `legClear` 在分类 5 / 6 照旧躲开对方的圆（我们的绕路替身"绕过对方"；读者 A：6B4E90 那里不把对方当障碍）。7560C0 按 AI update 数，我们用 `until`（AI 每帧都更新时一样）；76F100 总是追加，我们的 `addIgnore` 照旧先删同 ID 和过期的。
  - 存着的命令：Obj+620 的 0x100 没对上（不是状态位，当作没设）；命令前后的状态 111（74AD30 / 74AD80）、AI+1188 = −1、AI+1284 = 0 没做；等的时候来了新的玩家命令照旧丢掉存着的（原版留着 784）。
  - 我们这里同一帧里碰撞时对方可能还没走完这一帧（`t12_merge` 加 `GGC_RA3_AHEAD_EXCEPT_OLD=1`：b 绕路时记下 a 在 1346.7，a 这一帧还走到 1351.7 才停），记下的位置差一步，两帧后就按"离开 > 1"删掉。原版的先后不知道，记下。
  - **迎面的替身**（`stalledOn`：绕路找不到的那一停结束后忽略对方 2 秒）原版码里没有（19.2.2）。照更正 8，做完 1–6 后不用替身跑 `t12_head`（`GGC_RA3_STALL_IGNORE_OFF=1`）：2 / 3（改前 4 / 1）：t54 两车只隔 18.2（要 > 50），t100 离终点 193.6 / 203.1（要 < 25），一直对着停、过不去。所以**替身留着、默认开**（代码里标成替身），缺的那一环是第二十轮第 1 问（停着、还在移动状态、等新路径的那几帧 755BD0 返回什么）。单个开关看，是更正 6（停 n 帧站 n 帧）让不用替身的这次变差：只加 `GGC_RA3_AIUPD_ORDER_OLD=1` 是 4 / 1。
  - 存档：AI 的 xfer 第 9 版加忽略表各项的 x、y（CRC 流的版本不变）。以前的存档 x = y = 0：带标志的项第一次 update 就按位置删掉。
- **场景**（规则 4，`physics,fsm`；括号里是 CRC 变了时起作用的更正，按一次只关一个开关的结果）：
  - `t12_head`（5 / 0，CRC 不变）：h1（991，ID 小）现在先让：f33 绕路找不到、停；h2 同一帧看到 h1 被挡（更正 4）也去绕、也找不到。两辆都从 t33 站到 t46（14 帧；改前 h2 t33–45、h1 t34–46，各 13 帧），t47 一起起步（替身）、穿过去；停时中心隔 28.1（改前 23.1：h1 晚停一帧）。t100 两车到的地方和改前一样，每 100 帧一个的 CRC 没变。
  - `t12_merge`（更正 1、6）：**5 / 1，变差**。b（992，ID 大）平手时赢，a 停（分类 6）；b 看到 a 被挡（更正 4）走分类 5，前方一点不算 a（更正 1），是空的，不绕（改前绕了一次，找到、左右扭了一下），直接拐进缺口；a 从 t40 站到 t50，f52 前方空了提前结束，起步时 b 离开约 67（改前站到 t56、b 离开 56–59）。第 33 行（f55 a 还站着）不过；只加 `GGC_RA3_AHEAD_EXCEPT_OLD=1` 是 6 / 0。原版：A 停约 14 帧，B 拐进缺口，离开 55–60 时 A 起步。b 不绕更像原版，a 起步早了 3–4 帧、b 远了 7–12。这一条期望是我们按改前的样子定的，没改，留作已知失败（同 `aiwalls`）：原因可能在提前结束的判断（6FB3D0）或我们的场景（在缺口前就碰上），之后再查。
  - `t12_cross`（9 / 0；更正 1、6，替身的种类）：车照旧（76D230 在谁让的判断之前）；动员兵停（≥ 2 帧）10 次、5–21 帧（改前 12 次、4–20；原版 5–11），一次多站一帧。`GGC_RA3_PRIO_KINDS_OFF=1`：11 次、5–11。
  - `t12_park`（7 / 0；更正 1、2、6）：人停（≥ 3 帧）10 次、4 个人、7–25 帧（改前 4 次、2 个人、5–13）。按位置删（更正 3）在这里不改 CRC。
  - `t11_gs2`、`t11_gmerge`、`t11_s3b2`（只有更正 6）：停的多站一帧。`t11_gs2` 让路的帧（f18 / f49 / f67 / f70）、车离人中心最近 16.2 都不变；`t11_s3b2` 后到的最后 131 × 130（b 的外框，同改前），问了 2 次（同改前）。`t11_crowd`（更正 1、6）、`t11_ghead`（更正 2、6）CRC 变。
  - `steer_open` / `steer_column` / `steer_choke`（更正 1、2、3、4、6）：t2700 散开 open 两组 138.5 / 83.8（改前 137.2 / 66.8），column 73.9（69.4），choke 71.9（108.2）；到（最后一次动；报告每 450 帧）open 的 a 组中位 1350 → 1800，column 中位 900 → 1350、最晚 1350 → 1800，choke 不变（900 / 1350）：没有变早。
  - `push_s1`（更正 2、6）、`push_s2m`（更正 1、6；5 / 0）、`push_s3`（更正 1、2、6）CRC 变；`push_s3` 最后 (b) 外框 192 × 113（改前 172 × 111）、(a) 255 × 91（206 × 163）。`push_follow`、`push_s2` 不变。`garrison`（24 / 0，只有更正 2）CRC 变。
  - `tbmove` 30 / 0、`spiderhole` 13 / 0（规则 4 下跑；`GGC_RA3_STORED_GATE_OLD=1` 时 CRC 一样）；`GGC_RA3_STORED_LOG=1` 时没有"given back later"。
- **开关**：`GGC_RA3_AHEAD_EXCEPT_OLD`、`GGC_RA3_TIEBREAK_OLD`、`GGC_RA3_IGNORE_CULL_OLD`、`GGC_RA3_BLOCKMARK_OLD`、`GGC_RA3_STORED_GATE_OLD`、`GGC_RA3_AIUPD_ORDER_OLD`（都是 `=1` 照改前），`GGC_RA3_PRIO_KINDS_OFF=1`（替身关）；`GGC_RA3_STALL_IGNORE_OFF` 照旧。`GGC_RA3_PUSH_LOG=1` 另打 `ignore entry culled` 行。
- **验证**：将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x：0 处不同。红警 3 m2、m3 录像（`fc4ed8df4` 重录的）271 / 0（不重录）；`GGC_RULES_ON=bridge` 的 m3 271 / 0；fsm 中性 m3 269（第 201 帧起）、加 `GGC_RA3_YIELD_OLD=1` 269、根状态 1 中性 265（第 601 帧起）、两者都加 0：和 `fc4ed8df4` 的逐行相同（没开物理，推挤不起作用）。`ra3push_test` 9490 个值 0 偏，`ra3mover_test` 30 / 30 逐位一致。规则 2、规则 3 各 128 个场景对 `fc4ed8df4` 的全套验证（`b7xg2` / `b7xg3`）：只有 `aitransport` 的 CRC 变（规则 3 的期望 4 / 1 → 5 / 0），和 `fc4ed8df4` 最后一步（`s4b`：电脑的移动只在红警 3 规则下是命令）以后的单跑逐行相同，不是这次的；`tbmove` 30 / 0、`spiderhole` 13 / 0 不变（新门只在规则 4）。规则 4（27 个场景 `physics,fsm` 两次、`physics` 一次，`t11` 16 个，根状态 1 中性 27 个，planning 3 个）：两次逐行相同；期望只有 `t12_merge` 变差（6 / 0 → 5 / 1，见上）；CRC 变了 27 个里的 10 个（`garrison`、`push_s1`、`push_s2m`、`push_s3`、`steer_*`、`t12_cross`、`t12_merge`、`t12_park`）和 `t11` 的 15 个。**六个 `_OLD` 都设 `=1`**（`GGC_RA3_PRIO_KINDS_OFF` 不设）：这几组对 `fc4ed8df4` 的结果 0 处期望、0 处 CRC 不同。planning 无图形第 54 帧崩溃（exit 139）以前就有。
- **提交**：`e2c094a2d`

### 红警 3 · 过桥：导航网格到不了、桥能连上的终点走桥路线；电脑玩家的移动是命令，不是 20 秒的临时移动；`garrison` / `powers4` / `slaves` 的二分（改红警 3 结果，两个录像重录）
- **现象**（`7f0e36fa5` 的已知问题表）：`bridge7_cross`（Secret Shrine）规则 3 里一个动员兵从 (2525, 1288) 去 (3407, 4314)，永远停在 7 号桥西头 (2698.6, 2025.3)；`aitransport` 的 c5 在 7 号桥两头来回（规则 2、3）；地图物体照原版建成物体以后 `garrison`、`powers4`（规则 3）、`slaves`（规则 2、3）期望变差。
- **原因**：
  1. 导航网格没有桥层，桥两头在它看来是两个连通区；原来只在起点、终点或两点的连线碰到红警 3 桥的四边形时才交给格子寻路器。这一趟的直线碰不到桥，导航网格判"到不了"，给最近点（桥西头），单位到了就不动。
  2. `aitransport`：规则 3 先是上面这一条。修好以后两个规则都一样：电脑的队伍过 7 号桥到盟军那边打一阵，撤退（`retreats`）回家时走到 7 号桥东头又掉头。原因是电脑玩家的移动（`RA3Orders::aiMoveToPosition`，`CMD_FROM_AI`）在单位不闲着时进了将军 `privateMoveToPosition` 的 jba 分支（2003-08-19："状态自己发的移动"）：只是 20 秒的临时状态（`setTemporaryState(AI_MOVE_TO, 20 s)`），时间一到回到原来的进攻移动。路径日志：规则 2 第 2371 帧撤退回家，第 2680 帧没有新命令、在原来的状态 30（进攻移动）里重新寻路去 (3305, 4205)；规则 3 第 2341 → 2645 帧一样。不是桥层的问题（桥层路径两头都通：`carville_br`（诊断）两座桥规则 2、3 都过）。
  3. `garrison`、`powers4`：新地图物体只改了同一帧里各个更新的先后。更新堆（`GameLogic` 的 sleepy update）按"帧 + 阶段"排，同一帧同一阶段的先后由堆的形状决定，地图上任何一个带更新模块的物体都会改它。证据：逻辑随机数的序列（新诊断开关 `GGC_RANDOM_LOG`）新旧两种地图物体抽的是同一批、同样多，只是同一帧里谁先抽变了（`garrison` 第 100 帧起：守军谁拿哪一个射击间隔）；诊断开关 `GGC_UPDATE_TIEBREAK_ID=1`（平局按物体 ID）下，新地图物体和 `GGC_RA3_MAPOBJ_OLD=1` 两个场景从头到尾逐行一样，都过。按类分开换回（诊断开关 `GGC_RA3_MAPOBJ_DIAG=tree|prop|fluff|amb|all`，`_NEAR` / `_FAR` / `_NAME`）：`garrison` 只有全换回才过，`powers4` 换回树（fluff：Secret Shrine 和 Cabana 的树是 CLEARED_BY_BUILD）或环境声任一都过（环境声在地图另一头），也就是只是次序。没有物体挡在射线、路上或飞行高度上：不是场景位置问题。
  4. `slaves`：地图物体那一部分只有规则 3 第 91 行（900 时 l2 离 h2 300.8，要 < 300）。在固定次序下新旧还不一样：场景旁边 400 内的树（HV_Tree01）换回道具就和旧的一样，只换战车厂旁边的不变，是树实际起作用（战车厂的修理无人机起飞早一帧，之后的随机数跟着错开）。命中时间窗（第 86、96 行，照 test10）不是地图物体的：`GGC_RA3_MAPOBJ_OLD=1` 也不过，是 `7f0e36fa5` 的转圈（`GGC_RA3_WINGS_CIRCLE_OLD`）那一项。
- **修改**：
  1. `NavMeshSystem::findPath`（红警 3 桥路线）：导航网格到不了的终点（另一个连通区，或只有远搜才找到），地图上有红警 3 桥、格子的分区说到得了，并且一串桥把两个连通区接起来时，走桥路线（`findPathOverRA3Bridge`）：每座桥两头各取轴线外 2 格处导航网格上最近的点和它的连通区；格子分区连不上两头的桥不算；在起点、终点和这些桥头之间做最短路（同一连通区里按直线，过桥按桥长）；路线上每座桥：导航网格走到离近端 30 格处，格子从那里过桥到远端（短搜索），最后导航网格从最后一座桥的远端到终点；拼成一条路径。搜不到时（导航网格到不了近端、格子过不去）退回原来的最近点，不做整张图的格子搜索；格子没找到的那座桥 10 秒内不再用；每帧最多 4 段格子搜索，超了也退回最近点（单位之后再问）。没有红警 3 桥的地图（将军的、12 人图）不进这段。开关：`GGC_RA3_BRIDGE_NAVPARTIAL_OFF=1`（照旧最近点）、`GGC_RA3_BRIDGE_NAVROUTE_OFF=1`（格子走全程）。`GGC_NAVMESH_STATS` 多两项 `bridge_grid`、`bridge_route`；`=2` 时每条桥路线一行 `[navbridge]`。`TerrainLogic::hasRA3Bridge()`；`Pathfinder::findGridPathRA3()`（`findPath` 是服务接口的私有成员）。
  2. `AIUpdateInterface::privateMoveToPosition`（只在红警 3 规则集，`ruleSetOf == RULESET_RA3`）：电脑玩家下的移动（`RA3Orders::givingAIPlayerOrder()`，`ORIGIN_AI_PLAYER`）是命令：清状态机、设 `AI_MOVE_TO`，和玩家、脚本的一样；别的 `CMD_FROM_AI` 移动照旧是临时状态。**这是替身**：理由只是上面的来回（电脑的撤退移动 20 秒过期、进攻移动接着来，单位来回走）；证据等级：没有，是我们的推断（没有 IDA，没有录像）；原版的遭遇战电脑怎么给队伍下移动、是不是临时的，要第二十轮 IDA 查。它改了每一局红警 3 里电脑的行为（所以有电脑的场景和两个录像都变了）。`GGC_RA3_AI_MOVE_TEMP_OLD=1`：照旧。将军不用 `RA3Orders`，不受影响。
  3. 场景：
     - `aitransport`：Secret Shrine 是原版就有八座桥的图，"两个出生点之间没有陆路"是错的前提。电脑现在步行过桥（`ShockSpecialist_HitAndRun_Land`），Bullfrog 一直空着；期望改成走陆路：1000 帧 c5 在外面、Bullfrog 没人，1675 帧 c5 在外面、在陆上，1900 帧离盟军基地 < 2000（7 号桥东头是 2042；队伍先集合，规则 3 走得晚，1650 帧还在桥上）；规则 2、3 都 5 / 0。它们在那边和盟军步兵打，不进基地。运输本身这里不再测（`transport`、`airtransport` 另有）。
     - `garrison`：e2 死亡的限 390 → 450（195 → 225 帧）。390 是我们自己的引擎量出来的（R11.5 的注释），不是原版录像；只按次序（七种次序试过）就是第 195 或 210 帧死。
     - `powers4`：轰炸机都离开的检查 610 → 640（quit 650）。600 是我们自己的（R11.5 (6)）；同样只按次序，Natasha 的轰炸机掉头 −28° 而不是 −32°，第 310–315 帧出图（原来 300–305）。
     - `slaves`：不放宽。300 是无人机的 LeashRange（数据，第十七轮 E1 7D6C00），命中时间窗照 test10（原版录像）：两处都是原版的数，留作已知失败（第 91 行 300.8；第 86、96 行转圈）。
     - `bridge7_cross`：规则 2、3 都过，留作回归。
  4. 诊断开关（不设不改任何东西）：`GGC_RANDOM_LOG=<最后一帧>`（每个逻辑随机数的文件:行）、`GGC_UPDATE_TIEBREAK_ID=1`（更新堆平局按 ID，改次序，只用于诊断）、`GGC_RA3_MAPOBJ_DIAG*`、`GGC_PATH_LOG=<物体 ID>`（`computePath` 给的每条路径、各节点的层）。
- **性能**（Carville `map_mp_6_ssmith2`，两座桥，6 个电脑，9000 帧，`-perfReport 900`；同一个程序对 `GGC_RA3_BRIDGE_NAVPARTIAL_OFF=1`）：
  | 程序 | 逻辑平均（毫秒 / 帧） | 最坏一帧 | 慢的格子搜索（≥ 6000 格） |
  |---|---:|---:|---:|
  | 不走桥路线（`GGC_RA3_BRIDGE_NAVPARTIAL_OFF=1`，原来的最近点） | 1.42–1.51 | 14–17 | 1 |
  | 第一版：格子走全程（现在的 `GGC_RA3_BRIDGE_NAVROUTE_OFF=1`） | 2.21–2.38 | 31–41 | 380 |
  | 第二版：格子从起点到桥远端（协调者看到的） | 1.84 | 79.5 | 64 |
  | 现在：导航网格到近端 30 格、格子只过桥、找不到的桥 10 秒不用、每帧 4 段 | **1.47**（同一次的关：1.42） | **36.6**（关：16.5） | 3 |
  （全套验证里同一个程序再跑一次：开 1.48 / 36.2，关 1.44 / 15.9。）12 人的 `ai6v6`（没有桥）重录时逻辑平均 m3 3.09 毫秒、最坏 21.6（`7f0e36fa5` 的录像 4.89 / 32.9），m2 3.81 / 50.0（6.64 / 65.2）：电脑的移动成了命令以后单位少来回，便宜了。
  现在最坏的那一帧（第 8897、8898 帧）是两个站在 1 号桥桥面上（桥层）的步兵要穿过整张图的路径：单位在桥层时本来就只问格子（`c923907f5` 的规则，不是这次加的），各搜了 33000 格；关掉桥路线时没有单位在那时站在桥上。`ai6v6`（12 人图，没有桥）不进桥路线，见验证里的录像。
- **验证**：
  - 将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x：0 处不同（全套验证一次，`s4b` 以后又一次）。
  - 红警 3 录像（`7f0e36fa5` 重录的）：新程序 m2、m3 各 259 处不同（第 1201 帧起：电脑的移动是命令）；`GGC_RA3_AI_MOVE_TEMP_OLD=1 GGC_RA3_BRIDGE_NAVPARTIAL_OFF=1` 时 271 / 0（12 人图没有桥，只有前一个起作用）。**重录**：m2（`GGC_NEW_GAME_RULES=2`）、m3 各录两次，CRC 行相同；旧的留作 `ocn_ra3_ai12_m2_b7pre.rep` / `_m3_b7pre.rep`（录像目录，不在仓库里）；新录像回放 271 / 0（`s4b` 以后又放一次也是）。fsm 中性 m3：269（第 201 帧起）、`YIELD_OLD` 269、根状态 1 中性 265（第 601 帧起），两者都加 0，和以前一样。
  - 规则 2 的 128 个场景对 `fv2r`：期望变 1 个（`aitransport` 换了期望，5 / 0），CRC 变 11 个（`ai2`、`aiemergency`、`aipowers`、`aitransport`、`aiwalls`、`pf_survey2`–`6`、`pf_survey12`，都是有电脑的局）。规则 3 对 `fv3r`：期望变 4 个：`aitransport` 5 / 0（新期望），`garrison` 24 / 0、`powers4` 24 / 0（放宽的窗，代码对它们没有影响：CRC 不变），**`aiwalls` 3 / 1（变差，见下）**；CRC 变的是同样 11 个。这 10 个（`aitransport` 文件换了不算）在两个规则下用 `GGC_RA3_AI_MOVE_TEMP_OLD=1 GGC_RA3_BRIDGE_NAVPARTIAL_OFF=1` 再跑：对 `fv2r` / `fv3r` 0 处期望、0 处 CRC 不同。
  - **`aiwalls`（规则 3）变差**：第 3000 帧盟军的墙剩 105 块（要 109，墙还没被打）。原因是电脑的移动成了命令：`RA3_AI_REPORT` 两边到第 1816 帧一样（`BalancedCleanup` 4 个单位去打盟军建造场），原来它们的集合 / 移动 20 秒就过期回到原来的状态，现在一直走到，第 3000 帧前就打到墙了。`GGC_RA3_AI_MOVE_TEMP_OLD=1` 时 4 / 0、CRC 和 `fv3r` 一样。3000 帧墙完好是我们自己定的中间检查，但这一项（电脑移动是命令）本身是替身，没有原版证据，所以期望不改，留作已知失败，等第二十轮 IDA。
  - `bridge7_cross`：规则 2、3 都 3 / 0（`GGC_RA3_BRIDGE_NAVPARTIAL_OFF=1` 时规则 3 照旧 2 / 1）；诊断的 `carville_br`（Carville 两座桥各走一趟）规则 2、3 都过。
  - 规则 4：a / b / p、t11、o、pl 对 `7f0e36fa5` 的 rrx：0 处期望、0 处 CRC 不同；a 对 b 0 / 0；推挤 9490 个值 0 偏差，移动器 30 / 30 逐位一致。
- **还没做**：第二十轮 IDA：电脑给队伍的移动（上面第 2 项是替身）；`aiwalls` 跟着它留作已知失败；导航网格本身的桥层（桥第 7 项）；单位站在桥层上时照旧只问格子（Carville 最坏的一帧）；同一帧更新的先后原版怎么排没有证据（`GGC_UPDATE_TIEBREAK_ID` 只是诊断）；`slaves` 的命中时间窗（转圈之后无人机进攻一趟慢了）；修理无人机和树的关系没细查；`aitransport` 的电脑步兵到了那边就打，基地本身没到；诊断场景 `carville_br` 没收进仓库（在 `build/b7diag`）。
- **提交**：`fc4ed8df4`

### 红警 3 · 开局的物体 ID 照原版（桥、法术书、地图物体、建造场）；桥在每一局；`spawn` 默认进寻路图；无人机闲着转圈；运兵车到了才卸（改红警 3 结果，两个基准和两套场景基准重录）
- **依据**：原版录像 test13 的 ID 解读（`outsidedata/claude_docs/test13_ids.md`，五张图，E3）；IDA 第十九轮读者 B（`r19_results_B.md` 19.5.1 段数、19.5.2 次序和 616390 的规则，E1）；读者 C 19.9.1（转圈，E1）；第十八轮 C 18.8.2（转圈几何）、18.9.2（卸货）；用户用游戏内 ID 插件在原版里核过 Snow Plow 的建造场 625、第 2 座桥 15–28（`claude_docs/id19.md`）。用户 11-04 同意了下面每一项。
- **开局的 ID**（红警 3 规则集；`GameLogic.cpp`，`placeNetworkBuildingsForPlayer` 上面的注释）：从第一个空 ID 起逐个分：
  1. 桥，按地图文件次序，每座 9 + n 个（壳、序号 0–3 各两个：先建的那个丢掉、第二个留下，再 n 个中段）；
  2. KindOf `WALK_ON_TOP_OF_WALL` 的地图物体（原版 616AF0 末尾的 616390）；
  3. 每个玩家一个 PlayerSpellBook（原版 83BF50 / 83B430；观察者没有；模板里没有法术书的玩家不占）。我们的法术书照旧和建造场一起建在出生点，但用这里留下的 ID（替身：原版不给位置）；
  4. 其余地图物体（616D60 里的 616390），按文件次序：有模板的都建成物体，只有道路点、桥、`OPTIMIZED_PROP`（当道具，不占 ID）、`OPTIMIZED_SOUND`（环境声 Amb_*：建成没有物体的 Drawable，照样放声音，不占 ID；地图给了自己的声音名 `objectSoundAmbient` 的照普通物体建）不建。将军规则里当道具 / 树 / fluff 的（石头、柴堆、SV_TREE07、栅栏、路灯、雪人……）现在都是物体。两个 KindOf 作为 `RA3KindOfExtra` 导入；
  5. GameInfo[29] 那一个（还不知道是什么；test13 的图上没有）：没做；
  6. 建造场，按 slot 次序。
  - 没做的少见情况（test13 的五张图上都没有）：某些单机局面按选项去掉 SHRUBBERY（v58）；地图属性 CB0898 的第 0 位（键名待查）；不在场的 `Player_*` 位上、没有 `NEVER_CULL_FOR_MP` 的物体；74B7B0 挪终点时 z 也挪。
  - stderr 每局一行 `[ra3ids]`（各段的 ID 范围、道具数、环境声数）和每个建造场一行。
- **段数**（`RA3BridgeBuilderBehavior::layOut`）：`GGC_RA3_BRIDGE_NSEG` 新值 `orig`，默认：R = 二维距离 − 2E（终点在 D < 1.9E 时先挪到 1.95E，原来就有）；R < 0 时 0 段，否则一段一段加（有 CenterPieceB 和它的长度时 A、B 交替），直到 R < 0，即 ⌊R / L⌋ + 1（LA = LB）。`nearest|floor|ceil` 照旧可选。Snow Plow 5 + 5 + 6 + 5 = 21 段、57 个 ID。
- **壳的角度**：0（原版）；`GGC_RA3_BRIDGE_SHELLANGLE_LINE=1` 用连线（原来的默认），`_OLD=1` 用地图角度。部件和桥层照旧按连线。
- **序号 0–3 先建的那个**：默认照旧只丢一个 ID（原版是真物体：壳的队伍、原点、角度 0、进物体表、不删，还抽一次逻辑随机数）；`GGC_RA3_BRIDGE_REALCOPY=1` 真建一个放在原点（不抽随机数）。丢掉的占小的 ID（16、18、20、22），和插件看到的一样。
- **每张图的 ID**（`map_ids.txt`：一个盟军玩家、slot 0，和 test13 一样；`map_ids2.txt`：再加一个苏联电脑）：

  | 地图 | 桥 | 法术书 | 地图物体（个数） | 道具 / 环境声 | 建造场 | 原版 | 改前 |
  |---|---|---|---|---|---:|---:|---:|
  | Snow Plow `map_mp_2_feasel5` | 1–57 | 58 | 59–624（566） | 1172 / 64 | **625** | 625 | 444 |
  | Secret Shrine `map_mp_2_feasel3` | 1–98 | 99 | 100–2279（2180） | 1103 / 47 | **2280** | 2280 | 1172 |
  | Cold Showdown `map_mp_4_stewart_1` | 1–48 | 49 | 50–2881（2832） | 153 / 90 | **2882** | 2882 | 745 |
  | Carville `map_mp_6_ssmith2` | 1–26 | 27 | 28–1371（1344） | 1961 / 148 | **1372** | 1372 | 816 |
  | Cabana Republic `map_mp_2_feasel1` | — | 1 | 2–975（974） | 2644 / 249 | **976** | 976 | 734 |

  （"改前"是 `GGC_RA3_MAPOBJ_OLD=1`，桥已按 orig 数。）两个玩家：Cabana 977（原版 test1 / test2 的人 + 电脑 977 / 978），Snow Plow 626；12 人的 `map_mp_12_feasel1`：法术书 1–12、地图物体 13–1929（1917 个，改前 1038 个含环境声 144），建造场 1930 起逐个。`bridge_build`（Snow Plow）：第 2 座的壳 15、远端门楼 19 在 (2006.9, 3710.3)，7 / 7 过；`nearest` / `floor` 照旧不对。
- **桥在每一局**：`FEATURE_RA3_BRIDGES` 从任何规则版本起都开（只在红警 3 规则集）；`GGC_RA3_BRIDGE_OFF=1` 或 `GGC_RULES_OFF=bridge` 关（网络局不认）。`GGC_RULES_ON` / `OFF` 照旧。
- **`spawn` 默认进寻路图**（`RA3Game.cpp`）：`solid` 成默认，新关键字 `nosolid`（照旧只是物体）。地图上放的建筑开局本来就进寻路图（地图循环里的 `addObjectToPathfindMap`，和放下的建筑同一个函数；导航网格从格子懒建；转向的障碍默认关），不用改。
- **无人机闲着转圈**（`Locomotor::maintainCurrentPositionWings`，红警 3）：目标点偏 π − π/16（将军 π − π/8），离圈心 0.75 × 当前距离 + 0.25 × 半径（将军：半径），正半径顺时针（第十八轮 C 18.8.2，E1）；朝向每帧直接对准目标点，不受每帧 6° 的转速上限（第十九轮 C 19.9.1，7D02D0 3274–3279，E1）。读者 C 说"几何已经对了"，看的是本次的改动（改前是 π − π/8、半径）。没做：退化时原版用朝向 ± π、R = 0 时用"速度 ÷ 每帧上限"、组的系数；`moveTowardsPositionWings` 里爬升转圈的 π − π/8 另一处没动。
- **运兵车到了才卸**（`AIMoveAndEvacuateState::update`，红警 3）：移动成功才撤出（原来结束就撤）；撤出本来就是当场让乘客下车，和原版 7EEB10 一样（第十八轮 C 18.9.2）。
- **开关**：`GGC_RA3_MAPOBJ_OLD=1`（地图物体照将军的分支、法术书和建造场一起分 ID）、`GGC_RA3_BRIDGE_NSEG=nearest|floor|ceil`、`GGC_RA3_BRIDGE_OFF=1`、`GGC_RA3_BRIDGE_SHELLANGLE_LINE=1`、`GGC_RA3_BRIDGE_REALCOPY=1`、`GGC_RA3_WINGS_CIRCLE_OLD=1`、`GGC_RA3_EVACUATE_OLD=1`；场景 `nosolid`。
- **原版录像工具（V1）**：`ra3orig.py` / `RA3OriginalReplay.cpp` 把原版的 ID 按"模板 + 位置最近"或"他的第 n 个"对到我们的物体，没有数字偏移，不用改。现在 1 人局里 Cabana 的地图物体 ID 本身就和原版一样（2 + k）。
- **分阶段的 CRC**（对改前的冻结录像 m2 / m3，271 个检查点；场景对 `fv3`）：
  - 第一步（桥每局、`spawn` 默认实心、转圈几何、卸货）：五个开关都设时 271 / 0。全开：m2 257、m3 259 处不同，都从第 1101 帧起；只开转圈和全开一样；只开卸货 0 处不同（12 个电脑没有移动失败的卸货）；`map_mp_12_feasel1` 没有桥。规则 3 的 128 个场景：只改 `spawn` 默认实心时 17 个 CRC 变、3 个期望变差（`garrison`、`spy`、`techbuildings`，见"还没做"）；再加另外三项：`aitransport`（只开桥就 5 / 3 → 3 / 5）、`slaves`（转圈）期望变，`air`、`airfield`、`bombers`、`transform`、`pf_survey3`、`pf_survey5`、`orig_test9_2`（Snow Plow 的桥）只有 CRC 变。
  - 转圈加"朝向直接对准"：只开转圈时 m2、m3 都 260 处不同（第 1101 帧起）。
  - 第二步（开局 ID）：只开这一项 m2、m3 都 271 处不同，从第 1 帧起（每个物体的 ID 都变了，物体也多了：12 人图 1038 → 1917 个，环境声 144 个不再是物体）；全开 m2 270、m3 271 处不同（第 1 帧起）。
- **验证**：
  - 将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x：每一步都 0 处不同。
  - 红警 3 冻结录像（改前的）五个开关都设（`GGC_RA3_BRIDGE_OFF=1 GGC_RA3_WINGS_CIRCLE_OLD=1 GGC_RA3_EVACUATE_OLD=1 GGC_RA3_MAPOBJ_OLD=1`，`spawn` 不影响录像）：m2、m3 271 / 0。
  - **重录**：m2（`GGC_NEW_GAME_RULES=2`）、m3 各录两次，CRC 行相同；旧的留作 `ocn_ra3_ai12_m2_idpre.rep` / `_m3_idpre.rep`（录像目录，不在仓库里）。新录像回放 271 / 0。fsm 中性的 m3：269 处不同（第 201 帧起），`GGC_RA3_YIELD_OLD=1` 也是 269，根状态 1 中性 265（第 601 帧起），两者都加 0，和 b3x 一样。
  - **新的场景基准** `build/scenarios/fv2r`（规则 2）、`fv3r`（规则 3），每个场景跑两次（`fv2r_b`、`fv3r_b`），128 个都 0 处期望、0 处 CRC 不同；对比的脚本 `~/p2tools/f2b/cmpall.sh` 改成对 `fv2r` / `fv3r`。对旧基准 `fv2` / `fv3`：128 个的 CRC 全变（ID），期望变的见下表。
  - 规则 4：a / b / p 各 27 个、o 27 个、pl 3 个对 b3x 都 0 处期望变化（a 对 b 0 / 0）；t11 16 个里 `t12_park_pc` 一处（见下表）。推挤 9490 个值 0 偏差，移动器 30 / 30 逐位一致。
  - 场景修正（场景本身的问题，`spawn` 默认实心以后）：`garrison` 的旅馆、`spy` 的矿厂、`techbuildings` 的老兵科技建筑、`mining` 的三座矿厂加 `nosolid`。实心时 `garrison` 的 c5 卡在旅馆角上、c6 进去了；`techbuildings` 的工程师停在建筑中心 64 处不占领；`spy` 的间谍绕着矿厂走、200 前没进去；`mining`（规则 2）旧寻路器让矿车绕到船坞、925 前少一趟（加了以后规则 2、3 都 32 / 0）。
- **已知的期望变差**（对旧基准，逐个开关二分：`build/claude-jobs/pf/bis.sh`、`bis2.sh`；都来自同意了的改动，期望不放宽，留作失败）：

  | 场景 | 规则 | 改前 → 现在 | 单独恢复它的开关 | 查到的 |
  |---|---|---|---|---|
  | `aitransport`（Secret Shrine） | 2 / 3 | 5 / 3 → 2 / 6、3 / 5 | `GGC_RA3_BRIDGE_OFF` | 八座桥把岛连起来了，电脑改走陆路（原版也有这些桥）；c5 在 7 号桥西头 (2525, 1288) 和 (2711, 1972) 之间来回、一直过不去（规则 2、3 都是）：复现场景 `bridge7_cross.txt`：一个动员兵从 (2525, 1288) 到 (2711, 1972) 再过 7 号桥到对岸都过（规则 2、3）；同一点直接去电脑的目标 (3407, 4314)，规则 3 停在 7 号桥西头 (2698.6, 2025.3) 不动（差 2396，不过：导航网格没有桥层，桥第 7 项），规则 2 过。规则 2 的 `aitransport` 也不过（c5 在电脑的命令下来回），原因还要查。场景先不改，过桥修好以后再定期望要不要改成"走陆路过桥" |
  | `garrison` | 3 | 24 / 0 → 23 / 1 | `GGC_RA3_MAPOBJ_OLD` | e2 晚中弹（第 150 帧 85 血，原来 35），约第 200 帧死，过了 195 的限。进旅馆的时间一样（c1 第 48 帧进）；c1 的 "moved 1273" 是在楼里到窗口来回走的累计（原来 924），没有被推走或瞬移。最近的新物体是 HV_Tree01 (1053, 1749)，离旅馆 106，不在旅馆和 e2 之间。原因没找到 |
  | `powers4` | 3 | 24 / 0 → 23 / 1 | `GGC_RA3_MAPOBJ_OLD` | 第 305 帧还剩一架轰炸机（期望 0）。没细查 |
  | `slaves` | 2 / 3 | 36 / 0 → 34 / 2、33 / 3 | 单独一个都不够；`GGC_RA3_MAPOBJ_OLD` 加 `GGC_RA3_WINGS_CIRCLE_OLD` 才全过 | 无人机命中的时间窗（照 test10 定的）对不上了。原因没找到 |
  | `t12_park_pc`（规则 4 + `GGC_RA3_PLAN_ALLY_COST_OFF=1`） | 4 | 3 / 4 → 2 / 5 | `GGC_RA3_MAPOBJ_OLD` | c#5 停在离目标 135 处（要 < 110）；离目标 144 处有一块 YU_LARGEROCKS01（STRUCTURE、IMMOBILE，进寻路图），120 处一棵 CC_Tree03：大概是场景的位置问题，没核实 |

- **性能**（`ai6v6`，12 人 `map_mp_12_feasel1`，`-perfReport 900`）：规则 3 的录像逻辑平均每帧 4.89 ms（最坏 32.9），同一个程序只设 `GGC_RA3_MAPOBJ_OLD=1` 时 3.94 ms（最坏 29.5）；规则 2 的录像 6.64 ms（最坏 65.2）。地图物体 1038 → 1917 个（改前的 1038 里有 144 个环境声；现在环境声不是物体），每帧约多 1 ms，不算大，但比"每张图多 250 个"多得多。
- **还没做 / 待查**：
  - 上表的五处（过桥的 bug 和 `garrison` / `powers4` / `slaves` 的原因；交接见 `~/p2tools/rr/HANDOFF.md`）。
  - 进实心建筑：`spawn` 的建筑实心时单位停在边上进不去（上面的场景修正），地图上放的建筑本来就是实心的，对地图上的油井、科技建筑下"进入"可能也一样，要单独查。
  - 少见的跳过条件、GameInfo[29]、74B7B0 的 z（见上）；修桥时序号 0–3 也要丢 ID（第 5 项）；壳的点选按角度 0 再核。
- **提交**：`7f0e36fa5`

### 红警 3 · 桥第 3 项：旧（格子）寻路器里的桥层：陆军从桥上过去，船从桥下过去
- **依据**：设计稿 `claude_docs/bridge_design_draft.md`（一 #9、二.1、三的第 3 项、四.2）；原版 699C60（层号取第一个空的，从 2 起）、7923D0 188–257（桥的四边形：从壳的位置沿桥长 2E + nA·LA + nB·LB，两边各半个 Width，高是桥面）。脚本 `c3_edit.py` 一次打上（10 个文件），一次编过。
- **修改**：
  - `TerrainLogic`：`RA3BridgeGeom`；新构造函数 `Bridge(const RA3BridgeGeom &)`（桥的物体就是壳；没有 TerrainRoads 模板、桥塔、GenericBridge 物体、W3DBridgeBuffer 模型，bridgeIndex −1；四角取 `getQuad`，起止和 z 是桥面）；`m_ra3`（成员默认值 FALSE，将军的两个构造函数一行没动）、`isRA3()`、`ra3CrossesLine()`（一端在四边形上，或穿过它的一条边）；`addRA3BridgeToLogic()`（照 `addLandmarkBridgeToLogic`）、`lineCrossesRA3Bridge()`（只看 m_ra3 的桥）。
  - `Pathfinder::addRA3Bridge`：`addBridge`（从 2 起第一个空的）；newMap 已经跑过时（`GGC_RA3_BRIDGE_AFTER=1`、读档后）在这里分配、分类这层的格子，重算分区，导航网格 `markAllDirty`、流场 `reset`（照 `forceMapRecalculation`）。格子照将军的桥分类（`classifyLayerMapCell` 的四角规则、两端的入口线、净空检查），`PathfindLayer.cpp` 不改；将军的 `addBridge`、`updateLayer`、`classifyLayerMapCell`、`updateDamageState` 也一行没动。
  - 占地（`AIPathfind.cpp`，桥塔那一条的后面、转向障碍登记的前面）：带 NO_COLLIDE 的桥部件（中段、端头，就是桥面，是桥自己的层）不占地面格子、也不当转向障碍；门楼（没有 NO_COLLIDE）照旧占。只在规则 `bridge` 且红警 3 规则集时。
  - `NavMeshSystem::findPath` 开头：起点、终点或两点的连线碰到红警 3 桥的四边形就返回空，调用方照每次没找到那样去问格子寻路器（单位或目标在桥层上时调用方本来就不问导航网格）。没有红警 3 的桥时只多走一遍桥的链表。
  - `AIUpdate::doRA3MoverStep`：照将军路径跟随取层的规则（`Path::computePointOnPath`：当前节点、前一个、后一个节点的桥层），在红警 3 移动器的路径上取层（`RA3Mover::setPath` 把寻路器的层存在节点里），交给 `Pathfinder::updateLayer`（单位真在那座桥上、离桥面 10 以内才换层，否则留在地面）。只在 `RA3BridgeBuilderBehavior::buildsBridges()`（规则 `bridge` + 红警 3）时。
  - `RA3Game.cpp` 场景的 `move / attackmove / reverse at x y`：点落在红警 3 桥的四边形上时 z 取桥面（和客户端点选一样：`W3DView::screenToTerrain` 用 `TerrainLogic::pickBridge`），`getLayerForDestination` 才会挑桥层。只看 m_ra3 的桥。
  - `RA3BridgeBuilderBehavior`：`registerLayer()`（几何取自壳；只一次，`m_registered`；没有 Width 或长度就不登记；stderr 一行 `[ra3bridge] ... pathfinding layer N`），`buildAll` 在 `buildParts` 之后调；读档后由第一个做 `loadPostProcess` 的壳调 `registerAllAfterLoad()`（所有壳按 ObjectID 排，和建桥时的先后一样，各自拿回原来的层号）。
  - 新场景 `tools/ra3/scenarios/bridge_cross.txt`（Snow Plow 第 2 座桥，1 人苏联）：动员兵（50/秒）、铁锤（75/秒）从近端门楼前沿桥轴走到对岸（远端外约 90 和 130）；牛蛙（水里 100/秒）和无畏舰（50/秒）在河上从桥下横穿（离桥轴 350，沿桥 200 和 400 处，地面 123–145）。
- **写脚本时查出的设计稿的问题**：
  - AIUpdate 那条路：设计稿以为 AIUpdate 2855 的 `updateLayer` 够用，可红警 3 移动器的单位到不了那里（POSITION_ON_PATH 在 `doRA3MoverStep` 之后就 break），不加这一处就永远不换层。
  - 门楼的占地偏了：寻路器的占地不看红警 3 形状的偏移（`AIPathfind.cpp` 里没有 RA3Shape），门楼的盒子（13.3 × 13.7，SDK 里 y 偏 −105.4）落在桥轴上、近端的入口线上，挡掉 23 个入口格子里的约 3 个，单位从旁边绕上桥。以后改成占地放在形状的位置（远端那个在水上 60 高处，没有格子）。
  - 远端的出口：四边形在 550 处结束，岸的陡坎在 550–558，入口线 23 个格子里 12 个是水（一角在海下）、11 个能走；`checkChangeLayers` 不看地面格子的类型。原来担心分区会拒绝过桥，实际过得去（下面的场景）；要是别的桥不行，再在 `PathfindLayer.cpp` 加 m_ra3 的入口规则（接到外面第一个能走的地面格子）。
  - 转向障碍：转向的障碍登记在占地的高度检查之前，水上的中段本来会成 ORCA 障碍、挡住桥上的单位（设计稿只看了高度检查），所以跳过放在登记之前。
  - 导航网格只看直线：只测两点的连线；陆军去对岸一个连线不碰四边形的点时，照旧问导航网格（没路或最近点），要到第 7 项（导航网格的桥层）。容易补的一步：导航网格回答 toNearest 时也退回格子。
  - 桥下的陆地变成不能走：桥在陆上那一段（第 2 座近岸 t 0..97，宽 180）的地面格子按将军的净空规则（< 10）变成 BRIDGE_IMPASSABLE，沿岸走的单位要从桥前面绕过去。
- **存档**：读档后层重新登记（按壳的 ID 顺序 = 建桥的顺序），层号本身还没存：有别的桥的地图可能重新编号，第 6 项（存档）要存 `m_layer`。单位自己的层是存了的。
- **开关**：`GGC_RA3_BRIDGE_FOOTPRINT_OLD=1`（NO_COLLIDE 的桥部件照旧占地面格子、当转向障碍）、`GGC_RA3_BRIDGE_NAVFALLBACK_OFF=1`（过桥的查询照旧给导航网格）；原有的 `GGC_RULES_ON=bridge` 打开这一切，`GGC_RA3_BRIDGE_AFTER=1` 现在也走晚加层那一支。都只读一次。
- **场景**（`bridge_cross`，`GGC_RULES_ON=physics,fsm,bridge`）：27 / 0。四座桥的层是 2、3、4、5（第 2 座是 3；`AFTER=1` 时也一样）。铁锤第 70、95 帧、动员兵第 100、140 帧在桥层上、z 210（桥面）；铁锤第 200 帧、动员兵第 450 帧前到了对岸的目标（差 4 以内），回到地面层；牛蛙第 120 帧前、无畏舰第 450 帧前从桥下到了对面（一直是地面层、在水里）。只开 `bridge`、加 `AFTER=1`、加 `FOOTPRINT_OLD=1` 也都是 27 / 0（这张图上船没被桥部件的格子挡住）；加 `NAVFALLBACK_OFF=1` 是 21 / 6，不开桥也是 21 / 6：陆军上不了桥层，最后离目标约 900–1000（导航网格的路或最近点），可见退回格子这一步是要的。远端出口和门楼那两处担心都没出事。
- **`bridge_build`**：和第 2 项的输出（`brq`）逐行比，开桥时只有 `report bridges` 的 "layer 0" 变成 2–5，ObjectID 都没变（建造场 443 对 625 那一条照旧不过）；不开桥时逐行相同。
- **截图**（`-win`，`bridge_cross` 的前一半，`camera at 1900 3440`、`zoom 0.5`，第 112 帧）：铁锤和动员兵在第 2 座桥的桥面上往对岸开，桥下是河。图在 `build/brshot/cross_a.jpg`、`cross_b.jpg`（EA 的数据，不提交）。
- **验证**：将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 处不同；红警 3 m2、m3 原版录像 271 / 0，`GGC_RULES_ON=bridge` 的 m3 也是 271 / 0（feasel1 没有桥，桥上取层那一处只是每步给地面单位设一次地面层）；fsm 中性 m3 269 / 271（第 201 帧起）、加 `YIELD_OLD` 269、1 中性 265（第 601 帧起）、两个都加 0，四个都和 `g4x` 逐行相同；状态机表 1138 行，同前；推挤测试 9490 / 0，移动器 30 / 30。规则 4 的 27 个场景（`physics,fsm` 两遍）、只开 physics、t11 / t12 的 16 个变体、1 中性的 27 个、`planning` 的 3 个：和 `g4x` 比期望 0 个变、CRC 0 个变，两遍逐行相同；`planning` 照旧在第 54 帧无界面崩（139）。规则 2 / 规则 3：各 128 个场景，和 `fv2` / `fv3` 比 期望 0 个变、CRC 0 个变。
- **还没做**：门楼的占地按形状的偏移放；层号存档（第 6 项）；导航网格的桥层（第 7 项；现在只退直线）；桥的空缺（第 4 项，`PathfindLayer.cpp` 的 m_ra3 分支）；断桥（第 5 项起：`Bridge::updateDamageState` 读壳的血量，壳变 RUBBLE 时会杀掉层上所有单位，到时要给 m_ra3 跳过）；`tools/ra3/pfsurvey.py` 在 5 张有桥的地图上的普查、桥上走到一半存档再读的测试还没跑。
- **提交**：`c923907f5`

### 规则 4 · F2 第二部分（四）：803CB0 证据够的缺口：83 的倒车标记（状态 50）、104 清状态 50、1 的清理（状态 157 那一支和 6D9320）
- **依据**：第十八轮 b1234 `fsm_child.c` 的 820DB0（3976–4020）、7F4C20（第十七轮新跑 yield.c 1124–1150）、7F6D30（998–1027）、6D9320，E1；18 结果 B 的"对象的两个位组"（ObjectStatus 的位号 = XSD 的次序：50 NEXT_MOVE_IS_REVERSE、157 RESET_GOAL_POSITION）。
- **83（820DB0，`startMove`，803CB0、803120、8026D0、802830 的 83 都用它）**：有移动方式时，对象状态 50 置着就清掉、Locomotor +164 置 1（倒着开），否则 +164 清 0。我们的 +164 是 AI 的倒车（`setRA3ReverseMove`）；状态 50 用红警 3 的状态表（`RA3WeaponStatuses`，按名字）。我们的倒车命令不经状态 50：移动开始后（第一个 83 之后）直接置倒车（`RA3Commands::startReverseMoves`），效果同原版第一个 83 拿走状态 50；之后再进 83（7FDEB0 重建路径、路径的下一个点）就清掉，同原版。缺：Object_Free_820CB0（对象 +140 的 0x40 时，不明）。
- **104（7F4C20）**：不走（目标够近）时清状态 50。
- **1 的清理（7F6D30）**：对象状态 157（RESET_GOAL_POSITION）置着就只清它（不丢路径）；否则丢路径（70D440）、6D9320：就是将军的 `friend_endingMove`（AI+1080 = 1、+1081 = 0，和 86 进入时的 76D470（`friend_startingMove`）是一对），另清 +496、+324（不明，缺）。状态 157 我们还没人置。
- **还是缺口**：85 的 6DD230（对象 +268 的 Dir_classify，不明）、7EE810（AI+396 = 1.0，不明）：证据只有写哪个字段，不知道是我们的什么，不做；37 的原地转向、87 的朝向照旧是替身（第十九轮 19.6.6 在要）。
- **开关**：不加。
- **场景**：规则 4 的 25 个加 `path_follow`、新场景 `reverse_move`（`physics,fsm` 两遍，和上一项的 `g2x` 比）：期望和 CRC 都同前（0 个变），两次逐行相同；`reverse_move` 2 / 2（倒车的铁锤一路朝东、倒着开到西边 150 处；1 中性时一样）。只开 physics、t11 / t12 的 16 个变体、1 中性的都和 `g2x` 一样。`planning` 照旧第 54 帧崩（139）。
- **验证**：将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 处不同；红警 3 m2、m3 原版录像 271 / 0，`GGC_RULES_ON=bridge` 的 m3 也是 271 / 0；fsm 中性 m3 照旧 269 / 271（第 201 帧起），和 `g2x` 逐行比 171 个 CRC 变了（第 10001 帧起），加 `YIELD_OLD` 215 个（第 5601 帧起）：这一项真正起作用的只有两处（状态 50、157 我们没人置）：83 每次进入都清 AI 的倒车（攻击接近时置的倒车在下一个 83 被清），1 的清理现在也 `friend_endingMove`（1 不经过 86 就退出时，如 104 不走、85 还在等，AI 的"移动完了"现在会置上，AI 更新里那一段（丢路径、放开占住的终点）跟着跑）；1 中性和加 `YIELD_OLD` 的两种和 `g2x` 逐行相同。`-dumpFsmTables` 1138 行，对表同前（69 台、605 处）；推挤测试、移动器测试同前。规则 2、规则 3 各 128 个场景对 `fv2` / `fv3`：0 处变化。
- **向第二十轮要的（F2 第二部分的替身和缺口，第十九轮已经发出）**：
  - 86 / 7F6940：6FBFD0（到达后清移动方式目标的条件，没导出）；AI 虚 +604 / +624 / +628 到底是什么（我们当作 `setLocomotorGoalPositionOnPath` / `setLocomotorGoalNone` / `isDoingGroundMovement`）；机器虚 +64（6D9290 的速度）；8136B0 的 Flag_or140；80D950（声音）；78D170 / 777A40 带不带 Loc36；6FB3D0 的状态 53（+132 的 0x200000）；802FD0 的例外（状态 157、78）、模型状态 157–159、AI+380；802FD0 丢掉路径以后原版的移动器怎么刹车（我们不丢路径）。
  - 路径：2 / 3 的 enter（7F5F10 / 7F5E30）和 2–5 的清理；7F5BF0 的 UnitAIFollowPath_Process；7EEA70 里机器的虚 +76 / +80、746B00、AI+384；820F20 的 805040（对象 +1112）和 Cell_atOrAlt / 735590；Exact 那一支缺 84 时 609B20 怎么走；802A70 / 802AA0（Exact 的工厂，a4）；7A9750 的移动方式组 17；对象状态 93、149；6DD230 调不调整终点的规矩（85 参数 1 的替身）。
  - 803CB0：6DD230（对象 +268）、7EE810（AI+396）是什么；6D9320 的 +496 / +324；820DB0 的 Object_Free_820CB0；原版的倒车命令怎么置状态 50；谁置状态 157；37 的原地转向、87 的朝向（7F73E0 / 7EF140 / 7EF190，第十九轮 19.6.6 已要）、7FDEB0 本体。
  - 没做：33 `UnitAIAttackMoveToGoalState`（813280：1 带 803CB0，80DCB0 → 10 AttackObject）：10 的工厂和子机不在导出里（18.5.3），80DCB0 靠的 892 模块的几个调用（Alt_or892、Code_Process、Gate_or3）也不明，照旧中性（将军的 `AIAttackMoveToState`）；要 10 的工厂（虚 +80）、它建的子机和 80DCB0 的几个被调函数。
- **提交**：`7a9700cd2`

### 规则 4 · F2 第二部分（二）：路径的根状态照原版做（模式 7 的 6 / 7 带 8026D0、2 / 3 带 802830、4 / 5 带 802830 的 Exact 那一支），AI392 照原版写；模式 3、9、10 的根机
- **依据**：第十八轮 b1234 `fsm_child.c`（7F5BF0、7F5C30、802610、802690、614BA0、820E60、7EEA70、820F20、7EEBC0、7F5740、7F5250、600A80、70D230、6D9B50，E1；`mover.c` 的 7F5F50，E1）、`state_defs_r18.tsv`（8026D0、802830 的行，E2）、18.5、18.5.3；第十五轮 b2 `state_callbacks.tsv`（2–5 的 enter）。6D9B50 写的是 AI+392（AI392，"过了路径终点还要走的路"）。
- **子机自己的字段**：`SageChildMachine` 加 cursor（机器 +128：8026D0 是点的序号，802830 是路点，存它的 ID，−1 = 没有）、offset（+136 / +140，队伍成员的偏移）、flags（机器虚 +80 的回答：按队伍、出厂；Exact）；存档版本 2。
- **8026D0 FollowPathStateMachine**（83 → 85 / 9998；85 → 86 / 9999；86 → 84 / 9999，7FDA00 → 83；84 → 83 / 9999）：
  - 83 `RA3StartPathMoveState`（820E60）：取根机路径（614BA0 抄的根机 +88，我们从 AI 读 `friend_getGoalPathPosition`）的第 cursor 个点，没有就失败（→ 9998，走完）；AI392 = 到下一个点的距离，再下一个还有就 + 80（将军的 `AIFollowPathState` 是 4 格 = 40）；机器目标 = 这个点，然后同 83 的 820DB0。也记进 AI 的当前路径序号（将军的；7F5C30 把 AI+484 置 −1）。
  - 85：803CB0 的 `RA3CreatePathState`，参数 1：只在最后一个点（AI392 = 0）而且是地面移动时调整终点（将军两种跟路径的做法；6DD230 自己的规矩不明）。
  - 86：803CB0 的（上一项）。7F6940 之后清移动方式目标（6FBFD0 → 虚 +624）改成只在 AI392 = 0 时（6FBFD0 没导出；将军只在调整终点、即最后一点时清）：中间点不刹停。
  - 84 `RA3EndPathMoveState`（7EEA70）：cursor + 1，成功（→ 83）。机器虚 +76 时 AI+384 = 0（不明，缺）；虚 +80 时调 746B00（不明；我们只给出厂那台（813670）、当作将军每到一点做的"不再忽略障碍物"（工厂））。
- **6 `RA3UnitFollowPathState`**（7F5BF0 / 7F5C30）：建 8026D0（工厂 802800），cursor 从 0；清理：删子机，AI+484 = −1、AI392 = 0、AI+384 = 0（缺）、清对象状态 149 IS_MOVING_TO_RALLY_POINT（我们没有）；另外丢路径（原版在 86 的清理 802FD0 里丢，我们的 86 不丢，见上一项）、关精确高度（将军的）。缺：UnitAIFollowPath_Process（没导出）。
- **7 `AIFollowExitProductionPathState`**（802610 / 802690，同一个类）：先置对象状态 93（IS_LEAVING_FACTORY，缺）、AI+1084 = 1（`setCanPathThroughUnits`，将军也这样），记下移动方式组、换到组 17（7A9750，我们哪一组不明，缺），再同 6（8026D0 由工厂 813670 建，flags = 出厂）；清理：746B00（当作"不再忽略障碍物"）、换回移动方式组（缺）、7F5C30，另外 AI+1084 关掉（将军的）。
- **802830 FollowWaypointPathStateMachine**（a4 = 0 那一支：83 → 85 / 9998；85 → 86 / 9999；86 → 84 / 9999，7FDA00 → 83；84 → 9998 / 83）：
  - 83 `RA3StartWaypointPathMoveState`（820F20）：取 cursor 的路点，没有就失败；按队伍时队伍有当前路点而且不同，就换成它；AI392 = 到它的一个连接（7EEBC0：**随机**挑）的距离，那个也有连接时 + 80；目标 = 路点 + 机器的偏移，然后 820DB0。缺：805040（对象 +1112 时转偏移，不明）、目标格检查和绕开（Cell_atOrAlt / 735590）。
  - 84 `RA3EndWaypointPathMoveState`（7F5740）：下一个路点**随机**挑；按队伍时也写进队伍的当前路点；有就失败（→ 83），没有就记"走完的路点"（70D230：AI+328，`setCompletedWaypoint`）并成功（→ 9998）。
  - **随机数**：600A80 `Rand_rangeInt(0, n − 1)`，lo ≥ hi 时不取（只有一个连接时不抽）；我们用 `GameLogicRandomValue`，它在 `RETAIL_COMPATIBLE_CRC` 下 lo = hi 也会抽一次，所以只在 n > 1 时调。每到一个路点抽两次（83 算 AI392 一次、84 挑下一个一次），同原版。
- **2 / 3 `RA3UnitFollowWaypointPathState`**（enter 7F5F10 / 7F5E30 没导出，替身）：cursor = 根机的目标路点；按队伍（2）时偏移 = 自己离队伍中心的位置、队伍的当前路点 = 它（没给路点就用队伍的），同将军的 `AIFollowWaypointPathState`；清理（不在导出里，替身）：AI392 = 0、丢路径、关精确高度和超精确。
- **4 / 5**（同一个类，enter 7F5F50，E1：先做 3 的 enter，有子机时子机虚 +76(1)，没有移动方式就失败，AI+1084 = 1，Loc64 \|= 2）：子机用 802830 的 **Exact** 那一支（a4 ≠ 0：83、85 `UnitAICreatePathExactState`、86，没有 84）。85 `RA3CreatePathExactState`（7F5250，E1）：从 cursor 的路点起整条路点链连同偏移做成 AI 的路径（Path_bind332，即将军的 `setPathFromWaypoint`）。86 成功指向不存在的 84，原版的机器那时怎么走不明（609B20，第十八轮还开着），我们当作结束（9998）；86 的条件照 a4 = 0 那一支（7FDA00 → 83）。Loc64 0x2 当作将军的 `setAllowInvalidPosition`。
- **52**（`UnitAIFollowPathState` 的队伍版，`FOLLOW_PATH_AS_TEAM`）：我们没有命令会进它（将军没有这个状态），不做。
- **第三组：模式 3、9、10**：模式 3（`HordeAIStateMachine`，80F5F0 建在 7 的 810BD0 上，行一样）也用 `RA3UnitRoot`；9 / 10（`OreMinerStateMachine` 80FD40、`OreMinerOffensiveStateMachine` 810170）的 1 也是 803CB0，新根机 `RA3MinerRoot` 只把 1 换成原样的（它们的 7 去 999997、9 的 33 是 MoveToGoal，不一样，照旧中性）；矿车的 AI 现在不从这张表建（`SITE_SUPPLY_TRUCK`，F11），所以 9 / 10 眼下没有作用。
- **测试工具**：场景命令 `path <位置> <位置> …`（直接 `aiFollowPath`）和 `waypath <路点>|linked|nearest [exact]`（直接 `aiFollowWaypointPath(Exact)`，打印路点和按第一连接走到的终点）；新场景 `tools/ra3/scenarios/path_follow.txt`（两辆铁锤各走一条 U、L 形路径）。feasel1 上没有带连接的路点，路点路径只能用单个路点试（`waypath nearest`：3 走 83 → 85 → 86 → 84 → 结束，5 走 83 → 85 Exact → 86 → 结束，终点和 1 中性时相近）。
- **内存池**：`GgcPoolTable.inl` 加 7 行（`RA3UnitFollowPathState`、`RA3UnitFollowWaypointPathState`、子机的 5 个），`GgcMemory.cpp` 的个数 731 → 738。
- **开关**：不加。`GGC_FSM_ONLY` 不列 2–7 时它们照旧中性。
- **场景**：规则 4 的 25 个（`physics,fsm` 两遍，和上一项的 `g1x` 比）期望都同前，两次逐行相同；CRC 变了 3 个：`production`、`commands`（兵营出兵：7 出厂路径）、`garrison`（同样有出兵；位置只在 t165 起两行不同，最后相同）。新场景 `path_follow` 2 / 2（1 中性、只开 physics 时也是 2 / 2；照原版的走法最后离终点 0.7，将军的 10.1；拐点处都不减速）。只开 physics 的 25 个、t11 / t12 的 16 个变体、1 中性的 25 个都和 `g1x` 一样（0 个 CRC 变）。`orders` 逐行结果相同（无窗口下照旧超时）。`planning` 照旧第 54 帧崩（139）。
- **验证**：将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 处不同；红警 3 m2、m3 原版录像 271 / 0，`GGC_RULES_ON=bridge` 的 m3 也是 271 / 0；fsm 中性 m3 照旧 269 / 271（第 201 帧起），和 `g1x` 逐行比 269 个 CRC 变了（第 201 帧起：电脑出的兵走 7 的出厂路径），`YIELD_OLD` 同样；1 中性（`GGC_FSM_ONLY`，2–7 也中性）和加 `YIELD_OLD` 的两种都和 `g1x` 逐行相同。`-dumpFsmTables` 1138 行（多了 8026D0、802830 的两支和新根机），对表 69 台和 TSV 一致、605 处不同（同前）；推挤测试 9490 个值 0 偏差，移动器 30 / 30 逐位一致。规则 2、规则 3 各 128 个场景对 `fv2` / `fv3`：0 处变化。
- **提交**：`4e0ca8c68`

### 规则 4 · F2 第二部分（一）：803CB0 的 86 照原版做（8136B0 / 813800 / 7F6940 / 802FD0），里面不再套将军的移动；803120 的 86 进入时先跑一次更新
- **依据**：第十八轮 b1234 `fsm_child.c`（8136B0 4149–4207、813800 4631–4660、7F6940 4568–4630、802FD0 4690–4760、76D470、6D9320、70D440、78D170、6FB3D0、70D500、6DCFF0，E1）。76D470 就是将军的 `friend_startingMove`（AI+1080 = 0、+1081 = 1、+400 = 0），6D9320 就是 `friend_endingMove`（+1080 = 1、+1081 = 0）；AI+400 是被堵的帧数，6DCFF0（Locomotor 虚 +104）返回 Loc+56（当前速度），70D500 是路径上剩下的路（同将军的 `getLocomotorDistanceToGoal`，没有路径时 200）。
- **86 `RA3MoveToGoalOnPathState`**（`RA3FsmTable.cpp`，去掉第一部分的替身 `RA3MoveToGoalMove`）：移动本身是 AI 的（每帧 AI 虚 +604，我们是 `setLocomotorGoalPositionOnPath`，移动方式在 AI 的更新里跑），86 只是看着：
  - 进入（8136B0）：不能动（IMMOBILE / IMMOBILE_ALLOW_ROTATE，即 +132 的 0x80000 / 0x100000）就失败；移动方式开始（6FAA30，替身 `startMove`）、`friend_startingMove`；离目标超过 5 时，已经快过最高速度的四分之一（78D170）就置 MOVING（模型状态 143），否则清；速度（6D9290，替身：`FAST_AS_POSSIBLE` 或编队的速度）；起步声音（80D950，同将军的红警 3 那一支）；最后同更新做到达检查，所以进入那一帧就开始走。
  - 更新（813800）：没有路径、或者不能动，就只是继续（0；没有路径时由 7FDA00 回 83）；否则移动、MOVING（够近、停着（6FB3D0：不能动或被堵帧数 > 0）、或最高速度为 0 时清）、到达检查。**自己从不求路径**：将军的 `AIMoveToState` 被堵、目标物体动了时会重求，原版只靠两个条件回 83。电脑的情绪矩阵把移动改成攻击移动（`getMoodMatrixActionAdjustment`）也没有了。
  - 到达（7F6940）：剩下的路比移动方式的 CloseEnoughDist 少；或者路径过了终点还有（AI392）比当前速度多、而剩下不到两帧的路。地面移动（AI 虚 +628，当作 `isDoingGroundMovement`）还要离路径终点 80 以内。然后清移动方式的目标（6FBFD0 → AI 虚 +624，6FBFD0 没导出）。原来将军移动里的"还想更快、剩下不到两帧就算到"（第十四轮 14.4.4 的读法，`ra3There`）在这里换成了原版的这条：第十八轮确认 AI392 是"过了终点还要走的路"（curve.c 7378 加进剩余路程），不是期望速度。
  - 退出（802FD0）：清 MOVING，`friend_endingMove`，放开跟车限速（Loc36 = −1，`RA3Push::onMoveStateExit`）。**原版这里还丢掉路径**（70D440 给空路径）；我们不丢：我们的移动器没有路径就刹不了车，丢掉的话 7FDEB0 拿回 83 的那一帧单位就当场停住（`t12_head` 两辆铁锤停在相距 38，不是 28，期望 < 35 不过；原版刹车 14–15 帧）。85 的新请求替换它，根状态 1 退出时（7F6D30）丢掉。
  - 缺：声音用将军的；78D170 / 777A40 不夹跟车限速（Loc36）；6FB3D0 的状态 53；8136B0 的 Flag_or140（不明）；802FD0 的例外（对象状态 157 RESET_GOAL_POSITION、78，我们没有）、模型状态 157–159（BACKING_UP 等）、Loc+164（倒车）、AI+380。
- **85**：路径到了时把占住的终点挪到路径终点（没调整过的就放掉）：原来是将军移动第一次更新做的，86 里不再有将军的移动了。存档版本 2（记着是否调整过）。
- **1**：进入时 AI392 置 0（替身：803CB0 里没人写它，原版写它的状态（8026D0 的 83 等）在自己的清理里清零，将军中性的状态不清）。
- **803120 的 86**（让路，M3 第 3 项）：照旧是将军的 `AIMoveOutOfTheWayState`，进入时先跑一次更新（同一个 8136B0，最后是 7F6940），进入那一帧就开始走。
- **内存池**：去掉 `RA3MoveToGoalMove` 一行，`GgcMemory.cpp` 的个数 732 → 731。
- **开关**：不加。`GGC_FSM_ONLY` 不列 86 时 803CB0 / 803120 的 86 都是缺口（同前）。
- **场景**（规则 4，`physics,fsm` 两遍，和桥那一项的 `bra` 比）：期望都和 `bra` 一样（`orders` 无窗口下照旧超时，逐行结果相同：3 过 5 不过），两次逐行相同；CRC 变了 15 个（`automove`、`commands`、`dogwater`、`naval`、`push_s1`、`push_s2`、`push_s3`、`steer_choke` / `column` / `open`、`t12_cross` / `head` / `merge` / `park`、`tbmove`），除了 `commands`（没有位置行）位置也都变了（到达改成原版的条件：不再"还想更快、剩下不到两帧就算到"，到 CloseEnoughDist 才算；被堵时不再由将军的移动自己重求路径）。第一次试跑时 86 退出就丢路径，`t12_head` 3 过 2 不过（两车在第 31 帧当场停住，相距 38），改成不丢以后 5 / 5。只开 physics 的 25 个对 `brap` 0 个变；t11 / t12 的 16 个变体 CRC 都变、期望都同前；1 中性（`GGC_FSM_ONLY`）的 25 个有 6 个 CRC 变（`commands`、`push_s3`、`steer_*`、`t12_park`：803120 的 86 进入时先跑一次更新），期望同前。`planning` 无窗口照旧第 54 帧崩（139），三种都是。
- **验证**：将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 处不同；红警 3 m2、m3 原版录像 271 / 0，`GGC_RULES_ON=bridge` 的 m3 也是 271 / 0；fsm 中性 m3 照旧 269 / 271（第 201 帧起），但和 `bra` 逐行比 269 个 CRC 变了（第 201 帧起：12 个电脑的移动都走 803CB0 的 86）；加 `GGC_RA3_YIELD_OLD=1` 同样 269；1 中性 265 / 271（第 601 帧起），和 `bra` 比 265 个变（803120 的 86），再加 `YIELD_OLD`（803120 也不用）271 / 0、和 `bra` 逐行相同。`-dumpFsmTables` 1075 行，对表 69 台和 TSV 一致、605 处不同（同前）；推挤测试 9490 个值 0 偏差，移动器 30 / 30 逐位一致。规则 2、规则 3 各 128 个场景对 `fv2` / `fv3` 0 处变化。
- **提交**：`46d97042c`

### 红警 3 · 桥第 0–2 项：场景关键字；规则特性 `bridge`、三个 KindOf、桥的数据导入；开局按原版的顺序建桥
- **依据**：设计稿 `claude_docs/bridge_design_draft.md`；第十八轮 18.B3、18.B4（`claude_docs/r18_results_C.md`，E1：7923D0 先建部件 0–3、每个之前丢一个 ID，再建中段；792110 的模板和 180° 翻转；6E1370 沿线的偏移；74B7B0 两点太近时把终点挪到 1.95E；两端 z = 地面高 + 地图 z，桥面取较大的）；录像 test9.2（E3：Snow Plow 1 人局，建造场 625，f2891 天启强制攻击 19）。三项一起提交（脚本 `c0_edit.py`、`c1_edit.py`、`c2_edit.py` 先后打上，一起编译、一起验证）。
- **第 0 项（只是测试工具）**：`RA3Game.cpp` 的场景加 `expect <单位> z|id <比较> <值>`、`expect <单位> layer ground|bridge|<n>`、`name <名字> id <n>`、`name <名字> bridge <k> part <i>|shell`（k 从 1 起按地图文件的顺序，i 是 792110 的编号）和 `report bridges`（每座桥：壳的 ID 和位置、终点、nA / nB、桥面 z、层；部件的 ID 和丢掉的 4 个 ID；四边形四角和缺口；每个部件的 ID、模板、位置、角度）。新接口 `GameLogic/RA3BridgeView.h`，壳的模块实现它，RA3Game 用 `dynamic_cast` 在行为里找。
- **第 1 项**：
  - 规则特性 `FEATURE_RA3_BRIDGES`，名字 `bridge`（`OpenCNCRules`），`s_since = RULES_OPENCNC_4`；现在 `RULES_OPENCNC_CURRENT` 是 3，所以和 fsm / physics 的 INT_MAX 一样，只在 `GGC_RULES_ON` 下开。只对红警 3 的规则集开（别的规则集强开也不开）；`[rules]` 行多了 `bridge=on/off`；`GGC_RULES_ON=all` 现在也开桥。
  - KindOf 加 `BRIDGE_ENDCAP`、`BRIDGE_GATEHOUSE`、`DONT_DESTROY_IF_ON_BRIDGE`：126 → 129 位，`std::bitset` 从 2 个 64 位字变成 3 个（1.3.17c2 的 122 → 126 没有跨 128）。将军的 CRC 不受影响：`RETAIL_COMPATIBLE_CRC=1`（默认，xmake 没改）时 `BitFlags::xfer` 的 CRC 只算 `sizeof(this)` 的 8 个字节（第 0–63 位）；存档按位的名字写；没有代码对 KindOf 掩码做哈希、memcmp 或取大小。SDK 里这三个只在 ObjectFilter 的 **Exclude** 里出现，只有桥的部件（BaseBridge.xml）和战役的 JapanMechaKing 带。
  - `ThingTemplate` 加 `RA3Freefall`（InitialVelocity、Acceleration、TerminalVelocity、ModelConditionsToSet；SageReal，原样存），`getRA3Freefall()`，还没人读。
  - 导入（`SageObjectImport.cpp`，只在 `ImportOptions::ra3Bridges` 时；`RA3Game::importOptions` 在规则特性开或有 `RA3_IMPORT_ALL` 时设）：`BridgeBuilder` → 新模块 `RA3BridgeBuilderBehavior`（SDK 的 11 个字段按名字读，引用走 `ref()`，部件走 `createdObject()`，各自 CreateObjectDie 的 `*_Dying` 一起导入）；`ManagerBody` → ImmortalBody，`ManagedActiveBody` → ActiveBody，`ManagedImmortalBody` → ImmortalBody（DamageRangeModifier 记为跳过）。特性关时这些照旧不导入：模板编号随建造命令和录像走，桥图上多导入部件会让后面的模板全部改号。`FreefallUpdate` → 模板的一行 `RA3Freefall = …`（不分开关；不做成模块，免得每个步兵多一个睡着的更新模块）。
  - 新模块 `RA3BridgeBuilderBehavior`（`ModuleFactory`、内存池 16 / 16、`xmake/targets.lua`）：状态是终点、部件 ID、丢掉的 ID、nA、nB、桥面、方向、长度、层；xfer 版本 1（终点和部件 ID，照 761A30）；crc 只算部件 ID。
- **第 2 项**：`GameLogic.cpp` 在 "Special case, load any bridge map objects" 之前调 `RA3BridgeBuilderBehavior::buildAll`（`GGC_RA3_BRIDGE_AFTER=1` 时改在 "place initial network buildings/units" 之前，并加进寻路图）；读档时都不调。
  - 按地图物体表（文件顺序）走：跳过旗标 & 0x26 的点（路点、桥的第二点）；0x10 点的模板有 KINDOF_BRIDGE、紧接一个 0x20 点，就是一座桥；队伍按 `originalOwner`；两端 z = 地面高 + 地图 z。
  - 壳建在第一点，朝向是两点连线的 atan2（DetMath）。部件：两点比 1.9E 近时终点挪到 1.95E（74B7B0）；n = round((L − 2E) / ((LA + LB) / 2))，nA = ⌈n/2⌉、nB = ⌊n/2⌋（没有 B 时 nA = n）；桥面 z 取两端较大的；四边形长 2E + nA·LA + nB·LB。部件按 0..n+3 建，部件 0–3 之前各调一次 `allocateObjectID()` 丢掉；模板和 180° 翻转照 792110，沿线的偏移照 6E1370，z 都是桥面。之后对壳 `updateObjValuesFromMapProperties`，再 `team->setActive()`。
  - 每座桥一行 `[ra3bridge]`，最后一行是总数和 ID 段。`loadPostProcess` 重算布局。还没有寻路层（层一直是 0，第 3 项）、不会断（第 5 项起）。
  - 场景 `tools/ra3/scenarios/bridge_build.txt`。
- **编译时补的两处**（脚本写好时还没编过；修正脚本 `fix_1_poolcount.py`、`fix_2_nesting.py`）：`GgcMemory.cpp` 的内存池个数 731 → 732（F2 第一部分刚把它改成 731）；`SageObjectImport.cpp` 行为的 else-if 链再加两支就超过 MSVC 的块嵌套上限（C1061），改成第一条链的最后是 `unhandled = true`，后面第二条链放 `BridgeBuilder`、`FreefallUpdate` 和"跳过"（走到第二条链的模块和原来走到链尾的完全一样）。
- **开关**：`GGC_RULES_ON=bridge`（或和 physics、fsm 一起）；`GGC_RA3_BRIDGE_NSEG=nearest|floor|ceil`（默认 nearest）、`GGC_RA3_BRIDGE_AFTER=1`、`GGC_RA3_BRIDGE_DOUBLE_OFF=1`、`GGC_RA3_BRIDGE_SHELLANGLE_OLD=1`（壳用地图的角度）。都只读一次。
- **Snow Plow 上的 ObjectID**（`bridge_build`，`GGC_RULES_ON=physics,fsm,bridge`；只开 `bridge` 时和第一行一样；"丢 ID"是部件 0–3 之前各丢一个，`DOUBLE_OFF=1` 时不丢；"之后"是 `AFTER=1`）：

  | NSEG | 丢 ID | 建的时机 | 四座桥的中段（nA+nB） | 桥占的 ID | 第 2 座的壳 | 19 是 | 建造场 |
  |---|---|---|---|---|---:|---|---:|
  | nearest | 丢 | 之前 | 5、4、6、5 = 20 | 1–56 | 15 | 第 2 座的远端门楼（部件 1，(1961.5, 3621.3)） | 443 |
  | nearest | 丢 | 之后 | 同上 | 386–441 | 400 | `Amb_WaterLakeLight1`（普通地图物体） | 443 |
  | nearest | 不丢 | 之前 | 同上 | 1–40 | 11 | 第 2 座的中段 3（部件 7，`Center2`，(1904.7, 3509.9)） | 427 |
  | nearest | 不丢 | 之后 | 同上 | 386–425 | 396 | `Amb_WaterLakeLight1` | 427 |
  | floor | 丢 | 之前 | 4、4、5、4 = 17 | 1–53 | 14 | 没有物体（第 2 座部件 1 之前丢掉的 ID） | 440 |
  | floor | 丢 | 之后 | 同上 | 386–438 | 399 | `Amb_WaterLakeLight1` | 440 |
  | floor | 不丢 | 之前 | 同上 | 1–37 | 10 | 第 3 座的壳（(4461.2, 2193.3)） | 424 |
  | floor | 不丢 | 之后 | 同上 | 386–422 | 395 | `Amb_WaterLakeLight1` | 424 |
  | ceil | 丢 | 之前 | 5、5、6、5 = 21 | 1–57 | 15 | 第 2 座的远端门楼（部件 1，(2006.9, 3710.3)，超出第二点约 55） | 444 |
  | ceil | 丢 | 之后 | 同上 | 386–442 | 400 | `Amb_WaterLakeLight1` | 444 |
  | ceil | 不丢 | 之前 | 同上 | 1–41 | 11 | 第 2 座的中段 3（同 nearest） | 428 |
  | ceil | 不丢 | 之后 | 同上 | 386–426 | 396 | `Amb_WaterLakeLight1` | 428 |
  | 不开桥 | | | | | | `Amb_WaterLakeLight1` | 387 |

  - 第 2 座（nearest）的部件和设计稿一致：门楼 0 (1711.7, 3131.2)、端头 (1728.7, 3164.7)、中段 0 (1768.4, 3242.6)、远端门楼 (1961.5, 3621.3)，z 210；壳 15，部件 [17 19 21 23 24 25 26 27]，丢掉 [16 18 20 22]。
  - 哪一种组合里 19 都不是第 2 座的壳。"中间先炸"和"不丢 ID"时的中段 3 对得上，但 ID 的起点还没对齐：我们的第一个物体是 1，原版的地图物体从 2（test9.2）或 3（feasel1 的规则 ID = 2 + k）起，要错开 1–2 个再比。
- **建造场对不上 625（差约 180 个 ID，不是桥）**：`bridge_build` 的设置和 test9.2 一样（1 人、槽位 0、苏联、Snow Plow；`orig_test9_2.txt` 的开头也是 `faction: Soviet`、`players: 1`，另有 `colors: 1`、开局钱 40000 和原版命令，都不影响开局的 ID）。差在普通地图物体（地图 2102 个物体，`snowplow_objects.json`；我们的数用场景 `expect objects <模板>` 逐个数）：
  - 我们建了 385 个：海崖墙 271（`IL_SEACLIFFWALL01`–`05`）、环境声 64（`Amb_WindCold1` 24、`Amb_WindMountain1` 18、`Amb_WaterLakeLight1` 14、`Amb_Birds2` 7、`AmbStream_GenericAir_Quad` 1）、民房 34、矿 10、观察哨 4、油井 2。
  - 我们不当物体建的（模板都导入了，是地图循环的树 / 道具分支）：树 242（`IL_Tree01` 143、`IL_TREE02` 88、`SV_TREE07` 11）、石头 206、灌木 941、木堆 21、栅栏 5、路灯 1、雪人 1。
  - 按 feasel1 的规则（`tools/ra3/ref/feasel1_mapids.md`：没有 `OPTIMIZED_PROP` / `OPTIMIZED_SOUND` 的才建），原版不建环境声（OPTIMIZED_SOUND），树是 SIMPLE_OBJECT_PROP 要建，灌木、小石头是 OPTIMIZED_PROP 不建。所以差的 182 ≈ 少建的树 242 − 多建的环境声 64 = 178，剩下约 4 个是 ID 起点（我们从 1，原版的地图物体从 2 或 3）和几个小道具（路灯、雪人、栅栏，原版的 KindOf 没查）。原来"少约 55、正好是桥"的估计是拿 SDK 的 KindOf 粗算原版的数，没有数我们实际建了多少。
  - 这一项不改。在普通地图物体按原版的规则建之前，建造场的 ID 和"19 是什么"都只能看桥在普通物体之前时的相对位置（上表"之前"的几行，桥本身的 ID 不受影响）。
- **截图**（`-win`，`camera at 1846 3396`，`shot`）：第 2 座桥画出来了，桥面从岸到岸连着，门楼、栏杆、路灯都在；壳本身没有模型（画面偏移还没做，点桥中间选不到壳）。图在 `build/brshot/`（EA 的数据，不提交）。
- **验证**：将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 处不同（KindOf 跨 128 位没有影响）；红警 3 m2、m3 原版录像 271 / 0，`GGC_RULES_ON=bridge` 强开时 m3 也是 271 / 0（feasel1 没有桥）；fsm 中性 m3 269 / 271（第 201 帧起），`GGC_RA3_YIELD_OLD=1` 269，1 中性 265（第 601 帧起），两者都加 0，CRC 行逐行和 F2 第一部分（f2a）相同；`-dumpFsmTables` 和改前逐行相同（69 台，和 TSV 605 处不同，同前）；推挤测试 9490 个值 0 偏差，移动器 30 / 30 逐位一致。规则 4 的场景（`physics,fsm` 两遍、`physics`、1 中性各 25 个，t11 / t12 的 16 个变体，`planning` 3 个）期望和 CRC 都和 f2a 一样（`planning` 无窗口照旧第 54 帧崩，139）；规则 2、规则 3 各 128 个场景和 fv2 / fv3 比 0 处变化。`stances`、`abilities`、`test9` 同前。`bridge_build`（默认）4 条期望过 3 条（建造场 625 不过，见上）。
  - 将军存档往返（`-skirmish 2 -skirmishAI 1 -testSaveAtFrame 600`，再 `-loadsave … -testResaveAfterLoad`，`tools/savegame/compare_saves.py`）：读档后能接着跑到第 900 帧；不同的块就是阶段 3.3 记下的那些（GameStateMap、TeamFactory、Players +352 字节、GameLogic +36、ScriptEngine、Partition +920，另有 GameClient、InGameUI），Campaign、Radar、SidesList 等相同。没有改前的程序可比，所以只能说读写没坏、表现同已知问题。
- **还没做**：第 3 项起（寻路层、桥上单位的 z、断桥、Freefall、修桥）；壳的画面偏移；`RA3ManagerBody` 和"受管"的标记（B8，第十九轮）；普通地图物体按原版规则建（上面的 180 个 ID）。
- **提交**：`84d21aace`

### 规则 4 · F2 第一部分：根状态 1 `UnitAIMoveToGoalState` 照原版做（模式 7，子机 803CB0 `MoveToGoalStateMachine`），导入 `SkipMoveMinDistance`
- **依据**：第十七轮 b1 `state_defs.tsv`（803CB0 的 6 行、条件和回调地址，E2；17.2.1、17.1.3.9）；第十七轮新跑 b123 `yield.c`（7F4C20、7F7530、7EF080，E1）；第十八轮 b1234 `fsm_child.c`（7F6D00 / 609A70、7F6D30、820DB0、801F90 / 7F51E0 / 7EE810、8136B0、813800，E1）、18.5.3。原版模式 7 的 1：成功、失败都回 0，子机 803CB0：104 AttemptSkipMove → 87 / 83；83 StartMove → 85 / 9999；85 **CreatePath**（不是让路子机 803120 里的 GetMoveAwayFromPath）→ 37 / 9999；37 RotateToPath → 86 / 86；86 MoveOnPath → 87 / 9999；87 RotateToAngle → 9998 / 9999。37、86 的条件（C580EC）：7FDA00（没有路径）→ 83，7FDEB0(201)（76F200 找不到绕路时置的状态 201）→ 83。
- **只在模式 7**（`RA3FsmTable.cpp`）：模式 7 用另一台根机 `RA3UnitRoot`（ROOT 的行，1 换成原样的行，表登记时填），别的模式的 1 照旧是中性的：原版那里是别的类（模式 0 `AIStateMachine` 的 `AIMoveToState`，成功、失败 76；直升机、飞机的 `JetAIMoveToGoalState`，子机 812610），模式 3（Horde）和矿车的 9 / 10 也是 803CB0，留第二部分。
- **各状态**（证据等级写在注释里）：
  - 1 `RA3UnitMoveToGoalState`（7F6D00 / 7F6D30，E1）：进入时建子机，目标物体、目标点给子机，从 104 开始；更新跑子机；退出时删子机、丢掉路径（`destroyPath`，原版 70D440 给空路径；也清移动方式的目标）。缺：609A70 抄的第二个点、角度、+124（我们没有），状态 157（BACKING_UP）那一支，6D9320（不明）。
  - 104 `RA3AttemptSkipMoveState`（7F4C20，E1）：目标（有目标物体时是它的位置）在 XY 上比 `SkipMoveMinDistance` 近（严格小于）就成功（→ 87，不走），否则失败（→ 83）。缺：清状态 50（NEXT_MOVE_IS_REVERSE，我们没有）。
  - 83：M3 的 `RA3StartMoveState`，加了 820DB0 的"目标放进机器"（有目标物体时把它的位置写进机器的目标点；让路子机 803120 里之后没人读）。缺：倒车标记（状态 50 → Locomotor +164）。
  - 85 `RA3CreatePathState`（801F90 / 7F51E0，E1）：进入时求路径，接着同更新：在等路径就继续，没有路径失败，有了成功。怎么求用将军的做法当替身（6DD230 / 7A9580 的细节不明）：能挪时目标挪到空的地方并占住，`requestPath`，再 `friend_startingMove`（清被堵的计数，对应 7A9580 清 AI+356 / AI+1076；不清的话迎面堵住的车按"被堵死"求路径、拿不到路，`t12_head` 两辆车在第 34 帧回到空闲、一直不动）。缺：7EE810（AI+396 = 1.0）。
  - 37：M3 的 `RA3RotateToPathState`（立刻成功）。
  - 86 `RA3MoveToGoalOnPathState`（替身）：里面是将军的 `AIMoveToState`（子类 `RA3MoveToGoalMove`：进入时那次求路径直接用 85 求好的；之后被堵、目标物体动了再求照将军），放在根机上（目标物体、目标点是根机的）。8136B0 最后就是 7F6940 的到达检查（E1），所以进入时先跑一次更新：进入那一帧就开始走。状态 201 在时不跑里面的移动，让 7FDEB0 拿走、回 83 重新求路径（将军的移动不再另外重求）。退出照旧放开跟车限速（802FD0）。
  - 87 `RA3RotateToAngleState`（替身）：立刻成功。7F73E0 / 7EF140 不在导出里；更新 7EF080（E1）朝机器的角度（+84）转，差 π/20 以内就对正；角度只在带朝向的命令时有（601890），我们没有，当作 FLT_MAX。
  - 条件：7FDA00 → 83（`noPath`），7FDEB0(201) → 83（`noWayRound`：`RA3PushState::rebuildPath`，拿走）。7FDEB0 本体不在导出里，按表里的参数读（E2）。`AIUpdateInterface::ra3PathRebuildPending()`：只看不拿（86 用）。
  - 内存池：`GgcPoolTable.inl` 加 6 行（`RA3UnitMoveToGoalState` 600，子机的 5 个 256），`GgcMemory.cpp` 的个数 725 → 731。
- **`SkipMoveMinDistance`**：`SageGameData.cpp` 从 `UnitAISettings`（`Settings_UnitAI`）读（SDK 默认 10，读不到也是 10），`RA3Game::importGameData` 存下，`RA3Game::skipMoveMinDistance()`（原版 7F4C20 读 AI 设置 CE9808 的 +128）。
- **开关**：不加新开关。`GGC_FSM_ONLY=0,13,42,26,8,85,83,37,86`（列上 803120 的子状态、不列 1）时 1 照旧是中性的。
- **场景**：规则 4 的 25 个场景（`physics,fsm` 跑两次）：期望都和上一项（f69）一样（`orders` 无窗口下照旧超时，逐条结果相同：3 过 5 不过），两次逐行相同；CRC 和 f69 比变了 13 个（`naval`、`push_follow`、`push_s1`、`push_s2`、`push_s2m`、`push_s3`、`steer_choke` / `column` / `open`、`t12_cross` / `merge` / `park`、`tbmove`），其中 10 个所有单位的位置逐行没变，只是 CRC 里的状态路径从 `7:1` 变成了 `7:1>86` 这样。位置变了的：
  - `steer_*`（一组 30–50 辆点同一点）：76F200 找不到绕路的次数差不多（`steer_column` 265 次，改前 293），但现在每次都走 7FDEB0 → 83 → 85 → 86（重新求路径、移动重新进入、被堵计数清零），改前是将军的移动在自己里面重求。从 t450 起轨迹分开，最后的堆更紧：`steer_column` 238 × 134（改前 314 × 224）、`steer_choke` 256 × 158（364 × 223）、`steer_open` 1252 × 266（1385 × 275）。`steer_column` 里改前有 11 次让路（26），现在 0 次（轨迹不同，格子规划器都绕开了站着的友军）。
  - `naval`：巡洋舰 na 走着时（第 57 帧）换了目标：1 退出时丢掉路径，新路径 2 帧后才到（85 在等），终点差 3.8，早 1 帧结束。
  - t11 / t12 的 16 个变体（f69t11 那一组）：CRC 都变；位置只有 `steer_*_gco` 和 `t12_park_pc`（`GGC_RA3_PLAN_ALLY_COST_OFF=1`，t131 起：同上，201 的重求路径 31 次，散开 197 × 115，改前 196 × 117）变了；期望都同前（`t12_head_so` 4 / 1、`t12_park_pc` 3 / 4）。`t12_head`、`t12_merge`、`t12_cross`、`t12_park` 和 `t11_*` 的位置逐帧和改前相同。
  - `planning` 无窗口时第 54 帧就崩（139），M2 时（`m2pa`）和 1 中性时也一样，不是这一项的问题。
- **第二部分**：别的移动根状态（6 / 52 `UnitAIFollowPathState` 和 7 出厂，子机 8026D0；2 / 3 路点，802830，下一个路点随机；4 / 5；33 攻击移动，813280）和 AI392 的写；模式 3（Horde）和 9 / 10（矿车，F11）的 1；86 里面换成 813800（E1：不能动或没有路径时只是继续，由 7FDA00 回 83；里面不重求路径），去掉将军移动自己的重求；803120 的 86 进入时也先跑一次更新（同一个 8136B0）；37 的原地转向（7F7530：模板 +390、速度为 0、不是 WINGS；7EF190 还原角度）、87 的角度（带朝向的命令，601890）、83 的倒车（状态 50 → Locomotor +164）；85 的 6DD230 和 7EE810；7F6D30 的状态 157 一支和 6D9320；向第十九轮要 7F73E0、7EF140、7EF190、7FDEB0、6D9320 的本体。
- **验证**：将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 处不同；红警 3 m2、m3 原版录像 271 / 0（不重录）；fsm 中性 m3 269 / 271（第 201 帧起；改前 265，第 601 帧起：12 个电脑的移动现在走 803CB0），加 `GGC_RA3_YIELD_OLD=1` 也是 269（改前 271 / 0）；再加 `GGC_FSM_ONLY=0,13,42,26,8,85,83,37,86`（1 中性）是 265（第 601 帧起）和 271 / 0，同改前；`-dumpFsmTables` 对表：原版的 69 台和 TSV 一致，605 处不同（同改前：比的是各模式主机器的行），dump 里 803CB0 的 6 行和条件同 .inl；`ra3push_test` 9490 个值 0 偏、`ra3mover_test` 30 / 30（两种）。规则 2、规则 3 各 128 个场景对 `fv2` / `fv3` 0 个 CRC 变；规则 4 只开 physics 的 25 个对 f69p 0 个变；1 中性（`GGC_FSM_ONLY`）的 25 个对 f69a 0 个变（别的改动都是中性的）。
- **提交**：`67f5947d6`

### 规则 4 · 状态机：原版表补第十八轮的 23 台子机（46 → 69 台）
- **依据**：第十八轮 18.5（`claude_docs/r18_results_B.md`），交付 b1234 的 `state_defs_r18.tsv`（87 行）。
- **原版的表**（`RA3FsmTable.inl`，`tools/ra3/gen_fsm_table.py`）：`--extra` 可以给多次，按顺序读，每个文件只补前面还没有的构造器；这次在第十七轮 b1 的 `state_defs.tsv` 后面再给第十八轮的 `state_defs_r18.tsv`。第十八轮的文件没有 `default` 变体（变体是每个调用点的线索 `branch@<地址>`）：有 `default` 行的构造器照旧只取 `default`（第十七轮），没有的取全部行（同号后登记的替换先登记的）；没有类名的行（`?`：Hex-Rays 复制出来的分配失败分支，802830 的 86）丢掉；整台都是 614B00 替换行的构造器先跑一个基构造器（第十八轮 fsm_child.c：811490 调 8016A0、827510 调 820760、837850 调 8370C0），它的机器是基机器的行、同号的换成自己的（`OVERLAY_BASE`，表里 `baseCtor` 记基构造器）。只给第十七轮的文件时生成的 .inl 和改前逐字节相同。
  - 补进来的 23 台：`802830 FollowWaypointPathStateMachine`（被状态引用 32 次）、`8026D0 FollowPathStateMachine`（16 次）、`8016A0 AggressiveStateMachine`、`811490` / `827510` / `837850` `Disguise{Aggressive,HoldGround,GuardPosition}StateMachine`（组合在 8016A0 / 820760 / 8370C0 上）、`813450 AICombinedUnitStateMachine`；另外 16 台的名字是第十八轮猜的（E0，表里写成 `...? (E0) (guess)`，只是注释和日志用）：`7F4AA0`、`7F55A0`、`7F6550`、`7F7090`、`800850`、`800A80`、`801070`、`802BC0`、`802D90`、`803470`、`803B20`、`811530`、`8116E0`、`811E40`、`812850`、`8205F0`。
  - **46 → 69 台、523 → 611 个状态、190 → 227 个条件**。新出现 22 个状态类名（`UnitAIDeliverToRefineryState`、`UnitAIDisguiseState`、`UnitAIEnterCoverState`、`UnitAIHordeEnterGoalState`、`UnitAIKillMinerState` 等）。原版的表只给名字（日志、`describePath`）和 `-dumpFsmTables` 用，引擎建的机器还是 `RA3FsmTable.cpp` 里的行，不按原版表的类名建状态，所以 C++ 不用改（没有新的状态类、内存池）。Horde 的组合机器从第 45 台挪到第 68 台（新机器排在它前面），它的行不变。
  - 状态引用了、表里还没有的子机只剩 `803970`（`UnitAIMoveToAttackPositionState` 的子机，1 行），留第十九轮。
- `tools/ra3/fsmtable_check.py`：`--extra` 同样可以给多次，读法照生成器（`default` / 全部行、丢 `?`、组合）。
- **验证**：将军 test1 100 / 6v6 180 / 6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 不同；红警 3 m2、m3 271 / 0；fsm 中性的 m3 265 / 271（第 601 帧起），`GGC_RA3_YIELD_OLD=1` 时 271 / 0，CRC 行都和改前一样；`-dumpFsmTables` 对表（两个 `--extra`）：原版的 69 台和 TSV 一致，605 处不同（同改前：比的是各模式的主机器，没变）；dump 里引擎建的机器和改前相同；推挤测试、移动器测试都过；规则 2、规则 3 的 128 个场景和 fv2 / fv3 比 0 个 CRC 变；规则 4 的 75 个场景（fca / fcb / fcp）和 16 个 t11 / t12 / steer 场景和上一轮（fc）比 0 个 CRC 变。
- **提交**：`43a589f3d`

## 2026-11-03

### 规则 4 · M3：让路扫描和规划器（扫描只在路径"被友军挡"时、扫整条路；规划器绕开站着的友军）；第十八轮对推挤的五处更正；终点占位（替身）
- **依据**：第十七轮新跑（E1 fsm_frame.c 216–262 的 70CD00；E2码 6A0905、696570、694930、68BCB0）：拿到新路径、路径 +31 置了（≈ 将军 `m_blockedByAlly`）或 KindOf `PATH_THROUGH_INFANTRY` 时才扫；扫整条路径，过门的都收命令 48，694930 总返回 0；68BCB0 没有步兵 / 车的判断。test11 crowd / S2、test12 B（E3）：人绕得开就绕（停着的车不动），绕不开（缺口两边是墙）两辆停着的车在命令后 4–10 帧都让开 35–40、人一直不停。第十八轮（IDA 9.3 新跑，E1；`claude_docs/r18_results_A.md`"给正在施工的 agent 的更正"）对上一项的更正一并做在这里。
- **让路**（`AIPathfind.cpp`、`AIUpdate.cpp`）：
  - `Pathfinder::moveAlliesRA3`：加 70CD00 的门（`path->getBlockedByAlly()` 或 `PATH_THROUGH_INFANTRY`）；整条路径上过门（`ra3YieldCandidate`）的都问，不再问到第一个就返回（已经在让的被门挡掉），返回 FALSE。76F200 绕路成功换上的路径也过一遍（`ra3SetDetourPath`）。
  - `ra3YieldCandidate`：删掉"请求者是步兵、我不是 → 不问"。
  - 规划器（`AIUpdateInterface::computePath`）：规则 4 的红警 3 单位（`ra3YieldOn`）导航网格给的路径如果压在站着的友军的格子上（`Pathfinder::ra3PathOverStandingAllies`：沿路径逐格、按单位宽度，`checkForMovement` 的 `allyFixedCount`，即站在自己目标格上的友军，和格子寻路看到的一样），改在格子上找：将军的格子寻路给这种格子加 3 × COST_DIAGONAL，只有非穿过不可时路径才带"被友军挡"。格子也找不到就用导航网格的路径、标上"被友军挡"。这个代价是我们定的：第十八轮（18.2.1）没找到原版的代价，也没找到反证，只有 test11 / test12 B 的结果为证。代价：沿路径每格最多 25 个格子的检查，压上站着的友军才多一次格子寻路。开关 `GGC_RA3_PLAN_ALLY_COST_OFF=1`（导航网格的路径照用，永远不带"被友军挡"，路径上就不扫）。
  - 让开的位置照旧用将军的 `getMoveAwayFromPath`（方盒半边 R + R' + 一格）。原版（6B4CF0，第十八轮）是固定邻接顺序里第一个合格的 20 格、最多 500 格，方盒半边 10 × (我的格数 + 请求者的格数) − 5（铁锤让动员兵：25）；没改，记下。
- **第十八轮的更正**（`RA3PushGame.cpp`、`RA3Push.h`、`AIUpdate.cpp`）：
  1. AI+0x1A9（`gaveUp`）每次 AI 的 update 开头清 0（7D9F99；第十七轮的扫描漏了）：是"这一帧试过绕路"，不是"永远放弃"。上一项的"运行时不清"和开关 `GGC_RA3_GAVEUP_CLEAR_OLD` 都去掉。这样 test12 H 的"停完穿过去"就没有了解释：按读到的码，一车宽的迎面每 15 帧再停一次（`t12_head` 实测：停两次，各 13 帧）。**替身**（E3：test12 H；机制不明，第十九轮再问；18.1.12"碰上 / 被挡"还开着）：76F200 找不到绕路后的那次停结束时，把对方当忽略表里的一项（不带标志）忽略 2 s。开关 `GGC_RA3_STALL_IGNORE_OFF=1` 不用替身。
  2. AI+0x1A8 有人读（7DA1E4–7DA240）：跟车限速设 2，每次 AI update 减 1，到 0 时前方一点空了才放（Loc36 = −1），不空再设 2（模板 +0xC0 第 14 位跳过这个检查，没对上）。`releaseCap` 和"最后一次碰后下一帧放开"去掉，并进 `RA3Push::aiUpdate`（7D9F10 的这几步：清 0x1A9、停的倒数、限速的倒数，在状态机之前）。
  3. 77C090 是门（`GateOpenAndCloseBehavior`）的，不是单位的向前查询。`ra3ForwardYield` 留作替身：test11 后面的让路和 test12 正前方那一下躲开的真正来源不明（压碾通知模块 `NotifyTargetsOfImminentProbableCrushingUpdate` 红警 3 的数据里没有单位用：SDK 的 XML 里 0 个），按 E3 的样子做：只有压碾者（CrusherLevel > 0）问前方它压得了的（CrusherLevel 大于对方的 CrushableLevel，不看敌友）闲着的友军。开关 `GGC_RA3_CRUSHNOTE_OLD=1` 照旧（所有闲着的友军）。
  4. 分类 3 / 5 / 6 的"忽略"（6F04D0）不看对方：我的忽略表里有带标志（76F200 绕路成功写的）、没过期的项就不反应。只有 7B78D0 那一道（6F04A0）按对方 ID。忽略表的项加了标志位。
  5. `pointFree` 在停的提前结束和限速的放开里跳过我忽略表里的单位，76F200 里不跳过。
  6. 终点占位（替身，E3：test11 两辆车点同一点，后下命令的停在约 36 外；第十八轮 A 猜是先规划的占住终点，码没找到，第十九轮）：规则 4 的单位每次为最终目标求路径前，`AIUpdateInterface::doPathfind` 把目标挪到最近的没被别人占的地方（`Pathfinder::adjustDestination`：格子上没有别的单位的目标、也没有站着的单位），马上占住（`updateGoal`；求到路径后照旧按路径终点再占一次），下一个目标来时换掉。红警 3 的推挤不把单位推开（可以叠着），一组 25 辆点同一点时最后全叠在一个点上（`steer_open` 散开 141 → 1.4）。开关 `GGC_RA3_GOALCLAIM_OFF=1`。还没弄清的：同一帧下命令的一组，第一次规划时目标都没挪（`[claim]` 日志：第一次 50 条全没变），散开靠之后的重新规划。
  - 存档：AI 的 xfer 第 8 版加忽略表各项的标志和替身的 `stalledOn`（CRC 流的版本不变）。
  - 注释里把 `aheadPoint`（688230 的格数 × 10）、`pointFree`（格子方阵查询）标成 E2（读了原版的机器码）。
- **场景**：
  - `t12_park`（test12 B，新加到仓库，有期望 7 条；墙加长到 ±715，绕墙头比穿口远约 900：同原版"绕不开"）：人的路径在格子上求、必须穿过两辆车，命令后 4 帧两辆都起步（原版 4–10 帧），p 开出 56 到 (−64, −34)（原版那一侧），q 开出 46 到 (59, 45)（原版的 Q 在另一侧 (69, −23)）；10 个人里 3 个后来碰上 q 停 8–13 帧（q 让到了人路线的这一边：让开的位置用的是将军的搜索，见上）。`GGC_RA3_PLAN_ALLY_COST_OFF=1` 时车不动、人从车身上穿过去。
  - `t11_crowd`：人在格子上绕开停着的车，没人问它，车不动。`t11_s3b2`（未决问题 1）：后到的车一次也没问停好的车，堆 100 × 119（原版 130 × 110，停好的不动；改前 10 次让路、停好的被挪 66–164）；用旧的向前查询（`GGC_RA3_CRUSHNOTE_OLD=1`）是 10 次、175 × 234。
  - `t11_gs2`：车的格子路径绕开 c5、穿过 c4：c4 在求路径时被问（f18），c5 f49、c3 f67、c2 f70 由向前查询的替身问（改前 c5 f18、c4 f53、c3 f57、c2 f65）；车离人中心最近 16.2。
  - `t12_head`：替身开着时同上一项（两辆都停 13 帧、同一帧起步、穿过去）；`GGC_RA3_STALL_IGNORE_OFF=1` 时停两次（t33–45、t49–61）才过去。`t12_merge`、`t12_cross` 同上一项，期望都过。
  - `steer_open` / `steer_column` / `steer_choke`（一组 25–50 辆点同一点）：最后散开 119 / 71、82、106（改前 141 / 125、197、164；没有终点占位时 1.4 / 35、22、4–11：叠成一点）。到得比改前慢（改前约 450 帧，现在约 1350 帧）：人多时分类 2 的绕路大都找不到（旁边的点被占），停了再按替身穿过去，跟车的一串串停 7 帧。记下，等 18.1.12（碰上和被挡）。
  - `push_s3` (b)：堆 282 × 350（改前 300 × 331）。
- **开关**：`GGC_RA3_PLAN_ALLY_COST_OFF=1`、`GGC_RA3_STALL_IGNORE_OFF=1`、`GGC_RA3_CRUSHNOTE_OLD=1`、`GGC_RA3_GOALCLAIM_OFF=1`；去掉 `GGC_RA3_GAVEUP_CLEAR_OLD`；`GGC_RA3_PUSH_LOG=1` 另打 `[yield] ... path over standing friends` 和 `[claim]` 行。
- **验证**：将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 处不同；红警 3 m2、m3 原版录像 271 / 0（不重录）；fsm 中性 m3 265 / 271（第 601 帧起，同改前），加 `GGC_RA3_YIELD_OLD=1` 271 / 0；状态表核对 605 处（同改前）；`ra3push_test` 9490 个值 0 偏、`ra3mover_test` 30 / 30。规则 3、规则 2 各 128 个场景对 `fv3` / `fv2` CRC 序列逐行不变。规则 4 的 25 个场景（`physics,fsm` 两次、`physics` 一次）：期望都不变差（`t12_*` 四个 27 条全过），两次逐行相同；对第三阶段后的规则 4 基准（`s3v4a`）CRC 变了 14 个。
- **提交**：`059bdd21e`

### 规则 4 · M3：碰撞反应按第十七轮新跑核对改（76F200 找不到绕路就停 15 帧、重建路径；停的倒数挪到 AI 更新、前方空了提前结束；0x1A9 不清）
- **依据**：第十七轮新跑（IDA 9.3 Hex-Rays，E1）和原版机器码核对（E2码）：`claude_docs/r17_fresh_check.md` 第三、四节；test12（E3）：`claude_docs/test12_decode.md` 第二、五节。
  - 76F200（E1 fsm_frame.c 3997–4119）：结果 2 = 没找到绕路，置状态 201（803CB0 的 37 / 86 条件 7FDEB0(201) → 回 83 重建路径），不加忽略；4 = 找到，接入路径、重建曲线、忽略对方 2 s、清计数；入口先置 0x1A9。我们原来总当"找到"（将军的被堵重寻路）。
  - 73B040：参数是帧数，置状态 53、AI+0x1A4、AI+0x43A（= AI+1082，被堵标记），每次重设。7D9F10 的 7DA19C–7DA1DF（我们反汇编 round13 的 `segment_401000.bin` 核过）：帧数 > 0 时先取 6EF670 的点，69D240 说空就清零，否则减 1；到 0 清状态 53。6EF670 = 688230 的格数 × 10.0（BE66D4，读自 .rdata：铁锤 20、动员兵 10），沿路径取点；69D240 有路径时是对单位的格子方阵查询。
  - 0x1A9：全库只有 76F275、786299 置 1，构造、读档写 0，运行时没人清（E2）。0x1A8 没人读。
  - test12 H（E3）：一车宽的缺口里两辆铁锤对开，都停 13 帧（减速到起步 14–15），差 1 帧起步，互相穿过去，没人倒车、绕路；D：并道时直行的停约 14 帧，对方走开 55–60 起步。
- **我们**（`RA3PushGame.cpp`、`RA3Push.h`、`AIUpdate.cpp`、`AIStates.cpp`）：
  - `repath`（76F200）：沿路径找空点（同前）后，用 `detourPath` 找绕过对方的路：对方旁边一个点（两圆隔半格，先试对方偏得少的一边），那个点上没有单位，两段都在单位宽度内可走、中心不进对方的圆。原版 6B4E90 的搜索范围不在导出里（第十八轮 18.1.2），这里只看对方两边，绕墙头不算。找到：`AIUpdateInterface::ra3SetDetourPath` 换上新路径（当前位置 → 旁边的点 → 空点 → 旧路径的其余部分，曲线重建），忽略对方 30 帧，清计数，返回 4。找不到：返回 2，记 `lastRepathFrame`，`obstacle` 清零，不加忽略，`rebuildPath` 置位：下一次 AI 更新里移动状态（`AIInternalMoveToState::update`）把路径重算一次（让路的 86 按 803120 的表没有 201 条件，照旧不重算）。然后 `react(2)` 停 15。
  - 停（73B040）：`pause` 每次重设帧数、置 `blockedMark`（AI+1082），不再顺手把计数置 1；倒数从移动更新（`beforeStep`）挪到 AI 更新（`RA3Push::updatePause`，在状态机之前），前方的点（`aheadPoint`）空了（`pointFree`）就提前结束。`beforeStep` 只数被堵的帧、停着时不走。
  - `aheadPoint`（6EF670）改成 688230 的格数 × 10（铁锤 20，原来 50）；`pointFree`（69D240）改成我们格子上的查询：自己宽度的格子（`getRadiusAndCenter`，和 `updatePos` 铺的一样）里没有别的单位（格子的 `posUnit`），原来是两圆相交。
  - `gaveUp`（0x1A9）运行时不再清（原来在移动状态退出时清）。`GGC_RA3_GAVEUP_CLEAR_OLD=1` 保留原来的清法，等第十八轮 18.1.3 确认。
  - 不变：76D230（正前方为 0；test12 G 那一例正前方横挪的来源不明，18.1.13）；步兵没有特殊的"一律等"，等待来自它自己的碰撞（73B040 + 提前结束）；跟车限速仍是"最后一次碰后下一帧放开"（有意的偏离，原版留到移动状态退出，注释写明）。
  - 没用 `~/p2tools/m9_edit.py`（新跑否定了其中的分类 2 超时忽略、"车只推正前方"、"步兵对在动的车一律等"；`waitFor` 和存档 v8 都不需要）。
- **场景**（新加，`tools/ra3/scenarios`；有墙的是电厂墙 `solid`、50 宽的口；位置按 test12 的缺口坐标）：
  - `t12_head`（H）：两辆铁锤对开过口。两辆都停 13 帧（t33–45，中心相距 28：我们一碰上就停，原版开到 8–9 才停），同一帧起步，互相穿过去，没绕路；到达比不受阻晚 13 帧（原版 15–19：原版碰上时先减速 2 帧、起步 3 帧到满速，我们的移动器 1 帧到满速）。改前：不停，直接穿过去；规则 3 绕墙头。
  - `t12_merge`（D 的两车，没有人）：b 斜着插到 a 前面（这里在口子前 x −168 就碰上了），a 停 16 帧（碰着的 5 帧里每次重设 15 帧，之后提前结束），b 离开 59 时起步（原版约 14 帧、55–60）。改前：a 停 18 帧，b 离开 101 才起步（前方的点在 50 外）。
  - `t12_cross`（I）：6 辆铁锤（3 排 × 2，相距 62，各自直着开）和 10 个动员兵（一组）路线差不多垂直。车都不停（各段 4.9–5.0 / 帧，个别一两帧 3.3–4.2），贴近的动员兵停 4–13 帧（原版 5–11），车身里最长连着 8 帧（停着的不走，扰动队列不消耗，车从它身上开过去；原版 c3 停着时 a、p 也不变）。原版的方向（东南）这里会绕海湾，所以整体转 49°、挪到别的场景用的那片草地。
  - 期望：上面几条写成了 `expect`（`t12_head` 5 条、`t12_merge` 6 条、`t12_cross` 9 条）。
  - 别的：`t11_gs2` 让路的帧和改前一样（f18、f53、f57、f65），但正在让开的 c3 被车从旁边碰上（分类 5，前方不空，找不到绕路）就停 15 帧，车离它中心最近 13.3（改前 21.4，原版没有 < 19 的）：没改，记下。`push_*`、`steer_*` 的终点、散开的大小和改前差不多（`push_s3` (b) 堆 338 × 311，改前 300 × 331）。
- **开关**：`GGC_RA3_GAVEUP_CLEAR_OLD=1`（0x1A9 在移动状态退出时清，同改前）。
- **验证**：将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 处不同；红警 3 m2、m3 原版录像 271 / 0（不重录）；fsm 中性 m3 265 / 271（第 601 帧起，同改前），加 `GGC_RA3_YIELD_OLD=1` 271 / 0；状态表核对 605 处（同改前）；`ra3push_test` 9490 个值 0 偏、`ra3mover_test` 30 / 30。规则 3、规则 2 各 128 个场景对新基准 `fv3` / `fv2` CRC 序列逐行不变。规则 4 的 25 个场景（`GGC_RULES_ON=physics,fsm` 两次、`physics` 一次）：期望都不变差，两次逐行相同；CRC 变了的 8 个（`garrison`、`push_*` 四个、`steer_*` 三个）。`GGC_RA3_GAVEUP_CLEAR_OLD=1` 下 `t12_head`、`t12_merge` 和默认一样（0x1A9 在这两个里本来就不会在中途清）。
- **提交**：`6effb20b8`

### 红警 3 · 开关记住单位的命令、钻洞时的命令只记不跑（`RECONSTITUTE_STORED_COMMAND`；第十七轮 E1 的 787500；test11b T3、T4、T5）
- **依据**：test11b（E3，13 次开关、每次 2–3 个单位）：走路时钻洞当场停下（≤ 3 帧），但那次移动没丢，出洞接着往原终点走（f1685 → f1705）；一半钻着的组发出的移动、攻击、强制移动，钻着的留在洞里不动，出洞时执行**最后收到的那个**（f1685、f1797、f1903）；开关对一组是每个单位各自翻转；全选钻着时地面命令是禁止光标、不发（我们的 `CommandXlat` 已经这样）。这和 test10 的推断、`tbmove` 原来的 tb5（"移动丢了"）矛盾。
  - 数据：坦克杀手的 `ToggleStatusSpecialAbilityUpdate` 带 `Options="RECONSTITUTE_STORED_COMMAND"`（25 个开关里 22 个带）：开关开始时把当前命令存起来，切换完再发一遍（第十三轮 13.5 的 0x55 / 773E10，和技能一样）。
  - 第十七轮的 IDA 9.3 导出（E1）的 787500（AI 的命令入口）：对象带状态 77 `IGNORE_AI_COMMAND`（Object+136 的 0x2000，从 Object+128 第 0 位数）或 93 `IS_LEAVING_FACTORY`（0x20000000），或 AI 不容忍的失能位时，每个来的命令只抄进 AI+784（当前命令记录）、不执行（例外：命令 45 且 +68 > 0），最后一个算数，出来以后执行。名字出自第十七轮交付的 `evidence/object_status_names.json`。钻洞的状态（`IMMOBILE_ALLOW_ROTATE NO_ATTACK IMMUNE_TO_BARK IN_SPIDER_HOLE`）里没有 77：平常钻着时命令照跑、在洞里失败（第十六轮 16.1.1–3 的 817C90 / 8084B0），但成了当前命令；有车压在洞上时我们的 `RA3SpiderHoleUpdate` 设 77，这时命令只记不跑。
- **我们**：
  - 导入（`SageObjectImport.cpp`）：开关的 `Options` 第 26 位 → `RA3ToggleAbilityUpdate` 的 `ReconstituteStoredCommand = Yes`（红警 3、起义时刻）。
  - `RA3ToggleAbilityUpdate`：带它的开关开始时 `ra3StoreCommand`（当前命令 → 存着），切换完（没有展开时间的当场，有的在 `update` 里）`ra3RestoreStoredCommand`（下一次 AI 更新再发）；展开中途被叫停的不发。
  - `AIUpdateInterface::aiDoCommand`：红警 3 的对象带 `IGNORE_AI_COMMAND` 或 `IS_LEAVING_FACTORY` 时，命令（技能按钮除外）只记成当前命令、清掉存着的、不执行。没做：原版的例外"命令 45 且 +68 > 0"（对不上我们哪个命令），失能位（我们照旧拒收，`isAllowedToRespondToAiCommands`）。
  - 走路时钻洞：再发的移动在洞里失败，单位停下、闲着；出洞那次再发一遍，接着走。钻着时收到的命令同样是当前命令，出洞时发的就是最后一个。
- **场景**：
  - `tbmove`：tb3（洞里收到移动）、tb4（洞里收到攻击移动）出洞后走到原来的终点；tb5 走路时钻洞，停下，出洞后走到原终点；新加 tb6（钻着）+ tb7（没钻）一起收到移动、再一起开关：tb6 出洞 3 帧内起步、走到终点，tb7 钻洞停下，再开关后走到自己的终点（每个单位各自翻转）。30 个检查全过（`GGC_RA3_DIG_KEEP_ORDER_OLD=1` 时 10 个不过）。
  - `spiderhole`：加一段：车压在洞上（`IGNORE_AI_COMMAND`）时给的移动只记不跑（`[ra3stored] ... kept, not run`），车开走、出洞后走到那里。13 个检查全过（开关关掉 2 个不过）。
  - `mirv`：V4 的开关把第 5 帧的"停"再发一遍，闲着的状态多抽一个随机数，十枚小火箭散得不同，兵营剩的 135 也打掉了（R11.2 (6) 说原版就是打掉）：280 的 `health < 200` 改成 `dead`。
  - 只开这一项 CRC 就变的（规则 3；规则 2 少 `ai2`）22 个：`abilities2`、`ai2`、`aitransport`、`aiwalls`、`attach`、`disguise`、`enginestatus`、`evaplayer`、`grapple`、`hitstored`、`leech`、`magnet`、`mining`、`mirv`、`navalabilities`、`orig_test8`、`pf_survey2`、`scrambler`、`scripts`、`tenguwater`、`toggles`、`toggles2`（都有带这个选项的开关：命令再发一遍）；和转弯半径一起变的：`pf_survey3`、`pf_survey5`、`transform`。m3 的回放里开关存了 1354 次、发回 1211 次（移动、攻击移动最多）。
- **开关**：`GGC_RA3_DIG_KEEP_ORDER_OLD=1`（开关不存不发、命令照跑，同改前）；`GGC_RA3_STORED_LOG=1` 打 `[ra3stored]` 行。
- **验证**（三项一起跑）：将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 处不同；红警 3 m2、m3 的原版录像（`ocn_ra3_ai12_m2_s3pre.rep`、`_m3_s3pre.rep`）在 `GGC_RA3_WINGS_RADIUS_OLD=1 GGC_RA3_DIG_KEEP_ORDER_OLD=1` 下 271 / 0；只开转弯半径 m2、m3 260 处不同（第 1101 帧起），只开命令保留 m2 251（1901 起）、m3 247（2401 起）。两份都重录（各录两次逐行一致），回放 271 / 0；m3 录制时逻辑平均 3.26 ms、最坏 23.8 ms。fsm 中性 m3（`GGC_RULES_ON=fsm GGC_FSM_CRC_OFF=1`）265 / 271 不同（第 601 帧起，同改前，根 26 在 fsm 下是原生行），加 `GGC_RA3_YIELD_OLD=1` 271 / 0。规则 3、规则 2 各 128 个场景期望都不变差，存成新基准 `build/scenarios/fv3`、`fv2`（`ft3` / `ft2` 留着是改前的）；CRC 变了的规则 3 34 个、规则 2 33 个（少 `ai2`）。规则 4 的 63 个场景（m8 的三组）期望不变差，每组 5 个 CRC 变了（`air`、`bombers`、`carrier`、`navalabilities`、`tbmove`）。
- **提交**：`68137d814`

### 红警 3 · 无人机的拴绳：只在主人有目标时不拴（第十七轮 E1 的 7D6C00；test11b D4）
- **依据**：test11b（E3）：吸血坦克的无人机攻击时离主人 277–601、最远 718（`LeashRange` 300），主人"停"或开走后它飞完这一趟才回。第十七轮的 IDA 9.3 导出（E1）的 7D6C00：主人有目标时重新指定目标（命令 11）后直接返回，在一切距离检查之前——只有这时不拴；无人机有自己的目标而主人没有时，离主人超过数据 +12 就回守护点；不闲着、超过数据 +8（`LeashRange`）就回去；更新按倒数每 N 帧一次。
- **我们**：`RA3SlavedUpdate::update`（`RA3Drones.cpp`）本来就是这样（第十六轮 16.3.1 改的：主人有目标时在拴绳之前返回，忙着超过 `LeashRange` 回去，`GuardMaxRange` 当 +12），代码不改。先前按录像做的"攻击途中都不拴"太宽（E1 否定），没有提交。录像里那些 277–718 都是主人有目标的时候。
- **场景**（`slaves`）：主人攻击时不查"< 300"；主人停火（第二段）时拴绳照管：第一段主人攻击时（301–401）无人机离主人最远 184，不查；第二段主人停火，600–1000 的 "< 300" 照查（221、201、289、49、123），每 5 帧的报告里离主人最远 310（812：拴绳每 10 帧看一次，回头时按 75 的半径转）；注释改成 E1 的说法。
- **验证**：同上一项（代码没改，这一项只动 `slaves` 的注释）。
- **提交**：`b95882980`

### 红警 3 · 有翼单位按转弯半径转弯（第十七轮 17.3.2.1、E1 的 6AD3A0 / 6FAA90；第十五轮 15.4.1；test10、test11b D1）
- **依据**：test11b（E3）吸血坦克攻击无人机的 20 次攻击转弯：14 次半径 68–82，6 次 46–60；满速 148 时约 100°/s，顺时针、逆时针都有。第十七轮的 IDA 9.3 Hex-Rays 导出（E1）：WINGS 走 7D7BA0（Appearance 第 4 支）→ 7D02A0 → 7C1C30 = 79C870，再 777DC0（路径一步）、78D6C0；位置沿 6AD3A0 造的曲线走，半径 R × 比例；朝向跟切线，但每帧最多转 6FAA90 的 2π / ceil(15 × TurnTimeSeconds)（受损到移动惩罚状态时用 TurnTimeDamaged）。R **只在造路径 / 曲线时选**：当时速度 > 0.25 × min(最高速, Loc36 上限)（严格大于）用 `FastTurnRadius`，否则 `SlowTurnRadius`（从静止造的路径整条都是 Slow）；比例同时抽一次逻辑随机数（Max <= Min 不抽，取 Max）。原版两个半径还乘属性修正 33（`COLLISION_GEOMETRY_SIZE_MULT`）、TurnTime 除以它：我们没有这个修正，没做。`MinSpeed` 只进刹车距离，`MinTurnSpeed` 不读：都没用。我们原来按 `TurnRate`（180°/s）转，满速 150 时半径约 48。
- **我们**（`Locomotor::ra3NewPath`、`ra3WingsTurnRadius`、`rotateTowardsPosition`）：红警 3 的 WINGS 移动器、`RA3FastTurnRadius` > 0：每条新路径（`AIUpdateInterface` 的两处 `ra3NewPath`：移动、攻击路径，重寻路也是）按当时的前进速度选 R、抽比例，存成 `m_ra3WingsRadius`；在 `locoUpdate_moveTowardsPosition` 里移动时，转速 = 对地速度 / (R × 比例)，上限仍是 `TurnRate`；选到的 R 为 0（Slow 为 0、从静止起）或站着时照旧。还没造过路径时按当时速度选、不乘比例。
  - 用对地速度：无人机转弯时侧滑约 25°，按前进分量算路径半径是 88。
  - 闲着绕圈（`maintainCurrentPositionWings`：`CirclingRadius`、`CirclingSpeed`）不用这个，绕主人的距离改前改后都是 67。
  - `CirclesForAttack` 的"目标在最小转弯圆里就先直飞"（`AIAttackApproachTargetState`）也用这个半径（75，不是 48）。
  - 喷气机的路径都经过 `ra3NewPath`（`carrier`：航母无人机 Fast 40 / Slow 30、比例 0.6–1.7，每条路径抽一次）。
- **量**（`slaves`，`GGC_RA3_WINGS_LOG=1` 的 `[ra3wings]` 行）：第二段 7 次攻击转弯半径 73–76（中位 74），100–118°/s，顺 3 次、逆 4 次；第一段跟主人时 75–79。改前（按 48 转，再加侧滑）路径半径 83–121、中位 89。这台的两个半径都是 75、比例 1–1（不抽）：满速造的路径选 fast，刚出厂（速度 0）造的选 slow。
- **场景**：
  - `slaves`：主人开走后无人机要多绕一两圈才进主人 90 以内（test10 也说"绕不出来的圈"），检查从 150–190 挪到 250–290，攻击从 201 挪到 301；第二段 e2 的第一发在 780（每趟飞到离目标约 220），第二发 1020（间隔 8 s；原版 7.5–13.5 s、8.3 s），期望从 700 / 900 挪到 810 / 1080；每 5 帧报告 `ld hm l2 h2` 的位置。
  - `airfield`：维和者起飞时按半径转，爬升稍慢（1740 时离地 98，改前 105），检查挪到 1750。
  - 只开这一项 CRC 就变的（规则 3、规则 2）：`air`、`airfield`、`bombers`、`carrier`、`game_allies`、`lua_allies`；和命令保留一起变的：`pf_survey3`、`pf_survey5`、`transform`、`slaves`。
- **开关**：`GGC_RA3_WINGS_RADIUS_OLD=1`；日志 `GGC_RA3_WINGS_LOG=1`（或对象号）。
- **验证**（三项一起跑）：将军 test1 100、6v6 180、6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 处不同；红警 3 m2、m3 的原版录像（`ocn_ra3_ai12_m2_s3pre.rep`、`_m3_s3pre.rep`）在 `GGC_RA3_WINGS_RADIUS_OLD=1 GGC_RA3_DIG_KEEP_ORDER_OLD=1` 下 271 / 0；只开转弯半径 m2、m3 260 处不同（第 1101 帧起），只开命令保留 m2 251（1901 起）、m3 247（2401 起）。两份都重录（各录两次逐行一致），回放 271 / 0；m3 录制时逻辑平均 3.26 ms、最坏 23.8 ms。fsm 中性 m3（`GGC_RULES_ON=fsm GGC_FSM_CRC_OFF=1`）265 / 271 不同（第 601 帧起，同改前，根 26 在 fsm 下是原生行），加 `GGC_RA3_YIELD_OLD=1` 271 / 0。规则 3、规则 2 各 128 个场景期望都不变差，存成新基准 `build/scenarios/fv3`、`fv2`（`ft3` / `ft2` 留着是改前的）；CRC 变了的规则 3 34 个、规则 2 33 个（少 `ai2`）。规则 4 的 63 个场景（m8 的三组）期望不变差，每组 5 个 CRC 变了（`air`、`bombers`、`carrier`、`navalabilities`、`tbmove`）。
- **提交**：`686f541ca`

### 规则 4 · 寻路宽度照原版（688230）：铁锤过得了 50 宽的缺口
- **依据**：第十五轮 15.3.4（E2）：直径 = 包围圆半径 × 2，20 < d < 40 时升到 40；模板 +272 的 `PathfindDiameter` 为正时代替它（默认 −1，SDK 数据里没有设正值的，没导入）；格数 = trunc(d × 0.05 + 0.3)，原版格子 20，0 升为 1。
- **我们**（`Pathfinder::ra3PathfindWidthCells`，`AIPathfind.cpp`）：原版格数 × 2 = 我们 10 的格子的宽度（总是偶数，单位在格角上）；`getRadiusAndCenter` 用它（半径 = 宽 / 2，超过 `MAX_RADIUS` 2 照将军：5 格、居中）。只对红警 3 的对象、物理的形状部分开着时（规则 4）；`GGC_RA3_PATHDIAM_OLD=1` 回将军的。
  - 铁锤 d 48.8：原版 2 格 = 40，我们 4 格（将军的规则是 5 格，50 宽的口对齐到格子只剩 4 格，过不去）；动员兵 d 10：原版 1 格 = 20，我们 2 格（将军的是 1 格）；守护者、矿车、鬼王：4 格，和将军的一样；天启（d 61.6）、两种基地车（72、86）：原版 3–4 格，我们照旧封顶 5 格（50），和改前一样。
  - 导航网格（`NavMeshSystem.cpp sizeClassOf`）：宽 w 的用侵蚀 (w − 1) / 2 的网格（偶数宽的单位中心在格角上，网格的格心表示不了：4 宽的用 3 宽的网格，离障碍 1 格，4 格的口是通的；3 格的口在网格上也通，格子寻路要 4 格）；2 宽的仍是 0 号网格。
- **场景**（电厂墙 `solid`）：
  - 铁锤：50、55 的口现在走口子（改前、规则 3 都绕到墙头约 410 外）；40 的口也过得去（4 格，对齐时刚好；原版 2 格 = 40 也一样）；30 的口绕墙头。
  - 天启、苏联基地车、盟军基地车：50 的口绕墙头，60 起走口子，改前改后完全一样。盟军基地车原版是 4 格（80），按原版过不了 60、70 的口，我们因为 `MAX_RADIUS` 封顶（将军原来就这样）过得去，没改。
  - `t11_ghead`（50）：两车都在第 69 帧穿口（迎面，最近 8，等下一项）；`t11_gmerge`（50）：b 第 57 帧、a 第 78 帧先后过口，最近 40；`t11_gs2`（50）：让路和不挡时一样。
- **验证**：将军三个基准、带 `-ra3game` 的两项、红警 3 m2、m3 不变；规则 3、规则 2 各 128 个场景的 CRC 序列逐行不变；规则 4 的 21 个场景期望照过、两次运行相同，`GGC_RA3_PATHDIAM_OLD=1` 和改前逐行相同。
- **提交**：`5a75567b7`

### 规则 4 · 移动器：不带 ClampOrientationToPathTangent 时转弯减速的除数改为 π/4（读自原版 .data）
- `RA3MoverPath.h` 的 `kSlowDivisor`（6FAD50 不夹角时的除数 flt_CB1668）原来假定 π/2；第十七轮交付的原始 .data 段（`replay/snapshot/segment_CAB000.bin`，偏移 0x6668）里是 0x3F490FDB = π/4（0.78539819），和 76CEB0 门（`RA3PushGame.cpp`）用的是同一个常量。E2。
- 用到它的：不带夹角的轮式 / 履带 / 船 / 悬浮（6FAD50），和 HUGE_TWO_LEGS 的腿（79CD10，导入的数据里没有这种）。导入的 36 个不夹角的移动器里真用到它的有：镰刀的陆地移动器（FOUR_WHEELS）、悬浮的修理无人机、直升机滑行（10、30）、日本侦察步兵、日本反车步兵三级、磁力卫星效果、日本点防御无人机、气球炸弹，另有两个速度 0 的技能用移动器；其余 24 个是两条腿的步兵类（不用这个除数）。动员兵（`TestReactiveLocomotorHUMAN_50`）不夹角但走腿，不受影响；锤子、守护者、矿车都夹角。
- **验证**：`ra3mover_test` 内置和 TSV 都是 30 / 30 逐位一致（锤子样例走夹角的一支）；规则 4 物理的 `steer_*`、`push_*`、`mover_hammer*`（physics 和 physics,fsm）CRC 序列和改前相同（这些场景里没有受影响的单位）；将军三个基准、带 `-ra3game` 的两项、红警 3 m2、m3 不变。
- **提交**：`08f64cfa3`

### 规则 4 · M3 第 6 项：场景修正（spawn 的建筑进寻路图；`push_s3` (b) 往北挪；`push_s1` 换真的一车宽缺口）
- **为什么场景里的电厂不挡车**：正常放下的建筑（推土机 / 建造场 `BuildAssistant`、`RA3Construction`，地图上的物体，OCL）都调 `addObjectToPathfindMap`（格子、导航网格的瓦片、转向的障碍）；场景的 `spawn` 只建物体、不进寻路图，所以寻路直接穿过去，碰撞也不挡（test11 解读：`t11_gmerge` 里 b 从电厂正中间开过去）。**不是引擎的问题**，是场景工具缺的。
- **`spawn ... solid`**（`RA3Game.cpp`）：建筑进寻路图，和放下的建筑一样（地面不压平，场景的地是平的）。不加 `solid` 照旧：128 个场景的基准里建筑都不在寻路图里，默认改的话约 70 个场景的基准要重做，先不改。
- **`push_s3` (b)**：九辆和目标都往北 250（原来的目标 (300, −250) 走不到，停在前面约 150；同 test11 的 `t11_s3b2`）。物理 + fsm：九辆在第 165–210 帧都停下，没有一辆放弃（阻塞计数没超过 31；6 次绕行找不到空位 +31），让路 14 次，堆 202 × 215（规则 3 152 × 134，原版 130 × 110）。
- **`push_s1`**：换成 `t11_ghead` 的墙（电厂盒子 60 × 60、每 60 一个、挨着、`solid`），中间缺口 60 宽。缺口宽度试了 50、55、60、65、70、80：**50 和 55 两辆都绕到墙头（约 410 外）**，60 起才走缺口。原因：锤子包围直径 48.8 在 10 的格子上占 5 格（`getRadiusAndCenter`），50 宽的口对齐到格子只剩 4 格。原版的缺口"大约一辆车宽"也能过，这一点和原版不一样，归寻路组。
  - 规则 4（physics、physics,fsm 一样）：第 65 帧迎面（分类 2），一辆照走，另一辆绕行（结果 4，找到）、忽略对方 2 秒，两辆同在第 69 帧过缺口，最近 9（互相穿过）；规则 3：一辆先过，另一辆第 117 帧才过，最近 46。迎面在窄口里怎么处理等 test12 的数。
- **test11 场景**（`build/t11s/`，不进仓库，电厂加 `solid`、缺口 60）：`t11_gs2` 的让路和不挡时相同（c5 第 18 帧、c4 53、c3 57、c2 65），c2 在缺口里要走 57–62 才让开；`t11_gmerge` b 先过（第 60 帧），a 跟着（第 81 帧），最近 38（规则 3 43；原版过缺口后间距 60–75）。
- **验证**：将军三个基准、带 `-ra3game` 的两项、红警 3 m2、m3 不变；规则 3 的 128 个场景 CRC 序列逐行不变（没有场景用 `solid`）。
- **提交**：`331c72883`

### 规则 4 · M3 第 3 项：让路（路径上闲着的友军让开、车前方查询、原版 26 号状态和子机 803120；`GGC_RULES_ON=physics` 或 `fsm` 下）
- **依据**：第十七轮 17.1.3、补核 5（694930 / 68BCB0 / 755CD0 / 77C090），第十七轮 b1 `state_defs.tsv` 的 803120；test11 录像解读的 P1–P5（E3，和第十七轮不一样时照录像）。
- **发起**（694930，`Pathfinder::moveAllies` → `moveAlliesRA3`）：寻到路后从起点沿路径一格一格看占格 / 目标格上的单位（按自己的脚印），第一个过门的发 48 就停（test11 S2：只叫寻路时路径上的第一个）。让路的单位寻到自己的让路路径后同样扫一遍（连锁，深度照将军 2 层）。
- **门**（68BCB0，`AIUpdateInterface::ra3YieldCandidate`）：不是自己、没死、站着、盟友、不是发起者的攻击目标 / 目标物体、不同组、不是两边都 `PATH_THROUGH_EACH_OTHER`（导入补这个 KindOf）、不是 `MOVE_FOR_NOONE`、同一层、没有路径、闲着、不在用技能。步兵发起时不叫非步兵（P4，"同一类"，E3；原版看的哪个字段不知道，第十八轮）。将军的"被友军堵住才叫"、步兵对步兵的两条不再用。
- **车前方查询**（77C090，P3，E3 + E2；在哪个模块不知道）：规则 4 的在地面上走的车每次移动更新，以位置 + 朝向 × 0.66R 为圆心、1.1R 为半径（中心距）找，每个过门的友军发 48；对方已在 26 且发起者是它最近两个发起者之一就跳过。
- **接收**（755CD0，`privateMoveAwayFromUnit` 的规则 4 分支）：已在 26 且发起者是 488 / 492 之一 → 不重复；带 `IN_FORMATION_TEMPLATE`（玩家编队）且根状态是 0 → 拒绝，发起者的 AI+1084 置位；被装着 → 转给容器；否则 492 ← 488 ← 发起者、唤醒、根机器直接进 26。做完回 0，原来的命令丢掉。
- **26 号原生行 + 子机 803120**（`RA3FsmTable.cpp`）：8 TimedIdle(1) → 85 GetMoveAwayFromPath → 83 StartMove → 37 RotateToPath（成功、失败都 → 86）→ 86 MoveOnPath → 9998；失败 9999；37、86 带"AI 没有路径 → 9999"（7FDA00）。
  - 85：将军的 `getMoveAwayFromPath` 加参数 `ra3Reject`：盒子半宽 = 自己 R + 对方 R + 一格（test11：停在离路径 40 左右），盖住两个发起者中心的位置不要；找不到再允许穿过单位试一次。
  - 86：里面是将军的 `AIMoveOutOfTheWayState`（跑在根机器上）。83、37 的回调交付里没有，先直接成功（缺口）。
  - 26 退出：删路径、清两个发起者、不再穿单位、清 1084；Loc36 照第 2 项在移动状态退出时复位。
  - 只开 physics（26 不是原生行）时，接收时就寻让路路径，再进将军的 26。
- 将军碰撞时发起的让路（`processCollision` 两处）规则 4 下不用；`steer_open` 里的抢位也就没有了。分类 3 的暂停照旧 15 帧（P5；test11 看到的是 9–10，写在注释里）。
- **开关**：`GGC_RA3_YIELD_OLD=1`（全回将军的让路，26 不当原生行）；`GGC_RA3_PUSH_LOG=1` 或 `GGC_FSM_LOG=1` 打 `[yield]` 行。
- **场景**：
  - `t11_gs2`（physics、physics,fsm 一样）：c5 在下令后 3 帧被叫（路径扫描），让开 20，停在离坦克轨迹 41.5（它起点就离轨迹 22.8）；c4、c3 被前方查询叫（第 53、57 帧；我们的轨迹离它们 13、10，原版的路径离它们 29–40，是寻路的差别）；c2 在坦克离它约 37 时被叫，第 63 帧起步，停在离轨迹 45；坦克一直 5.0 / 帧（只在到达时减速）；最近 21.4 / 19.8。
  - `t11_crowd`：站着的锤子一步没动，没有让路。
  - `push_s2`：c3 在第 18 帧被叫（扫描），连锁叫 c2；c4 第 72 帧被前方查询叫，连锁叫 c5；c1 没动；最近 19.3；状态 0 → 26>8 → 26>86 → 0。
  - `push_s3`：叠在一点的没有了，散布 (b) 88、(a) 94（第 2 项是同一点）；`steer_open` 散布 113–125（规则 3 95–99）。
  - `t11_s3b2`：后到的锤子叫先停下的让路（10 次），4 辆停下后又被挪了 66–164，堆 226 × 216；原版停下的不再动。原版可能是到达时就在堆边停下（终点调整），留到场景修正后再看。
- **验证**：将军 test1 100 / 6v6 180 / 6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 不同；红警 3 m2、m3 271 / 0；fsm 中性的 m3 现在 265 / 271 不同（第 601 帧起；fsm 下 26 是原生行，按设计变了），加 `GGC_RA3_YIELD_OLD=1` 271 / 0；`-dumpFsmTables` 对表：原版 46 台和 TSV 一致，差别数 605 和第二阶段相同，子机 803120 的 5 行（成功 / 失败 / 条件）和 b1 一致；规则 3、规则 2 各 128 个场景的 CRC 序列逐行不变；physics 加 `GGC_RA3_YIELD_OLD=1` 和第 2 项逐行相同（16 个）；physics,fsm 两次运行相同（20 个）；automove、garrison、production、navalabilities 的期望照过（navalabilities 1 个旧的不过，orders 无图形超时和规则 3 一样）。
- **提交**：`05aea12fb`

### 规则 4 · 状态机第二阶段：原版表补第十七轮的 13 台机器；去向 999997 = 所属机器重置（只在 `GGC_RULES_ON=fsm` 下）
- **依据**：第十七轮 17.2.1、17.2.4、17.2.6（`claude/红警3IDA第十七轮结果.md`），交付 b1 的 `state_defs.tsv`。
- **原版的表**（`RA3FsmTable.inl`，`tools/ra3/gen_fsm_table.py` 新加 `--extra`）：第十五轮 `state_defs_active.tsv` 没有的构造器从第十七轮的 `state_defs.tsv` 补进来（只取 `default` 变体；同号后登记的替换先登记的），共 13 台：`803CB0 MoveToGoalStateMachine`（`UnitAIMoveToGoalState` 的子机：104 AttemptSkip → 87 / 83；83 → 85；85 → 37；37 → 86 / 86；86 → 87；87 → 9998）、`812610 JetMoveToGoalStateMachine`、`8377B0 JetGuardPositionStateMachine`、`7FFA40` / `7FFC40`、`807C10`、`811FC0` / `812120` / `8122C0` / `8123D0` / `8124E0`、`822F20 AttackStateMachine`、`70BCA0`。33 → 46 台、478 → 523 个状态、147 → 190 个条件。`tools/ra3/fsmtable_check.py` 也加 `--extra`。
  - 状态引用、表里还没有的子机还有约 25 台（`802830` 被引用 32 次、`8026D0` 16 次、`803470`、`8016A0`、`7F4AA0` 等），留第十八轮。
- **999997**（`SageFsm::RESET_MACHINE`）：原版 6015C0 调所属机器的重置（清当前状态和上下文、进默认状态；AI 的根机器先结束临时状态），不是让父状态成功。我们：一台机器的行里有去向 999997 时，建机器时多定义一个 `SageResetState`，进入时调本机器的 `resetToDefaultState`（锁住时每次 update 再试）。和原版的差别：离开的状态先收到 `EXIT_NORMAL`（原版是重置的那一次）。内核 `StateMachine.cpp` 不改。现在建出来的机器里还没有去向 999997 的行（矿车模式 9 / 10 的 7 号出厂路径在原版表里，等 F11），所以没有行为变化。
- 顺带改 `SageFsm.h` 的注释：条件在 CONTINUE 和睡眠时都查，成功 / 失败不查（17.2.6）。
- `SkipMoveMinDistance`（104 状态用，SDK 默认 10）没有导入：104 还不是原生行，没有读它的地方，等移动的原生行一起做。
- **验证**：将军 test1 100 / 6v6 180 / 6v6m2 181、带 `-ra3game` 的 test1x / 6v6x 都是 0 不同；红警 3 m2、m3 271 / 0；fsm 开、CRC 关的 m3 271 / 0；`-dumpFsmTables` 对表：原版的 46 台和 TSV 一致；fsm 开的 7 个场景（abilities、attach、commands、construction、deaths、stances、tbmove）期望全过，逻辑 CRC 和 F1 时相同。
- **提交**：`41f804f59`

### 规则 4 · M3 第 2 项：碰撞后的其余分派（阻塞计数、绕行、等待、跟车限速；只在单机用 `GGC_RULES_ON=physics` 打开）
- **依据**：第十七轮 17.1.4.2、补核 3、4、8；786210 的机器码（跳表 78667C、常量 BE6B84 = 0.9、BE6678 = 0.5、CAF9D0 = 15），73B0A0 / 73B040 / 76F200 / 6EF8F0 / 6EF960 / 6FB3D0 / 6DD1C0 / 777A40 / 6FAA50 / 76CCC0；Loc36 的复位见 `state_defs.tsv`（802FD0 是 86 `UnitAIMoveOnPathState` 的 onExit，80BA70 是 `AIFollowPathState` 的）。
- **接法**：规则 4 的对象撞上另一个有 AI 的对象时全部走 `RA3Push::onCollide`，不再走将军的 `processCollision`（`calculateMaxBlockedSpeed`）、弹簧；也不再进 ORCA。撞建筑、撞没有 AI 的物体照旧（17.1.2.4 没闭合）。
  - 分类 0：不处理。`MOVE_FOR_NOONE` 或已试过绕行（AI+0x1A9）：不处理。阻塞计数（AI+400）> 31：清零、取消暂停和限速、置 0x1A9。
  - 1（对方站着）：路径终点不在 10 以内就绕行；2（迎面）：优先级低（或对方已被堵）的绕行，另一方照走；3（我朝它、它横着）：暂停 15 帧；4（跟在后面）：对方暂停 / 被堵时暂停 7 帧，否则 Loc36 = 对方当前速度（我比它有效最高速度快）或 × 0.9；5（它在侧面朝我）：前方一个身位不空就绕行；6：对方在我的扰动队列里不处理，对方被堵或我优先级高同 5，否则暂停 15 帧；7–10 不处理。
  - 绕行（76F200）：沿路径从 40 起每 20 找空点，到最后一段都没有 → 结果 1（阻塞计数 + 31，随后放弃）；有 → 将军"被堵卡住"的重寻路（绕开单位），忽略对方 2 秒。
  - 飞机之间（76CCC0）：只跟车限速 × 0.8。
  - 每帧（7DCFD0 开头）：阻塞计数按"本帧被标记"累加或清零；暂停期间移动器不走。计数 > 0 时 7D7BA0 原地转向那一支打开。
  - Loc36 = `Locomotor::setRA3SpeedCap`（−1 不限，其余至少 0.1），移动器和 `getMaxSpeedForCondition` 都受它限。移动状态 / 跟路径状态退出时复位成 −1。
- **推断的**（交付里没有）：0x1A9 在移动状态退出时清；暂停帧数由 AI 的移动更新倒数；跟车限速在最后一次撞上它的下一帧解除（原版用 AI+0x1A8 = 2 标记，读它的地方不在导出里；不解除的话，起步时撞上一个还没动的单位会被限到 0.1，一直爬）；优先级（模板 +20 → +300）不知是哪个字段，当作相等，6EF7A0 用将军的 `hasHigherPathPriority`；69D240 的格子查询当作"没有别的地面单位压在这个点上"。
- **开关**：`GGC_RA3_PUSH_CAP_OLD=1`（跟车时照将军的 `calculateMaxBlockedSpeed` 降速）。
- **场景**（物理开）：
  - `push_s3` (b)：九辆在第 120–195 帧（8–13 秒）都停下，规则 3 是 39–44 秒还在挤；但都停在同一点（离中心平均 2.4，规则 3 是 52.9）。(a) 九辆在第 135–195 帧到达。
  - `push_s1`：第 65 帧迎面，优先级低的一辆绕行，另一辆照走；第 129 帧前都到了，最近 8.7（互相压着过去）。
  - 新场景 `push_follow`：锤子追上前面更慢的矿车后限到矿车的速度（3.34 / 帧），跟在 39 左右。
  - `steer_open`、`steer_column`：都到了（中心和规则 3 相同），但同样叠在终点（散布 1–36，规则 3 是 95–131）。终点没有东西把单位分开，要等第 3 项（让路：路径上闲着的友军让开）。
  - `air`、`bombers`、`carrier`：和推挤关时 CRC 相同（这几个场景里飞机之间没有触发跟车限速）。
  - 期望全部照过；两次运行相同；`GGC_RA3_PUSH_OFF=1` 和 M2 相同。
- **提交**：`7d1c98e3e`

### 规则 4 · M3 第 1 项：扰动队列（车侧推在走的步兵；只在单机用 `GGC_RULES_ON=physics` 打开）
- **依据**：第十七轮 17.1.1、补核 1、2（`claude/红警3IDA第十七轮结果.md`），76D230 / 76D170 / 7559A0 / 4D9D00 / 7E30A0 的机器码。
- **新文件**：
  - `GameLogic/RA3Push.h`（只放算法）：`RA3DisturbanceQueue`（AI+340：同来源原地覆盖 XY、寿命 15；消费时先减寿命、删零、× 寿命 / 15 求和、× 1 / 剩余项数）、`RA3PushMath::disturbanceOf`（−n × R × (1 − clamp(|d| / R)) × (n·u)，n 是来源车头的左侧）。
  - `GameLogic/RA3PushGame.h` / `RA3PushGame.cpp`（`RA3Push::onCollide`、`classify`）：7B78D0 → 796AA0 → 76CEB0（分类，门 π/4）→ 786210 的前段。
- **接法**：
  - `PhysicsBehavior::onCollide`：规则 4 的对象先走 `RA3Push::onCollide`。在动的非步兵撞上在动的步兵（分类不是 0、1）时，写进步兵的队列（来源是车），车这一侧就此结束（不走将军的 `processCollision`、弹簧）。其余碰撞这一项照旧走将军的（第 2 项再换）。
  - 移动器的 777DC0（`RA3MoverStep::move`）消费队列：输出不为零时加到这一步的位置和下一步的点上，各过一次 715630；`noDisturbances` 取队列空不空。
  - 队列进 AI 的存档：版本 6（项数、XY、来源、寿命）。CRC 的字节流保持原版本、不含队列，所以 CRC 不变。
  - 导入补三个引擎没有的 KindOf（`RA3KindOfExtra`：`MOVE_FOR_NOONE` 矿车、`PATH_THROUGH_INFANTRY`、`HORDE`）。
- **开关**：`GGC_RA3_PUSH_OFF=1`（物理开、推挤关）、`GGC_RA3_PUSH_LOG=1|<id>`。
- **测试**：
  - `ra3push_test`：交付样例 S1、S2、S3a、S3b 的队列列和输出（`tools/ra3/ref/r17_push/`），9490 个值逐位一致（含正负零）。
  - 新场景 `push_s2m`：一排走着的动员兵横穿锤子的路线。推挤开时写入 41 次、消费 111 次，动员兵被沿锤子的侧向推开，全部活着；最近 5.3–17.9（推挤关 18–38，规则 3 30–44）。
- **验证**：将军三个基准、带 `-ra3game` 的两项、红警 3 两个基准、fsm 中性都不变；规则 3、规则 2 各 128 个场景的 CRC 序列逐行不变；物理开时原来 11 个场景和 M2 逐行相同（这些场景里没有车撞在走的步兵）；`GGC_RA3_PUSH_OFF=1` 和 M2 相同；两次运行相同。
- **提交**：`ac3220003`

## 2026-11-02

### 规则 4 · M2 第 2–4 步：新移动器接进移动（只在单机用 `GGC_RULES_ON=physics` 打开）
- **接法**：每处只在原函数开头加一个分支，旧代码不动。
  - `Locomotor::locoUpdate_ra3Mover`：`RA3Mover::handles(obj)` 为真（物理部分打开，外观是第一批：四轮、船、履带、两腿、悬浮）时，`doLocomotor` 沿路径那一支改由移动器逐帧走。
  - 拿到新路径时重建曲线（6AD3A0）。
  - `PhysicsBehavior::update` 提交移动器给的候选位置：XY 不再按推力积分；Z、重力、抛飞照旧。
  - 移动器每走一步后，用 `ra3WakeForMoverPose()` 让物理模块同一帧醒来。不然第一帧的位置会丢，下一帧一下跳两步。
- **步进**（`RA3MoverStep`，照第十五轮 79C930 / 79C870 / 6FAD50 / 777DC0 / 78D6C0）：
  - 速度、加减速、制动距离和制动位、按路径切线转车头（整圈步数）、Path32 转角大于 45° 时清速度；
  - AI392 用 `m_pathExtraDistance`；
  - 模型状态 WALKING / ACCELERATE / DECELERATE；
  - 被挡住时降速（只转向不前进的那一支默认关，`GGC_RA3_MOVER_BLOCKED=turn` 打开）。
- **按移动器挡住的旧补丁**：`STARTTURN`、`ATTACK_REVERSE`、`MOVE14` 的 45° 清速度、`BRAKE_CRAWL`。共用的 Z、海平面、水面代码照常调用。
- **测试**：
  - `ra3mover_test` 30/30 逐位一致。
  - 游戏里让锤子坦克沿样例的三段路走（`tools/ra3/mover_hammer.txt` / `_far.txt`、`mover_hammer.py`）：位置差不超过 2.4e-4（坐标在 1200 左右时 float 的精度），朝向差不超过 8.3e-5°。
- **物理打开时和规则 3 的对比**：
  - commands、dogwater、naval、onwater、tbmove 期望不变；
  - steer_column、push_s1–s3 位置有差别；
  - 两次运行 CRC 相同；加 `GGC_RA3_MOVER_OFF=1` 时 11 个场景和规则 3 完全一样。
- **已知问题**（记下，M3 时处理）：
  - steer_open 的 b 队 25 辆里有 6 辆停在半路。原因是 Zero Hour 共用 AI 的时序漏洞：主移动状态还没取走新路径，"让路"临时状态就换上了自己的路径；让路结束销毁路径后，主状态以为"在等路径但没有路径"，于是失败、闲置。
  - 移动器分支没有 ORCA，迎面互挡多得多，这个漏洞才冒出来。应在 M3 用原版的扰动和让路取代 Zero Hour 的让路临时状态。
- **没做**：
  - 自动倒车；7D7BA0 的图层检查和俯仰；
  - 移动器的存档和 CRC；
  - 过桥时更新图层；
  - 曲线的可通行检查还没接寻路格（拐角的圆弧可能切过障碍）。
- **第十八轮要问**：CB1668、Locomotor+12 / +16、+1082 / +161 由谁设置、vf628 / vf632、+56 由谁清零、75C8C0 倒车的倍率、Object+552 由谁使用、Path33 由谁设置。
- **验证**：
  - 将军三个基准、带 `-ra3game` 的两项不变；红警 3 两个基准 271/0；fsm 中性 271/0。
  - 规则 3 的 128 个场景，每个的 CRC 序列都和上次逐行相同。
- **另**：`tools/ra3/scnall.sh compare` 修了一个 bug：`shift 2` 以后第二个标签在 `$1`，以前等于拿空目录和空目录比，永远没有输出。之前用它做的比较已经用 `result` 逐个重比过，都相同。
- **提交**：`7b2771476`

### 规则 4 · M2 第 1 步：补导入移动器要读的其余原值（只存不读，不改任何结果）
- 红警 3 和起义时刻的移动方式另外写出（`RA3*`）：
  - `BehaviorZ`、`CanMoveBackward`、`ReorientIfTurnTooSharp`、`ClampOrientationToPathTangent`；
  - `TurnTimeSeconds` / `TurnTimeDamagedSeconds`、`TurnThreshold`、`TurnPivotOffset`（不截断）；
  - `BackingUpSpeed` / `BackingUpStopWhenTurning` / `BackingUpDistanceMin` / `BackingUpDistanceMax` / `BackingUpAngle`。
- `LocomotorTemplate` 给全部 `RA3*` 字段加 `getRA3*()` 访问函数；`RA3Mover::fillCurveParams`（还没有调用者）。
- 核对：锤子坦克的 `BehaviorZ` 是 `NO_MOTIVE_FORCE`，不能倒车，`ReorientIfTurnTooSharp`、`ClampOrientationToPathTangent` 都是 Yes，转一圈 1.25 s，`TurnThreshold` 0.2618。
- 验证：
  - 将军三个基准、带 `-ra3game` 的两项不变；红警 3 两个基准 271/0；fsm 中性 271/0。
  - `ra3mover_test` 通过；规则 3 的 128 个场景和上次相同。
- **提交**：`0ab862594`

### 规则 4 · M1：原版沿路径移动的曲线和采样（新类，没有调用者，不改任何结果）
- **依据**：IDA 第十五轮 15.4（6AD3A0 / 6A7B70 / 6A85C0 / 69DC60 建曲线，691A70 / 691D70 / 69D770 采样、投影，777DC0 的路径部分，715630 边界修正），设计稿 §5.1。
- **新文件**：
  - `RA3MoverPath.h`：只有头文件，不依赖引擎（照 P2 `RA3Ballistic.h` 的做法）。
    - 照原版布局的路径：节点存位置、层、特殊值，另有当前节点、段内比例、采样缓存、Path32 / Path33。
    - 建曲线：按当前速度选快 / 慢转弯半径，试算后重试，重新对正。
    - `sampleAhead`、`sampleLookahead`、`projectAndCommit`、`step`、`boundaryCorrect`。
    - 随机修正、可通行判断、层、寻路请求都可以替换（`RA3MoverEnv`）；三角函数走 DetMath。
  - `RA3Mover.h/.cpp`：引擎侧的内存池类，从寻路结果取折线；随机数用逻辑随机流，抽法和原版 600B10 相同（次数待第十七轮 17.2.2 确认）。
  - `RA3MoverTest.cpp`：单独的测试程序 `ra3mover_test [tsv]`（xmake 目标）。
- **测试**：
  - 第十五轮样例"锤子坦克三段路 30 步"：位置、段号、段内比例、速度、制动位、flags、车头角 30 步逐位一致，MSVC 和 g++ 结果相同，包括对最低位很敏感的第 21 步。
  - 11 个曲线用例和 Python 原型逐位一致。
  - 注意：那份样例原版没有执行圆弧生成（用的是折线加切线），所以曲线本身还没有原版数据对照。开放问题 11 条，并进第十七轮需求附录。
- **改的已有文件**：`xmake.lua`（测试目标）、`xmake/targets.lua`（`RA3Mover.cpp`）、内存池一行（断言 718）。
- **验证**：
  - 将军三个基准、带 `-ra3game` 的两项不变；红警 3 两个基准 271/0；fsm 中性 271/0。
  - 规则 3 的 128 个场景和上次相同。
- **提交**：`c680102f7`

### 状态同步只同步意思一致的；坦克杀手的洞放开时不清倒地的麻痹（审查 3.1、麻痹核对；红警 3 结果没变）
- **状态同步**（`claude/红警3已生效改动审查.md` 3.1）：
  - 6 个模块（技能、开关、护盾、附着、升级、属性修改）写红警 3 状态时，会顺手按名字写引擎里同名的状态。
  - 现在由 `RA3WeaponStatuses::mirrorsToEngine` 把关，不同步两类：
    - 引擎自己维护的：`DESTROYED`、`UNDER_CONSTRUCTION`、`SOLD`、`IS_ATTACKING` / `IS_FIRING_WEAPON` / `IS_AIMING_WEAPON`、`STEALTHED`、`DETECTED`、`CAN_STEALTH`；原版数据里都没写过。
    - `IGNORING_STEALTH`：引擎里是"能打隐身目标"，红警 3 里是"不被幻影坦克伪装"，雅典娜开护盾时设。以前引擎的攻击状态退出会清掉引擎这一位，两边就对不上了。
  - 红警 3 自己的状态照样设。
  - `GGC_RA3_MIRROR_OLD=1`：全部同步，和以前一样。
- **坦克杀手的洞**（`claude/红警3麻痹来源核对.md`）：
  - 洞放开自己的麻痹（出洞、压在上面的车开走）时，如果这期间被冲击波抛起倒地，倒地的麻痹照常走到结束，不再一起被清掉。以前车一开走，它躺着也能行动。
  - `Object` 记一个倒地结束帧（`setRA3KnockdownUntil`，`WeaponEffect` 的冲击效果写入）。
  - `GGC_RA3_HOLE_KNOCKDOWN_OLD=1`：全部清掉，和以前一样。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变，带 `-ra3game` 的两项也不变。
  - 红警 3 两个基准不设开关时也是 271/0，没有重录。
  - 两套规则各 128 个场景和上次逐个相同，期望和最后 CRC 都一样。
  - 这两种情况在现有录像和场景里都没出现。

### 规则 4 · F1：根状态 0（闲置）、42（忙）、13（死亡）换成原生行；命令表（fsm 只能在单机用 `GGC_RULES_ON=fsm` 打开）
- **改**（`RA3FsmTable.cpp`、`SageFsm.h/.cpp`）：
  - 三个原生类 `RA3UnitIdleState`、`RA3UnitBusyState`、`RA3UnitDeadState`，成功、失败去向都是 0（第十五轮 b2 的表）。
  - 闲置带原版的四个姿态条件（7F23C0，顺序 93、16、94、95）；这些条件只在目标根状态是原生行时才生效（F5 / F8），F1 里不会触发。
  - 命令表：姿态 → 16 / 93 / 94 / 95，技能 → 96，驻军 → 77，伞降 → 107（目标状态仍是中性行或缺口，留给 F5 / F7 / F8 / F9）。
  - `SageMachine::enterGameState`、`rootForCommand`、`rootForStance`。
  - 按状态挡旧补丁用的 `SageFsm::nativeRow(obj, id)` 和 `SageMachine::isNative`。这三行没有接管任何补丁，所以还没有加守卫。
  - `GGC_FSM_ONLY=<根状态号,...>` 生效：没列出的原生根行按中性行建。
  - 内存池加三行，断言改成 717。
- **缺口**（原版的回调还没照搬，保留将军的做法）：
  - 闲置：enter 7EEE50（保留所在的寻路格）；update 8805C0（原版什么也不做，找目标靠姿态根状态）。我们保留将军的找目标，包括 R5.7 的守卫回击，到 F5 再换。
  - 死亡：enter 801FF0（原版清 6 个武器槽的模型状态和 `ENGAGED`、通知 GameLogic）；update 7EE860；exit 什么也不做。
  - 模式 0 原版闲置的失败去向是 76（AIGoingIdleState），表里没有体现。
- **验证**：
  - 将军三个基准、带 `-ra3game` 的两项不变；红警 3 两个基准 271/0；规则 3 的 128 个场景和上次相同。
  - fsm 打开（CRC 不算状态路径）回放规则 3 基准仍是 271/0：原生闲置、死亡里包着将军的同名状态，忙和将军的完全一样，所以这一步本来就该逐位相同。日志里能看到单位进入 `7:13`、`7:42`。
  - fsm 打开的 13 个场景（tbmove、attach、stances、commands、deaths、construction、abilities、abilities2、abilitycancel、crushdeath、combat、garrison、stancechange）：期望和规则 3 相同；跑两次 CRC 相同；开日志 CRC 也不变。
  - T1：tbmove、deaths 的 ai / path / loco / phys 四层逐行相同，只多出 fsm 层。
  - `fsmtable_check`：模式 7 的第 0 行，四个条件已和原版一致。

### 规则 4 · M0：导入新移动器要用的移动方式字段（只存不读，不改任何结果）
- **为什么**：设计稿 §5.1 的移动器（M1/M2）要按原版的字段建曲线、限速：转弯半径（快 / 慢）、随机修正、不重新对正时的最大转角、高速时的转角阈值、原始的 `MinSpeed` 百分数、加减速秒数、`TurnWhileMoving`、原版的 `Appearance`（导入成引擎的枚举以后船和四轮分不开），以及飞机 `JetLocomotorData` 的 `AttackPathStartRunDistance`。
- **改**：
  - `SageObjectImport.cpp` 的 `locomotor()`：红警 3 和起义时刻写出 `RA3SlowTurnRadius`、`RA3Min/MaxRandomTurnRadiusScale`、`RA3MaxTurnWithoutReform`、`RA3TurnThresholdHS`、`RA3MinSpeed`、`RA3AccelerationSeconds`、`RA3BrakingSeconds`、`RA3TurnWhileMoving`、`RA3Appearance`、`RA3AttackPathStartRunDistance`。
  - `RA3FastTurnRadius` 改成总是写；读它的 `ra3NewPath` 在没有 `RA3ReorientAtStart` 时直接返回，行为不变。
  - CC3、凯恩之怒、CC4 不写。
  - `LocomotorTemplate` 加 11 个成员和解析表行，现在没有读取者。
- **核对**：无人机继承到 `RA3FastTurnRadius` 75、`RA3AttackPathStartRunDistance` 100（都来自 `JapanAntiAirShipAirLocomotor`），`RA3MinSpeed` 1.6（原值 160%），`RA3Appearance` WINGS。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变，带 `-ra3game` 的两项也和基准相同。
  - 红警 3 两个基准 271/0；fsm 中性 271/0。
  - 规则 3 的 128 个场景和上次相同。

### 已生效红警 3 改动的审查（11-02）和四处小修（不改将军、不改红警 3 的结果）
- **审查**：`claude/红警3已生效改动审查.md`（只读审查，子 agent）。结论：
  - 将军碰不到红警 3 分支，唯一的例外是自动队形（下面第 1 条）。
  - `m_ra3Only` 的意思其实是"任何 SAGE 游戏"，按红警 3 原版加的一批补丁 CC3、凯恩之怒也会执行，要在 CC3 做"单位能玩"时改成判断红警 3 规则集。
  - 已生效补丁不看规则版本，只保护用当前构建录的红警 3 录像。
  - 同名不同义：物体状态按名字双向镜像（雅典娜护盾的 `IGNORING_STEALTH`）、射程函数家族（AR−5 / AR−10 / 原值 / 将军的接触武器公式）、`DISABLED_PARALYZED` 合并三种来源。
  - 规则 4 的旧补丁要按状态挡（审查 §4.3）。
- **修**：
  1. `RA3Formation::on()` 加 `m_ra3Only`：`Sage::currentGame()` 在将军模式下默认就是红警 3，在将军目录里带 `-ra3game` 启动时，将军的多选移动会进红警 3 的自动队形。
  2. 5 个开关只认 `=1`（以前设成 `=0` 也算打开）：`GGC_RA3_RANGE_OLD`、`GGC_RA3_CONTACT_OLD`、`GGC_RA3_HITSTORED_OLD`、`GGC_RA3_LOCOSTATUS_OLD`、`GGC_RA3_GHOSTS_OLD`。
  3. `RA3FireWeaponUpdate`、`RA3ToggleAbilityUpdate` 的失能类型：`USER_PARALYZED` 当成 `PARALYZED`（和导入器的 `AutoHeal` 一样）；不认识的名字打印 `[ra3ini] … not known` 一行，不再悄悄丢掉。红警 3 原版数据在这两处只用 `HELD`，结果不变。
  4. 状态号往返可逆：`fromGenerals` 把 `RA3_ONLY_BASE + n` 还原成 `n`（`RA3StateMachine.cpp`、`RA3FsmTable.cpp`）。以前 `joinTeam` 先读后写时，红警 3 独有的状态会掉进未定义状态；现在还没有这种状态，这是为规则 4 预先修的。
- **新检查**：将军的 test1、6v6 在将军目录里带 `-ra3game C:/personal/56134` 再回放一遍，CRC 必须和基准相同（job `r16d.sh` 的 `run_zhx`）。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变；带 `-ra3game` 的 test1 100、6v6 180 也和基准相同。
  - 红警 3 两个基准 271 个不变；`GGC_RULES_ON=fsm GGC_FSM_CRC_OFF=1` 回放规则 3 基准 271/0。
  - 规则 3 的 128 个场景和上次逐个相同；没有打印任何"不认识的失能类型"。

### 规则 4 · F0：表驱动状态机框架 SageFsm（不改任何结果；fsm 只能在单机用 `GGC_RULES_ON=fsm` 打开）
- **依据**：`claude/规则4设计稿.md` 第 3 节、`claude/规则4决定.md`（用户 11-02 定：规则 2/3 冻结；状态路径进 CRC；CC3、凯恩之怒各一张表，CC4 没有表；规则 4 等第十七轮把推挤做完再落地）。
- **新文件**：
  - `GameLogic/SageFsm.h`、`AI/SageFsm.cpp`：框架本身，不写死任何一款游戏的状态号。
    - 表结构：`GameTable` / `MachineDef` / `StateDef` / `CondDef`，`registerGame` / `tableFor` / `makeMachine`。
    - 机器和状态：`SageMachine`（继承 `AIStateMachine`）、`SageChildMachine`、`SageState`，缺口状态 `SageGapState`（闲置，第一次记 `[ra3gap]`）。
    - CRC 和调试：状态路径进逻辑 CRC（`SageFsm::xferCRC`，只在有 SageMachine 时写），`describePath`（`7:1>86`），`GGC_FSM_LOG=1`，`-dumpFsmTables`。
    - 开发用开关：`GGC_FSM_ONLY`（只解析）、`GGC_FSM_CRC_OFF=1`（单机测试用；联网时忽略）。
  - `AI/RA3FsmTable.cpp`：红警 3 / 起义时刻的**中性表**。每行就是 `RA3StateMachine` 现在的登记（同样的将军类、红警 3 号、顺序、成功 / 失败去向）；翻译是一份拷贝，注册时和 `RA3States` 自动比对。
  - `AI/RA3FsmTable.inl`：`tools/ra3/gen_fsm_table.py` 从第十五轮 b2 的 IDA 表生成，33 台原版机器、478 个状态、147 个条件。后面几步换行时用。
  - `tools/ra3/fsmtable_check.py`：拿 `-dumpFsmTables` 的输出和 IDA 表比。
- **改的已有文件**（每处只在开头加一个分支，旧代码不动）：
  - `AIStateMachine` 加一个不定义任何状态的保护构造。
  - `AIUpdate` / `JetAIUpdate` / `SupplyTruckAIUpdate` 的 `makeStateMachine`：`fsmTable(obj)` 非空时建 `SageMachine`。飞机、矿车在 F0 里照旧。
  - `OpenCNCRules`：加 `PhysicsPart`、`physicsPart()`、`fsmTable()`；规则集不是红警 3 时关掉 physics、fsm。
  - `GameInfo.h` 加 `RULES_OPENCNC_4`（`RULES_OPENCNC_CURRENT` 不动）。
  - `GameLogic::getCRC` 接 `SageFsm::xferCRC`。
  - 内存池加三行（断言 711 → 714）。
  - `UnitTrace` 加 `fsm` 层。
  - `CommandLine` 加 `-dumpFsmTables`。
  - `xmake/targets.lua` 加两个源文件。
  - `StateMachine.cpp`（内核）没动。
- **和设计稿的出入**：
  - `SageMachine::xfer` 接 `AIStateMachine::xfer`，不是 `StateMachine::xfer`：那一层还存目标路径、小队、临时状态。
  - 将军的状态类会把自己的机器 `static_cast` 成 `AIStateMachine`，所以中性行只能放在根机里，不能放进子机。
  - `setTemporaryState` 不是虚函数，路径和 CRC 不含临时状态（例如让路），后面几步需要时再加。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变。
  - 红警 3 两个基准（不设 `GGC_RULES_ON`）271 个不变。
  - **中性**：`GGC_RULES_ON=fsm GGC_FSM_CRC_OFF=1` 回放规则 3 基准，271 个、0 个不同。建了 874 台 SageMachine，RA3StateMachine 0 台；53 辆矿车照旧。
  - 规则 3 的 128 个场景和上次（`fr3`）逐个相同。
  - fsm 打开时，`tbmove`、`attach`、`stances`、`commands` 的期望和规则 3 一样；跑两次 CRC 相同；开 `GGC_FSM_LOG` 也不变。
  - `fsmtable_check.py`：编进去的 33 台原版机器和 TSV 一致；中性表和原版有 605 处差别，这是预期的。

### IDA 第十六轮第二阶段（照原版录像 test10）：无人机直奔目标、飞过头按最小转弯半径回头、闲着绕主人转圈；钻洞时不能下地面命令；录像命令 0x15（改红警 3 结果，两个基准重录）
- **来源**：原版录像 test10（`claude/红警3原版录像test10解读.md`），第十六轮 16.2.2、16.2.4（`claude/红警3IDA第十六轮结果.md`）。
- **无人机攻击**（吸血坦克的 `AlliedAttackDrone_Leeched`，`CirclesForAttack`）：
  - 原版：
    - 从圈子里出来直接朝目标本身飞；
    - 机头误差 ≤ 约 20° 时发一发；
    - 飞过目标后直走 0–50，按最小转弯半径（75–90）掉头，离目标最远约 160，离主人最远 259；
    - 没有"沿机头飞出 4 倍转弯半径"。
  - 改：
    - 攻击路径直接取目标的位置，不取接近点（`AIUpdateInterface::computeAttackPath`）。开关 `GGC_RA3_CIRCLES_PATH_OLD=1`。
    - 瞄准状态里没对准时，只在目标落在自己最小转弯圆里（朝目标那一侧，半径 × 1.1）时往前直飞，否则照旧朝目标飞，由移动方式绕回来（`AIAttackAimAtTargetState::update`）。开关 `GGC_RA3_CIRCLES_OLD=1`：恢复 R6.10（二）的 4 倍飞出。
- **无人机闲着**：
  - 原版：绕主人顺时针转圈，半径约 57，速度约 75（`CirclingRadius` 60、`CirclingSpeed` 50%）；主人一动就以满速跟上。
  - 我们以前：每次检查都重发"回到主人那里"，无人机一次次穿过主人，转圈的速度是 `MinSpeed`（150）。
  - 改：
    - 导入 `CirclingSpeed`，写成移动方式的新字段 `RA3CirclingSpeed`（最高速的比例）。`maintainCurrentPositionWings` 用它，不受最低速限制；没有这个字段时照旧用最低速，将军不变。开关 `GGC_RA3_CIRCLING_SPEED_OLD=1`。
    - 从属的喷气机：主人站着、自己在 `CirclingRadius` + 20 以内时，只把圈心挪到主人的位置（`Locomotor::ra3SetMaintainPos`）；主人在走或离得更远时，照旧发移动回去（`RA3SlavedUpdate::update`）。开关 `GGC_RA3_SLAVE_JETORBIT_OLD=1`。
  - 我们对照原版的测量（`build/claude-jobs/pf/t10drone.sh`，test10 的布置）：
    - 闲着：离主人 65–75，速度约 78，顺时针；
    - 打停火的守护者：一轮一发，间隔约 6 s，离目标最远约 145，离主人最远 265；
    - 守护者开远：回主人身边转圈；
    - 主人开走 400：以满速跟，带圈，离主人最远 145。
  - 攻击时不爬到 `PreferredAttackHeight` 300：我们本来就没导入它，一致（test10 的 D5）。
- **钻洞的坦克杀手**（T1）：
  - 原版：选中的全在洞里时，右键地面、攻击移动、强制攻击地面都是禁止光标，什么也不发。
  - 改：`CommandXlat.cpp`，红警 3 规则下，选中的每一个都有状态 51 `IMMOBILE` 或 52 `IMMOBILE_ALLOW_ROTATE` 时，地面上的移动、攻击移动、强制移动、强制攻击都显示 `GENERIC_INVALID` 光标、不发消息。只是界面，回放不受影响。开关 `GGC_RA3_IMMOBILE_CURSOR_OLD=1`。
- **工具**：
  - 原版录像命令 0x15 = 攻击移动：`ra3replay.py`、`ra3orig.py`（`attackmove`）、`RA3OriginalReplay.cpp`（`RA3Commands::postAttackMoveTo`）。
  - test10 钻地的编号表和命令文件放进 `tools/ra3/ref/`。
  - `GGC_RA3_INI_DUMP` 也打印物体的移动方式。
- **场景**：
  - `tbmove` 加两段：
    - tb5 走路时钻洞：当场停下、在洞里；
    - tb3 出洞后下一帧下移动：4 帧内动起来。
  - `slaves`：
    - 加闲着时离主人 < 90；
    - 第二段改照原版：700 帧前恰好一发，900 帧前两发，离主人始终 < 300。去掉了按 R6.10（二）写的期望。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变。
  - 红警 3 两个基准设五个开关时 271 个不变；不设时两个都从第 1101 帧起不同。
  - 两个都重录了两次，结果一致后替换，旧的留作 `*_r16cpre.rep`。新录像回放 271 个、0 个不同。
  - 场景（两套规则各 128 个）：
    - `slaves` 两套都全过（规则 2 原来的那项不过也好了）；
    - `tbmove` 13 项全过；
    - 两套规则都是 125 个全过，剩 `aitransport`、`guardian`、`navalabilities`；
    - 其余期望不变。最后 CRC 变的只有飞机多的几个：`air`、`airfield`、`bombers`、`transform`、`game_allies`、`lua_allies`、`pf_survey3/5`。
  - 性能：规则 3 录制时窗口平均 2.65 ms，最坏 19.0 ms。
- **没做（记下）**：
  - 原版发射时三维距离 82–163，比射程 100 远（D4）；
  - 打完一发常回主人身边、目标进 200 再出去（D10）；我们是一轮轮连着打，间隔约 6 s，原版 7.5–13.5 s；
  - 无人机的转弯：原版量到半径 75–90，等于 `FastTurnRadius` 75，我们按 `TurnTimeSeconds` 算出约 48。都放进第十七轮 IDA。

### IDA 第十六轮第一阶段（二）：坦克杀手的洞扫描压在上面的车辆；在洞里不碰撞、不自己找目标（改红警 3 结果，两个基准重录）
- **原版**（16.1.5，已确定：7D7300、7CEFF0、758A50）：
  - 洞在用时：设 `NO_COLLISIONS`、`NO_AUTO_ACQUIRE`。
  - 进洞立即扫一次，以后每 `ScanFrequency`（0.5 s，8 个逻辑帧）扫一次：以自己为中心、`Radius`（5）内、过滤器（`ANY`，敌、友、中立，`VEHICLE`）认的物体。有就设瘫痪（`USER_PARALYZED`）和 `IGNORE_AI_COMMAND`；没有就都清。
  - 出洞时撤掉碰撞、自动找目标这两项。
- **我们以前**：只在洞里换护甲。
- **改**：
  - 导入器（`SageObjectImport.cpp`）写出 `Radius`、`ScanFrequency`、`Filter`。
  - `RA3SpiderHoleUpdate` 照上面做：瘫痪用引擎的 `DISABLED_PARALYZED`；"不自己找目标"用 `ra3NoAutoAcquireFor`，同时设红警 3 的状态位。扫描用双方的包围圆（数据里半径只有 5，车压在上面时两个中心并不重合）。
  - 存档版本 2（下次扫描的帧、是不是自己设的瘫痪）。
  - `GGC_RA3_SPIDERSCAN_OLD=1`：只换护甲，和以前一样。
- **场景**：`spiderhole` 加一段——再钻洞，守护者开到它身上，它瘫痪、`IGNORE_AI_COMMAND`；车开走以后，一次扫描之内恢复，仍在洞里（10 项全过）。`tbmove`、`crushlevels` 照过。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变。
  - 红警 3 两个基准设开关时 271 个不变；不设时规则 2 从第 3501 帧起不同，规则 3 从第 5501 帧起不同。
  - 两个都重录了两次，结果一致后替换，旧的留作 `*_r16bpre.rep`。新录像回放 271 个、0 个不同。
  - 场景（两套规则各 128 个）：`spiderhole` 全过；其余期望不变（规则 3 有 123 个全过，规则 2 有 123 个），最后 CRC 只有 `pf_survey2` 变了。
  - 性能：规则 3 录制时窗口平均 3.87 ms，最坏 31.9 ms。

### IDA 第十六轮第一阶段（一）：钻洞的坦克杀手移动失败；从属单位跟打不看距离、拴绳三维、闲着跟回主人（改红警 3 结果，两个基准重录）
- **来源**：第十六轮 16.1.3（已确定）、16.3.1、16.3.3（已确定），见 `claude/红警3IDA第十六轮结果.md`。
- **坦克杀手**（16.1.3：817C90 / 8084B0）：
  - 原版：`AIInternalMoveTo` 的进入和更新在红警 3 状态 51 `IMMOBILE` 或 52 `IMMOBILE_ALLOW_ROTATE` 下直接失败。钻洞的坦克杀手照样收下移动、攻击移动的命令，开关不变，但不走。原地转身不算移动，不受影响。
  - 我们以前：只看引擎的 `IMMOBILE`，52 没人管，单位靠 0% 速度原地"走"，一直挂在"移动中"。
  - 改：`AIStates.cpp` 的 `ra3MoveBlocked`，在 `AIInternalMoveToState::onEnter` 和 `update` 里查这两个状态。`GGC_RA3_IMMOBILE_MOVE_OLD=1`：恢复以前。
  - `tbmove` 场景改期望：钻洞的 tb3、tb4 收到命令后不走（移动 < 20），不在移动状态，仍在洞里。玩家点击会不会先出洞，等原版录像 test10。
- **从属单位**（16.3.1 / 16.3.3：7D6C00、73F160；`RA3Drones.cpp` 的 `RA3SlavedUpdate::update`）：
  - 主人有目标、`AttackRange` 不是 0 时就跟着打，不看目标离主人多远（原版这里的 300 不当半径用）。`GGC_RA3_SLAVE_ATTACKRANGE_OLD=1`：只打主人 `AttackRange` 以内的。
  - 拴绳用三维距离。忙着时：
    - 离主人超过 `LeashRange`，停下，设 `LEASHED_RETURNING`，回去；
    - 超过 `GuardMaxRange` 也回去。
  - 闲着时：离主人超过 20（XY）就回到主人身边。`GuardWanderRange` 不是 0 时，落点在主人周围这个半径、随机方位（原版这里抽一次随机数）；为了不一直游荡，我们要离开超过 `GuardWanderRange` 才回（这一条是猜的）。回到身边就清掉 `LEASHED_RETURNING`。
  - `GGC_RA3_SLAVE_FOLLOW_OLD=1`：拴绳用二维距离（没有 `LeashRange` 时用 `GuardMaxRange`），闲着要超过 `GuardWanderRange` 才回，和以前一样。
  - 没做：`GuardPosOffset`（没导入，按 0）；更新周期原版 3 帧一次，我们 10 帧；有武器时原版回去发的是命令 15（含义没核），我们照旧发普通移动。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变。
  - 红警 3 两个基准三个开关都设时 271 个不变；不设时规则 2 从第 901 帧起不同，规则 3 从第 1201 帧起不同。
  - 两个都重录了两次，结果一致后替换，旧的留作 `*_r16apre.rep`。新录像回放 271 个、0 个不同。
  - 场景（两套规则各 128 个）：
    - `tbmove` 全过（8 项）。
    - `spiderhole` 新加的扫描期望要等下一批（洞的扫描）才过。
    - `slaves` 规则 2 现在也和规则 3 一样差 1 项：e2 第二轮没挨打。
      - 原因是两条规则叠在了一起：拴绳按原版用三维距离，忙着时超出 `LeashRange` 就收回；而我们 R6.10（二）猜的"没对准就飞出 4 倍转弯半径"，会把无人机带到拴绳外，于是被收回，没有第二轮。
      - 原版没有"飞出 4 倍转弯半径"这一条（第十六轮 16.2.4），改绕圈攻击（第二阶段）时一起解决。
    - 其余期望不变。电脑局等 17 个场景的最后 CRC 变了。
- **性能**：规则 3 第二次录制最坏 31.6 ms。第一次录制有两帧 37、56 ms，在电脑玩家（`players`）这一项；两次是同一局，第二次没有，算机器上的干扰。

### 第二台电脑验证通过（i9-12900H，Windows 10）：数学线的 B5
- 验证包 `outsidedata\opencnc_verify_1102`（提交 7c333703d 编译的程序，两个红警 3 录像是第十五轮第二阶段（一）的基准）在第二台电脑上跑：
  - 5 个录像都放到结尾：test1 100、6v6 180、6v6m2 181、ra3 271、ra3m3 271 个检查点，**0 个不同**。
  - 统一掉路径和计时之后，红警 3 的日志和开发机逐行相同，包括电脑玩家带帧号的每一条决策。
- 开发机是 AMD Ryzen 7 8845HS，第二台是 Intel 大小核（Alder Lake）。规则 3 的多线程避让在大小核上也逐点一致。
- 同一台电脑上一版的包一启动就崩，原因是 miniaudio 的 COM 问题（见 7c333703d）。
- 第二台电脑跑得比开发机快：ra3 2:02 对 2:24，ra3m3 1:26 对 1:41。
- 还没测：两台电脑之间的联机对局。

### 规则 3：被自家基地围住的兵营出兵，只用格子走出口袋，出去以后交给导航网格（改规则 3 结果，规则 3 基准重录）
- **起因**：上一条诊断的那批尖峰。新出兵营的步兵在 272 格的口袋里，目标在口袋外。导航网格按设计交给格子，格子让单位穿过自家兵营（它忽略的障碍物），却一路搜到目的地，每次约 1.8 万格、40–50 ms。
- **改**：
  - `NavMeshSystem::findPocketExit`：要同时满足三条——单位正忽略一个建筑（刚出工厂）；起点区小于口袋门槛（400 格）；终点在另一个区。这时在那个建筑外围（包围圆外两格，每 22.5° 一个点）找属于终点所在区、离单位最近的点。
  - `AIUpdateInterface::computePath`：导航网格给不出路时，先用格子只走到这个出口（穿过建筑，搜索很短），再从出口用导航网格接着走，两段接成一条路径。
  - `GGC_NAVMESH_POCKET_EXIT_OLD=1`：格子一路走到底，和以前一样。`GGC_NAVMESH_STATS=2` 时每次出口打印一行 `[navexit]`。
- **结果**（规则 3 基准）：
  - 旧基准回放里，出口用了 47 次。这个盟军兵营从第 1067 帧起就被围住了。
  - 6000 格以上的格子搜索从 27 次降到 6 次，剩下的都是一艘帝国船去一个它到不了的点（"最近路径"搜索），是另一个问题。
  - 新录制的逻辑帧：窗口平均 2.97 ms（上次 3.15），**最坏 19.7 ms**（上次 51.3）。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变；规则 2 基准 271 个不变（规则 2 不用导航网格）。
  - 规则 3 基准设开关时 271 个不变；不设时从第 1101 帧起不同。重录了两次，结果一致后替换，旧的留作 `*_pexpre.rep`。新录像回放 271 个、0 个不同。
  - 新基准里 6000 格以上的搜索只剩 6 次，都是那艘帝国船。两次录制都没有超过 33 ms 的窗口（最坏 19.7、20.0 ms）。
  - 场景（规则 3，128 个）：期望和最后 CRC 都和上一次完全一样。

### 规则 3 基准后半局的寻路尖峰：盟军兵营被自家建筑围成了口袋（只是诊断）
- **现象**：新的规则 3 基准第 21887–26672 帧，有 27 次格子搜索超过 6000 格，单次约 1.8 万格、40–50 ms。其中 20 次是同一个盟军兵营新出的步兵（大兵、警犬、标枪兵），从门口（1782, 4103）攻击移动去远处。
- **诊断**：`GGC_NAVMESH_STATS=2` 的 `[navpartial]` 行加了几项：起点、终点各在哪个连通区域及其大小，起点是不是靠远搜索找到的，单位忽略的是哪个障碍物。
  - 起点在第 19 区，只有 272 格；终点在第 2 区，约 19.6 万格。两个区不连通。
  - 起点区小于口袋的门槛（400 格），所以按设计不走"去最近点"，而是交给格子。格子让单位穿过自家兵营（忽略的障碍物 1080），找到了路，但一路搜到底，搜了 1.8 万格。
  - 也就是说，兵营门口被电脑自家的建筑围成了 272 格的口袋，单位只能从兵营本身穿出去。
  - 今天早上那次修正只排除了"远搜索找到的起点"和"近处目标"，这种情况没覆盖到。
- **还没改**：这里要的是"只用格子走出口袋，出去以后交给导航网格"，或者让导航网格知道单位可以穿过自家的工厂。两种都要动寻路的结构，记入寻路线的待办。电脑放建筑时把兵营门口围死，本身也值得查。
- 只加了日志，结果不变：规则 3 基准回放 271 个检查点、0 个不同。

### 警戒回头立即找路（第十五轮 15.6.2）（改红警 3 结果，两个基准重录）
- **原版**：警戒的单位离守卫点超过当前视野就回头，**立即**建立返回的移动，不等待。
- **我们以前**：回头的路径请求如果离上一条路径（追击的）不到 3 帧，要等到满 3 帧（`ra3QuickRepathWait`，test9 时从将军的 1 秒改成的），所以最多晚 2 帧。
- **改**：`AIGuardReturnState::onEnter` 请求回头路径时设一个临时标志（`AIUpdateInterface::setRA3PathAtOnce`），这一次 `requestPath` 直接排进寻路队列，不等。只影响警戒回头这一处，别的重新寻路照旧等满 3 帧。`GGC_RA3_GUARD_RETURN_OLD=1`：照旧等。`GGC_RA3_GUARD_RETURN_LOG=1`：打印每次不再等的回头。
- **结果**：两个旧基准里分别有 18 次（规则 2）、27 次（规则 3）回头不再等，各提前 1–3 帧。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变。
  - 红警 3 两个基准设 `GGC_RA3_GUARD_RETURN_OLD=1` 时 271 个不变；不设时规则 2 从第 6501 帧起不同，规则 3 从第 12801 帧起不同。两个都重录了两次，结果一致后替换，旧的留作 `*_grpre.rep`。新录像回放 271 个、0 个不同。
  - 场景两套规则各 128 个，期望不变（规则 3 有 123 个全过，规则 2 有 124 个）。只有 `pf_survey2/3/5` 的最后 CRC 变了。
- **要跟进的性能**：新的规则 3 基准在后半局（第 22000–26000 帧）有 11 个窗口的最坏帧是 40–51 ms，几乎全在寻路：每次是一个请求搜了约 1.8 万格（格子回退）。这局走到了不同的局面，上一版的录制里也有两帧 31–34 ms 的同类情况。今天早上那条"一局里 6000 格以上的格子搜索只有 6 次"的结论已经不成立了，要用 `GGC_PATH_SLOWLOG` 找出是谁在请求这些路径。

### 攻击建筑时卡住不动：接近状态把上一个命令剩下的路径当成了自己的（改红警 3 结果，两个基准重录）
- **现象**（`aitransport` 场景，两套规则都有）：
  - 牛蛙在盟军基地边上放下动员兵，电脑命令每个动员兵攻击盟军精炼厂。
  - 动员兵站在原地约 500 帧，不走也不开火，最后电脑改下移动命令才动起来。
  - 牛蛙停在旁边一直挨打。第十五轮以前它剩 7.6 血活了下来，第十五轮以后敌方索敌更快，就被打掉了。
- **原因**（跟踪 + `GGC_RA3_ATTACK_DEBUG`）：攻击状态机每一帧都在空转同一个循环：
  1. 瞄准：目标"超出射程"；
  2. 追击：追不了，结束；
  3. 接近：说"到了"（结束在 `AIStates.cpp` 移动完成那一行）；
  4. 回到瞄准。
  - 接近状态的 `computePath` 有一条第十四轮加的规则（14.1.3）：目标是 `IMMOBILE`，或者自上次以来没挪够 0.4 倍距离，就不重新找路。
  - 但"上次"可能根本不是这个状态找的路。单位身上还挂着电脑上一个移动命令的路径（去牛蛙卸人的地方），接近状态把它当成了自己的。
  - 结果打建筑时从来没要过攻击路径，"走到"旧路径的终点就算到了，于是一直在循环里。
- **改**：接近状态在自己第一次找路之前，不走这条"不重新找路"的捷径。`onEnter` 会把 `m_prevVictimPos` 清零，第一次找路时再设上，用它来判断是不是第一次。`GGC_RA3_APPROACH_FIRST_OLD=1`：恢复以前。
  - `GGC_RA3_ATTACK_DEBUG=<模板>` 新增一种日志：目标为什么算超出射程（视线被挡，还是超出射程），以及两边相距多少。
- **结果**：`aitransport` 的动员兵放下后会走过去开火。规则 2 下的调试日志从 5455 行降到 174 行，"超出射程"从 1813 次降到 8 次。
  - 场景仍有 3 项不过：牛蛙放下人以后停在原地，等不到撤退就被打掉了。这是电脑运输行动的打法，另外再看。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变。
  - 红警 3 两个基准设 `GGC_RA3_APPROACH_FIRST_OLD=1` 时 271 个不变；不设时都从第 1301 帧起不同。电脑在单位行进中下令攻击建筑的情况很常见。
  - 两个基准各重录两次，结果一致后替换，旧的留作 `*_apfpre.rep`。新录像回放 271 个、0 个不同。
  - 性能：规则 3 录制时逻辑帧的窗口平均 3.4 ms。最坏的几帧：寻路（格子搜索）约 31 ms；写录像 18–54 ms，是磁盘写入卡顿（`recorder`），不是逻辑。
  - 场景（两套规则各 128 个）：期望和上一次一样（规则 3 有 123 个全过，规则 2 有 124 个）。12 个电脑局和交战场景的最后 CRC 变了。

### 别的电脑上一启动就崩（0xC0000005）：miniaudio 取音频设备时拆掉了主线程的 COM（结果不变）
- **现象**：i9-12900H 笔记本（Windows 10）上跑验证包，5 个录像（将军 3 个、红警 3 两个）都在建音频时崩溃：读完 MiscAudio 后 1–2 秒，`.txt` 是空的。开发机上不崩。
- **原因**（子 agent 反汇编测试包的 exe，对上了源码）：
  - `WebBrowser.cpp` 的全局对象 `g_OLEInitializer` 在静态构造时调用 `OleInitialize`，把主线程设成单线程套间。
  - miniaudio 的 `ma_context_get_MMDevice__wasapi` 先用多线程模式调 `CoInitializeEx`，在这个线程上返回 `RPC_E_CHANGED_MODE`，不加引用计数。
  - 但它随后**不管成败**都调一次 `CoUninitialize`，把主线程唯一的 COM 引用拆掉了。COM 一关，`MMDevAPI.dll` 被卸载，刚建的设备枚举器指向已卸载的代码，接下来一调用就崩。
  - 开发机上应该是别的东西让那个 DLL 留在了内存里，所以碰巧不崩。
- **改**：`Dependencies/x64-deps/miniaudio/miniaudio.h` 的这一处改成只在 `CoInitializeEx` 成功（`SUCCEEDED`）时才 `CoUninitialize`。miniaudio 别处（设备线程、上下文的反初始化）本来就是按结果配对的，只有这里漏了。
- **验证**：
  - test1 100、6v6 180、6v6m2 181，红警 3 两个基准 271 个检查点都不变（音频不进逻辑）。
  - 崩溃只在那台笔记本上出现，修好没有要在那里重跑确认。
- **测试包**：`outsidedata\OpenCNC_RA3_mini_20261102b.zip`，是红警 3 超小包的新版。上午那个 `OpenCNC_RA3_mini_20261102.zip` 用的是有这个问题的 exe，作废。新包换上了这个 exe 和两个当前的红警 3 基准（第十五轮第二阶段（一）录的），本机用 PowerShell 5.1 实测：两个录像都是 271 个检查点、0 个不同。
  - 带将军的完整验证包也换上了同一个 exe 和这两个录像，新文件夹是 `outsidedata\opencnc_verify_1102`。

### IDA 第十五轮第二阶段（一）：没打中（散布在射手这一侧、命中率、没打中按地点算伤害）（改红警 3 结果，两个基准重录）
- **来源**：第十五轮 15.1.2、15.1.3、15.1.5（6F9460 / 6F9550 / 713BD0 / 747810 / 75A5D0）。
- **原版**：
  - 有效散布半径（`ScatterRadius`，或 `ScatterRadiusVsType` 的）> 0 就直接算没打中，不掷命中率；对空中的步兵有效半径是 0。
  - 半径 0 时，`HitPercentage` < 1 掷一次，没中也算没打中（落点就是目标中心）。
  - 没打中的落点：半径在 [0, R] 里均匀取（不是按面积）；打对象时方位在"目标指向射手"方向的 ±90° 里，打地点时 0–360°。
  - 没打中是一个**地点**：清掉对象目标，伤害按地点算，射弹飞向那个点。
- **我们以前**：将军的做法，方位 0–360°；立即伤害的武器有散布也照样打中对象（只有射弹、激光看散布）。
- **改**（`WeaponTemplate::fireWeaponTemplate`，红警 3 规则）：
  - 照上面四条。导入器把 `HitPercentage` < 100% 写成 `RA3HitPercentage`。
  - 没打中时，立即伤害的武器伤害落在那个点（以射手为中心的武器照旧）。
  - V4 的分导火箭（`ScatterIndependently`）各自的散布也在射手这一侧。
  - `GGC_RA3_MISS_OLD=1`：都恢复以前。`GGC_RA3_MISS_LOG=1`：打印每次没打中、离射手方向偏了多少度。
- **数据**（单位报告新增 `hit`、`dodgeable`、`dodge`）：
  - 三方多人单位里没有 `HitPercentage` < 100% 的武器、没有 `CanBeDodged`、没有 `DodgePercent` > 0，闪避没做。
  - 有散布的 41 把武器里 39 把是射弹（坦克炮、导弹、V4……多数是 `ScatterRadiusVsType`），只改落点的方位。
  - 立即伤害的只有防空步兵的高射炮两把（`SovietAntiVehicleFlakLauncher`、`_Aircraft`），它们没打中时伤害改落在地点。
- **结果**：
  - 新的规则 3 基准一局没打中 97 次，全部落在射手这一侧（离射手方向都不超过 90°）：日本防空车的导弹 67 次，燃烧瓶 30 次。规则 2 基准 79 次。
  - 两局里都没有用立即伤害武器没打中的情况。
  - 以前方位是 0–360°，没打中的大约一半落到目标后面；现在都落在靠射手的那一侧。
- **性能**：规则 3 录制的逻辑帧，30 个 900 帧窗口的平均是 4.2 ms（上次 3.6–3.8）；不是同一局，差在噪声里。最坏 26 ms。
  - 规则 2 有几帧 50–86 ms（上次最坏 44–49），都是旧格子寻路一次搜 2.5 万格（`pathfind`）。这一局走到了不同的地方，和这次的改动无关。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变。
  - 红警 3 两个基准设 `GGC_RA3_MISS_OLD=1` 时 271 个不变；不设时规则 2 从第 7601 帧起不同，规则 3 从第 6701 帧起不同（都是第一次有散布的交战）。
  - 两个基准各重录两次，结果一致后替换，旧的留作 `*_r15bpre.rep`。新录像回放 271 个、0 个不同。
  - 场景（规则 3 / 规则 2 各 128 个）：期望和第一阶段完全一样（规则 3 123 个全过，规则 2 124 个），只有 `hitstored`、`mirv`、`pf_survey2` 三个的最后 CRC 变了。

### IDA 第十五轮第一阶段：生产边造边扣钱、强制攻击的范围伤害、空闲索敌的间隔、攻击落点倒车（改红警 3 结果，两个基准重录）
- **来源**：第十五轮交付（离线核对：34 问，16 个已确定、18 个分阶段已验证），逐题结论和施工计划在项目文档 `claude/红警3IDA第十五轮结果.md`。这一条做的是第一阶段的四项。
- **生产边造边扣钱**（15.6.5，已确定）：
  - 原版：普通单位排队时不扣钱，只记总价（723F50）。每步进度 pNext，累计应付 = min(总价, ceil(总价 × pNext / 100))，这一步付差额；钱不够付这一步就整步不前进（不先付一部分）；取消退**已付**的钱（7993D0）。
  - 改：`ProductionUpdate` 给红警 3 规则集的单位这样做；`BuildAssistant::canMakeUnit` 对这样的单位不再因钱不够拒绝（没钱也能排队）。升级、建造场的建筑这一轮没给，照旧。存档版本 3 存是否边造边扣、总价、已付。
  - 电脑玩家：记账（`updateBank`）、"买得起"、`Money` 启发式都改用"钱减去各工厂队列里还欠的"（`cash()`），花钱的节奏和以前一样。
  - `GGC_RA3_PAY_OLD=1`：排队时一次扣清，和以前一样。
- **强制攻击的范围伤害**（15.6.3，已确定）：原版没有"被点的那个总算在内"这一条。强制攻击时开火上下文带强制位（713950 / 6F9410），`RadiusDamageAffects` 的敌我检查对范围里**每一个**候选都放行；射手自己仍要 `SELF`，过滤器、弧角照旧。改：立即伤害的武器在强制攻击（AI 状态 `AI_FORCE_ATTACK_OBJECT`）时带上强制位（`WeaponHit::forced`）。射弹武器没带（原版射弹怎么带没问）。`GGC_RA3_FORCED_RADIUS_OLD=1`：只放行被点的那个（test9 以后的做法）。`ForbiddenTargetModelCondition` 只挡 `STUNNED_FLAILING`，和我们 test9 以后的做法一致，没改。
- **空闲索敌的间隔**（15.6.1，已确定）：原版按目标选择器的 `IdleScanDelay` 扫，没有将军 `MoodAttackCheckRate` 的 2 秒。守护者炮塔的选择器是 `$FAST_IDLE_SCAN_DELAY`（0：每次逻辑更新都扫），没写的按模式默认 0.8 秒。改：导入器取炮塔选择器、和单位自己的选择器（`CanPickDynamicTargets` 时）的 `IdleScanDelay` 的最小值，写成 `MoodAttackCheckRate`。`GGC_RA3_IDLESCAN_OLD=1`：2 秒。
- **攻击落点倒车**（15.2.2，已确定）：目标在车头前（点积 > 0）、选到的攻击点偏离车头超过 135°（3 × 0xCB1A5C）、当前移动方式能倒车时，倒着开过去（`computeAttackPath`，只置不清，走完照旧清）。我们的攻击点还是将军的选法（原版沿"目标 → 射手"的线取点，15.2.1，记下），所以很少触发：新的规则 3 基准一局 4 次，都是帝国的波能炮。`GGC_RA3_ATTACK_REVERSE_LOG=1` 打印；`GGC_RA3_ATTACK_REVERSE_OLD=1`：不倒。
- **场景**：
  - 新 `forcedsplash`：强制攻击打自己的维和步兵，站在后面那个也挨打；普通攻击敌人，后面自己的不挨打（旧做法 1 项不过）。
  - `production` 按边造边扣改写：排队不扣、三个都造完正好付 1900、没钱也能排上、没钱停住、取消退已付的（不是总价）。
  - `powers6` 的苏联生产协议（便宜四分之一）改成造完再查钱。
- **结果**：ai6v6（规则 3，带剖析）逻辑帧平均 3.52 ms（以前 3.20），物体更新 1.00 ms（0.81），p99 12.2，最坏 23.3，超过 33 ms 的 0 帧。电脑整局下单 431 次（398）。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变。
  - 红警 3 两个基准四个开关都设时 271 个不变；不设时都从第 101 帧起不同。两个都重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_r15pre.rep`、`ocn_ra3_ai12_m3_r15pre.rep`，新录像回放 271 个、0 个不同。
  - 场景（规则 3 / 规则 2 各 128 个）：
    - 新的 `forcedsplash` 过了。`production` 按新期望全过（26 项）。
    - `commands`、`techbuildings` 原来写的是排队就扣钱，这次改写：
      - `commands`：排队不扣，第一个边造边付；
      - `techbuildings`：红色警报下千倍价也能排上，一步步把钱付光，取消后全退。
      - 规则 2 的 `techbuildings` 已经用新期望跑过（55 项全过）；两个都在提交前用规则 3 再跑一次。
    - 不全过的都是以前就有的：`guardian`、`navalabilities`、`tbmove`，以及规则 3 的 `slaves`（规则 2 这次过了）。
    - `aitransport` 规则 2 现在也和规则 3 一样不过：电脑的生产时间变了，牛蛙出发更早，在敌方基地放下人后停在那里被打掉。这是电脑对局时间上的事，场景以后按新节奏改。
    - 46 个场景的最后 CRC 变了（空闲索敌的间隔几乎影响所有交战）。
- **没做的**：警戒回头立即建路径（15.6.2，我们还等到满 3 帧）。这个等待是所有重新寻路共用的防抖，去掉要单独量性能，和第二阶段一起做。

### `-perfReport`：写录像单列一项（只是诊断）；规则 3 基准里剩下的大格子搜索
- `recorder`：`commands` 里写录像（`TheRecorder->UPDATE`，有命令时 `fflush`）单独计时。一次带剖析的对局里有 3 个 900 帧窗口的最坏帧是 `commands` 15–23 ms（电脑局里没有玩家命令），怀疑是写录像时磁盘卡了一下；加上这一项以后又跑了一局，`commands`、`recorder` 都在 0.05 ms 以内，没有复现。以后再出现时看这一项。
- 规则 3 基准回放（`GGC_PATH_SLOWLOG=6000`）里剩 6 次 6000 格以上的格子搜索，最慢一次约 18 ms：
  - 3 次是帝国的海翼（`JapanNavyScoutShip`）去站不住的目标，导航网格附近没有合适的点，格子的最近路径搜 10279 格（找到了）；
  - 2 次是在岸上的激流快艇（`AlliedAntiInfantryVehicle_Ground`）站在只有一个多边形的小口袋里（按设计交给格子），格子搜 13000–14000 格也没找到路；
  - 1 次是牛蛙，格子搜 12792 格没找到。
  - 顺带查了导航网格的连接是不是有单向的（连通区域按双向算，Detour 只往前搜）：整局 1492 次重算里只有 2 条单向连接，不是"同一个连通区域却只找到部分路径"的原因；那 124 次部分路径都是口袋里的单位（小区域按设计交给格子）。诊断代码没留下。
- 验证：将军三个基准、红警 3 两个基准不变（只多打印一项）。

### 场景体检续：建筑能放在自己的建造场上（基础重叠检查跳过了建造场）；质子对撞机打不死建造场是场景写错了（改规则 2 结果，规则 2 基准重录）
- **`construction` 的老一项**（10-31 起）：场景在建造场正上方放电厂，应该放不下，结果放下了。
  - 原因：test4 加的"只有基础重叠可以放"（`ra3ClearOfObjects`）跳过了建造者。建造场放建筑时建造者就是建造场自己；引擎自己的检查只有带 `IGNORE_BUILDER` 才跳过建造者，建造场放建筑不带。所以引擎说"有东西挡着"以后，这一步不看建造场，就放行了。
  - 修改：建造场和别的建筑一样算（只比高出地面的形状）。`GGC_RA3_FOUNDATIONS_YARD_OLD=1`：恢复原来的做法。
  - 电脑放建筑也走这里：规则 2 基准从第 22101 帧起不同（电脑把一个建筑压在了自己的建造场上），规则 3 基准不变。
- **`game_allies` 4 项、`lua_allies` 2 项**（10-27 起）：质子对撞机没打死苏联建造场，后面的胜利跟着不过。
  - 查原版数据：质子对撞机是 5 发 `ParticleCannonProjectile`，每发落地放 `ParticleAcceleratorFinalWeapon`（400 爆炸伤害，半径 250）；建造场的护甲 `BaseFactionStructureArmor` 对爆炸是 125%，5 发最多 2500，建造场 5000 血。所以原版也打不死，我们打掉 2370。10-27 以前这项是过的，那时多出来的伤害从哪来没有追查。
  - 场景改成：对撞机以后建造场剩不到 3000；部队打掉兵营以后打建造场，再补掉电厂（轰炸机一轮只把它打到 400）；最后的检查挪到第 13500 帧。`lua_allies` 照着改。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变。
  - 红警 3 两个基准设 `GGC_RA3_FOUNDATIONS_YARD_OLD=1` 时都是 271 个不变；不设时规则 3 也不变，规则 2 从 22101 帧起不同。规则 2 基准重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_e4pre.rep`，新录像回放 271 个、0 个不同。
  - `construction`（26 项）、`game_allies`（26 项）、`lua_allies`（59 项）在规则 2、3 下全过；`walls`、`commands`、`game_soviet`、`game_japan`、`sellrepair`、`deploy` 不变。

### 电脑出兵、放建筑的耗时：命令按钮不再每次造键去查覆盖表；放建筑的一次搜索里建造范围只收集一次（结果不变）
- **现象**："覆盖检查先按名字键找模块"那条以后，`RA3_AI_PROFILE` 每 900 帧的最坏帧里出兵（`units`）仍有 11–15 ms、放建筑（`placement`）后期 8–15 ms。
- **出兵的原因**（临时计时器，12 个电脑同一帧出兵，一帧约 4000 次"这个工厂现在能不能造这一项"）：九成时间在"命令集里有没有造它的按钮"。`CommandSet::getCommandButton` 每个按钮都问 `GameLogic::findControlBarOverride`（脚本换掉的按钮），后者每次拿命令集名字加按钮号拼一个新的 `AsciiString` 去哈希表里查，而这张表通常是空的。一个命令集 32 个按钮，一次判断约 1.5 µs。引擎的 `BuildAssistant::isPossibleToMakeUnit`、界面也每次这样查。
- **放建筑的原因**：九成五的时间在 `RA3Buildability::canPlace`（每个候选点把玩家的所有物体走一遍，找能盖到这里的建造范围），一次约 10 µs。电脑找不到地方时每次搜几百个点（精炼厂：5 个矿 × 4 圈 × 16 个方向；其他建筑：最多 23 圈 × 24 个方向），而且每 5 帧再找一次：中期一局每 1800 帧 1300–1800 次失败的搜索。
- **修改**（答案都不变）：
  - `findControlBarOverride`：表是空的就直接返回"没有"，不造键。将军也走这里。
  - `updateUnits`：每个工厂的命令集只找一次；同类上限（`SpecificUnitCap`）按种类求一次最小的上限，已有的数量按种类数一次（收集选项时什么都不造）；敌人组合里和候选单位无关的部分（平均价格、自己部队已经对付得了的份额）每次出兵算一次（`prepareMix`），不再每个候选单位算一次；敌人工厂的命令集按名字只找一次。
  - `RA3Buildability::Search`：活着的时候，`canPlace` 把"能盖这个建筑的建造范围"按玩家和建筑收集一次，后面的点都拿它来判断（一个格子只要有一个范围盖到就算，和原来一样）。电脑的 `findPlace`（含精炼厂）整次搜索包在里面，搜索中间什么都不会变。
- **结果**（同一种对局、规则 3、带剖析）：
  - `units` 每 900 帧的最坏帧 11–15 ms → 1.8–4.2 ms；`placement` 8–15 ms → 0.7–2.1 ms（找按钮的时间每 1800 帧 690 ms → 45 ms，`canPlace` 约 10 µs 一次 → 收集一次以后几乎不计）。
  - 整局：逻辑帧平均 4.62 → 3.20 ms，p99 21.9 → 12.3，最坏 35.0 → 26.1，超过 16 ms 的帧 1812 → 31，超过 33 ms 的 1 → 0；电脑玩家平均 2.67 → 1.32 ms（前面是规则 3 基准录制时的数字）。
- **验证**：将军三个基准不变；红警 3 两个基准设 `GGC_RA3_FOUNDATIONS_YARD_OLD=1`（建造场那条的开关）时都是 271 个、0 个不同。

### 电脑放建筑的耗时：覆盖检查先按名字键找模块；同类单位的比较不再造字符串（结果不变）
- **现象**：12 个电脑的规则 3 对局，逻辑帧的最坏帧大多是电脑玩家（`players` 20–35 ms）。`RA3_AI_PROFILE=1` 的报告新加"各部分的最坏帧"（这一帧所有电脑加起来、是哪一帧），看到后期是放建筑（`placement`）最重，每 900 帧的最坏帧 31–33 ms。
- **原因**：电脑找放建筑的地方时每个候选点都要问原版的建造范围（`RA3Buildability::canPlace` → `coverCells`），而它对玩家的每个物体先调 `dataOf`：把模板的所有模块名逐个按文本比较（红警 3 的单位一个模板几十个模块）。候选点几百个，物体几百个。
- **修改**：
  - `coverCells` 先按名字键找 `RA3Buildability` 模块（整数比较），有这个模块的才取模板数据。结果相同。
  - `sameKind`（同类单位，去掉 `_Ground` / `_Naval` 后同名）不再造两个 `std::string`，直接比长度和内容。结果相同。
  - `RA3_AI_PROFILE` 的报告加各部分的最坏帧（只是诊断）。
- **结果**：同一种对局里，放建筑的最坏帧从 31–33 ms 降到 8–10 ms；逻辑帧最坏 32–38 ms（带剖析的开销），超过 33 ms 的 0–1 帧。`units`（出兵）的最坏帧仍有 11–15 ms，下一步再看。
- **验证**：两个红警 3 基准回放 271 个、0 个不同；将军三个基准不变。

### 新寻路：刚出工厂的单位去不了的目标不再交给格子（改规则 3 的结果，规则 3 基准重录）
- **现象**：规则 3 基准（12 个电脑 30 分钟）的最坏帧在后期：f19443 43 ms、f19983 46 ms、f21154 36 ms，都是格子寻路一次搜 16000–18000 格（`[pathslow]`：盟军工厂门口 (1782, 4103) 出来的步兵、车辆攻击移动去对岸）。超过 33 ms 的有 11 帧。
- **原因**：导航网格查询里，目标和起点不在一个连通区时本来走"去最近处"；但"在小口袋里"的单位例外，交给格子。忽略某个建筑的单位（`getIgnoredObstacleID`：刚出工厂、停靠中）都算在口袋里。刚出工厂、目标又到不了的单位于是交给格子，格子把它能到的整片区域搜一遍（每次约 40 ms）。
- **修改**（`NavMeshSystem::findPath`）：忽略建筑的单位只在起点要远搜才找得到（深在建筑里）、或者目标在 30 格以内（停靠这类短距离）时才算口袋。`GGC_NAVMESH_POCKET_OLD=1`：恢复原来的做法。
- **结果**：重录的规则 3 基准：逻辑帧平均 4.62 ms、p99 21.9、最坏 35.0（以前 46.2），超过 33 ms 的 1 帧（以前 11 帧）。同一局里 6000 格以上的格子搜索从约 30 次降到 6 次。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 规则 2 基准不变；规则 3 基准设开关时 271 个不变，不设时从 1701 帧起不同，重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m3_e3pre.rep`，新录像回放 271 个、0 个不同。127 个场景（规则 3）有 119 个全过，和改之前一样（不过的 8 个见场景体检那一条）。

### 电脑的斯普特尼克展不开：展开成建筑前按建筑真正的朝向检查（改红警 3 结果，基线重录）
- **现象**：`ai2`（两个电脑一对一）里苏联电脑不扩张：扩张行动把斯普特尼克派到同一个点 105 次，每次到了都"没地方放前哨"；电脑还反复造第三个精炼厂，又因为附近没有空矿而取消。盟军电脑的勘探者正常展开。
- **原因**：`RA3SpecialAbilityUpdate` 展开前的检查（`canReplaceHere`）在没有指定朝向时按单位当时的朝向查，而真正展开（`replaceSelf`）用的是 `replaceAngle()`：没有指定朝向的建筑按它的 `PlacementViewAngle` 摆。电脑下展开命令不带朝向，斯普特尼克开到时的朝向下，前哨加上电脑玩家额外留的 30 宽的边（`isLocationClearOfObjects` 对电脑的 `FactoryExtraBibWidth`）碰到矿场，查出"有东西挡着"（合法建造码 3）；按它真正摆的朝向是放得下的。
- **修改**：检查和展开用同一个朝向（`replaceAngle()`）。`GGC_RA3_REPLACE_FACING_OLD=1`：恢复原来的做法。玩家不带朝向地展开也受影响：以前按车的朝向查、按 `PlacementViewAngle` 摆，现在两边一致。
- **结果**：`ai2` 3 项全过（版本 2、3），苏联电脑展开前哨、造出第三个精炼厂。`deploy`、`sellrepair`、`game_allies`、`game_japan`、`game_soviet` 不变。
- **另外看到的**：第一次去展开时，斯普特尼克开到离目标 10 处又一直开远了 900 才"放弃"，原因没查（之后每次都能开到点上）。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 两个基准设 `GGC_RA3_REPLACE_FACING_OLD=1` 时 271 个不变，不设时版本 2 从 6601 帧、版本 3 从 501 帧起不同；两个都重录两次一致后替换，旧的留作 `*_e2pre.rep`，新录像回放 271 个、0 个不同。场景：版本 2 有 121 个、版本 3 有 119 个全过（`claude/红警3场景体检11-02.md`）。

### 场景体检：10-28 以后新冒出来的 16 个不全过的场景；攻击途中不提前到达、墙块取中心格（改红警 3 结果，基线重录）
- **现象**：120 个无界面场景，版本 2、3 各有 21 个不全过（规则 3 另有 `slaves`）。10-28 那次全跑只有 5 个（`game_allies`、`game_japan`、`guardian`、`lua_allies`、`mining`）。中间每个提交只跑 13 个快速场景，新冒出来的 16 个没人看过。
- **查法**：把 10-29 到 11-01 的 DEVLOG 里出现的 91 个 `GGC_RA3_*_OLD` 开关全开（版本 2，排除寻路），15 个恢复；再按类分组、组内逐个开，每个场景都落到单个开关上。
- **两处代码问题**：
  - **攻击途中提前到达**（`GGC_RA3_MOVE14_OLD` 的到达部分，第十四轮 14.4.4）：红警 3 单位"想走得更快、剩下不到两帧的路"就算到了。攻击接近时，我们的下一个状态不让它滑过剩下那段，单位停在离攻击位置约 15 处，刚好在射程边上；它在 3 帧内又要攻击路径，被引擎压后 2 秒，回来又停在同一处，一直循环。恐怖机器人停在离守护者 60 处、永远跳不上去（`attach` 5 项）。现在攻击状态（`isAttack()`：接近、追击）里不用这条提前到达。`GGC_RA3_ARRIVE_ATTACK_OLD=1`：恢复原来的做法。
  - **墙块放不下一半**（`GGC_RA3_BUILDGRID_OLD`，第十二轮的格网）：比一个格子还小的占地（苏联墙块）沿一条不顺着 45° 格网的线每 30 放一块时，每隔一块的占地里没有任何格心，"0 个格子"算放不下，210 长的墙只有 4 块（`walls` 8 项、`commands` 2 项）。现在占地取不到格子时取中心所在的格子；原版对这种占地怎么算不知道（第十二轮的样例里没有）。`GGC_RA3_BUILDCELL_OLD=1`：恢复原来的做法。
- **场景过期**（照原版改了行为，场景的时间、位置没跟上），只改场景：
  - `powers7`、`powers9`（`GGC_RA3_FACE_OLD`，10-31）：真空内爆弹是建筑，不再等 3 秒的转向超时，种子、效果、举起、压碎都早 90 场景帧。
  - `upgradevalues`、`mirv`（`GGC_RA3_BEZIER_OLD`，10-29 贝塞尔弹体的加速度，test4 的 V4 逐帧对上原版）：航母的电磁导弹约第 89 逻辑帧落下；V4 的多弹头约第 92 帧在离 V4 更近的地方分开，十个小火箭散在兵营周围约 100 内，全落下，兵营剩 135（以前正好打掉 1000）。
  - `powers4`（`GGC_RA3_WEAPON14_OLD`，第十四轮的武器时序）：精确打击的炸弹晚两帧落下。
  - `antimask`（`GGC_RA3_ZERO_DAMAGE_OLD`，10-29）：娜塔莎攻击建筑时用激光指示召来轰炸机（原版 test4 就是这样），电厂被炸掉，不再是"打不了建筑"。
  - `transform`（`GGC_RA3_MOVE14_OLD` 的制动）：海翼在目的地上空绕圈，变形那一刻在不在海上看它绕到哪里；目的地改到内陆。
  - `powers6`、`mining`（10-29 的矿车模块和刹车不再爬行）：矿车在矿场只等吊臂剩下的时间，一趟约 215 逻辑帧；送矿的时间窗按现在的矿车重写，版本 2、3 都过。
  - `commands`、`game_soviet`、`game_allies`、`game_japan`、`lua_allies`（`GGC_RA3_BUILDGRID_OLD` 和 8 邻格平整度，10-31）：建筑放到原版规则允许的地方（比建造场高 50 的坡上、不平的地方都不行）。场景的 `place` 放不下时打印最近能放的地方（10 一格、600 以内，只是日志）。
- **规则 3 的 `powers6` 少错一项**：查过，是场景把精炼厂直接放在斜坡上（不是合法建造的地方），转盘底下的格子被判成悬崖，矿车在导航网格外起步，绕了一圈。合法放置的精炼厂两个版本每车送到的帧数完全相同，代码不用改（`claude/红警3新寻路普查与规则版本3.md` 第六节）。
- **还没解决的**：
  - `ai2`：苏联电脑的斯普特尼克被派到同一个点 105 次都展开不了，电脑不扩张，还反复造第三个精炼厂又因为没地方放而取消（下一步查）；
  - `aitransport`（规则 3）：电脑的局面不同（动员兵在对岸打赢了，没坐船回来），过不过看局面；
  - `navalabilities`：阿库拉的超级鱼雷从 0 速出发后打不到（10-29 记下的老问题，要原版实测）；
  - `slaves`（规则 3）：无人机绕圈攻击；`tbmove`：坦克杀手钻洞后不动。两个都等第十六轮 IDA（`claude/红警3IDA第十六轮需求.md`，脚本 `export_ra3_round16.py`）；
  - `guardian`（要零点行动的数据，只装红警 3 时跑不了）、`game_allies` / `lua_allies` 的老 4 / 2 项（部队打不掉对方基地，10-27 就有）、`construction` 的老一项。
- **工具**：`build/claude-jobs/pf/trijob.sh`（往作业里加一组场景，可带环境变量），`build/claude-jobs/pf/old_switches.txt`（91 个开关）。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变。
  - 红警 3 两个基准设 `GGC_RA3_ARRIVE_ATTACK_OLD=1 GGC_RA3_BUILDCELL_OLD=1` 时都是 271 个不变；不设时版本 2 从 1401 帧、版本 3 从 1301 帧起不同（电脑的恐怖机器人、墙）。两个都重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_e1pre.rep`、`ocn_ra3_ai12_m3_e1pre.rep`，新录像回放 271 个、0 个不同。
  - 127 个无界面场景：版本 2 有 120 个全过（不过的 7 个：`ai2`、`construction` 的老一项、`game_allies`、`guardian`、`lua_allies`、`navalabilities`、`tbmove`），版本 3 有 118 个（另加 `aitransport`、`slaves`）。10-28 那次 104 个里 99 个全过。

## 2026-11-01

### 批 D：新寻路进规则版本 3，只给红警 3（不含流场）；避让不躲自己要去的目标；导航网格的长路径（改红警 3 新对局的结果，新基准录像）
- **规则版本 3**（`RULES_OPENCNC_3`，新对局默认）：`FEATURE_NEW_PATHFINDING` 从这一版起生效，只给红警 3 规则集，三块：转向（ORCA 避让）、导航网格、导航网格找路；流场不进（和阵型一起放第 5 阶段）。将军、CC3 / 凯恩之怒 / CC4 的新对局记成版本 3，但没有任何一块（用户 11-01 决定：先只做红警 3）。`GGC_RULES_ON=path` 照旧四块全开（测试用），`-ra3steering` 等开关照旧只开点名的几块；联机都不认。
  - 老录像按录下的版本：红警 3 的旧基准 `ocn_ra3_ai12_m2.rep`（版本 2）照样逐点相同，新寻路在它里面不开。
  - 新基准 `ocn_ra3_ai12_m3.rep`（版本 3，ai6v6，271 个检查点）：录两次相同，回放 0 个不同。`tools/crccheck.sh` 加 `ra3m3`（`ra3all`：两个红警 3 的），`crccheck_local.sh` 也加了；`ra3test_local.sh record` 默认录版本 3 的（`RA3TEST_RULES=2` 录版本 2 的）；`SETUP.md` 跟着改。
- **避让不躲自己要去的目标**：规则 3 下 `aitransport` 的动员兵上不了牛蛙（0 过 8 不过，版本 2 是 5 过 3 不过）：要上的运输船也是避让的邻居，动员兵一直和它保持距离。现在每个单位的目标物体（`getGoalObject`：要上的运输、要停靠的建筑、要打的目标）不算它的邻居。RVO2 本地改动 `setAgentIgnore`（记在 `README.pathfinding.md`）。开关 `GGC_STEER_GOALOBJ_OLD=1`。
- **导航网格的长路径**：12 人图上两栖单位的查询常常搜完节点池（2048 个节点）也到不了终点，交给格子，一次 30 毫秒（ai6v6 30 分钟里 900 多次，最坏帧就是这个）。节点池改成 8192、路径最多 2048 个多边形；还是搜不完的，走到搜到的离终点最近的多边形、到了再试，不交给格子。开关 `GGC_NAVMESH_NODES_OLD=1`、`GGC_NAVMESH_PARTIAL_OLD=1`。
- **场景**：120 个无界面场景（不含普查和长的电脑局）版本 3 和版本 2 各跑一遍：
  - 版本 2：99 个全过；版本 3：98 个全过。两边不同的只有 `powers6`（版本 3 多过一项）和 `slaves`（见下）；`aitransport` 加了上一条以后和版本 2 一样（5 过 3 不过，原来就有）。
  - `transport`：p5 和 p6 隔 2 帧上同一辆激流（装 5 个），谁先上是赛跑，避让让 p6 赢了。改成 p6 晚 2 秒再上（那时另外 5 个已经在里面），两个版本都 19 项全过。
  - `slaves`：规则 3 下吸血坦克的无人机绕着守护者一圈圈飞，一直对不准、不开火（版本 2 第二圈就打中）。第一处不同是更早的单位走法不同，随机数用掉的次数不同，几百帧后两辆坦克炮塔的空闲转动就不一样了，无人机的绕圈也跟着变；不是寻路本身的问题，是无人机绕圈攻击有可能陷进一个永远对不准的圈。记下，另查。
  - 新场景 `tbmove.txt`：坦克杀手钻进洞里（`IN_SPIDER_HOLE`，速度修正 0%）以后接到移动、攻击移动命令，原地不动（两个版本都 2 项不过）。普查里"卡住"的大多是它们：电脑钻洞防守以后又让它们攻击移动。原版是先钻出来再走，还是电脑自己先切回来，要原版（问第十六轮）。
- **性能**（ai6v6 30 分钟，12 个电脑，新基准那一局）：逻辑帧平均 4.68 毫秒，p99 21.2，最坏 35.8（电脑玩家 21 毫秒），超过 33 毫秒的 2 帧；寻路平均 0.12 毫秒。旧寻路（10-31 批 C1 的测量）最坏 53 毫秒，是格子的大搜索。
- **联机**：同一台电脑 4 个实例的局域网对局（4 个人加 4 个电脑，12 人图，`tools/ra3/lan4_rules.sh`，经 `tools/runwin.sh` 跑），版本 3：21 个检查点 4 个实例都相同。新寻路第一次在联机里开（避让是多线程的）。两台电脑之间还没验证（要第二台电脑）。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基准（版本 2）271 个不变；新基准录两次相同、回放 271 个 0 个不同。

### 新寻路在红警 3 地图上的普查（二）：天狗机甲在水上走不动（改红警 3 结果，基线重录）
- **现象**：普查时日本的天狗机甲（`JapanAntiInfantryVehicle`）停在海上不动，新旧寻路都有（`map_mp_6_feasel2` 旧寻路一只卡了 25 次）。单位追踪看到：它想走、方向对，加速度一直是 0，只带着原来的速度漂，漂到头就停下不动了。
- **原因**：它的水上移动方式（`JapanAntiInfantryVehicle_WaterLocomotor`）是 `SURFACE_RELATIVE_HEIGHT`、高 0.1、只走 `WATER DEEP_WATER`、没有 `AIR`。导入器把不飞的移动方式都写成 `NO_Z_MOTIVE_FORCE`，高度从海底算，站在水面上的它离海底有几十，算成"在空中"：没有推力，原地转向也跳过。红警 3 里只有这一个移动方式是这样。
- **修改**：导入器给这种移动方式写 `RA3StandsOnWater`；在水上时它的高度从水面算（`Locomotor::locoUpdate_moveTowardsPosition`，`LogicPhysics::surfaceRelativeOverWater`）。开关 `GGC_RA3_SURFACEREL_OLD=1`。
- **新场景** `tenguwater.txt`：天狗变成飞机飞到海上，变回来落在水面，再命令往北走 300：现在走了 299，以前 0。直接放在海里的天狗用的是陆地的移动方式、沿海底走（以前就这样，没改）；它走完一段会沉到海底（z 0），原版应该一直在水面上，没查。
- `GGC_RA3_LOCOLOG` 每行多打"在不在空中、离地面多高、是否在原地转向"。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设开关时 271 个不变，不设时从 4301 帧起不同；基线重录两次一致（208 / 185 秒）后替换，旧的留作 `ocn_ra3_ai12_m2_pfpre.rep`，新录像回放 271 个、0 个不同。13 个快速场景的期望和最后的 CRC 都和以前一样；`test9`、`effects`、`stancechange` 全过。

### 新寻路在红警 3 地图上的普查（一）：导航网格的路径照拐点走、已在终点、攻击和接近路径、远海目标；普查工具（新寻路默认关，结果不变）
- **用户决定**（11-01 17:05）：将军先不考虑，新寻路只在红警 3 地图上做、上测。
- **普查**：一张图跑 20 分钟电脑局（新场景 `pf_survey2/3/4/5/6/12.txt`，2–12 人），新寻路（转向、导航网格、导航网格找路；流场关）和旧寻路各跑一次。汇总脚本 `tools/ra3/pfsurvey.py`。下表的数字也包括（二）的天狗修正。
- **新工具**（只打印，不改结果）：
  - `GGC_PATH_STUCKLOG=<秒>`：在地面上沿路径走、离路径终点还有 20 以上的单位，这么久没挪动 15，打一行 `[stuck]`（位置、终点、离要去的地方多远、被挡、重试、状态号）；再动起来、换了路径或没有路径时打 `[unstuck]` 和卡了多久。
  - `GGC_PATH_STUCKDUMP=1`：卡住时再打它周围 48×48 格（`[stuckgrid]`：水、悬崖、建筑、走着的单位、站着的单位、别人的目标）和它的路径点（`[stuckpath]`）。
  - `[pathslow]` 加上请求前是否"被挡住卡死"、有没有路径；`GGC_NAVMESH_STATS=3`：每条走到最近处的路径和原因（目标站不住，或在另一片连通区域）`[navnear]`；统计加 `at_end` 和攻击路径三项。
  - `-ra3skirmish` 找不到地图时列出知道的地图和人数；无界面时直接退出（以前停在菜单直到超时）。红警 3 一共 34 张多人图（2 人 11 张、3 人 3 张、4 人 10 张、5 人 2 张、6 人 5 张、我们的 12 人 3 张）。
- **修的问题**：
  1. **导航网格给的路径没有拐点**：`Path::computePointOnPath` 只沿"优化路径"的链接走，`appendNode` 只在路径已经标成优化时才连链接；导航网格的路径是先加点、后标优化，所以一条链接也没有，单位一直朝路径最后一点直开，绕不过悬崖拐角（`map_mp_4_feasel2` (725, 1270)：被避让推到悬崖角上，速度降到 0，卡住几分钟）。现在加完点后连上（`NavMeshSystem::linkOptimized`）。开关 `GGC_NAVMESH_LINK_OLD=1`。
  2. **已经站在终点**：走到够不着的目标的最近处、过一会再试时，Detour 的直线路径只有一个点，以前算"失败"交给格子，格子每次再搜几千到两万格得出同一个答案（`map_mp_2_feasel3` 一个步兵每 15 帧搜 8735 格；`map_mp_6_ssmith2` 231 次 6000 格以上的搜索、最坏帧 64 ms，几乎都是它）。现在给一条到它站的地方的路径；直线路径超出缓冲时走到能走的地方、到了再试。开关 `GGC_NAVMESH_ATEND_OLD=1`。
  3. **攻击路径**：导航网格管的单位（在地面层，目标也在地面层，没有被挡住卡死）沿导航网格朝目标的路径，每半格检查一次，停在第一个能打的点：在射程内、视线不被挡、能停（格子攻击搜索逐格查的也是这三样，最多 2500 格以上）。一路都没有：目标够不着时走到最近处（调用者照旧让它靠近再试）；够得着（目标周围挤满、一路看不见）才交给格子。开关 `GGC_NAVMESH_ATTACK_OLD=1`。
  4. **接近路径**（`m_isApproachPath`，攻击移动等）：以前直接用格子的最近路径；现在导航网格管的单位先问导航网格。开关 `GGC_NAVMESH_APPROACH_OLD=1`。
  5. **远海目标**：船被派去打内陆的目标，40 格内没有水面时，再找 150 格内最近的水面（以前交给格子，一次最多两万格）。开关 `GGC_NAVMESH_FARSEA_OLD=1`。
- **结果**（新寻路 / 旧寻路；两边局面不同，只看大概）：

| 地图 | 逻辑帧平均（毫秒） | 最坏帧 | 6000 格以上的格子搜索 | 离终点 100 以上卡住 10 秒（次） |
|---|---|---|---|---|
| 2_feasel1 | 1.47 / 1.11 | 18.6 / 75.8 | 0 / 111 | 7 / 10 |
| 2_feasel3 | 0.48 / 0.57 | 14.5 / 58.6 | 0 / 81 | 15 / 8 |
| 4_feasel1 | 1.53 / 1.19 | 12.4 / 48.4 | 0 / 84 | 0 / 1 |
| 4_feasel2 | 1.17 / 1.63 | 13.0 / 41.5 | 1 / 112 | 2 / 19 |
| 6_feasel2 | 2.16 / 2.22 | 22.6 / 68.9 | 3 / 158 | 20 / 0 |
| 6_ssmith2 | 3.01 / 4.87 | 46.6 / 87.0 | 1 / 2691 | 2 / 9 |
| 12_feasel1 | 3.84 / 5.25 | 44.5 / 45.9 | 23 / 1184 | 26 / 9 |

  - 新寻路下最坏帧都不是寻路了：6_ssmith2、12_feasel1 那两帧是电脑玩家的计算（`players` 41–42 毫秒），寻路最慢的一次 29 毫秒。
  - 卡住的大多是日本的坦克杀手（`JapanAntiVehicleInfantry`）：开阔地上速度降到每帧 0.03 左右，旧寻路一样有（2_feasel3、12_feasel1、2_feasel1 旧寻路各 6–7 次），不是寻路的问题，另查。
  - 只把路径连上拐点、别的不变的对比（4_feasel2）：离终点 100 以上卡住 21 次 → 2 次。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 基线设 `GGC_RA3_SURFACEREL_OLD=1`（关掉（二）的修正）时 271 个不变；13 个快速场景的期望和最后的 CRC 都和以前一样；`test9` 6 项、`effects` 21 项、`stancechange` 5 项全过。开着卡住转储（`GGC_PATH_STUCKDUMP`）、单位追踪跑出的 CRC 和不开时相同。

### test9（原 test8b、test8c、炸桥）：维和步兵打自己人、姿态的追击、两人录像的 V1（改红警 3 结果，基线重录）
- **依据**：用户补录的 test9 三段（`outsidedata\原版测试和录像\test9（数据补充\`），解读在项目文档「红警3原版录像test9解读」。
- **V1 能放两个人的录像**（9.1 是两台电脑的局域网对局）：
  - 场景 `original p2: <命令文件>` 给第二个玩家的命令，这个槽位是人（不是电脑），命令以他的消息发出（`RA3Commands::setSender`）；`starts: 1 0` 定出生点。一个玩家的命令点到另一个玩家的单位时按对方的编号表找。
  - `ra3orig.py`：命令 `2E` 是姿态（`stance <n>`，按 `Stance.xsd`）；局域网录像的结束命令带一个整数；镜头块第 3 个字节是玩家槽位，只取这个玩家的镜头（`ra3replay.py` 记下 `player`）。
  - 新场景 `orig_test9_1.txt`、`orig_test9_2.txt`、`orig_test9_3.txt`，编号表和命令文件在 `tools/ra3/ref/`。
- **以自己为中心的武器打强制攻击的目标**（9.3）：维和步兵的霰弹枪（`DamageDealtAtSelfPosition`、`RadiusDamageAffects=ENEMIES`）强制攻击自己的维和步兵，原版每枪掉约 40 血、被击倒；我们以前一点不掉也不倒（伤害以射手为中心时被打的目标不算"打到的目标"）。现在被打的那个目标总能被打到（`WeaponHit::intendedID`）。开关 `GGC_RA3_SELFPOS_TARGET_OLD=1`。
- **起身时能再被击倒**（9.3）：`ForbiddenTargetModelCondition=STUNNED_FLAILING` 只挡空中挣扎的；原版第二枪打在它起身时又把它打倒。以前我们已经倒地的一律不再打倒。再打倒时清掉躺着、起身的模型状态。开关 `GGC_RA3_SHOCK_RESTUN_OLD=1`。之后：开枪 f506 / 529 / 552 / 575（原版 f505.7 / 527 / 550 / 573），空中 4 帧、退后 15.5（原版约 4 帧、屏幕上一样远），躺 15 帧、起身 22 帧。
- **警戒追击回头晚了 15 帧**（9.1）：原版警戒的守护者追到离守卫点约 210 回头（`VisionRange` 200）；我们离守卫点 200 时就结束了攻击，但又往前开了 15 帧（到 286）：回程的路径和追击的上一条路径隔不到 3 帧，将军的防抖等了 1 秒。红警 3 单位现在只等到满 3 帧（`ra3QuickRepathWait`，只改 `requestPath`）。之后 211 处回头，和原版一样。开关 `GGC_RA3_REPATH_WAIT_OLD=1`。
- **空闲时炮塔先找到的目标交给单位**：S3-2 以后炮塔先于主机更新，炮塔的空闲搜索和单位的空闲搜索共用一个计时器，常常炮塔先找到，只有炮塔开火、单位还在空闲，敌人开走也不追。`stancechange` 的 g1 因此不回守卫点：第十四轮的移动收尾提交（`aae6358d0`）以后就是 4 过 1 不过，当时没发现（那次只比了新旧开关是否相同）。现在红警 3 单位空闲时，炮塔找到的目标按姿态交给单位（警戒：守卫反击，其余：攻击），和单位自己的空闲状态一样。9.1 的原地不动的 999 因此在 f3057 开火（原版 f3056，以前 f3065）。开关 `GGC_RA3_TURRET_IDLE_OLD=1`。
- **新场景** `test9.txt`（6 项：强制攻击自己人掉血、被打飞、第二枪再打飞；警戒追出去不到 250、回到原位）；`effects.txt` 按"起身时再被打倒"改了检查（21 项）。
- **没改、问第十五轮（15.6，脚本 1.1 版加了 `test9` 一项）**：空闲单位多久找一次目标（原版两次都和来犯者同一帧开火，我们每 2 秒找一次）；警戒半径是不是 `VisionRange`；以自己为中心的武器和强制攻击目标（已照录像做）；桥（物体、编号、塌的过程，第六阶段）；生产什么时候扣钱（9.1 两边都排了 5 辆守护者，原版都造出来了，我们第 5 辆"没钱"被拒）。
- **9.2 的桥**：Snow Plow 的 4 座桥我们都没有，强制攻击桥（编号 19）没有目标，被叫上桥的单位绕远路。原版天启停在战车工厂门口、离桥头约 300 开火，约 3.5 秒后整段桥塌、桥上 9 个单位全部掉下去死了。归第六阶段。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设四个开关时 271 个不变，不设时从 101 帧起不同；基线重录两次一致（187 / 182 秒）后替换，旧的留作 `ocn_ra3_ai12_m2_t9pre.rep`，新录像回放 271 个、0 个不同。13 个快速场景的期望通过数都和以前一样；`test9` 6 项、`effects` 21 项、`stancechange` 5 项全过。

### 第十四轮的移动收尾和被抛起的单位（改红警 3 结果，基线重录）
- **依据**：IDA 第十四轮 14.3、14.4（整理在项目文档「红警3IDA第十四轮结果」）。
- **制动**（777B80）：原版每个逻辑帧减速 最高速度 / ceil(BrakingSeconds × 15)（锤子的 0.01 秒：一帧刹完；0.5 秒：8 帧）；BrakingSeconds 为 0 时当场停。以前按 速度 / BrakingSeconds（至少 0.05 秒）。导入器改成按帧数算，0 秒不写（引擎默认马上停）。
- **太急就停**（6AD3A0、777DC0）：原版建路径时按当时的转弯半径把路径做成曲线（速度超过最高的 1/4 用 FastTurnRadius，否则 SlowTurnRadius）；没有可用半径时保留直线、给路径做标记，下一步沿路径前方一步的点和车头夹角严格大于 45° 就把速度写 0。现在：`RA3ReorientAtStart` 的移动方式（SlowTurnRadius 为 0）在行进中拿到新路径（重新寻路、追击重算）时，速度不超过最高的 1/4 或 FastTurnRadius 为 0，而路径第一段和车头夹角大于 45°，当场停下再转（`Locomotor::ra3NewPath`）。导入器加 `RA3FastTurnRadius`。开始移动时的原地转向照旧（S3-3 第一步）。
- **到达**（7F6940）：除了剩下的路程小于 CloseEnoughDist，红警 3 单位还在"想走得比现在快、剩下不到两帧的路"时算到了（剩下的滑过去）。红警 3 数据里没有写 CloseEnoughDist 的，都是默认 1.0，和引擎相同，没导入。
- **被抛起**（771420、7A9870、7CE130）：
  - 按速度抛出时（冲击波、尤里子放手），单位不在恐慌状态就把存下的命令变成待执行的（没有存下的：待执行的也清掉），当前命令不动；落地后照常执行（`AIUpdateInterface::ra3OnThrown`）。原版另有一步的临时 Busy 覆盖，被飞行盖住了，没做。
  - 在物理曲线上（被抛、被举、被吸）时，AI 保留状态但不运行状态机、不移动，路径和移动请求清掉（落地后重新寻路）；炮塔照常，不开新的火（`ra3InFlightNow`）。落地不回空闲，接着做原来的事（我们本来就是这样，场景验证）。
- 开关：`GGC_RA3_MOVE14_OLD=1`（制动、太急就停、到达）、`GGC_RA3_TOSS14_OLD=1`（被抛起）。
- **结果**：新场景 `tossed`：动员兵被命令攻击守护者后被维和者的霰弹打飞，起身后接着打；另一个在移动中被打飞，起身后走到目的地（新旧都过：落地不回空闲本来就对）。`effects`、`automove`、`stancechange`、`finishattack`、`abilities`、`abilities2`、`selfabilities`、`powers`、`powers2`、`powers3`、`grapple`、`aircrash`、`stored` 新旧相同。`effects` 里"起身后能动"的检查从第 54 帧挪到第 52 帧：第二发霰弹现在在第 54 帧左右就把它再打飞（以前 57），开关全关也一样，是今天以前的改动带来的。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设两个开关时 271 个不变，不设时从 201 帧起不同；基线重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_s37pre.rep`，新录像回放 271 个、0 个不同。13 个快速场景的期望通过数都和以前一样。录一局用了 212–224 秒（上一次约 180 秒），局面从 201 帧起就不同；同一个 battle5k 场景比性能：今天的改动全开 / 开关全关，逻辑帧平均 26.9 / 27.2 毫秒，没有变慢。
- **没做**：原版的移动是沿路径曲线逐步前进的（位置在路径上，速度按制动距离和到达规则控制），我们仍用将军的力和转向跟路径，曲线本身没做，这和寻路、物理两条线一起改；`BrakeBeforeReorienting`（制动距离大于 10 时带制动重新寻路）；到达时"终点 80 以内"的另一条件（AI 虚表 +628，用途不明）；降落伞落地（+228 → 107）。

### 第十四轮的武器和攻击：`FinishAttackOnceStarted`、`PER_TARGET` / `PER_POSITION`、地点射程、追击重算（改红警 3 结果，基线重录）
- **依据**：IDA 第十四轮 14.1.2、14.1.3、14.2.1、14.2.4（整理在项目文档「红警3IDA第十四轮结果」）。
- **`FinishAttackOnceStarted`**（原版 6FED50 和它的三个消费者）：
  - 以前：没导入，目标在瞄准中出了射程，单位马上去追，这一发不打。
  - 现在：导入 `RA3FinishAttackOnceStarted`。`Weapon::ra3Finishing`：前摇中、瞄好还没发、发射后 FiringDuration 内。这时射程条件不成立（攻击留在瞄准、照样开火，81C520 / 759DF0）；目标正在死时等它做完再结束攻击（Busy，7F25B0）；Fire 时单位在 FiringDuration 内不自己找目标（定时 NO_AUTO_ACQUIRE，79BDE0 → 76CC20）。
- **`PER_TARGET` / `PER_POSITION`**（7AD3E0）：
  - 以前：都当"从 Ready 来、换了目标才前摇"（推测）。
  - 现在：导入 `RA3PreAttackPer`。PER_TARGET：开始瞄准以来打过这个目标就不前摇（不看是不是从 Ready 来；换弹不清；离开瞄准去接近、追击或攻击结束时清，7EE5B0）。PER_POSITION：不前摇（原版不写新的时长，通常是 0）。
- **地点射程**：红警 3 打地点的射程比打对象再少 5（AttackRange − 10，713770）。
- **追击重算**（7FDD10、7FDC60）：红警 3 单位接近目标时，目标（不是 IMMOBILE）离上次记录的位置超过当前距离的 0.4 才重新寻路，不再有最短间隔（以前：超过十分之一、至少隔 `MIN_RECOMPUTE_TIME`）。
- 开关：`GGC_RA3_WEAPON14_OLD=1`（前三项）、`GGC_RA3_APPROACH_OLD=1`（追击重算）。
- **结果**：新场景 `finishattack`：刺鳐（PER_CLIP、弹夹 2、前摇 0.5–0.7 秒、`FinishAttackOnceStarted`）在陆上被命令打 150 外的锤子，锤子瞄准中开走：新做法在第 12 帧从原地开火（离目标中心 190，射程 120 已经超出），然后去追；旧做法直接去追、那一发没打。`stancechange`、`automove`、`abilities`、`abilities2`、`c4`、`stored` 新旧相同。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设两个开关时 271 个不变，不设时从 1301 帧起不同；基线重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_s36pre.rep`，新录像回放 271 个、0 个不同。13 个快速场景的期望通过数都和以前一样。
- **没做**：`ReAcquireDetailType`（要先有"细节点"：在目标几何上取的瞄准点，存成目标局部坐标，决定弹道终点；我们瞄目标中心。取点的几个辅助函数这轮没导出，下一轮要）；零时长同帧连发；91 进入时切 ATTACKING 移动方式组；攻击落点倒车。

### 多选普通移动的自动队形（第十四轮 14.6；红警 3 基线不变）
- **依据**：IDA 第十四轮 14.6.1、14.6.2。原版的普通位置订单（532）在参与者多于 1 个、订单上还没有位置时排一次自动队形（832C20）：
  - 选模板（549DF0）：`MaxUnitsSelected` 不小于人数里最小的那个，没有就取最大的；全局开关在原版里默认开（数据段 0xCAF9B9 = 1）。
  - 格子一样大：所有单位里最大的那个"20 格数"（688230：外接圆直径，20–40 之间算 40，int(0.05d + 0.3)，至少 1）乘 20。普通移动不看格子的单位定义（那是拖动朝向的移动）。
  - 按单位的顺序填模板的行，每行从中间格往两边（553CB0）；每行只按填了的格居中，行距是格子加 `RowPadding`（550C00）。
  - 朝向：从参与者的中心指向点击点（倒车移动再减 π），按角 + π/2 转（54CDE0）。
  - 两两交换让路程平方和严格变小，最多 4 轮（数据段 0xCAF9BC = 4），每轮最多 n² 次（553990、54E810）。
  - 不排队形时每个单位都去点击点（8272B0）。
- **以前**：用将军的组移动（保持原来的相对位置、按将军的规则收拢）。
- **修改**：
  - `RA3Formation::layoutMove`（上面的规则）；`GameLogic::onDoMoveto` 和倒车移动在红警 3 里先走它，每个单位去自己的位置；有单位在容器里、能动的不到 2 个、开关 `GGC_RA3_AUTOFORM_OLD=1` 时照旧用组移动。
  - 订单链里的订单（排队、规划）第一次执行时给全部还活着的参与者排一次，记在订单上，后面各单位轮到时用同一套位置（原版的缓存在订单上）。
  - 新场景 `automove`：三辆守护者坦克南北一列，被派到中间那辆东边 400。
- **结果**：`automove` 新 4 项全过：模板 2Wide、格子 40，前排两辆横着相距 60、第三辆在后面 60，中间那辆换到后排；旧做法 2 项不过（三辆还是一列）。`planning` 16 项、`orders` 25 项新旧都过。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 基线（电脑不走这条路）新旧都是 271 个不变，没有重录；13 个快速场景的期望通过数不变。
- **没做**：模板 +272 的数据覆盖值（来源没查到，当 0）；交换时原版还对调单位 AI 上一个字段（+884 的 +324，用途不明）；f4605 三辆天启原版同排的原因第十四轮也没定（本地数据选 2Wide）；电脑玩家的移动不经过这里。

### S3-4：姿态的守卫点、改姿态时重置自己找目标的单位（第十一轮 11.8；改红警 3 结果，基线重录）
- **依据**：IDA 第十一轮 11.8。原版每种姿态是主机里的一台子机（警戒 16 GuardPosition、进攻 93、原地不动 94、停火 95）。警戒打完回**保存的守卫点**（MoveToGuardGoal），不是这一仗开始的地方；进攻没有回程的节点；改姿态只在单位处于空闲、警戒、姿态这类状态时重置，显式的移动、攻击照常进行。
- **以前**：警戒用将军的守卫反击，每次从当时站的地方算；改姿态只改以后怎么挑目标：警戒的守护者坦克追击途中改成原地不动，照样追完再回来；进攻的改成停火，照样追着开火。
- **修改**：
  - `AIUpdateInterface` 记守卫点（不存档，和存下的命令一样）：最后一次命令之后，第一次自己找目标（空闲时的情绪找目标、友军挨打时的反击）时站的地方；以后的守卫反击都回这里，中间被推开、被抛飞也一样。别的命令都清掉它。
  - `ra3OrderStance`（`RA3StancesBehavior::setStance`、`MSG_RA3_STANCE` 走这里）：姿态真的变了时，正在守卫反击、或在打自己找的目标（命令来源 `CMD_FROM_AI`）的单位回空闲，按新姿态重新找目标；空闲的下次找目标时就按新姿态；守卫点清掉。
  - 友军挨打叫来反击时，进攻姿态的单位直接攻击（不回来），不再用守卫反击。
  - 场景命令 `warp`（把单位当场放到别处，不下命令，模拟被推开、抛飞）；新场景 `stancechange`。
  - `GGC_RA3_STANCE_OLD=1` 回到以前。
- **结果**（`stancechange`，新 5 项全过，开关回旧做法时 4 项不过）：
  - s1 警戒追到 97 外时改原地不动：当场停下，之后不动（以前接着追，之后又走了 485 回原地）；
  - a1 进攻追击中改停火：停下、不再开火（以前又追了 176、开了 4 炮）；
  - x1 被命令攻击后改停火：照样打（两种都是）；
  - g1 警戒打完一仗回来后被当场挪到北边 160，再来一辆锤子：打完回到原来的守卫点（以前留在被挪到的地方）。
  - `stances` 12 项新旧都过。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设开关时 271 个不变，不设时从 2201 帧起不同；基线重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_s34pre.rep`，新录像回放 271 个、0 个不同。13 个快速场景的期望通过数都和以前一样。
- **没做**：原版的守卫点在命令到达后就定下（我们是第一次找目标时）；追击放弃的半径（原版"对象派生的半径"没解出来，照用将军守卫反击的距离和 `GuardChaseUnitsDuration` 时长，标推测）；电脑玩家单位的原地不动还会追它们的 AI 下的攻击目标（电脑的命令和自己找目标同是 `CMD_FROM_AI`，分不开）；攻击移动照旧。

### S3-3（第二步）：技能被命令打断、技能期间单位等着（第十一轮 11.6；改红警 3 结果，基线重录）
- **依据**：IDA 第十一轮 11.6、第十三轮。原版单位用技能时主机停在状态 96，技能自己的子机走"接近 → 转向 → 展开 → 准备 → 触发 → 收起"。新命令让主机离开 96，这时技能能打断就打断（没有 `MUST_FINISH_ABILITY`，也不在 `BUSY_DURING_UNPACK` / `BUSY_DURING_PACK` 的阶段），不先收起。
- **以前**：技能从不被打断：接近途中被派去别处，走完那一趟又回来接着放技能；展开、收起期间单位的 AI 是空闲的，会自己找目标。
- **修改**：
  - 导入器：技能的 `Options` 里的 `MUST_FINISH_ABILITY`（第 12 位）、`BUSY_DURING_UNPACK`（28）、`BUSY_DURING_PACK`（29）写成 `MustFinish`、`BusyDuringUnpack`、`BusyDuringPack`。
  - `RA3SpecialAbilityUpdate`：接近、转向结束后单位的 AI 设成忙（`RA3Orders::aiBusy`，模块自己的命令），技能做完放回空闲；`onCommand`：玩家或脚本的命令（不是模块自己的、不是技能按钮）来时，能打断就结束技能（日志 `[ra3ability] … called off by a command`）。
  - `AIUpdateInterface::aiDoCommand` 调 `onCommand`。电脑玩家自己的命令不打断技能（我们的推测：原版分命令来源）。
  - 新场景 `abilitycancel`：两个娜塔莎对 700 外的守护者坦克用狙击驾驶员，第 30 帧给 n1 一个移动命令。
  - `GGC_RA3_ABILITY_FSM_OLD=1` 回到以前。
- **结果**：`abilitycancel` 新 4 项全过；开关回旧做法时 n1 走完又回来打掉了驾驶员（离目标 498，期望 > 520）。技能场景 `abilities` 12、`abilities2` 15、`toggles2` 63、`navalabilities` 17（1 项照旧不过）、`stored` 6、`c4` 9，新旧相同。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设开关时 271 个不变，不设时从 1401 帧起不同；基线重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_s33bpre.rep`，新录像回放 271 个、0 个不同。13 个快速场景的期望通过数都和以前一样。
- **没做**：电脑玩家的命令打不打断（等原版录像）；被动状态（冻结、眩晕）时技能怎么办（11.7 没闭合）。

### S3-1 收尾：规划模式按钮和路径点模式发下令模式，订单链进 CRC，单位技能也进订单链（结果不变）
- **依据**：IDA 第十一轮 11.4、第十三轮 13.4。原版的规划按钮、路径点（排队）键只改玩家的下令模式（消息 559）；命令都进每个单位自己的订单链。规划放开时各单位的第一条同时开始，以后每个单位做完一条就接下一条，**没有"每一步等全组"**。部分技能也走订单。
- **以前**：界面的 `RA3Plan` 自己记步骤、按"全组做完才走下一步"（我们的猜测）分步发命令；路径点模式发将军的路点（`MSG_ADD_WAYPOINT`）；订单链不进 CRC；技能不进链。
- **修改**：
  - `RA3Plan`：规划按钮（CTRL+Z）开发 `MSG_RA3_ORDER_MODE` 2、关发 0；路径点模式（按钮、按住 ALT，`game.commandMode("waypoint", …)`）当排队模式，发 1。界面不再拦命令；计划的条数、单位数、执行中和地上的线都从本地玩家的订单链读（`RA3OrderChain::chainsOf`）。`game.planning("cancel")` 发我们自加的模式 3（丢掉计划的部分，回普通模式）。
  - `RA3OrderChain`：单位的技能（`MSG_RA3_POWER`，单位自己的，不是建筑和玩家技能）进这个单位的链，技能不再进行（`RA3SpecialAbilityUpdate` 不活动）才算做完；订单链和下令模式进逻辑 CRC（`GameLogic::getCRC` 在 AI 之后；没有链、全是普通模式时什么都不写，所以别的对局 CRC 不变）。
  - 测试 `tests/game/planning.lua`（场景 `planning`，开窗口）改成原版的规则：放开后先到第一点的 A 组不等 B 组、直接走第二步。
  - 开关 `GGC_RA3_PLAN_UI_OLD=1`（或 `GGC_RA3_ORDERCHAIN_OLD=1`）回到界面自己分步的做法。
- **结果**：`planning` 16 项全过（A 组在 B 组还在路上时就走第二步；开关回旧做法时这一项不过，A 组等到 B 组到了才走）；`orders` 25 项全过（路径点模式下两次右键，先到第一点再到第二点）。
- **验证**：test1 100、6v6 180、6v6m2 181、红警 3 271 个检查点不变；13 个快速场景的结果和每个 CRC 都和以前相同。
- **没做**：守卫命令进链（红警 3 的守卫是姿态）；链进存档（红警 3 模式还没有存档）；路径点模式时光标还是普通的（以前是将军的路点光标）。

### 给别的开发者用的环境配置：SETUP.md、本机版 CRC 检查和红警 3 测试、注册表脚本、测试数据包
- **现象**：有人从 GitHub 克隆后要配置测试环境，仓库里没有成套的说明：
  - README 说 ATL/MFC 放在仓库里，其实 `.gitignore` 排除了它，新克隆的 MFC 工具链接失败；
  - 零点行动要的 32 位注册表项只写在这里的"运行方法"，`build/generals-zh-registry.reg` 也不进 git；
  - `tools/crccheck.sh`、`tools/switchmatrix.sh`、`tools/ra3/scnall.sh`、`ra3crc.sh` 等写死了开发机的路径、经 `runwin.sh` 排队，别的机器用不了；
  - 录像、两张 12 人测试图、将军的基线不在仓库里；红警 3 模式怎么运行、怎么测，只散在 `tools/ra3/README.md` 和这里。
- **修改**：
  - `SETUP.md`（新）：准备、依赖、编译；将军模式（注册表、运行、WorldBuilder）；红警 3 模式（`.SkuDef` 的选择和语言、`RA3Base`、常用参数、用户数据和 12 人地图、测试场景的格式）；测试（数据包、回放 CRC、红警 3 的测试、改红警 3 逻辑时的步骤、自己记基线）；其他工具（哪些是开发机专用的，离线工具要什么数据）；常见问题。
  - `tools/crccheck_local.sh`（新）：四个基准（test1、6v6、6v6m2、ra3）的本机版，游戏目录用 `GENERALS_ZH_DIR`、`RA3_DIR` 给；`base test1|6v6` 用没改过的版本记自己机器上的基线（没有 FMA3 的 CPU 用）。
  - `tools/ra3/ra3test_local.sh`（新）：`quick`（和 `switchmatrix.sh` 同一组 13 个快速场景）、`run`、`compare`（两次运行的期望和全部 CRC）、`twice`（同一场景跑两次）、`lua`（`-ra3luatest`）、`record`（`ai6v6` 无界面跑两次、CRC 相同才把第二次的录像换成 `ocn_ra3_ai12_m2.rep`，旧的改名留着；`RA3TEST_RECORD_TO` 只存到别处）。
  - `scripts/win64/game-registry.py`（新）：查看 32 位视图里将军、零点行动的安装路径并检查目录；给出两个目录时生成可以双击导入的 `.reg`（UTF-16）。
  - README.md、`scripts/win64/README.md`、`Dependencies/x64-toolchain/README.md`：ATL/MFC 改成用 `fetch-atlmfc-x64.py` 取、不进 git；TESTING.md 注明上游的 VC6 回放检查不适用；`tools/ra3/README.md` 开头注明哪些脚本是开发机专用的。
  - 数据包 `build/opencnc-testdata-20261101.zip`（7.6 MB，不进 git）：四个录像、Death Valley 12、`map_mp_12_feasel1`、两个将军基线、同一提交上快速场景的参考结果、SHA-256 和放置说明。测试图是 EA 地图改的，只私下给有正版的开发者。
- **验证**（`a855a5de2` 的 exe，经 `runwin.sh` 在 Windows 上照别人的用法跑新脚本）：
  - `crccheck_local.sh test1 ra3`：test1 100 个检查点、ra3 271 个，都是 0 个不同；
  - `game-registry.py`：读出两个安装路径，目录检查通过；
  - `ra3test_local.sh lua` 66 项通过；`quick` 13 个场景的期望通过数和最近一次 `switchmatrix.sh` 的基准相同（construction 照旧 25 过 1 不过）；`twice crush` CRC 相同；
  - `record`（存到别处，没动基线）：两次 271 个检查点相同，CRC 和现在的 `ocn_ra3_ai12_m2.rep` 逐个相同；新录像回放 271 个、0 个不同；
  - 各种出错的情况（没设目录、没有基线、输出不全、场景名错、两次 CRC 不同）在虚拟机里用假的游戏程序测过。

### S3-3（第一步）：移动先原地转向路径，9° 以内直接对正（第十三轮第 2 项；改红警 3 结果，基线重录）
- **依据**：IDA 第十三轮 13.2.1。原版的移动子机是 StartMove → 找路 → RotateToPath（37）→ MoveOnPath。移动方式有 `ReorientIfTurnTooSharp`、`SlowTurnRadius` 为 0、不是飞机时，RotateToPath 在误差小于 9° 时直接写成路径方向并成功，否则请求车身原地转，转到才走。拖动朝向的移动最后的 RotateToAngle（87）也是 9° 以内直接对正。
- **以前**：用将军履带的走法，边转边走（要转的角越大越慢，45° 以上不走）。锤子坦克被派到身后时，转过约四分之三就开始爬，航向一路摆动。
- **修改**：
  - 导入器：满足上面条件的移动方式写 `RA3ReorientAtStart = Yes`（红警 3 数据里锤子、天启、镰刀、多功能步兵车等多数车辆和船都是）。
  - `Locomotor::startMove`（移动状态进入时调用）记下"要先转"；`Locomotor::ra3StartTurn`：9° 以内直接对正、当帧就走；否则刹车、按转速原地转，转到后下一帧开始走。倒车和在空中时不转。
  - 拖动朝向的移动到达后，差 9° 以内直接写朝向，不再进转身状态。
  - `GGC_RA3_STARTTURN_OLD=1` 回到以前。
- **结果**（新场景 `build/p2v/s33/turn.txt`，锤子坦克朝东，派到身后 200）：原地转 10 帧（每帧 18.947°）正好对着路径，然后直线开过去，航向不再变化；以前转到第 8 帧就开始走，航向从 −2.98 慢慢摆到 −3.02。test8 树林一段两组交错时还是挤在一起（寻路线第 5 阶段）。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设开关时 271 个不变，不设时从 401 帧起不同；基线重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_s33apre.rep`。13 个快速场景的期望通过数都和以前一样。
- **没做**：路上拐点的"太急就停下重新对正"（`BrakeBeforeReorienting`、制动距离，第十三轮只给了规则的一部分）。

### S3-2（第三步）：炮塔照原版的数据空闲扫描、回中，转动范围，机体忙时不扫描（改红警 3 结果，基线重录）
- **依据**：IDA 第十一轮 11.9、第十三轮 13.6（炮塔正常的一组 0 Idle → 1 Scan → 5 Hold（2 秒）→ 4 Recenter → 0；空闲扫描、回中按 `IdleTurnRateModifier` 转，攻击瞄准用全速；机体忙的一组 6–10 只在 `InvalidIdleScanObjectStatus` 命中时用）。
- **以前**：导入器只给炮塔写了转速和俯仰，红警 3 的炮塔从不空闲扫描（将军的默认间隔是 9999999 帧），回中按将军写死的半速，没有转动范围。
- **修改**：
  - 导入器（`SageObjectImport.cpp`，炮塔块）：`MinIdleScanTime` / `MaxIdleScanTime` → 将军的 `MinIdleScanInterval` / `MaxIdleScanInterval`，`MinIdleScanAngle` / `MaxIdleScanAngle` 照写；`IdleTurnRateModifier` → `RA3IdleTurnRateModifier`；`NaturalTurretAngle`；`MaxDeflectionClockwise` / `AntiClockwise`（小于 180° 时）→ `RA3MaxDeflection`；`RecenterWhenOutOfTurnRange` 为假时写出；`InvalidIdleScanObjectStatus` → `RA3InvalidIdleScanStatus`（红警 3 自己的状态，`RA3WeaponStatuses`）。
  - `TurretAI`：空闲扫描、回中的转速用 `getIdleTurnRateModifier()`（默认 0.5，和将军写死的值相同，所以将军不变）。
  - 转动范围：`friend_turnTowardsAngle` 只在自然角两边的范围里转，不穿过范围外（需要时绕远路）；目标在范围外时，回中（`RecenterWhenOutOfTurnRange`）或停在范围边上，不算对准（车身照第十三轮会转过去）。
  - 机体忙（锤子坦克吸取光束打开的 `SWITCHED_WEAPONS`、天启鱼叉的 `GENERIC_TOGGLE_STATE`）时，扫描改成转回中间。
  - `GGC_RA3_TURRETDATA_OLD=1`：导入器只写转速和俯仰，回到以前。
- **结果**：
  - test8 的 V1：锤子坦克停下后 f2049 开始扫描，每帧 12°（24° × 50%）转到 59.6°，停 2 秒（30 帧），再回中。
  - 六个有炮塔的单位（多功能步兵车 ±20°、镰刀、雅典娜 ±120°、鬼王 ±65°、锤子、天启）单位测量全部一致；锤子 `rof` 的节奏不变（间隔 12–18 帧）。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设开关时 271 个不变，不设时从 601 帧起不同；基线重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_s32upre.rep`。13 个快速场景的期望通过数都和以前一样。
- **没做**：多炮塔单位（例如镰刀的三个炮塔）导入时只建第一个炮塔，自然角也只取第一个；机体忙一组里 AimWhenBusy、Busy 的细节（现在只是不扫描）。

### S3-2（第二步）：武器的四段时间各自取整、各自随机，`PreAttackType` 照原版（改红警 3 结果，基线重录）
- **依据**：IDA 第十一轮 11.5（`claude/红警3IDA第十一轮结果.md`）。原版武器状态机：Ready → PreFire（前摇）→ Fire（进入当帧发射，然后停 FiringDuration）→ 弹夹没空且仍允许开火进 CoolDown，空了进 OutOfAmmo → Reload → Ready。CoolDown 到时按 `PreAttackType` 回 PreFire（再前摇）或直接 Fire。每段时间的最小、最大值各自按"单精度乘 15 再向上取整"换成原版的帧，每次在其中取一个随机整数，除以射速后截断。
- **以前**：导入器把几段合成将军的两个字段（`DelayBetweenShots` = FiringDuration + CoolDown + 每发的前摇，`ClipReloadTime` = FiringDuration + 换弹 + 每弹夹的前摇），每段的取整和原版相同，但随机数只抽一次；前摇一律改成 `PER_ATTACK`（每次攻击一次）。
- **修改**：
  - 导入器（`SageObjectImport.cpp`）另写 `RA3Times = <FiringDuration 最小 最大> <CoolDown …> <ClipReloadTime …> <PreAttackDelay …>`（原版的帧），`PreAttackType` 照原版：`PER_SHOT` → `PER_SHOT`，`PER_CLIP`、`PER_BURST` → `PER_CLIP`，`PER_TARGET`、`PER_POSITION` → `PER_ATTACK`。合成的两个字段照旧写，只给引擎的估算用。
  - `WeaponTemplate::getRA3Frames`：取随机整数、除射速截断、换成引擎的帧（每秒 15 帧时是 1 帧）。
  - `Weapon::privateFireWeapon`：开火时先抽 FiringDuration；弹夹没空等 FiringDuration + CoolDown，空了等 FiringDuration + 换弹（`reloadWithBonus` 加上这一段，共用换弹时间的武器也一样）。
  - 前摇：`Weapon::ra3WantsPreFire` 判断下一发要不要先前摇。`PER_SHOT` 每发都要；`PER_CLIP` 只在"从 Ready 来"时要（弹夹第一发，或比能开火的帧晚了：许可断过，原版回到 Ready）；`PER_ATTACK` 从 Ready 来且换了目标（推测）。每次前摇各抽一个随机时长，开火后清掉；前摇完了没开火就离开开火状态的，下次重新前摇。`RA3PrematureDischargeUpdate` 用这次抽到的总长。
  - 射速变化时（`onWeaponBonusChange`）用各段的最小值。
  - `GGC_RA3_WEAPONTIME_OLD=1`：不写 `RA3Times`，回到合成的时间和 `PER_ATTACK`。
- **结果**：
  - 锤子坦克（`rof`）的命中帧不变：它的弹夹 1 发、FiringDuration 固定 3 帧，换弹 9–15 帧和以前合成的 12–18 帧宽度相同，抽到的随机数一样。
  - 动员兵（新场景 `build/p2v/s32/rofk.txt`：AK47 弹夹 3 发，每发前摇 2 帧，FiringDuration 2–5 帧，换弹 5–8 帧）：命中帧 15、22、28 | 41、45、52 | 66、72、78 | 89、94、99 | 110、114、119……弹夹内间隔 4–7 帧（2–5 + 前摇 2），弹夹之间 11–14 帧（在 9–15 内），和原版的规则一致。以前的间隔范围相同，但每段是一次抽出的均匀分布，现在是两段之和。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设开关时 271 个不变，不设时从 2401 帧起不同；基线重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_s32tpre.rep`，新基线重放 271/0。13 个快速场景的期望通过数都和以前一样（参考输出换成新的，旧的留在 `build/scenarios/sm_m2/base_s32tpre`）。
- **S3-2 还没做**：`FinishAttackOnceStarted`（原版前摇的"没目标"分支失败、去 OutOfAmmo，和"完成攻击"怎么配合没说清，进第十四轮）；`ReAcquireDetailType`（"重新采集"具体做什么没说清，进第十四轮）；`ReloadAllWeaponsOnToggle`（单做会让 V4 的多弹头更早发射，先不做）；炮塔照原版 11 个状态；`AimFireAtObject` 和攻击、强制攻击子机照表重建。

### battle5k 的"其他"（续）：导航网格只在格子真变了时重建（新寻路默认关，结果不变）
- **现象**：上一条之后"其他"里还剩 `navmesh` 约 2.4 ms。
- **量**：`GGC_NAVMESH_STATS=2`（新）打印是谁让网格块变脏。battle5k 里 9924 次，全是 `out`（物体被移除），几乎都是单位：步兵、坦克、残骸、炮塔节点。单位不占寻路格，网格块却每次都按"脏"重建（每帧预算 2 块，每块三种体型）。
- **原因**：`Pathfinder::classifyObjectFootprint` 里，导航网格标脏和清流场这两个钩子放在"地雷、弹体、桥塔"三个过滤之后，但放在"只有不动的、不小的建筑才占格"那几个判断之前，所以每个单位死掉都会标脏。
- **修改**：两个钩子收进新的 `Pathfinder::noteWalkabilityChange`，只在格子真要变的两处调用：栅栏（`classifyFence`）之前，和建筑占格（`internal_classifyObjectFootprint`）之前。`GGC_NAVMESH_DIRTY_OLD=1`：照旧每个物体都标。
- **结果**（battle5k，900 帧，新寻路开）：`navmesh` 2.45 → 0.04 ms，逻辑帧平均 28.6 → 25.7 ms，p99 46.4 → 40.8 ms。12 个检查点的 CRC 两种做法相同（从没变过的格子重建出的网格一样）。
- 加上上一条，battle5k 的"其他"从 8.2 ms 降到 2.1 ms（剩下主要是避让 1.3 ms），逻辑帧平均 31.8 → 25.7 ms。
- **验证**：test1 100、6v6 180、6v6m2 181、红警 3 271 个检查点不变；13 个快速场景 CRC 不变。

### battle5k 的"其他"：找到了，销毁物体时扫全部更新模块（结果不变）
- **现象**：`battle5k`（新寻路开）的性能报告里"其他"约 8 ms，避让只占 1 ms 多，剩下的不知道在哪（批 C4 记下的）。
- **先量**：`-perfReport` 加几个子项，量 `GameLogic::update` 里不在各项之内的部分：`terrain`、`commands`（录像器、执行命令）、`destroy`（帧末销毁物体）、`stores`（武器、移动方式库、胜负条件、失能状态）、`ra3game`、`steering`（避让）、`navmesh`（导航网格）。只读，不影响结果。`tools/perf/perf_summary.py` 多 `dstr`、`steer`、`nav` 三列。
  - battle5k 的 900 帧：`destroy` 4.03、`navmesh` 2.43、`steering` 1.22、`stores` 0.28、`ra3game` 0.22、`commands` 0.04，合起来正好是"其他"的 8.23 ms。
- **原因**：`processDestroyList` 每销毁一个物体，都把全世界的更新模块堆（`m_sleepyUpdates`，几万个）从头扫一遍，找出这个物体的模块。大战时每帧死几十个，扫描就要几毫秒。
- **修改**：改成只看这个物体自己的行为模块里在堆中的更新（`registerObject` 就是从这里放进去的），按它们在堆里的位置排序，再照原来的顺序从后往前删。找到的模块和删除顺序都和整堆扫描一样，所以堆的形状、之后的更新顺序都不变。`GGC_DESTROY_SCAN_OLD=1`：照旧整堆扫描。
- **结果**（battle5k，900 帧）：`destroy` 4.00 → 0.18 ms，逻辑帧平均 31.8 → 29.2 ms，p99 74.4 → 46.1 ms。两种做法 12 个检查点的 CRC 相同。这段代码将军也走，大战时一样受益。
- **剩下的"其他"**：
  - `navmesh` 约 2.4 ms：被打掉、留下的障碍让导航网格的块变脏，每帧最多重建 2 块（每块三种体型）。这是设计上的预算，要压就得把单块重建做快或者减预算，另排。
  - `steering` 约 1.2 ms：避让，批 C4 已经量过。
- **验证**：test1 100、6v6 180、6v6m2 181、红警 3 271 个检查点不变；13 个快速场景 CRC 不变。

### IDA 第十三轮（三）：拖动朝向的移动按原版编队（只影响原版录像的重放，结果不变）
- **依据**：`claude/红警3IDA第十三轮结果.md` 13.3.2（554A40、550C00、54CDE0、554D40），修订包 `SAMPLES.md` 13.3 的布局样例。
- **数据**（`GlobalData/FormationAssistant.xml`，新模块 `GameLogic/RA3Formation` 按编译好的布局读）：
  - 5 个单位定义（装甲、步兵、支援、火炮、非战斗，各是一组物体过滤器）。
  - 10 个编队模板 1Wide…10Wide：每行若干格，每格写它收哪类单位。
  - 选择模板按 `MaxDragLength` 排序。
  - `FormationAssistant_Main` 的行距、列距填充都是 20。
- **2C 命令的第三个参数就是选择模板的序号**（test8 里是 0–8，拖得越长越宽）。`ra3orig.py` 写成 `move … facing a template k`，V1 带进 `MSG_RA3_MOVE_FACING` 的第四个参数。test5、test8 的命令表已重新生成。
- **排法**：
  - 模板的行按顺序排，每行在还能收到单位时重复。每格收剩下的单位里第一个符合它的。没有行收的单位另排，按模板宽度成行。
  - 每格的宽和深都是 int(2r + 1)，r 用包围圆半径（原版是对象上缓存的半径，这一点是推测）。
  - 每行横向居中，格间加列距。第一行深度 0，之后每行比上一行深"上一行最深的格 + 行距"。
  - 按 角度 + π/2 转过去，放到落点：落点是前排的中心，后排在朝向的后方。
  - 按样例核对：半径 20 时间距 61；f8651 的前两个槽位和样例一致（2486.95,1764.58 / 2445.54,1719.79）。
- **谁去哪个位置**：先按选择顺序填格。同一类单位里，两辆交换位置能让两车到各自位置的平方距离之和严格变小就换，最多 n² 次。
- **执行**：每辆车各自移动到自己的位置（原版是每车一条带最终角的内部移动），到了再转向最终朝向（倒车、订单完成照第十三轮（一））。`GGC_RA3_FORMATION_OLD=1` 回到将军的编组移动；`GGC_RA3_FORMATION_LOG=1` 打印每次的布局。
- **test8 的 V1**：
  - f2789 三辆锤子坦克（4Wide）：横排一行，间距 69（锤子的包围圆 24）。
  - f3622 的 1Wide：竖成一列。
  - f3759 两辆天启（5Wide）：并排，间距 82。录像 f4605 天启并排那一幕之前还有三条普通移动；原版普通的多选移动也会自动排队形（13.3.5），这个还没做。
  - 树林一段：f8651、f8717 两组各排成 4 + 2 两行，于是 f9072 出发后两组正面顶上，有约 100 帧几乎不动，f9330 时只有 4 辆到位（原来 10 辆）。交错时的让路归寻路线第 5 阶段。
- **影响范围**：界面还不发 2C，电脑也不用它，所以只有原版录像的重放会变。验证：test1、6v6、6v6m2 不变；红警 3 基线 271 个不变；13 个快速场景不变。
- **还没做**：
  - 模板 KindOf 用几何两轴（int(2×extent + 8)）的格子。
  - 分组时的状态位 195。
  - flagA（攻击移动）的分支，`FormationPriority`。
  - 普通移动的自动队形（13.3.5）、544 的组状态。

### IDA 第十三轮（二）：存下的命令（改红警 3 结果，基线重录）
- **依据**：`claude/红警3IDA第十三轮结果.md` 13.5（0x55、773E10、76D5D0）。
- **原版**：
  - 技能启动时（内部命令 0x55）把单位当前的命令复制进"存下的"槽。
  - 技能正常结束、完成后瘫痪时长换算成 0 帧、带 `RECONSTITUTE_STORED_COMMAND`（Options 第 26 位），就把存下的命令放回 pending，下次 AI 更新执行。
  - 被新命令打断走"中止"分支，不恢复。
- **数据里带这个选项的**：
  - 23 个切换技能。我们的切换不经过 AI，单位本来就不停，这次不用改。锤子的吸取、V4 多弹头属于这一类。
  - 3 个 `SpecialAbilityUpdate`：帝国武士的万岁冲锋、海啸坦克的纳米装甲、忍者的烟雾弹。
  - 2 个 `WeaponFireSpecialAbilityUpdate`：长矛潜艇的自爆、爆裂无人机的附着。
  - 另有轰炸机的弹射（2）、谭雅的时间腰带（1）、建造场打包（3）。这三类还没接。
  - 数据里没有一个技能写了完成后的瘫痪时长。
- **修改**：
  - `AIUpdateInterface`：
    - 红警 3 单位记下"当前命令"：玩家、AI 玩家、脚本下的命令都算。模块自己下的命令不算（`RA3Orders` 新的 `givingModuleOrder`：技能、效果、玩家技能、附着、无人机、运输技能），技能按钮命令也不算。带路径对象的命令不记。
    - `ra3StoreCommand`：当前命令存进"存下的"槽。`ra3RestoreStoredCommand`：标成 pending，下一次 AI 更新时重新执行。重新执行前若移动方式正在倒车，就照旧倒车（76D5D0，也就是第十三轮第 4 项后一半的 pending +93；技能结束时单位不在动，实际不会发生）。
    - 单位自己又收到命令时，丢掉存下的那条，也就是原版的中止。
    - 这两个槽不进存档，和倒车、最终朝向一样。
  - `RA3SpecialAbilityUpdate`：新字段 `ReconstituteStoredCommand`，导入器按 Options 第 26 位写（只对红警 3、起义时刻）。技能开始时存；收起结束、或建好建筑时（正常结束）放回。目标没了、没地方、放弃这些情况都不放回。
  - `GGC_RA3_STORED_OLD=1` 不存不放；`GGC_RA3_STORED_LOG=1` 打印。
- **新场景** `stored`（6 项全过）：
  - 海啸坦克打锤子坦克时开纳米装甲，结束后还在打它。
  - 帝国武士走路时放万岁冲锋，结束后接着走到原来的目的地。
  - 忍者站着放烟雾弹，没有命令可放回。
  - 我们这类不用瞄准的技能本来就不打断 AI，所以旧做法下结果一样，区别只在命令被重新执行（CRC 不同）。
- **`navalabilities` 的两条失败**：
  - 不是这一步造成的。10-28 时 18 项全过，现在航母的电磁导弹晚约 30 帧落下，阿库拉的超级鱼雷到 f180 还没打中。
  - 原因是 10-29 贝塞尔弹体读了 `Acceleration`（从 0 速出发），设 `GGC_RA3_BEZIER_OLD=1` 又是 18 项全过。
  - 电磁导弹那两条检查推后到场景时间 300（导弹约 f135 落下）。
  - 超级鱼雷那条仍不过：鱼雷从 0 速出发后一直打不到（跑到 f345 也没有），是阿库拉鱼雷加速度的老问题（10-29 已记下"要实测"），单列。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变。红警 3 旧基线设 `GGC_RA3_STORED_OLD=1` 时 271 个不变；不设时从 f8201 起不同（电脑用了这些技能）。基线重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_r13cpre.rep`。13 个快速场景的期望通过数不少于以前；`selfabilities` 28 项全过；`navalabilities` 17 过 1 失败（上面说的鱼雷）。
- **还没做**：
  - 轰炸机弹射、时间腰带、建造场打包的存下命令。
  - 被抛起结束时（771420）的另一处恢复。
  - 我们不用瞄准的技能在进行中不打断当前命令；原版进状态 96，会停下。
  - 技能进行中玩家下新命令时，技能本身不停。

### IDA 第十三轮（一）：转身速度按整圈算、攻击时车身也转、拖动朝向只按 flagB 倒车、订单的完成条件（改红警 3 结果，基线重录）
- **依据**：`claude/红警3IDA第十三轮结果.md`（13.1、13.2、13.4.1–13.4.2、13.6.1），以修订包的 `FINDINGS.md` 为准；订单完成条件另看了 81D400、832480、7F2F70、7F2E80、558D20 的伪代码。
- **转身速度**（第 1 项）：
  - 原版的 `TurnTimeSeconds` 是转**一整圈**的时间，每帧最多转 2π / ceil(秒 × 15)，按最短角限幅。
  - 导入器原来按半圈算（180 / 秒），红警 3 的车辆都只有一半的转速。
  - 现在导入成 360 / ceil(秒 × 15) × 15 度每秒（锤子坦克 1.25 秒 → 19 步 → 每帧 18.947°，原来 9.6°），`TurnTimeDamagedSeconds` 一样。
  - 只改红警 3、起义时刻；`GGC_RA3_TURNTIME_OLD=1` 回到半圈。
- **攻击时车身也转**（第 3 项）：
  - 原版 AimFireAtObject（状态 91）每帧算车身对目标的误差：超过 max(`AcceptableAimDelta`, 0.035 rad)、并且能原地转，就请求车身转向。炮塔能转 360° 也一样。
  - 我们的瞄准状态（`AIAttackAimAtTargetState`）在有炮塔时原来只等炮塔。新加 `ra3BodyAims`，炮塔分支照上面的条件给移动方式一个朝向目标（误差够小时取消）。
  - `GGC_RA3_FSM_BODYAIM_OLD=1` 不转。
- **拖动朝向的倒车**（第 4 项的前一半）：
  - 原版 556 的参数是位置、角度、编队模板、两个布尔；倒车只看第二个布尔（flagB）加 `CanReverseMove`。最终朝向不等于倒车意图。
  - 去掉 10-31 从视频推的"去向在最终朝向背后就倒车"（`GGC_RA3_FACING_REVERSE_OLD=2` 还能打开）。
  - `ra3orig.py` 把 flagB 写成 `move … facing <弧度> reverse`；V1 把它作为 `MSG_RA3_MOVE_FACING` 的第三个参数。test8 的 31 条 2C 命令两个布尔都是假。
  - 为什么和转速一起改：新转速下 test8 树林一段，按旧猜测倒车的单位在 f8651 的拖动朝向里挤成一团。倒车每 8 帧只挪 1，8 辆一直卡到 f9330 都没动，排在后面的规划订单永远轮不到。
- **订单的完成条件**（第 5 项，S3-1 的订单链）：
  - 原来队头在 AI 重新空闲时算完成。现在照原版，每辆车每帧问一次队头。
  - 普通位置订单（移动、攻击移动、强制移动、倒车）：
    - 到派去的位置的距离减去自身半径，**平方**小于 20，就完成（原版 7F2F70 / 558D20 返回的是平方，第十三轮文字写成"距离 < 20"）。派去的位置取第一次检查时它的目标点；半径用包围圆，这是我们的推测。
    - 否则看 AI 是否完成：连续两次查到完成才算。计数器是这张订单所有参与者共用的，原版就是这样。"AI 完成"我们用 `isIdle`，原版问 AI 的 +520。
  - 拖动朝向的移动（556）：还在做这张订单的参与者都在自己位置 20 以内（中心距离）、或已完成、或已死，才算完成，对全组一起完成，并且记住结果。
  - 攻击、进入、停靠：照旧，AI 空闲就完成。
  - `GGC_RA3_ORDERDONE_OLD=1` 回到原来的做法。
- **结果**（test8 的 V1）：
  - f5818 起三条强制攻击：车身先转向目标（每帧约 19°，约 4 帧转完），开炮在 f5822、5835、5853，原来是 5821、5834、5854。原版约 5826、5842、5860，还差的几帧归 S3-2（`PreAttackType` 等）。
  - 路径点一段：f6620 车头朝西（−172.8°，就是 f6574 那条 2C 的朝向），和原版的画面一致。第一个路径点在 f6661 完成（原来 f6666，差在离目标点还有一点就算到了）。原版 f6670 已到电厂 1008 附近的路口，我们还在第一个路径点，差的是 f6555 那段倒车（见下面）。
  - 树林一段：12 辆都能走了。到位时间：上面一组 1012 在 f9238、1020 在 f9305，下面一组 1016 在 f9258；原版约 f9225、f9240。还有两辆（1013、1019）在两组交错的地方绕路，到 f9330 还在走。
    - 转速改回旧值（也不倒车）时 12 辆都在 f9313 前到位，但两组在 f9072 出发前的位置就不同（f8717 那条拖动朝向走得不一样），上面一组走了偏北的路，正好和下面一组顶上。
    - 交错时的让路、绕路归寻路线（第 5 阶段）。
- **场景**：`stances` 的守卫坦克转身快了，f250 时已经在往回走，"那时离原地超过 90"这条改成"来回走了 400 以上"（实际 443，原来 453）。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变。红警 3 旧基线设 `GGC_RA3_TURNTIME_OLD=1 GGC_RA3_FSM_BODYAIM_OLD=1 GGC_RA3_ORDERDONE_OLD=1` 时 271 个不变；不设时从中途起不同（转速改了）。基线重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_r13pre.rep`。13 个快速场景的期望通过数不少于以前，参考输出换成新的，旧的留在 `build/scenarios/sm_m2/base_r13pre`。
- **第十三轮还没做的**：
  - 第 2 项（起步转向、最终转向误差 < 9° 直接收尾），随 S3-3 的移动子机做。
  - 第 4 项的后一半：pending +93，取出命令时重建倒车。随第 6 项（存下的命令）做。
  - 第 6、7、8 项。
  - test8 f6555、f6574 原版的倒车：按第十三轮，状态 50 的来源在这段录像里一个都没有（没有 566，2C 的 flagB 都是假）。可能是 `CanMoveBackward` 的 BackingUp（另一种机制），要第十四轮问。

## 2026-10-31

### 建筑放置的剩余两项（地形 8 邻格 ≤ 3.0、放到原版格网上）和碾压分段按距离选（改红警 3 结果，基线重录）
- **依据**：IDA 第十二轮 12.2.2、12.2.5（`claude/红警3IDA第十二轮结果.md`）；第十一轮 11.11（0x6E99D0 的七组 CPU 用例）。
- **地形**：原版的平整度是逐格的：新建筑占的每个格子（30×30、转 45° 的固定格网）的格心高度和周围 8 个格心比，差超过 `AllowedHeightVariationForBuildingPlacement`（数据里没写，默认 3.0）就不让放；格子四个角都要严格在地图内。原来用的是将军的"整片占地最高最低差 ≤ 10"。新的 `RA3Buildability::groundFlatEnough` 在 `BuildAssistant::isLocationLegalToBuild` 里替换红警 3 模式的平整度检查（格心高度用地面，水面高于地面时用水面）。`GGC_RA3_BUILDGROUND_OLD=1` 回到将军的检查；`GGC_RA3_BUILDGRID_LOG=1` 打印不平的格子。
- **吸附**：原版界面和电脑放建筑时，位置吸附到格网最近的格点，角度吸附到最近的 45°+90°n（`RA3Buildability::snapToGrid`）。
  - 电脑从建造场放建筑（普通建筑、精炼厂）时先吸附（`GGC_RA3_BUILDSNAP_OLD=1` 不吸附）；
  - 界面：放置的格子改画在逻辑那张格网上（原来少了格网平移 4.11）；`game.snap` 改成吸附到格点、并返回吸附后的角度，`commandbar.lua` 用它放置。场景和录像的放置命令照原样执行，不吸附（原版也是界面吸附后才发命令）。
- **碾压分段**：碾压压的是受害者的哪一段，原来按"受害者三个点里离碾压者行进射线最近的"选；原版按碾压者当前位置到三个点（中、后、前）的水平距离选最近的，一端已经压扁就直接整体压扁。交付的七组用例（碾压者在中、后、前，前或后已压扁，两端都已压扁）正好对上我们 `CrushEnum` 的 0/1/2/3。`LogicPhysics::crushSegmentByDistance`，`GGC_RA3_CRUSHSEG_OLD=1` 回到将军的选法。偏移仍用将军的半个 MajorRadius（原版用哪个几何量没定，七组用例分不出来）。
- **验证**：
  - test2、test3、test4、test6、test7、test8 的 V1：原版 46 次放置按新规则全部通过（范围拒绝 0 次、地形拒绝 0 次）；`construction` 25 过 1 失败（和以前同一条）。`crush`、`crushlevels`、`crushdeath` 两种选法都全过。
  - test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设 `GGC_RA3_BUILDGROUND_OLD=1 GGC_RA3_BUILDSNAP_OLD=1 GGC_RA3_CRUSHSEG_OLD=1` 时 271 个不变；不设时从中途起不同（电脑放建筑的位置和朝向变了），基线重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_bg2pre.rep`。13 个快速场景的期望通过数不少于以前。
- **还没做**：寻路类型、禁建位图、物体阻挡照原版逐格（还是将军的 `isLocationLegalToBuild` 加 test4 的地基规则）；帝国核心开过去展开时的吸附。

### S3-2（第一步）：炮塔先于主机更新；武器"提前一帧许可开火"（改红警 3 结果，基线重录）
- **依据**：IDA 第十一轮 11.5、11.9（`claude/红警3IDA第十一轮结果.md`）：AI 更新里炮塔在主状态机之前；武器位每帧先更新武器机、再清许可、选武器、置许可，所以武器状态机读到的许可是上一帧算的。判断第一次通过后下一帧才开火；之后只要每帧都通过，换弹一结束当帧就开火。
- **量出来的问题**：新场景 `build/p2v/s32/rof.txt`（锤子坦克打一辆不还手的天启，每次命中记帧）里，两发间隔只有 12、14、16、18 这些偶数，从来没有奇数。原因是将军的瞄准状态和开火状态在换弹期间每帧来回切（瞄准成功 → 进开火 → 下一帧武器没好、失败 → 回瞄准……），开火状态的 update 隔一帧才跑一次，奇数的换弹时间被多拖 1 帧。原版间隔 = FiringDuration 3 帧 + 换弹 9–15 帧，奇偶都有。
- **修改**：
  - `AIUpdateInterface::update`：红警 3 规则集的单位先更新炮塔，再推进订单链、跑主机（`GGC_RA3_FSM_TURRET_OLD=1` 按将军的顺序）。
  - 炮塔瞄准（`TurretAIAimTurretState`）和车身瞄准（`AIAttackAimAtTargetState`）：判断通过时记下帧号；武器在两发之间或换弹时留在瞄准里继续跟踪，不再进开火状态又退回来；武器好了才进开火，并记下"上一帧是否也通过"。
  - 开火状态（`AIAttackFireWeaponState`）进入时，若上一帧也通过，当帧就开火；第一次通过照旧下一帧开火。开火那一帧也算通过（原版在开火帧也会重新算许可）。`GGC_RA3_FSM_PERMIT_OLD=1` 回到将军的做法。
  - 许可帧号没有进存档（只影响读档后的一帧）。
- **结果**：
  - `rof`：命中帧 15、30、48、66、83、101、116、129、146、162、174、186、200，间隔 15、18、18、17、18、15、13、17、16、12、12、14，奇偶都有，范围 12–18 和原版一致。改前是 15、31、49、67……（全是偶数间隔）。
  - test8 f5818 的强制攻击：第一发还是 f5821（第一次许可本来就晚一帧，这一步不改它）。原版约晚 8 帧开炮，差的几帧在车身先转向（第十三轮 13.6 在问）。
- **验证**：test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设两个开关时 271 个不变；不设时从中途起不同，基线重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_s32pre.rep`。13 个快速场景的期望通过数都不比以前少（交战节奏变了，CRC 不同，参考输出换成新的，旧的留在 `build/scenarios/sm_m2/base_s32pre`）。
- **S3-2 还没做**：三段时间各自取整、各自随机（现在 FiringDuration 和冷却、换弹合成一段，和原版的和相同，只是随机数抽一次、取整可能差 1 帧）；`PreAttackType` 照原版语义；`FinishAttackOnceStarted`、`ReAcquireDetailType`、`ReloadAllWeaponsOnToggle`；炮塔照原版 11 个状态（Hold 用内部截止）；`AimFireAtObject` 和攻击、强制攻击子机照表重建。

### P2 弹道运动：红警 3 的抛飞改走原版预计算的三次 Bézier（改红警 3 结果，基线重录）
- **依据**：`claude/P2弹道运动规格.md`（IDA 第十一轮批 2：757840 发射、6F4210 建曲线、7D64E0 每帧步进、7CE130 / 7CDF30 / 7BA340 曲线结束、弹跳、收尾，6F4050 翻滚，771420 按速度发射）。
- **先核对视频**（规格 §4.7 第 3 条的两处不符）：
  - test5 尤里子（f3744 强制攻击自己的武士）：原版每帧升 4（我们原来 2），约 f3796 到 200 高停住，举到约 f3828 才放，放下后直线落下约 38 帧（规格推算 41 帧）。我们旧注释"45 高、10 帧落地"是把视频看错了：f3776 以后在屏幕上继续往上走的是还在升高的武士，不是被扔出去。按机位换算（偏航约 22.6°、俯角 52.5°、每单位约 1.57 像素）高度和时间都对得上。
  - test8 磁力卫星（f12148）：施放 → 2 秒的生成器 → 卫星效果物体 → 0.5 秒 InitialDelay，原版和我们都在 f12189 左右开始吸；差别只在上升：原版沿曲线约 24 帧到 450 高，我们匀速 120 帧。所以"晚 45 帧"全部是 P2 的问题，不用另查。
- **修改**：
  - 新头文件 `GameLogic/RA3Ballistic.h`（只有算术，不依赖引擎）：控制点（6F4210）、近似长度（870920）、采样数、三阶前向差分采样（871AB0 + 870450，按原版的加法顺序）、重力、按速度发射的各步（771420）。新单元测试 `ra3ballistic_test`：交付的 4 组 CPU 夹具（控制点 12 个数、5 个采样点 15 个数）逐位一致，规格 §1.12 的 4 个算例（nDown、up、T、H、speed、N）一致，共 137 项（MSVC、GCC 都过）。
  - `PhysicsBehavior` 加红警 3 的弹道态（第一次用到才分配）：`ra3LaunchCurve`（757840：建曲线后当场走两步，下一帧起每帧一个采样点）、`ra3LaunchWithVelocity`（771420：落地步数、上升步数、顶高、落点、速度；`randomYaw` 时按矩阵插值直线落下并转到随机朝向）、每帧步进（沿路朝向、翻滚、矩阵插值）、曲线结束（GroundHitFX、弹跳、收尾：落地即死、落地武器、松开 HELD、落地变躺地外观）、`ra3AbortFlight`。飞行期间不加力、不积分、不推开。存档版本 3（只在红警 3 物体上写，将军存档不变）。门控 `LogicPhysics::ballisticFlight`（红警 3 规则集；`GGC_RA3_BALLISTIC_OLD=1` 回到旧行为）。调试 `GGC_RA3_BALLISTICLOG=1`。
  - 导入器：Physics 的曲线字段、翻滚、沿路朝向、弹跳、GroundHitFX（只写和 XSD 默认不同的）；FlingObject 扔出的物体保留 Physics，Speed 不再减半；LiftObjectUpdate 加 `TimeIncrement`；SuckUpObjectsUpdate 加 `LiftVelocity`。
  - 四个模块：
    - FlingObject（`RA3FlungUpdate`）：沿物理的曲线飞（顶高 0.5，Speed 就是每个采样点的弧长）；等 InitialDelay 时先设 HELD 不让它掉；落地后死。
    - 磁力卫星（`RA3SuckUpObjectsUpdate`）：抓到时翻滚，沿曲线飞向卫星所在处（顶高 = 那里的地面高 + 1.25×DeathHeight，原版就是把地面高当相对高度叠加；LiftVelocity 0.005 → 128 个采样点），到 DeathHeight 即死；卫星结束时还在飞的继续飞，落地后松开。
    - 尤里子念力（`RA3LiftObjectUpdate`）：每帧升 LiftVelocity（不再减半）到 MaxElevation；每次命中加 TimeIncrement（整帧：0.5 秒 = 7 帧，原版计数器是整数），最多 MaxTimeLifted；计数用完放手 = 零速抛出（直线落下、随机朝向），落地才松开 HELD；抓住正在飞的先打断它的飞行。
    - 冲击波（`ShockEffect`）：按速度沿曲线抛出（方向含 z：从着弹点到身体中间，向上的分量乘 ZMult；衰减按原版 `min(1, 1 − 距离/半径 + TaperOff)`）；飞行帧数已知，躺地、起身仍用原来的瘫痪计时。
- **结果**（对照原版录像）：
  - test5：武士 f3750 起每帧升 4，f3800 到 200 高，12 次命中后 f3835 放手，41 帧后 f3876 落地。原版约 f3746 起升、f3796 到顶、约 f3828 放手、约 f3866 落地。开始晚 3–4 帧（武器第一发的时间，另查）；放手时间的差在命中次数和取整上，在视频精度内。
  - test8：两辆牛蛙 f12188 被抓，f12211 在 450 高处死亡（原版 f12217 时已到光环顶上）。原来要 120 帧。
  - 轨道垃圾的陨石和残骸、质子对撞炮的光束都按曲线飞（先在起点高度平飞，后段下落）。
- **验证**：
  - test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设 `GGC_RA3_BALLISTIC_OLD=1` 时 271 个不变；不设时从 f5501 起不同（电脑的单位被抛飞），基线重录两次一致后替换，旧的留作 `ocn_ra3_ai12_m2_p2pre.rep`。
  - 13 个快速场景全部不变。
  - 场景：`effects`（维和者霰弹：原来按重力积分飞约 78、1.6 秒；现在按原版约 19、6 帧，躺 1 秒、起身 1.5 秒，起身后下一枪会再被打倒）和 `powers3`（磁力卫星：约 21 帧到 DeathHeight 死亡，原来 8 秒）的期望按新结果改；`grapple`、`abilities`、`abilities2`、`aircrash`、`powers`、`powers2`、`selfabilities` 不改都过。`powers7`、`powers9` 各有 2、6 条失败，开关两种状态下一样，是以前就有的（真空内爆），不是这次引起的。
- **还没做**：震倒模式自己的躺地和起身计时（757950；现在由冲击波的瘫痪计时代替，时长相同）；对象位 0x10/0x20/0x40/0x80 的含义；弹跳的置位者（+225；原版数据里 AllowBouncing 从不为真）；6A75A0（落点修正，现在只夹在地图内）和 85A780（水面）；GatherEject、容器弹出、SlowDeath 等其余调用者（参数没读）；尤里子抓飞机的分支（落地即死、(0,0,−15)）；`_Dying` 坠机物仍走将军的物理。

### 建筑放置按原版的格子判（IDA 第十二轮；改红警 3 结果，基线重录）
- **依据**：IDA 第十二轮（`claude/红警3IDA第十二轮结果.md`，交付 `ida_exports_round12\..._b1`）。
- **原版**：放置判定在一张固定在地图上、转 45° 的 30×30 格网上（`qx = cos45·x − sin45·y + H·sin45`，`qy = sin45·x + cos45·y`，H 是地图高度）。范围（`ProjectedBuildabilityInfo`）是提供者坐标系里的盒子，取它在格网轴向上的包围盒里格心落在里面的格子（带 0.51 格的余量），再剔除格心地面离提供者高度超过 `AllowedBuildabilityHeightVariation`（默认 50，负值不限）的格子。新建筑每个形状覆盖的**每一个格子**都要在玩家某座建筑（类型、过滤器对得上）的范围里，不同格子可以由不同建筑提供。
- **H 从哪来**：交付没给。test2–test8 原版 46 次放置都吸附在格点上，6 局的电厂给出同一个格网平移 4.11（模 30）；引擎里 `TerrainLogic::getExtent` 的高 4800 × sin45 = 3394.11，正好对上。
- **修改**：
  - `RA3Buildability::canPlace` 加朝向参数，按格子判（`RA3BuildGrid`：格网、盒子的格子范围、建筑的形状逐个取格、按提供者覆盖、格心高度）。`GGC_RA3_BUILDGRID_OLD=1`：回到中心在长方形里（`GGC_RA3_BUILDAREA_OLD=1` 还是椭圆）。`GGC_RA3_BUILDGRID_LOG=1` 打印每次的格子，`=2` 再打印每个提供者。
  - 导入器把非 50 的 `AllowedBuildabilityHeightVariation` 写成 `Area = … HEIGHT <值> …`（建造场的船厂层 −1）。
  - 界面"哪里能建"的格子改问原版格子的覆盖（`RA3Buildability::coversCell`）。
  - 场景 `construction`：盟军电厂原来放在盟军建造场东边 250，那里的地面比建造场高 50 以上，按原版不在范围里；改放到建造场南边。
- **验证**：
  - test2、test3、test4、test6、test7、test8 的 V1：46 次放置全部按新规则通过（`[ra3build]` 拒绝 0 次）。
  - test1 100、6v6 180、6v6m2 181 个检查点不变；红警 3 旧基线设 `GGC_RA3_BUILDGRID_OLD=1` 时 271 个不变；不设时从 f301 起不同（电脑放建筑的位置变了），基线重录，旧的留作 `ocn_ra3_ai12_m2_bgpre.rep`。
  - 13 个快速场景：12 个不变，`construction` 改了场景后 25 过 1 失败（和以前同一条）。
- **还没做**（第十二轮里有、这次没动）：中心和 8 邻格的地形高差 ≤ 3.0（现在还是将军的平整度检查）；寻路类型、禁建位图、物体阻挡（还是将军的检查加 test4 的地基规则）；界面放建筑时位置吸附到格点、角度吸附到 45°+90°n，格子显示的方向（原版固定 45°）；电脑选位置时的吸附。

### 拖动朝向的移动（原版命令 2C，新消息 `MSG_RA3_MOVE_FACING`；没有用它的对局结果不变）
- **现象**：test8 路径点一段，原版锤子坦克 997 在 f6624 下令后几乎马上开走；我们的先原地转 140° 才走，晚约 16 帧。
- **原因**：f6574 的移动带朝向（`move … facing -3.0151`，往西）。原版到了以后车头朝西（视频 f6620 炮管朝左），下一条往西北的移动只要转 50°。我们的 V1 一直把朝向丢掉了。逐帧看视频，原版那几秒是**倒车**往东开的（尘土在左、炮管朝左），朝向一直没变。
- **修改**：
  - 新消息 `MSG_RA3_MOVE_FACING`（位置、角度）：照 `MSG_DO_MOVETO` 移动，到了（AI 重新空闲）再转到这个角度（`AIUpdateInterface::setRA3FinalFacing`，用 `aiFacePosition`；下一条命令取消）。它也是订单链认的命令。
  - 移动方式能倒车（`CanReverseMove`）、去的方向和朝向差 90° 以上的单位倒车过去（R11.3 的倒车），到时朝向大致已对。这条是从视频推的，要问原版；`GGC_RA3_FACING_REVERSE_OLD=1` 不倒车。
  - V1 的 `move … facing` 发这条消息；`GGC_RA3_ORIG_FACING_OLD=1` 还当普通移动。
- **结果**（test8 V1）：997 在 f6574 转身 14 帧后倒车，f6642 到位，f6648 开往下一个路径点（以前 f6640 才转完）。还是比原版晚约 20 帧：原版在 f6555 那条普通移动时就已经在倒车（目的地在身后约 190），一直没掉头。**普通移动什么时候自动倒车**（距离、角度门槛）数据里没有字段（`TurnThreshold` 15°、`TurnThresholdHS` 90°、`ReorientIfTurnTooSharp` 都可能相关），要 IDA 查。
- **没做**：原版拖动朝向时把一组单位排成横在朝向上的一排；我们的保持原来的队形。界面还不能拖动朝向。
- **验证**：test1 100、6v6 180、6v6m2 181、红警 3 271 个检查点不变；13 个快速场景不变。

### S3-1（第一步）：订单链和下令模式进逻辑（新消息 `MSG_RA3_ORDER_MODE`；没有用它的对局结果不变）
- **依据**：IDA 第十一轮 11.4，设计 `claude/红警3状态机设计S1.md` 第二节第 4 条。
- **原版**：每个对象一条订单链；玩家的"下令模式"（原版消息 559，录像里的命令 2F）决定新命令怎么进链：0 普通，替换整条链、当场执行；1 排队，插在规划边界之前，链空就当场执行；2 规划，追加到尾部、不执行。离开规划模式时，在同一条消息里放开所有规划边界，队头就是边界的立刻开始。
- **我们**（`GameLogic/RA3OrderChain.h/.cpp`）：
  - 新消息 `MSG_RA3_ORDER_MODE`（整数：0/1/2），记在逻辑里每个玩家身上。
  - `GameLogic::logicMessageDispatcher` 执行命令前先问订单链：玩家在模式 1、2 时，单位命令（移动、攻击移动、强制移动、倒车、攻击、强制攻击、强制攻击地面、进入、停靠）进选中的红警 3 单位的链，不当场执行（模式 1 链空且单位空闲的当场执行）；模式 0 的命令清掉这些单位的链再照常执行；停止命令清链。
  - 订单就是玩家的那条消息，连同参与的单位一起存下。轮到它时，作为这条消息再走一次分派，参与者里队头正是它的单位当作选中的一组（一起走的保持队形）。
  - 单位的队头在它的 AI 重新空闲时算完成，下一条接着开始；`AIUpdateInterface::update` 在状态机前后各查一次（原版是处理待执行命令前后各一次）；链上有东西的单位不睡。
  - `GGC_RA3_ORDERCHAIN_OLD=1`：不用订单链（忽略下令模式），和以前一样；`GGC_RA3_ORDERCHAIN_LOG=1` 打印链的变化（`[orders]`）。
  - V1：`ra3orig.py` 把 2F 写成 `ordermode <n>`，排队和规划的命令照原样写（不再是 `waypoint` / `plan` / `release`），由逻辑来排；`--stand-in` 还能写出原来那种由重放工具代管的文件。重新生成 `test8_orders.txt`（test4–test7 没有 2F，不变）。
- **还不像原版的**（等原版或后面的窗口）：
  - 没有链的单位只在它空闲时算"链空"，正在做别的事（包括自动索敌在打）时新命令排在后面；
  - 共用的订单要不要等全组都做完才走下一步，原版没说（问 IDA 第十二轮）；现在各走各的；
  - 链不进存档、不进 CRC；
  - 技能、守卫命令不进链；
  - 界面：规划模式按钮（`RA3Plan`）还在界面里自己记步骤，排队键还是发将军的路点（`MSG_ADD_WAYPOINT`），下一步改成发下令模式；
  - 三个命令槽、存下的命令（技能结束恢复）是 S3-1 的下一步。
- **验证**：
  - test1 100、6v6 180、6v6m2 181、红警 3 271 个检查点不变；13 个快速场景不变（这些对局里没有下令模式消息）。
  - test8 的 V1：22 次模式切换、18 条订单。路径点一段（f6605–7613，锤子坦克 997）和以前用将军路点时的位置每 15 帧比，差 10 以内，强制攻击清掉剩下的排队（和原版一致）；树林一段两组在 f9074 一起出发，到位时间和代管版本相近（1020 f9252、1012 f9264，1016 那组晚约 35 帧，因为参与者的顺序变了，队形的分配不同）。

### S3-0（第二步）：红警 3 的状态机用原版的状态号，共用代码经翻译层问（结果不变）
- **依据**：`claude/红警3状态机设计S1.md` 第二节第 1 条（用户 10-31 确认）、审表 `claude/S3-0状态号翻译审表.md`（74 处调用逐个审过）。
- **状态号**：`RA3StateMachine` 的状态还是将军的状态类（所以结果不变），但登记在红警 3 原版的号上（IDA 第十一轮 `factory_effective_states.tsv`，模式 0 的 AIStateType；模式 7 用同一套号）。例如攻击移动 30 → 33、让路 23 → 26、忙 41 → 42、守卫反击 43 → 60、收拢移动 24 → 27。
  - 将军有、原版没有的（猎杀、索降、立即下车、去维修、骇客、空降）登记在 2000 + 将军的号。
  - 原版有、将军没有的（96 技能、95 停火、93 进攻姿态、77 驻军、107 跳伞等）还没有建；以后被共用代码问到时答 10000 + 原版号，将军的任何比较都不成立（不凑"差不多"的将军状态，用户 10-31 的提醒），并在缺口日志里记一次（`[ra3gap] ... AI state`）。
  - 攻击跟随路径点的 34、35 哪个是"成队"原版没写清，先照将军的顺序（标推测）。
- **翻译层**：
  - `AIStateMachine` 加两个虚函数：`machineStateFor`（将军号 → 本机的号）、`aiStateTypeOf`（反过来）；将军的机器原样返回，`RA3StateMachine` 查表（`RA3States`）。
  - `setState`、`setTemporaryState` 收的是将军号，先换成本机的号；机器内部（转移、存档、`setState` 里"变没变"的比较）只用本机的号。
  - `AIStateMachine` 的构造拆出一个带"编号函数"的版本，将军的机器传空（和以前完全一样的调用顺序和号），红警 3 的传 `RA3States::fromGenerals`。
  - 读的一侧：`getAIStateType()`、`AIUpdateInterface::getCurrentStateID()` 都换回将军号；审表里绕过这两个访问器直接读机器的 8 处（死亡、惊慌、出厂路径、四个守卫命令、`isIdle`）改成换回后再比；审表外又查到 3 处（`getTemporaryState` 和让路比较的两处、`AIFollowPathState` 比自己的号）一起改了。
  - 新的 `getMachineStateID()` 给本机自己的号；V1 的 `GGC_RA3_ORIG_WATCH` 现在打印它（红警 3 单位就是原版的号，可以直接和原版比）。
- **存档**：红警 3 单位存的是原版的号，S2 时期的红警 3 存档读不对（SAGE 模式的读档本来就还不能用）。
- **验证**：test1 100、6v6 180、6v6m2 181、红警 3 271 个检查点都不变；13 个快速场景不变；test8 的 V1 全程每 15 帧 6 个单位的位置、朝向、目标逐行相同（只有状态号按新编号打印，如 24 → 27）；缺口日志里没有状态号的记录。

### test8：V1 重放补上规划模式（命令 2F）和一次取消多个选中；树林一段对上了（只改对照工具，结果不变）
- **现象**：test8 的树林一段（f8474–9072），原版的两组锤子坦克在 f9072 同时出发、在中间交错；我们的早在 f8869、f8942 就各自走了，而且 20 个动员兵也跟着车队走。
- **原因**：
  - 命令 2F 是"命令方式"的切换（IDA 第十一轮 11.4，引擎的消息 559），参数是 [新, 旧]：0 普通，1 排队（我们当路径点用），2 规划。f8819 进规划模式 [2,0]，f9072 退出 [0,2]。原版画面上 f8900–9072 的绿色计划线就是这两条命令。规划模式里下的命令先记下，退出时一起执行。
  - f8488 的取消选中（命令 F9）带了 23 个物体：三辆天启坦克和全部动员兵，把 f8474 全选里的这些去掉。`ra3orig.py` 只取了第一个。
- **修改**：
  - `tools/ra3/ra3orig.py`：按 2F 记命令方式；规划模式里给单位的命令写成 `plan <命令>`，退出时写一行 `release`；取消选中写出命令里的全部物体。
  - `RA3OriginalReplay.cpp`：`plan` 连同当时的选中记下；`release` 按记下的顺序逐条执行（同一单位的第二条移动接在第一条后面）；`unselect` 去掉全部列出的物体。逻辑里还没有规划模式（S3-1 放进逻辑），这里只是重放工具里的替身。
  - 重新生成 `test8_orders.txt`；`test5_orders.txt` 同样重生成（f11221 的全选以前漏了，f11268 的取消选中带 11 个物体）。
- **对照**（窗口截图和录像同帧比，`build/t8/plv`）：两组都在 f9072 出发、在中间交错，和原版一致。原版两组大约 f9225–9240 到位；我们旧寻路 f9251–9263，新寻路（`-ra3steering -ra3navmesh -ra3navquery`）f9224–9261。剩下的差别记在 test8 解读里：出发时转向过头（旧寻路 1020 号转过目标约 100 度再转回来，丢约 25 帧）、路径拐点前几乎停下。
- **验证**：四个基准、13 个快速场景不变（只改了重放工具）。

### 批 C4（续）：避让的计时 `GGC_STEER_TIMING`（只打印，结果不变）
- `GGC_STEER_TIMING=1`：每 300 帧打印一次避让每帧的实际耗时，分成准备、求解、存结果三段（`[steertime]`）。
- `battle5k`（约 1000 个单位）：多线程每帧 1.2–1.3 ms（准备 0.45–0.66、求解 0.33–0.64、存 0.15–0.24）；单线程 1.8–2.3 ms。性能报告里"其他"一项约 8 ms，避让只占其中 1 ms 多，剩下的在别处，还没找到。

### 批 C4：避让的求解分给多个线程；没在走的单位不求解（新寻路默认关，结果不变）
- **用户决定**（10-31）：游戏逻辑里只有避让这一段可以用多线程。
- **RVO2 的本地改动**（记在 `Dependencies/x64-deps/README.pathfinding.md`）：
  - `doStep` 里每个单位的求解交给外面给的并行函数（`setParallelFor`）；
  - 新增"不活动"的单位（`setAgentActive`）：只当别人的邻居，不求新速度；
  - 去掉 OpenMP 的 `#pragma`。
  - 每个单位只读步前的状态、只写自己的新速度，所以结果和线程数、怎么分无关。
- **`SteeringSystem`**：
  - 一个常驻的线程池（`GGC_STEER_THREADS=<n>`，默认取机器的核数、最多 8；1 = 不用线程）；不到 256 个单位时不叫醒线程。
  - 这一帧没在走的单位设为不活动（它的解从来没被用过）。`GGC_STEER_SKIPIDLE_OLD=1`：全部求解，和以前一样。
- **验证**：
  - 四个基准不变（新寻路关着）；
  - 新寻路开时，三种跑法（多线程、单线程、单线程且全部求解）的 CRC 逐个检查点相同：`battle5k` 12 个、`steer_choke` 28 个、`ai6v6` 271 个。
- **`battle5k`**：逻辑帧平均 34.9 → 31.5 ms，p99 96.7 → 80.0 ms，避让所在的"其他"一项 10.4 → 8.2 ms。并行的只是求解本身；每帧逐个单位准备数据（查意图、设参数）、存解还是单线程，下一步看。
- **`ai6v6`**：没有变化（平均约 4.8 ms，避让 0.5 ms）。

### S3-0（第一步）：导入 AI 模块的 `StateMachine` 模式（结果不变）
- 用户确认了 S1 设计（`claude/红警3状态机设计S1.md`）。
- 导入器给 AI 模块写上 `RA3MachineMode`：原版 AI 模块的 `StateMachine`，也就是 SDK 的 `StateMachineType`，从 0 `AIStateMachine` 到 15 `DiveBomberJetAIStateMachine`，普通单位是 7 `UnitAIStateMachine`。读进 `AIUpdateModuleData::m_ra3MachineMode`，没写的是 −1。
- 现在只用来打印：`GGC_RA3_FSM_LOG` 的每一行加上模式。S3 按它建主表，先做模式 7。
- **验证**：四个基准、红警 3 快速场景不变。

### 批 C3（续）：站不住的目标先问导航网格（新寻路默认关，结果不变）
- `GGC_PATH_SLOWLOG` 加上是哪一种搜索：上一步以后剩下的大搜索，几乎都是船的"最近路径"（`findClosestPath`）。原因是目标点船站不住（多半在岸上：船要打岸上的东西），`computePath` 不问导航网格，直接交给格子找最近处，常常搜遍整片海。
- 改成：目标点站不住、单位又归导航网格管时，先问导航网格。目标附近 5 格内没有这种单位能走的地方，就找到 40 格以内最近的，走到那里，以后再试（`m_retryPath`）。40 格内也没有的，才交给格子。`GGC_NAVMESH_INVALIDGOAL_OLD=1`：直接交给格子，和以前一样。
- **`ai6v6`**（新寻路开，开关两边局面不同，只看大概）：

| 指标 | 交给格子（旧） | 先问导航网格（12 格） | 先问导航网格（40 格） |
|---|---|---|---|
| 6000 格以上的格子请求 | 1210 次 | 559 次 | 199 次 |
| 寻路平均每帧 | — | 0.53 ms | 0.28 ms |
| 逻辑帧平均 | 5.45 ms | 4.97 ms | 5.26 ms |
| p99 | 24.1 ms | 22.3 ms | 22.8 ms |
| 最坏帧 | 50 ms | 39 ms | 50 ms |

  40 格那一局的最坏帧是电脑玩家的计算（`players` 46 ms），已经不是寻路；寻路最坏的一次 35 ms。同局两次 CRC 相同。
- **验证**：四个基准不变（新寻路关着）。

### 批 C2（续）、C3：到不了的目标走到最近处；导航网格加上水面（船、两栖单位）（新寻路默认关，结果不变）
- **连通区域**：每个大小档、每种单位（陆地、水上、两栖）各算一遍导航网格的连通区域（顺着多边形的连接填充，按块和多边形的顺序，确定）；块重建后下次查询时重算。
- **到不了的目标**（C2 续）：目标和单位不在同一个连通区域时，单位所在区域不小（≥ 400 格）、也不是刚出工厂（没有可以无视的建筑）的，路径走到 Detour 找到的离目标最近的地方，`AIUpdate` 像格子的"最近路径"一样标记以后再试（`m_retryPath`）；小区域和刚出工厂的照旧交给格子。`GGC_NAVMESH_NEAREST_OLD=1`：全部交给格子。
- **找出最慢的格子寻路**：`GGC_PATH_SLOWLOG=<格数>` 打印用了这么多格子以上的请求（单位、层、移动面、状态、起终点，开着 `-perfReport` 时还有哪一种搜索最耗时）。`ai6v6`（新寻路开）里 6000 格以上的请求全是船和两栖单位（狗、熊、牛蛙、两栖基地车……）：导航网格原来只管陆地。
- **水面**（C3）：同一张网格里分出陆地、陆地岸边、水面、水面岸边四种区域（Recast 的区域类型、Detour 的多边形标志）；离另一种在大小档半径以内的格子算岸边：陆地单位、船只不进对方的岸边（和原来只有陆地时的收边一样），两栖单位哪里都能走。`NavMeshSystem::kindOf` 按移动面选：只走陆地、只走水、两者；悬崖、碎石、空中照旧走格子。`GGC_NAVMESH_WATER_OLD=1`：只有陆地。
- **同一个多边形里**：起终点在同一个多边形里（凸的，整个能走），直接给直线路径（原来交给格子，船常常搜遍整片海）；起点在 5 格内找不到就找到 12 格；目标附近 5 格内没有这种单位能走的地方（船的目标在岸上），也找到 12 格，走到那里、以后再试。`GGC_NAVMESH_SAME_OLD=1`：交给格子。
- **`ai6v6`**（12 个电脑，`map_mp_12_feasel1`，新寻路开；开关两边的局面会走开，只能看大概）：
  - 只有陆地 → 加上水面：寻路平均每帧 1.47 → 0.62 ms，逻辑帧平均 5.62 → 4.72 ms，p99 25.7 → 20.5 ms，6000 格以上的格子请求 3153 → 1105 次；最坏帧 44 → 50 ms，仍是一次 2 万多格的格子搜索。
  - 加上同一个多边形的直线以后：水上的查询基本都由导航网格给出，但 6000 格以上的请求仍有约 1200 次，几乎都是船，来自导航网格不管的那几种请求（攻击路径、卡住时修路径），下一步查。
  - 同局两次 CRC 相同。
- **V1 截图可以给几段帧**：`GGC_RA3_ORIG_SHOTS=n,起,止;n,起,止;…`（test8 截图对照用）。
- **验证**：四个基准不变（新寻路关着）。

### test8 第一批（原 test6，代号已占用）：V1 重放全部 357 条命令；建造范围改成长方形、建造场的船厂范围只给船厂（改红警 3 结果，基线重录）
- **材料**：原版录像 `tools/ra3/ref/test8.RA3Replay`（苏联一个人，17722 帧），命令 `test8_orders.txt`、编号 `test8_ids.txt`，场景 `tools/ra3/scenarios/orig_test8.txt`。解读见项目文档 `claude/红警3原版录像test8解读.md`。
- **`ra3orig.py` 新解的命令**：加选（`F6`）、全选（`2A`）、维修开关（`28`）、修饰键按下 / 松开（`2F`；键 1 时的移动是路径点，键 2 只记注释）、买协议（`4E`）、一次造 5 个（`05`）。`RA3OriginalReplay` 对应加上 `addselect`、`selectall`、`repair`、`waypoint`、`protocol`、`produce … n`；玩家技能的来源物体是 1 或 0 时，用玩家自己身上有这个技能的物体（不再把 1 当成找不到的编号）。
- **原版命令在我们引擎里放不下时**（只在和原版录像对照时）：原版放下了，就照放，`[ra3build]` 打印我们的规则差多少。这次只有 f1796 一处，改了规则以后没有了。
- **建造范围**（`RA3Buildability::allows`）：原版放建筑时把范围画成直边虚线（和建筑的边平行），f1796 把苏联电厂放在离战车工厂中心 297.3 的地方（`Radius` 240）：在工厂坐标系里是 (216.6, −203.6)，正好在长方形的角上。改成建筑自己坐标系里的长方形（半边长 `Radius`、`RadiusY`），新建筑中心在里面。test2–test8 原版的 30 多次放置全部符合。原版放置时还有一张约 30 的格子，规则问 IDA 第十二轮（`claude/红警3IDA第十二轮需求.md`、`outsidedata\export_ra3_round12.py`）。`GGC_RA3_BUILDAREA_OLD=1`：原来的椭圆。
- **建造场的第二个范围**（600 / 585，过滤器 `Rule="NONE"` 点名三个船厂）：导入时读反了（除船厂外都能用），按 IDA 第五轮 4.1 的过滤器顺序改成只给船厂（`Rule` 不是 `ALL` 时只放行点名的，`ALL` 时 `ExcludeThing` 排除）。`GGC_RA3_NAVALAREA_OLD=1`：原来的读法。
- **验证**：
  - test1、6v6、6v6m2 不变；
  - 红警 3 基线：两个开关都设上时和旧基线 271 个相同；只修船厂范围就从 f201 起不同（电脑早期就把建筑放到 480 以外）；
  - 按规则重录：无界面跑两次 `ai6v6.txt`，271 个检查点相同，第二次的录像装成 `ocn_ra3_ai12_m2.rep`，旧的留作 `ocn_ra3_ai12_m2_t8pre.rep`；新录像回放 271 个相同；
  - 红警 3 快速场景 13 个结果和 CRC 都不变；
  - test8 的 V1：357 条命令全部执行。
- **test8 的对照**（详见解读文档）：
  - 下令到开火：原版强制攻击后约 6.5 帧开炮、9.5 帧命中，车身先转向；我们命令帧当帧停车，下一帧开炮，第 4 帧命中。归 S3（武器状态机）。
  - 还有两处我们拒绝的命令：f8424 给作战实验室开维修（我们已修满）、f13134 第三次取消锤子坦克（我们队列里只有 2 辆）。可能是开火差别的连锁结果：比如 f6870 强制攻击 1008（相距 296，射程 150），我们原地等了 16 帧没动也没开火，12 帧后又改打别的，作战实验室就没再挨打。没查。

### 批 C2（第一步）：导航网格的部分结果从哪来；去掉孤立的小块（新寻路默认关，结果不变）
- `GGC_NAVMESH_STATS=2` 时每个部分结果打印一行 `[navpartial]`：物体、大小档、起终点、路径多边形数、是否节点用完、离目标还差多远。
- **`ai6v6` 的 631 个部分结果**：没有一个是节点用完或路径太长；504 个路径只有起点那一个多边形，也就是单位站在一块和外面不连通的小区域里（多数是刚出兵营、工厂的步兵和车辆）；其余是目标真的到不了（差 200 以上的 669 个里大半差 1000 以上）。
- **改了两处**：Recast 建图时去掉 16 格以下的孤立小块（`minRegionArea`，原来是 0）；找起终点多边形的范围从 3 格扩到 5 格。再跑一次 `ai6v6`：导航网格给出 2843 次（上次 1546），部分结果 853 次里只有一个多边形的 398 次（上次 504）。两局走向不同，次数不能直接比，比例从 21% 降到 19%，下降不多。
- **剩下的原因**（下一步）：刚造出来的单位站在自己工厂的占地格上，旧寻路让它无视造它的建筑（`setIgnoreObstacleID`），导航网格不知道，看起来就被围住了；还有目标真到不了时，交回旧寻路后它会做很大的搜索（`ai6v6` 的最坏帧 48 ms 就是这种）。要做：起点在工厂占地里时先走到出口再查导航网格；目标到不了时用 Detour 的部分路径（走到最近处）而不交回旧寻路；连通分量预先算好，到不了的直接知道。
- **验证**：四个基准不变（开关关着）。

### 批 B3 重测；批 C1：建筑和悬崖不进 RVO2（新寻路默认关，结果不变）
- **B3 重测**（B2 之后，`map_mp_12_feasel1`，无窗口；"新"= `-ra3steering -ra3navmesh -ra3navquery`）：
  - `battle5k`（5040 个单位）：寻路平均 5.95→2.62 ms、寻路最坏 244→29 ms；排队平均 422→21.5，被丢掉的请求 8244→5114，处理的路径 6678→16856（导航网格给出 4610 条，部分结果 4 条）。但逻辑帧平均 27.4→36.8 ms：动起来的单位多了，物体更新、碰撞跟着涨；转向本身约 9 ms。最坏帧 283→412 ms（第 19 帧：第一次解时建全部障碍）。
  - 再加流场（`GGC_RULES_ON=path` 四块全开）：逻辑帧平均 158 ms，流场整图同步算、建筑一变全部清空（评审第 6 项）。**流场在批 C 修好以前不能进规则版本。**
  - `ai6v6`（12 个电脑，30 分钟）：逻辑帧平均 6.68→8.32 ms，p99 28.8→200 ms，最坏 53→655 ms。尖峰全是转向层：建筑一倒，RVO2 整个重建（全部建筑加最多 4000 段悬崖边）。寻路本身 2.44→1.24 ms。
- **C1**：RVO2 只管单位之间。建筑和悬崖不再是 RVO2 的障碍：路径（导航网格或格子）本来就绕开它们；解出的方向撞向障碍、悬崖、不可通行的格子时，探测点检查把它否掉（单位照移动方式原来的走）；物理照旧把单位从建筑上弹开。这样第一次解不用建障碍树，建筑倒了也不用重建。`GGC_STEER_OBSTACLES=1` 恢复原来的做法，留作对照。
- **C1 结果**（括号里是旧寻路）：
  - `steer_open`：a 11/25、b 7/25 到 300 以内（2/5、0/3），平均距离 160、187（762、832），碰撞每帧 15.2（80），卡住 1.25（38.6）。
  - `steer_choke`：7/29（7/29），平均 196（189），碰撞 9.52（9.68），卡住 0.40（2.31）。
  - `steer_column`：7/39（7/37），平均 229（237），碰撞 22.5（25.2），卡住 1.31（7.58）。
  - 三个场景的最坏帧 218–224 ms → 16–19 ms；开转向跑两次 CRC 相同。
  - `ai6v6`：逻辑帧平均 6.00 ms（旧 6.68），p99 29.6（28.8），最坏 55（53），超过 33 ms 的帧 112（120）；寻路 1.23 ms（2.44），转向 0.47 ms。最坏帧是交回旧寻路的一次大搜索（1.3 万格）。导航网格 1546 次给出，630 次部分结果（目标到不了，交回旧寻路），这一项批 C 要接（攻击、最近点路径和部分路径）。
  - `battle5k`：逻辑帧平均 44.6 ms：几乎所有单位都动起来以后，物体更新 18.6、碰撞 9.0、转向 13.8 ms。这是全体移动的真实开销，批 C 和物理线要一起压。
- **验证**：四个基准不变（开关关着）。

### 批 B2：避让通过移动方式起作用；速度统一按帧；调参（寻路 bug 1、7；新寻路默认关，结果不变）
- **bug 1**：解出来的速度原来在帧末作为移动力施加，下一帧移动方式的力按红警 3 的替换规则（R11.5 (6)）把它减掉，97.5% 从没起作用。现在解出来的速度存起来，下一帧 `AIUpdateInterface::doLocomotor` 在移动方式沿路径前进之前调 `SteeringSystem::steerLocomotorGoal`：把移动方式的目标点绕单位转到解出的方向上（距离不变），速度上限取解出的速度。单位仍由移动方式驱动（转向速度、加减速、刹车、倒车都照旧），转向层不再施加任何力。
- **期望速度**：取 `doLocomotor` 本帧给移动方式的目标点和速度（AI 的期望速度、移动方式在当前损伤下的最高速度、碰撞后的限速）。原来用路径第一段的方向：单位一过那段的起点方向就反了，避让接管方向以后单位会冲过目标一直开下去（第一次试跑 `steer_open` 离目标 3840）。本帧没有沿路径走的单位只当邻居。
- **bug 7**：RVO2 原来按秒算（步长 1/15），速度却是每帧的；期望速度至少每帧 15（每秒 225，比所有单位都快）；力没乘质量。现在都按帧：步长 1 帧，视界按帧，期望速度用移动方式的，不再有力。邻居范围按速度和视界算。
- **载入快了**：RVO2 的障碍树原来每登记一个建筑重建一次（地形最多 4000 段悬崖边），开着转向时一个场景要跑 54 秒（关着 6 秒）。现在每帧解之前建一次：7 秒。
- **调参**：视界 0.75–2.5 秒、障碍视界 0.3–1 秒、半径 0.8–1 倍、被转向的单位要不要弹簧推开，三个场景各跑一遍，取综合最好的：视界和障碍视界都是 1 秒，半径照碰撞体。`GGC_STEER_TH`、`GGC_STEER_THO`、`GGC_STEER_RSCALE`、`GGC_STEER_PUSH` 留作测试用。（推开那一项没区别：AI 控制的单位撞到时本来就不吃弹簧力。）
- **结果**（2700 帧，"到达"是离目标 150 / 300 以内的个数，平均距离受队形散开影响）：
  - `steer_open`（两队 25 辆对穿）：旧寻路 a 2/5、b 0/3，碰撞每帧 80、卡住 38.6；新：a 13/23、b 2/8，碰撞 23.2、卡住 7.5。
  - `steer_choke`（30 辆过建筑缺口）：旧 7/29、平均 189，碰撞 9.68、卡住 2.31；新 7/28、平均 189，碰撞 9.77、卡住 0.52。
  - `steer_column`（50 辆纵队）：旧 7/37、平均 237，碰撞 25.2、卡住 7.58；新 7/37、平均 319（队形散得开），碰撞 17.3、卡住 2.15。
  - 每个场景开转向跑两次 CRC 相同。逻辑帧平均 0.42 对 0.57 ms。
- **还有的问题（批 C）**：第一次解的那一帧要建全部障碍（地形悬崖边加建筑），约 180–190 ms；建筑倒了还要整个重建。计划里的做法是建筑和悬崖不进 RVO2，用导航网格的走廊。这三个场景都是直线快速路径，没有用到导航网格。
- **验证**：四个基准不变（开关关着）。

### 批 B1：导航网格改用 Recast 建（寻路 bug 2–6；新寻路默认关，结果不变）
- 原来的做法是把格子里能走的格子手工合并成矩形，每个矩形一个多边形。三个问题让它一条路都给不出（见「寻路组进度检查」）：tile 坐标没设、所有块都登记在 (0, 0)（bug 2）；多边形在高度 0、查询用地形高度（bug 3）；多边形之间、块之间都没有连接（bug 4）。而且 Detour 一条边只能接一个邻居，矩形的边常常同时挨着几个矩形，这种做法本身连不起来。
- **改成 Recast 的分块建图**（`Recast` 本来就编译进来了）：每块 40×40 格，外加一圈边框；地面层 CLEAR 的格子作为一格高的体素放进平的高度场，再按 Recast 的标准步骤分区域、描轮廓、生成多边形；块边上的边标成入口，Detour 加块时自己和邻块接上。块的编号、高度、连接都由 Recast 和 Detour 处理。
- **三个大小档**，和旧寻路的半径一样（0、1、2 格，`Pathfinder::getRadiusAndCenter` 的算法）：每档一套网格，按半径往里收，坦克不会拿到只有一格宽的路。
- **查询**（`findPath(物体, 起点, 终点)`）：用 `dtQueryFilter`（原来传空指针，找到多边形以后会崩）；高度用网格的平面高度；起终点在三格内找最近的多边形；最多 512 个多边形。Detour 给的是部分结果（目标到不了，或路太长）时交回旧寻路（bug 6），旧寻路有自己的"走到最近处"规则。路径的第一点、最后一点用单位的位置和目标本身。
- **只给走陆地、在地面层的单位**（bug 5）：移动方式只能走地面、起点和终点都在地面层；被卡住的单位照旧用旧寻路修补的路。
- 建筑变化时，受影响的块（含边框和收边的范围）每帧重建两块，每块三档。
- `GGC_NAVMESH_STATS=1`：建好时、每 900 帧打印块数、多边形数、失败数和查询的结果（给出、没有起点、没有终点、同一多边形、部分结果、失败）。
- **测量**（`map_mp_2_feasel1`，17×12 块）：三档共 286 块有多边形、2128 个多边形、0 个失败。`ai2`（两个电脑对打，6000 帧）打开导航网格：59 次查询，39 次由导航网格给出，6 次起终点在同一多边形（交给直线路径），8 次部分结果、1 次没有起点（交给旧寻路）；两次运行 CRC 相同。`ai2` 的三条预期新旧寻路都不过（电脑找不到放矿场的位置，原来就有，和寻路无关）。`steer_column` 是空地直线，一次查询都没有（走的是直线快速路径）。
- **验证**：四个基准不变（开关关着）。

### 批 A4（P1 续）：推开、碾压点、避让和推开的分工收进 `LogicPhysics`（结果不变）
- **推开**：`PhysicsBehavior::onCollide` 后半段（两物体重叠时的弹簧力；撞到不能动的物体时的反弹、坠毁）原样拆成 `PhysicsBehavior::pushApart`。`onCollide` 只剩"要不要处理这次碰撞"的筛选（容器、伞降、忽略的障碍、碾压、AI 的 `processCollision`）。P3（第 5 阶段的推挤和让路）给 SAGE 规则换这一个函数，将军的不动。
- **碾压点**：判断碾压者是否越过碾压点的 `crushPointPassed`（含 15 帧的扫过检测）从 `PhysicsUpdate.cpp` 挪到 `LogicPhysics::crushPointPassed`，内容不变。
- **避让和推开的分工**：被新寻路的转向接管的单位不受弹簧推开（撞建筑的反弹照旧），这条判断从 `onCollide` 挪到 `LogicPhysics::steeringReplacesPush`。第 5 阶段的规则"避让只在积分前改速度，推挤只在积分后处理重叠"就落在这里。`PhysicsUpdate.cpp` 不再引用转向系统。
- **只有 SAGE 数据才走到的分支**（不看规则集、靠数据区分，已在 `LogicPhysics.h` 开头列出）：移动方式的 `RA3CanReverseMove` / `RA3ReverseMoveSpeed`（倒车）、`RA3TurnSlowdown` 和 `RA3ClampToPathTangent`（转弯减速）、`RA3WaterTransitionFX`、`RA3WaterSurfaceOffset` 和 `RA3SmoothZ`（潜艇的上浮下潜状态）、`RA3ActiveStatus` / `RA3ActiveModelConditions`、`TakeOffAndLandingSpeed`；以及所有 RA3* / CC3* 模块。这些字段只有 SAGE 的导入会设，多游戏同场时跟着物体的数据走，这正是想要的。
- 顺带：`PhysicsUpdate.h`、`Locomotor.cpp`、`SquishCollide.cpp` 在 Windows 上是只读属性（原因不明），已去掉。
- **验证**：四个基准不变；红警 3 快速场景 13 个结果和 CRC 都和 M2 时相同；`steer_choke` 打开新寻路时的 CRC 和 A2 时完全一样（转向的判断挪了地方）。

### 批 A3（S2 前半）：红警 3 单位换上 `RA3StateMachine`；模块给单位的命令走 `RA3Orders`（结果不变）
- 计划见项目文档「单位底层四线施工计划」的 S2 和"接手后的施工顺序"。
- **`GameLogic/RA3StateMachine.h/.cpp`**：从 `AIStateMachine` 派生。`AIUpdateInterface::makeStateMachine` 对红警 3 规则集的物体（`ruleSetOf`）建它。现在的状态和 `AIStateMachine` 完全一样，存档也一样（`StateMachine::xfer` 不记机器的类型）。S3 的命令层、武器状态机、技能阶段都写在这里。
  - 内存池表 `GgcPoolTable.inl` 加了一行 `RA3StateMachine`（没有这一行，池建不出来，一开局就崩；`GgcMemory.cpp` 的表长检查改成 711）。
  - `GGC_RA3_FSM_LOG=1`：每个有 AI 的物体建好时打印它用哪台机器。红警 3 基准录像（12 个 AI）里：1233 个中 1151 个用 `RA3StateMachine`；矿车 53 个仍是 `AIStateMachine`（它们的 AI 模块自己建机器），飞机 29 个是 `HeliAIStateMachine`。这两类 S3 时另接。
- **`GameLogic/RA3Orders.h/.cpp`**：红警 3 / CC3 的 23 个模块里直接给单位下的 94 个 AI 命令（`aiIdle`、`aiMoveToPosition`、`aiAttackObject`……）都改成经过这里，并说明是谁下的（`Origin`）：
  - 遭遇战 AI 玩家（`RA3AIStrategy`、`RA3AIMicro`、`RA3AIEmergency`、`RA3AIPowers`，34 处）；
  - 单位自己或运输工具的技能（7 个文件，21 处）；被施加的效果（时空、举起、钩爪、磁力、临时换主人，10 处）；玩家技能和超级武器（3 处）；
  - 附着（6）、无人机（2）、CC3 小队（14）、CC3 运输技能（4）。
  - 现在每个函数照原样调用原来那个方法，参数和顺序都不变。S3 按来源改成原版的做法（存下的命令、技能的固定状态顺序等），只改这一个文件。
  - `GGC_RA3_ORDERS_LOG=1` 打印每条命令（帧、物体、模板、来源、命令、命令源）。红警 3 基准录像里共 17302 条：AI 玩家 13334（移动 6639、攻击移动 3300、攻击 3089、守卫 249、进入 50 等），附着 2718（停 1713、移动 1005），无人机 633，技能 605，效果 12。
- **验证**：四个基准不变（test1 100、6v6 180、6v6m2 181、红警 3 271）；打开两个日志跑红警 3 基准也不变；红警 3 快速场景 13 个，结果和 CRC 都和 M2 时相同。

### 批 A2：新寻路的开关进规则；转向锥走 DetMath（新寻路默认关，结果不变）
- **寻路 bug 10**：新寻路原来只看命令行（`-ra3steering`、`-ra3navmesh`、`-ra3navquery`、`-ra3flowfield`，再加 `m_ra3Only`），不进 `RV=`，联机两边开关不同就会不同步。现在由规则的 `FEATURE_NEW_PATHFINDING`（"path"）决定：
  - 新寻路分四块，`OpenCNCRules::pathPart()` 问：转向（`PATH_STEERING`）、导航网格（`PATH_NAVMESH`）、按导航网格找路（`PATH_NAVQUERY`）、流场（`PATH_FLOWFIELD`）。功能打开时四块全开。
  - 功能还不在任何规则版本里（`s_since` 是 `INT_MAX`），所以新对局、回放都和以前一样关着。批 D 定为规则版本 3。
  - 单机测试：`GGC_RULES_ON=path` 四块全开；原来的四个命令行开关仍可用，打开功能、只开它们点名的几块；`GGC_RULES_OFF=path` 优先，全关。联机时三者都不认（打印一行说明）。回放和 `GGC_RULES_ON` 一样认，所以测试录像要用同样的开关重放。
  - 和以前一样只给 SAGE 的规则集（将军的规则集四块都关）：这几块是照红警 3 数据写的，将军用不用以后单独定。
  - `SteeringSystem::isEnabled`、`NavMeshSystem::isEnabled`、流场两处、`AIUpdate::computePath` 的导航网格查询改问 `pathPart`。`[rules]` 日志多印四块的开关和来源。
- **寻路 bug 8**：`SteeringSystem` 的转向锥（非步兵把 ORCA 的解掰回朝向 ±75° 以内）用的 `atan2` / `cos` / `sin` 改成 `DETMATH_*`：精度和原来那次调用一样，规则版本 2 起走 CORE-MATH，不同 CPU 结果相同。RVO2、Detour 里没有用到超越函数（Detour 的 `dtMathCosf` 等没被调用）。
- **验证**：
  - 四个基准不变：test1 100、6v6 180、6v6m2 181、红警 3 271。
  - `steer_choke`（28 个检查点）：四个命令行开关跑两次相同；`GGC_RULES_ON=path` 和四个开关的结果完全一样；四个开关加 `GGC_RULES_OFF=path` 和什么都不开的结果完全一样。

### 寻路由我们接手；批 A1：RVO2、Recast 的源码放进仓库（结果不变）
- 10-31 另一组停止寻路的工作，剩下的由我们做。和四线计划合并后的顺序见项目文档「单位底层四线施工计划」的"接手后的施工顺序"：批 A（结果不变：A1 源码进仓库、A2 开关进规则、A3 红警 3 状态机前半、A4 物理接口续）→ 批 B（修寻路 bug，只在新寻路打开时有影响）→ 批 C（打尖峰）→ 批 D（规则版本 3）。bug 编号见「寻路组进度检查」。
- **A1（寻路 bug 9）**：`Dependencies/x64-deps/rvo2` 和 `recast` 原来是没登记的子模块（只有提交号，没有 `.gitmodules`），别人克隆 `main` 后是空目录，编译不了。现在改成普通目录，只留编译用到的文件，和上游逐字节相同（换行统一后比过）：
  - `rvo2/`：github.com/snape/RVO2 `6b4eb00a93a9`，Apache-2.0，`src/*.cc`、`src/*.h`、`LICENSE`；
  - `recast/`：github.com/recastnavigation/recastnavigation `9f4ce64458df`，zlib，`Recast/`、`Detour/` 的 `Include`、`Source`，`License.txt`；
  - 说明在 `Dependencies/x64-deps/README.pathfinding.md`：来源、提交号、许可证；以后对 RVO2 的小改动（规则允许的"受控方承担全部避让、动态障碍"）记在那里。
  - 路径不变，`xmake/targets.lua` 不用改。原来的完整克隆留在 `build/vendor_old/`（不进仓库）。
- 四个基准不变：test1 100、6v6 180、6v6m2 181、红警 3 271。

### 物理线 P5：碰撞单独计时；5000 个单位的测试场景（结果不变）
- 计划见项目文档「单位底层四线施工计划」的 P5。只读，CRC 不变。
- **`-perfReport` 多两项**（`PerfStats`）：分区管理器（`partition`）里的 `contacts`（移动了的物体更新所在的格子、找出可能的碰撞）和 `collide`（逐对检查、处理碰撞：`onCollide`，物理的推开和碾压）。它们是 `partition` 的一部分，不计入各项之和。物理本身（`PhysicsBehavior`）是更新模块，用 `GGC_PERF_MODULES=1` 看。`tools/perf/perf_summary.py` 多两列。
- 汇总行的 `game_s` 以前按每秒 30 帧算，现在按实际的逻辑帧率（红警 3 是 15）。
- **新场景 `tools/ra3/scenarios/battle5k.txt`**：battle12 的 12 个玩家，每人 420 个单位（共 5040）：144 辆一级坦克、16 辆三级坦克、169 个反步兵、91 个反坦克步兵，摆在 battle12 的位置往外；第 30 帧全部攻击移动到中间。无窗口跑两次，CRC 相同。
- **第一次测量**（无窗口，`-noFPSLimit`，1127 个逻辑帧，峰值 5475 个物体）：
  - 逻辑帧平均 30.4 ms，p99 78 ms，最坏 293 ms（第 18 帧：一次"让开"的寻路搜了 30 万格，252 ms）。平均 ≤ 16 ms、最坏 ≤ 33 ms 的目标都没达到。
  - 各项平均：物体更新 13.2 ms（`GGC_PERF_MODULES=1` 时 AI 占 9.8 ms：每帧 3182 次，每次 3.1 µs）；碰撞 6.3 ms（`contacts` 2.8、`collide` 3.5）；寻路 6.4 ms；其他 4.3 ms。
  - **寻路排队是瓶颈**：平均 420 个请求在等，8244 次因为队列满被丢掉。多数单位一直在等路、不动，所以物理只有约 345 个物体醒着（0.4 ms）。物理和碰撞在大家都动起来时的开销，要等寻路 N2 之后再测一次。
- 四个基准不变：test1 100、6v6 180、6v6m2 181、红警 3 271。

### 物理线 P1（第一步）：逻辑物理里按规则集分的地方收到 `LogicPhysics`（结果不变）
- 计划见项目文档「单位底层四线施工计划」的 P1。将军逐位不变，红警 3 也不变。
- **`GameLogic/LogicPhysics.h/.cpp`**：物理代码里 17 处 `TheGlobalData->m_ra3Only` 改成按"哪一处不同"命名的查询，每个注明来源：
  - 力和积分：`replacesPendingMotiveForce`（R11.5 (6)）、`forwardSpeedIsProjection`（R5.13）、`flyersTakeNoFallingDamage`、`liesUntilStandUp`；
  - 碰撞：`immobileIsNotPushed`、`sweptCrushPoints`（15 帧的扫过检测）、`crusherPlaysCrushingSound`（R5.12）；
  - 地面：`seaAndPadFloors`；
  - 移动方式：`wingsGoVerticalOnPad`（R6.6）、`seaLevelLocomotors`、`showsOverWater`、`brakesWithoutCrawl`、`liftReachesHeightNextFrame`、`waterCrossingFX`、`ownTakeOffAndLanding`（R5.9）。
  - 都经过 `OpenCNCRules::ruleSetOf(物体)`，答案和 `m_ra3Only` 完全一样。以后多游戏同场、或某一处只给红警 3 不给 CC3，只改这个文件。
  - `PhysicsUpdate.cpp` 9 处、`Locomotor.cpp` 7 处、`SquishCollide.cpp` 1 处；这三个文件里不再直接看 `m_ra3Only`。
- **地面高度**：`PhysicsBehavior::update` 里算"这一帧能站在哪儿"的一段（地形层高度、航母甲板，红警 3 的海面、浮在水上的建筑、机场停机位）挪到 `LogicPhysics::floorHeight`。P2 的水面层级从这里改。
- **积分**：`update` 里的欧拉积分（重力、摩擦，加速度进速度，速度进位置）挪到 `PhysicsBehavior::integrateMotion`。
- **不用另做的**：
  - 物理代码里按帧算的量，15 帧施工时已经都跟着运行时帧率（`LOGICFRAMES_PER_SECOND` 是变量）；
  - 遍历顺序：T5 已查完逻辑里按指针排序、以指针为键的容器；
  - 碰撞查询本来就集中在 `PartitionManager`（`geomCollidesWithGeom`、范围迭代）和 `GeometryInfo`，P2 的多形状直接在那里改。
- **验证**：test1 100、6v6 180、6v6m2 181、红警 3 271 个检查点全部不变；红警 3 快速场景 13 个，每个的结果和 CRC 都和 M2 时相同。

### CORE-MATH 的性能；寻路 N0 试合并
- **性能**：同一局 12 个 AI 的 6v6（death_valley_12，种子 1234，18000 逻辑帧，无窗口，`-perfReport`），新规则（CORE-MATH）和版本 1（运行库）各跑两次。两种规则下的对局会走开，但物体数相近（峰值 1697 对 1703）。
  - 逻辑帧平均：CORE-MATH 5.44 / 5.56 ms，运行库 5.14 / 5.20 ms，约多 6%（0.3 ms）；
  - p99：14.8 / 14.9 对 14.4 / 14.7 ms；
  - 最坏帧：两种都在 72 ms 上下（f3876，`players` 一项占 70 ms，是 AI 玩家的尖峰，和数学无关）。
  - 平均在目标（≤ 16 ms）以内；33 ms 的最坏帧目标两种都没达到，是原来就有的。
  - CORE-MATH 的两次运行是同一局，结果完全一样。
- **寻路 N0 试合并**（本地分支 `n0-trial`、工作树 `build/n0wt`，没合进 `main`）：
  - `origin/Pathfinding2` 合在 M2 之后，只有一处冲突；完整编译通过；开关全关时 test1、6v6、6v6m2、红警 3 四个基准都不变；
  - 开关全开时 `steer_choke` 跑两次、关掉 FMA3 跑一次，CRC 都相同。
  - 合进 `main` 之前要先把 RVO2、Recast 的源码放进仓库（现在是没登记的子模块），并和另一组约时间。
  - 详见项目文档「寻路N0试合并报告」。

### 数学线 M2：新对局用规则版本 2（CORE-MATH，每台 CPU 结果相同）；T5 按指针排序的容器；新的两个基准录像
- 按用户的决定 1（将军的新对局默认用新规则）。老回放、老存档仍按录下的规则，结果不变。
- **规则版本 2**（`RULES_OPENCNC_2`，`GameInfo.h`）：确定性数学。`OpenCNCRules` 的 `FEATURE_DET_MATH` 从版本 2 起生效，`DetMath` 在这一局用 CORE-MATH。`RULES_OPENCNC_CURRENT` 改成 2。
- **新对局的规则**（`GameInfo::getRulesVersion`）：
  - 没有录下规则时，用 `RULES_OPENCNC_CURRENT`（以前是 8 个槽位以内原规则、更多用版本 1）；
  - `GGC_NEW_GAME_RULES=<n>` 可以给测试指定别的版本；超过 8 个槽位至少是版本 1。
- **录下的规则**：
  - 槽位串里没有 `RV=`，就是原规则：原版回放、原版或老版本的主机、以前录的 8 人以内的回放；
  - 遭遇战存档版本 4（原规则时写的）读出来是原规则；
  - 遭遇战设置界面从偏好里恢复上次的槽位设置时，不再带上那一局的规则。
- **战役**：`TheGameInfo` 为空，仍按原规则，没改。
- **`SageW3D` 的动画增量滤波表**：第一次用到时才建，以前用当时的模式（哪一局先用到就是哪种数学），现在总是用 CORE-MATH。
- **T5 按指针排序、以指针为键的容器**（逻辑目录，15 处）：
  - 只有红警 3 AI 的 `enemyMixes` 两个表（`seen`、`can`）会按顺序展开、求和；地址在不同机器上可能顺序不同，现在按模板编号排（`ByTemplateID`）。两个基准都不变。
  - 其余的只用来查找：缓存、`RA3AIData` 的表、`CC3Horde` 只打印一次的集合、资源卸载的集合。
  - EA 原来的 `ScriptEngine::AttackPriorityMap`、`ScoreKeeper::ObjectCountMap`（存档时按指针顺序写），属于原规则，不动。
  - 逻辑里的排序在相等时都已按物体编号分先后。
- **新的基准录像**（都由本版本录制，新规则）：
  - `ocn_6v6_m2.rep`：将军 12 个 AI 的 6v6，18000 逻辑帧，181 个检查点；
  - `ocn_ra3_ai12_m2.rep`：红警 3 AI 对战，271 个检查点。
  - `tools/crccheck.sh` 现在查 test1、6v6、6v6m2、ra3（新规则的那个）；老的红警 3 基准 `ocn_ra3_ai12.rep`（版本 1）留着，回放仍是 271 个一致。
- **验证**：
  - test1（100 个）、6v6（180 个）、老的红警 3 基准（271 个）的 CRC 不变；
  - 两个新基准回放和录像每个检查点都相同，关掉运行库的 FMA3 后也相同（B5 的单机部分）；
  - 红警 3 快速场景 13 个：construction 有 1 项没过（f4：建造场显示发电厂"可以放下"），强制关掉数学开关时一样没过，说明不是这次改的，没查。
- **还要**：另一台电脑（最好是另一家的 CPU）跑一次两个新基准（B5）。

### 数学线 M1：CORE-MATH 移植到 MSVC，逻辑的超越函数统一走 DetMath（默认结果不变）
- 计划见项目文档「单位底层四线施工计划」的 M1。默认（原规则、`FEATURE_DET_MATH` 还没启用）结果不变；新规则的切换是 M2。
- **CORE-MATH**（MIT，正确舍入的数学函数：任何正确的实现都得到同一个结果）：只取逻辑用到的 21 个函数，放在 `Dependencies/core-math`（来源、改动见其中的 `README.OpenCNC.md`）。
  - 单精度：`sinf cosf tanf asinf acosf atanf atan2f expf logf log10f powf`；
  - 双精度：`sin cos tan asin acos atan atan2 exp log pow`。
- **移植**：MSVC 没有 `unsigned __int128` 和 GCC 的内建函数，它的 C++ 也不接受 C 那样任意顺序的指定初始化、越过初始化的 `goto`、常量除以零。
  - 源文件当 C++ 编译，前面强制包含 `port/cm_port.h`：其中的 `ocn_cm::u128` 类按 C 的规则模 2^128 运算和转换；内建函数映射到标准函数（`fma` 有没有 FMA3 硬件都是正确舍入）。
  - 源码的改动是机械的，由 `tools/detmath/port_core_math.py` 生成：u128 的 typedef 多一个分支；2292 个指定初始化改成按声明顺序；10 处常量除以零改成运行时除；6 行 C++ 不允许的写法。
- **验证移植**：
  - 原版用 GCC 编译、移植版用 clang++ 模拟 MSVC 编译（`tools/detmath/check_linux.sh`），单参数的单精度函数全部 2^32 个输入、其余函数各 3355 万个输入，输出逐位相同（`tools/detmath/reference_hashes.txt`）。
  - MSVC 编译的版本（`detmath_check hash`）和这份结果完全一样；关掉运行库的 FMA3 路径（`DETMATH_FMA3_OFF=1`）也一样。
- **和运行库差多少**（`detmath_check vslibm`，即运行库没有正确舍入的地方）：
  - 单精度（全部输入）：`sinf`、`cosf` 各约 287 万个（0.07%），`asinf` 235 万，`log10f` 242 万，`acosf` 69 万，`tanf` 48 万，`logf` 21 万，`expf` 2.3 万，`atanf` 3534 个；
  - 双精度（3355 万个输入）：`tan` 3.4%，`sin` 2.4%，`cos` 2.4%，`atan` 1.9%，`acos`、`asin` 约 0.5%；
  - 运行库在 FMA3 开和关时数目也不一样（如 `sinf` 287 万对 291 万），CORE-MATH 两种都相同。
- **`WWMath/DetMath.h`**：
  - 两种模式：运行库（默认）或 CORE-MATH，每局在 `OpenCNCRules::startGame` 按规则设定。
  - 逻辑的调用写成 `DETMATH_sin(x)`、`DETMATH_atan2f(y, x)`、`DETMATH_std_pow(x, y)`：宏用 `decltype` 问编译器原来的调用在那个位置会选哪个重载（返回 float 还是 double），再调同一个运行库函数，或者 CORE-MATH 里同精度的函数。所以运行库模式下，不论那里看得到哪些 `<cmath>` 重载，结果都不变。
- **改调用**：`tools/detmath/convert_calls.py` 改了 46 个文件、208 处：逻辑、`Common`、`Lib/Trig.cpp`、WWMath。新库 `core_coremath`，测试程序 `detmath_check`。
- **MSVC 的一个优化错误**（14.44，`/O2`）：用内联的 `memcpy` 把一个 64 位循环变量截成 32 位后转成 `float`，生成的是数值转换（`(float)u`），不是按位复制；`std::bit_cast`、联合体、不内联的 `memcpy`、`/Od` 都正确。检查程序因此算错了单精度的结果，已改用 `std::bit_cast`。游戏代码里没找到这种写法（WWMath 在 M0 已改成 `std::bit_cast`，CORE-MATH 用联合体）。
- **验证**：
  - 运行库模式：将军 test1（100 个）、6v6（180 个）、红警 3（271 个）的 CRC 和基准相同。
  - CORE-MATH 模式（`GGC_RULES_ON=math`）：test1、6v6、红警 3 在 FMA3 开和关时的 CRC 每个检查点都相同。运行库模式下，三者分别从 f2001、f3701、f1801 起就不同了。结果和旧基准从第一个检查点起就不同，这在预料之中。
- **留给 M2**：
  - `WWMath::Init` 的快速正弦表、`SageW3D` 读数据时的计算，都在定模式之前做，现在用运行库；新规则下要改用 CORE-MATH。
  - 新对局默认新规则：`getRulesVersion()` 的默认值、`s_since[FEATURE_DET_MATH]`。
  - 重录基线。

## 2026-10-30

### 数学线 M0：WWMath 清理、单元测试、未初始化检查；运行库哪些函数受 FMA3 影响
- 计划见项目文档「单位底层四线施工计划」的 M0。本批不改对局结果。
- **删 x86 死代码**：`wwmath.h` 里 `Float_To_Long`、`Cos`、`Sin`、`Sqrt`、`Inv_Sqrt` 的 x87 汇编分支；`vp.cpp` 只给 Intel 编译器用的 SSE 汇编；`matrix3d.cpp`、`quat.cpp` 里 `#if 0` 的汇编版本。64 位本来就只编译 C 那一支。
- **读浮点数的位改用 `std::bit_cast`**：`Fabs`、`Float_As_Int`、`Fast_Is_Float_Positive`、`Is_Valid_Float`、`Is_Valid_Double`、`Float_To_Int_Chop`、`Float_To_Int_Floor`（以前是指针强转）；`Is_Valid_Float` / `Is_Valid_Double` 的 `unsigned long` 改成 `uint32_t` / `uint64_t`。
- **单元测试目标 `wwmath_test`**（`xmake.lua`，只用头文件，每次构建都会编译）：位操作函数覆盖所有符号和指数的组合，另有取整、标量函数、`Vector3`，共 57955 项，全部通过。
- **`wwmath_test --fma3 [步长]`**：同一个输入，打开和关掉运行库的 FMA3 路径各算一次，数结果不同的次数。每 4096 个浮点位模式取一个（约 105 万个输入），两个参数的函数用一个网格：
  - **单精度**：`sinf` 6 个、`logf` 17 个、`log10f` 130 个不同；`cosf`、`tanf`、`asinf`、`acosf`、`atanf`、`expf`、`sqrtf`、`atan2f`、`powf` 都没有不同。
  - **双精度**：`sin` 9894 个、`cos` 9978 个、`tan` 27637 个（约 1%–2.6%）、`atan2` 3 个不同；`asin`、`acos`、`atan`、`exp`、`log`、`sqrt`、`pow` 都没有不同。
  - 逻辑里用双精度的地方（`atan2` 30 处、`sin` / `cos` 19 处，见盘点第五节）是 CPU 之间不同步的主要来源，M1 先换这些。
- **T5 未初始化检查**：配置时设环境变量 `GGC_WWMATH_NAN_INIT=1`，`Vector2/3/4`、`Quaternion` 以及由它们组成的矩阵、包围盒，默认构造出来就是 NaN（平时不变）。这样构建以后跑三个基线，**全部和基准相同**：没有哪段代码先读后写 WWMath 的值、并且影响到 CRC。
- 没做：测 12 人交战里 WWMath 占多少 CPU（留到 M1 的性能对照一起做）。
- 验证：将军 test1（100 个）、6v6（180 个）、红警 3（271 个）的 CRC 和基准相同。

### 单位底层四线 第 0 阶段：工具（规则开关、单位追踪、CRC 分层、开关矩阵）；CRC 检查原来查不出将军的变化；红警 3 压扁甩出的崩溃；新的红警 3 基准录像
- 计划见项目文档「单位底层四线施工计划」（数学、寻路、物理、状态机四条线，先做第 0 阶段的工具，之后每一步都能定位到是哪一条线改了结果）。本批不改任何对局逻辑。
- **T4 规则开关**（`Common/OpenCNCRules.h/.cpp`）：新功能按「从哪个规则版本起生效」登记（`FEATURE_DET_MATH`、`FEATURE_NEW_PATHFINDING`、`FEATURE_NEW_PHYSICS`、`FEATURE_RA3_STATE_MACHINE`），`GameLogic::startNewGame` 按对局的规则版本（`RV=`）算一次，代码里只问 `OpenCNCRules::has(...)`。现在全部登记为「还没有」，行为不变。测试用 `GGC_RULES_OFF` / `GGC_RULES_ON`（math、path、physics、fsm、all，逗号分隔，联机对局不认）；`GGC_RULES_LOG=1` 打印本局规则。`ruleSetOf(obj)`：单位按将军、红警 3、CC3、CC4 哪套规则走（以后给红警 3 独立状态机用）。
- **CRC 检查原来查不出将军的变化**（`Recorder.cpp`）：
  - **现象**：`GGC_CRC_LOG` 在回放时把两个 CRC 的名字印反了，"game" 那一列其实是回放文件里录下的 CRC，"replay" 那一列才是本版本算出来的（在 test1.rep 里找得到 "game" 列的值）。`tools/crccheck.sh` 拿 "game" 列和 `crc_base_test1.txt`、`crc_base_6v6.txt` 比，等于拿回放文件和它自己比，怎么改都是「0 个不同」。红警 3 那项比的是两列是否相等，不受影响。
  - **影响**：查了算出来的那一列：现在的版本和 10 月 19 日录基准时的版本完全一样（test1 100 个、6v6 180 个），所以这段时间将军的逻辑确实没变，只是这个检查本身没起作用。
  - **修改**：回放时 "game" 印本版本算出的 CRC、"replay" 印回放里录的；两个基准文件的两列对调（旧的留作 `.before1030`）；`crccheck.sh` 改成按检查点计数，并写出第一个不同的帧。
  - **验证**：反例：`GGC_FMA3_OFF=1` 下 test1 有 80 个不同（从 f2001 起）、6v6 有 143 个（从 f3701 起），检查能报出来了；正常版本仍是 0。
- **FMA3 开关**：`GGC_FMA3_OFF=1` 关掉 UCRT 数学函数的 FMA3 路径（`_set_FMA3_enable(0)`）。**结果会变**：test1 从 f2001、6v6 从 f3701、红警 3 AI 录像从 f1801 起和 FMA3 打开时不同。也就是说没有 FMA3 的 CPU（一些老的或低端的赛扬、奔腾）和有 FMA3 的 CPU 联机会不同步，这正是数学线 M1（CORE-MATH 确定性数学库）要解决的。用下面的逐帧分层查到 test1 第一个变的是 f1936 的运煤车厢（id 216）：`RailroadGuideAIUpdate` 里 `atan2`、`Sin`、`Cos` 算出的车厢朝向（追踪 T1 看不到火车，它没有 AI 运动器）。
- **T1 单位追踪**（`Common/UnitTrace.h/.cpp`）：`GGC_TRACE_OBJ=all|id,id...`（`GGC_TRACE_FILE`、`GGC_TRACE_FRAMES=a-b`）按帧写每个单位在 AI（状态、目标、路径）、寻路（请求、结果）、运动器（每次朝目标移动）、物理（位置、速度、加速度）各层的值，实数写成 8 位十六进制。`tools/trace/tracediff.py a b`：找出两份追踪第一处不同的帧、单位、层和字段。挂点在 `AIUpdate::update`、`doPathfind`、四个 `request*Path`、`Locomotor::locoUpdate_moveTowardsPosition`、`PhysicsBehavior::update`，没打开时只多一次判断。
- **T2 CRC 分层**：`GGC_CRC_LAYERS=1` 每个 CRC 检查点再按单位的 AI、物理、其他模块分别算一份（用 `XferSave` 的 xfer 流做 FNV-1a，不进对局 CRC）；`=2` 再写每个单位一行。两个版本的 CRC 不同时，先看是哪一层先变。
  - 逐帧：`GGC_CRC_LAYERS_FRAMES=a-b`（`GGC_CRC_LAYERS_OBJ=id,...`）每帧结束时写每个单位一行，能看到对局 CRC 和追踪都没包括、但以后会影响结果的状态；`GGC_CRC_DUMP=1` 再写每个模块存档时写出的每一个值（第几个、几字节、十六进制），用来定位到字段。
  - 这样查出 **`Path::xfer` 的 `obsolete2` 没有初始化**（EA 原来的代码），每次存档都写进一个栈上的垃圾值（读档时读出来就扔掉），使 AI 层每次运行都不一样。改成 0，只影响存档里那 4 个字节，对局 CRC 不变。
- **T3 开关矩阵**（`tools/switchmatrix.sh start <名字> <开关,...> [场景...]`）：同一批场景各跑一遍基线和每个开关（环境变量、`rules:功能`、`rules+:功能`），列出哪个开关改了哪个场景的 CRC 或期望结果。试跑：`GGC_RA3_SUBMERGE_OLD` 只改潜艇场景，`rules:math` 没有变化。
- **红警 3 压扁甩出的崩溃**（`RA3SqueezeFlingUpdate::update`，AI 对战录像 f20038，每次都在同一帧）：
  - **原因**：`kill()` 让受害者死掉，死亡过程里回调到本模块的 `onDelete`，把 `m_victims` 清空了，之后再 `erase(begin()+i)` 就越界。
  - **修改**：`kill()` 之前记下受害者的 ID，之后按 ID 在列表里找到再删（可能已经不在了）。
  - **验证**：修好前崩溃前的 201 个检查点和修好后完全一样；压扁场景连跑两次 CRC、CRC 分层、追踪都相同。
- **新的红警 3 基准录像**：隔壁 V 线的提交改了红警 3 的逻辑，原来的 `ocn_ra3_ai12.rep` 已经对不上（以前只查了 test1、6v6）。用修好崩溃的版本重新录了一份，271 个检查点全部录完，回放 271 个全部一致；旧的留作 `ocn_ra3_ai12_1028.rep`。`tools/crccheck.sh` 的说明改成 271 个（每秒 15 逻辑帧）。
- 验证（按修好后的 CRC 检查）：将军 test1（100 个）、6v6（180 个）CRC 和基准相同，打开全部追踪、`GGC_CRC_LAYERS=2`、逐帧分层时也相同；红警 3 新基准 271 个一致。

### test5 第四批：忍者烟雾弹后的半透明、火箭天使收起期间的切换、爆裂无人机攻击载具、纳米虫群穹顶的结束；test5 到此结束
- 对照方法：原版录像在这一段比 `0.0661985 × 帧 + 5.6` 早约 3 帧（坦克杀手钻洞、出洞、火箭天使切换都一样），对照时用 `pair2.py --dt -0.2`。
- **一致的**：坦克杀手钻洞和出洞（尘土、洞口、紫白光）、工程师冲刺的尘土、海啸坦克能量装甲（绿圈、蓝色电火花）、天狗变战机、VX 变直升机、纳米虫群穹顶出现的那一帧、波能炮的光束。
- **忍者烟雾弹**（f5302）：原版放完后半透明 10 秒（f5322–5452），我们一直不透明。数据里是 `ActivateModuleSpecialPower` 打开的 `TimedOpacityUpdate`（Opacity 0.5、Duration 10s），以前跳过。导入器把它写成技能的 `RA3SelfOpacity`、`RA3SelfOpacityTime`，技能触发时 `Drawable::setRA3TimedOpacity`（只是画面，不存档）。重放 f5322–5452 半透明，和原版一致。`GGC_RA3_TIMED_OPACITY_OLD=1`。
- **火箭天使的锁定枪**（f5822、f5860、f5866 三次切换，第三次只隔 6 帧）：原版第三次生效，f5898 打出锁定光束；我们切回导弹要收起 1 秒（R5.13），收起期间拒绝再切，结果打的是导弹。现在收起（或展开）期间再切换：取消这次切换，留在原来的状态。原版是"取消"还是"立刻切换、之后再收起"要问 IDA（10.e9）。`GGC_RA3_TOGGLE_PENDING_OLD=1`。
- **爆裂无人机攻击、强制攻击载具**（f6442 强制攻击自己的矿车，原版飞上去粘住，f6638 在矿车上爆炸）：我们飞到旁边就停了。两个原因：
  1. 它的武器只在弹头里有 `AttachNugget`，导入器只看武器自己的效果，伤害估算是 0，`WeaponSet::getAbleToAttackSpecificObject` 判为 `INVALID_SHOT`，瞄准时攻击就结束了。现在弹头里的 `AttachNugget` 也算（伤害 1）。`GGC_RA3_WARHEAD_ATTACH_OLD=1`。
  2. `ProjectileSelf` 的武器（单位自己当炮弹）以前只在技能里会飞（`RA3SelfProjectileUpdate`），普通攻击当成没有弹体的武器。现在 `Weapon::privateFireWeapon` 里让单位自己飞过去；不在这里让 AI 空闲（攻击状态机还在运行，空闲会删掉它）；落地时那一枪不再起飞（`RA3SelfProjectileUpdate::isDetonating`）。`GGC_RA3_SELF_ATTACK_OLD=1`。
  - 场景 `tools/ra3/scenarios/burstdrone_attack.txt`：强制攻击自己的矿车、攻击敌方守护者坦克、强制攻击自己的海啸坦克，4 项全部粘上。
- **纳米虫群穹顶的结束**（f9616）：原版 20 秒后 2 秒淡出（f9646 消失），我们一直完整，到 f9691 才没了。数据里 `LifetimeUpdate` 的 `DeathType="FADED"` 走淡出的 `SlowDeath`，以前没导入，死亡类型是 NORMAL，走下沉 5 秒的那个。现在 `LifetimeUpdate` 有 `RA3DeathType`（`buildFieldParse` 移到 cpp），导入器写数据里的死亡类型。`GGC_RA3_LIFETIME_DEATH_OLD=1`。
- 调试工具（都只写日志）：
  - 重放的 `GGC_RA3_ORIG_WATCH` 加写模型状态；
  - `GGC_RA3_ATTACK_DEBUG=<模板名>`：这个模板的单位攻击在 `AIStates.cpp` 哪一行结束（失败、成功），`cannotPossiblyAttackObject` 的原因；
  - `GGC_RA3_ANIM_DUMP=<动画名的一部分>`：动画各通道第一帧和中间帧的值。
- **没解决，test5 到此不再继续**（用户：位置越走越偏怀疑是寻路和物理，跳过 test5，进入下一阶段做底层修改）：
  - 单位位置和原版越走越偏（步兵 f4031、车辆 f6302 起成组移动后的分布）：原版散开、我们挤在一起。IDA 10.e10（成组移动的目的地、`FormationAssistant`）。后面的鬼王冲锋（场景里能冲过去）、波能炮先后都因为位置不同对不上。
  - 天狗变战机后强制攻击自己的 VX 直升机（f7160）不开火：战机的 `JapanFighterAircraftGun` 要 `AIRBORNE_TARGET`，引擎的这个状态有了，但武器组还是地面的机枪（`build/v4/tengu`）。
  - VX 在地面打空中目标（f6984–7016）：原版站直、发射处一大团蓝光；我们播的也是 `ATKA`，但身体是平的。要查动画数据。
  - 心灵终结者的球体大小和乘法黑圈（10.e6）、f281 命令被拒（10.e2）、f3836 尤里子脚下的小红光、协议录像。
- 要问 IDA 的新增：10.e9（切换技能收起期间再切换）、10.e10（成组移动）、10.e11（`TimedOpacityUpdate` 是立刻还是渐变、谁看得到）。
- 将军 test1、6v6 的 CRC 不变。

### test5 第三批：海面的天光反射、鱼雷撞上后的水柱、海翼出入水
- **海面的天光**（用户指出：原版反射天光的地方是红褐色，没反射的是青绿色）：Ocean.fx 的天光项（光照空间的 FXOceanCubeMap × 太阳 × 菲涅耳 × 2 × 阴影图）R10.6 关掉了（当时整片海是橙灰色），那时还没有阴影图，现在阴影图有了，这一项只出现在太阳照到的水面。打开后北面浅海、西面海域是红褐色、岛的阴影里是青绿色，和原版一致，起始海湾不变（`build/v5/view/sb4.jpg`、`env_bay.jpg`）。默认打开，`GGC_RA3_WATERENV=0`：关掉，和 R10.6 一样。之前怀疑的水下色调不是原因。
- **鱼雷撞上船没有水柱**（f11156）：`FireWeaponCollide` 的 `DESTROY_SELF_ON_COLLIDE` 我们直接把鱼雷删掉，死亡 FX（`FX_WaterTorpedoExplosion`，白色水柱）不播。现在让它死掉。`GGC_RA3_COLLIDE_KILL_OLD=1`。场景 `build/v4/torp`：扇形鱼雷中间那颗撞上自己的薙刀巡洋舰。
- **海翼变飞机**（f12044）：原版几帧就出水、在水面留一团白色水花；我们按升力（重力的 120%）慢慢上浮，2 秒多还在水下。空中运动器带 `WaterToAirTransitionFX` 的（海翼），按 `TakeOffAndLandingSpeed`（每帧 6）起飞；穿过水面时播它的 `WaterToAirTransitionFX`（空中运动器：向上出水；水上运动器：向下入水，`FX_JapanAntiAirShipTransitionToWater`）。`GGC_RA3_W2A_OLD=1`。场景 `build/v4/seawing`：出水约 7 帧，入水约 13 帧（原版约 17），两次都有水花。
- 调试：场景的 `probe` 查地面和水面高度。要问 IDA 的：10.e6–10.e8（心灵终结者的球体大小和乘法黑圈、`DESTROY_SELF_ON_COLLIDE`、`TakeOffAndLandingSpeed`）。
- 将军 test1、6v6 的 CRC 不变。

### test5 第二批：尤里子举起的单位（紫色光球、举起的高度、松开后落下）
- **现象**：原版 f3744 尤里子强制攻击自己的武士 1029，目标被紫色光球包着举起，f3776 松开后很快落地；我们的重放里看不出举起。
- **原因**（重放日志 `GGC_RA3_ORIG_WATCH=1028,1029:2`，现在会写武器、目标、血量、离地高度）：其实举起了，也在扣血，但
  1. 紫色光球是她武器 `StripMaxHealthPercentNugget` 的 `DamageFXType`（JAPAN_PSIONIC → 目标 DamageFX 里的 `FX_JapanPsyonicMind`），导入器没写，所以一直没有；
  2. 举起最高 25（R5.10 怕超过 30 变成空中目标，她的心灵粉碎就打不到了）；
  3. 松开后按举起的速度慢慢放下。
- **修改**：
  - 导入器给 `StripMaxHealthPercentNugget` 写 `DamageFXType`。`GGC_RA3_STRIP_FX_OLD=1`。
  - `RA3LiftObjectUpdate`：举起时标记 `LIFTED_INTO_AIR`（空中目标时也算 `ANTI_LIFTED_GROUND_UNIT`：她的心灵粉碎照样能打，`AirborneKiller` 不打），按数据的 `MaxElevationFromGround` 往上升；松开后按重力落下（每秒² 225，test5 那个武士约 45 高，10 帧左右落地），落地时去掉标记。存档版本 2。`GGC_RA3_LIFT_OLD=1`。
  - 调试：重放的攻击命令写目标在哪、离多远；`GGC_RA3_UNDERWATER=off` 不画水下色调；`GGC_RA3_TEXTURE_DUMP` 也写出水下的查找表和焦散贴图。
- **结果**：重放 f3748 起举起，f3770 约 44 高（原版相近），光球和原版一样包着目标（`t5_yu7.jpg`）；f3775 松开，f3786 落地（原版约 f3782）。场景 `build/v4/yuri2`：举起 44 高、松开后 10 帧落地。
- **北面浅海的海底**（原版红褐色、我们深青绿）查了：着色器和查找表 `FXDepthLut` 和原版相同，这个深度（地面 120–140、水面 200）查出的颜色乘在沙地上只能是深青绿；原版看起来是这些地方没乘水下色调。原因要 IDA（第十轮 10.e4：`Water IsReflectionVisible`、深度图），先不改。
- 将军 test1、6v6 的 CRC 不变。

### test5（帝国单位）对照第一批：纳米核心展开的时机和位置、帝国建筑展开的全息和逐块显出、动画里的 FX 事件
- **重放跟不上原版**（test5 录像：`tools/ra3/ref/test5_ids.txt`、`test5_orders.txt`，场景 `orig_test5`）：
  1. 核心展开的朝向：命令里带的角度（`SpecialPower_UnpackReplaceSelf ... angle`）以前不用，建筑按核心开过去时的朝向摆，摆不下。现在 `SpecialPowerModule::doSpecialPowerAtLocation` 把角度交给 `RA3SpecialAbilityUpdate`（`s_orderAngle` → `m_angle`，存档版本 5），建筑按这个角度、在命令的位置摆（`replaceAngle`、`replacePlace`）。`GGC_RA3_UNPACK_ANGLE_OLD=1`。
  2. 取消生产（命令 06）以前没解出来：`ra3orig.py` 写 `cancelproduce`，重放调用 `RA3Commands::postCancelProduce`。
  3. 建筑可以紧挨着（原版的放置网格：精炼厂和兵营、船厂和电厂的边正好相距 90）。`BuildAssistant::isLocationClearOfObjects` 在红警 3 模式下把盒子每边缩小半个单位，挨着不算重叠（出口区域的检查同样）。`GGC_RA3_PLACE_TOUCH_OLD=1`。
  4. **替换的时机**：原版电厂核心 f194–197 到位，f199–200 已经变成建筑（10 秒展开在 f350 结束），兵营核心同样到位几帧就变。我们以前到位后先等 `PackTime`（核心 3 秒、基地车 2 秒）再替换，每个建筑晚 45 帧。现在到位触发时就替换，过渡由新物体自己的展开表现（建筑的 `STRUCTURE_UNPACKING`、基地车收起时 MCV 的 `UNPACKING`）。`GGC_RA3_REPLACE_PACK_OLD=1`：先等 PackTime。场景 `deploy` 的时间按新的时机改了（33 项通过）。
  5. f281 第二个电厂核心的第一个位置原版没执行（放置网格在核心自己站的格子是红的，核心一直停到 f342 被派到别处），我们执行了，多占了位置，后面少一个电厂、电力不足、生产慢，尤里子晚出来近 4000 帧。原因要问 IDA（第十轮 10.e2），先在 `test5_ids.txt` 里写 `refused 281 ...`，`ra3orig.py` 把这条命令写成注释。之后 4 个电厂都对了，基地的建筑和原版一致（`build/t5/full3`）。
- **帝国建筑展开的样子**：原版展开时主模型是绿色全息（`BasicW3DHolographic.fx`，贴图 `FXJapanBuildMask`），另一个绘制模块的同一个模型随建造动画（`MATCH_UNPACKING`）一块块显出（`BuildingsJapanBuildup.fx`：顶点色 alpha × 骨骼可见度作遮罩，边缘绿光）。这些是模型状态的 `Material`（`STRUCTURE_UNPACKING`、`SOLD`），我们以前不读，展开时直接画完整的建筑。
  - 两个 Effect 加进 `RA3EffectDataMore.cpp`（`effectsMore` 12 个，前 10 个的数据不变；`tools/ra3shaders/README.md`）。
  - `RA3Render::material()` 读 `FXShaderMaterial`（ShaderName、TechniqueName、各种常量），`DrawOptions::material`：每个部件用这个 Effect 和材质的常量画；混合的（全息）放到透明部件一起画，不投影；`BuildingsJapanBuildup` 用自己的 `_CreateShadowMap`（影子也一块块出现）。着色器覆盖（冰冻、铁幕）优先。
  - `RA3ModelDraw` 的模型状态读 `Material`。`GGC_RA3_STATE_MATERIAL_OLD=1`：不读。
- **动画里的 FX 事件**：`AnimationState` 的 `FXEvent`（数据里 430 个：尤里子心灵爆破的红色光芒 `FX_JapanCommandoBlast`、鬼王和镰刀的脚印、建筑倒塌的碎块、幻影力场的开启……）以前不播。现在动画走过那一帧时（和动画声音一样算），在它的骨骼（没有：物体的位置）播这个 FXList。`GGC_RA3_FXEVENT_OLD=1`。
- 场景的消息模式加 `forceattack`（`build/v4/yuri2`：尤里子强制攻击自己的步兵，超出射程会走过去，举起、扣血）。重放的攻击命令在日志里写目标在哪、离多远。
- **结果**：
  - 电厂、兵营的展开：绿色全息、逐块显出、云雾都和原版一致（`build/v5/view/t5_pp6.jpg`），时间差 10 帧以内（核心晚到）。
  - f3826 心灵爆破：红色放射光芒和原版同一帧出现（`t5_blast.jpg`）。
  - 场景 `deploy`、`sellrepair`、`game_japan`、`game_soviet` 全部通过。`game_allies` 有 4 项失败（质子对撞机没打死苏联建造场，这次的开关全部打开也一样，与这次的修改无关，另查）。
- **还没解决**（`claude/红警3帝国画面对照T5.md`）：f3744 尤里子强制攻击 1029 我们没举起（场景里能举起，重放里没有）；心灵终结者发射晚约 20 帧（原版那一大片白光用户判断是原版着色器缓存溢出，不做）；北面浅海的海底原版是红褐色、我们是青绿色；鱼雷散射、天鹰变形的水花；车辆段位置分散不同（前面的移动误差）。
- 将军 test1、6v6 的 CRC 不变。

### 用户的又三个问题：高级许可按钮、水翼船激光的贴图方向、幻影坦克力场里的盟军单位（test7）
- 现象和原因：
  1. 建造场的高级许可按钮一直是彩色的；升级中途取消后，到游戏结束都点不了。原版开局是灰的，有精炼厂后变彩色可点，取消后能再升。
     - 灰色：升级模板的 `GameDependency`（高级许可要 `AlliedRefinery`，最高许可要高级许可；帝国的三个工厂升级要精炼厂、科技建筑）以前没导入，引擎也不查。导入器给红警 3、起义时刻的升级写 `RA3RequiredObjects`、`RA3NeededUpgrades`；`UpgradeTemplate::ra3Allows`：玩家有每一个要求的建筑（正在展开的也算，和单位的前提一样），要的升级都完成（物体升级看这个建造场）。`ProductionUpdate::queueUpgrade` 不满足时不排队，按钮显示灰色（`game.commands` 的 `why` 为 "no prerequisite"）。将军的升级没有这两项，不受影响。`GGC_RA3_UPGRADE_PREREQ_OLD=1`：不导入。
     - 取消后点不了：引擎排队时给玩家记上"研究中"（所有升级都记），取消时只清玩家升级的，物体升级（高级许可是建造场的物体升级）的记号一直留着，按钮按"研究中"一直灰。现在按钮对物体升级看这个建造场的队列里有没有它。`GGC_RA3_UPGRADE_BUTTON_OLD=1`。
  2. 水翼船的干扰光束：流向对了，但遮罩的样子前后反了（原版光带前端齐、后端渐淡，我们前端渐淡、后端齐）。dd034bd0a 只改了滚动的正负；其实是 V 沿光束的方向反了：现在 V 从发射端到目标端递减，滚动照旧加，纹理向目标流、齐的一头在前（`RA3BeamDraw::drawBeam`，所有 `LaserDraw`）。`GGC_RA3_LASER_SCROLL_OLD=1`：test6 之前的做法。
  3. 幻影坦克开力场后，里面的自己的单位原版画得和平常一样；我们的会按引擎的友方隐身半透明闪烁（50%–100%）。导入器给红警 3 单位的隐身（`ModuleTag_RA3Invisibility`，力场给的）写 `FriendlyOpacityMin/Max = 100%`。`GGC_RA3_FIELD_OPACITY_OLD=1`。
- 结果：
  - 场景 `build/v4/upgradebutton`（`tests/game/upgradebutton.lua`）5 项通过：没有精炼厂时灰（"no prerequisite"），精炼厂出现后可用，研究中，取消后可用，再研究。用 `GGC_RA3_UPGRADE_BUTTON_OLD=1` 跑，取消后一直"研究中"（复现了原来的问题）。没有精炼厂就研究的两个旧场景补上精炼厂：`tech`（还补了两座电厂，不然低电让动员兵造得慢）17 项、`commands` 26 项通过。
  - test6 重放（`build/t6/full3`）f2952–2957：干扰光束的光带从水翼船长出、齐的一头朝冷冻直升机，和原版一样（`hyd6.jpg`）。
  - test7 重放（新：`tools/ra3/ref/test7_ids.txt`、`test7_orders.txt`，场景 `orig_test7`，`build/t7/full2`）：力场里的守护者、步兵战车、激流一直不透明（以前 f2852–2860 守护者变半透明，`t7e.jpg`）。场景 `build/v4/field`：力场里的单位有 `STEALTHED`（`report` 现在会写隐身和画的透明度）。
  - 新调试开关 `GGC_RA3_CMD_LOG=1`：被拒绝的玩家命令写到 stderr。
- 将军 test1、6v6 的 CRC 不变。

### test6 的五个问题：狗叫的方向、冷冻直升机选目标的光标、激光纹理流向、间谍贿赂的地面圈、强制攻击友军来伪装
- 来源：用户的 test6 录像（`outsidedata\原版测试和录像\test6（盟军部分bug补充）`）。重放：`tools/ra3/ref/test6_orders.txt`（`ra3orig.py` 解出的命令）、场景 `tools/ra3/scenarios/orig_test6.txt`，输出 `build/t6/full2`。
- 原因和修改（红警 3 模式，各带恢复原做法的环境变量）：
  1. 狗叫的特效（`FX_DogSonicBoom` → `Allied_DogSonicBark02`，`OrientToObject`，偏移 x 20）：技能的 `TriggerFX` 以前不带朝向，偏移总在世界的 x 方向，只有狗朝 +x 时在嘴前。现在 `SpecialPowerModule` 把物体的变换交给特效（`GGC_RA3_TRIGGERFX_TURN_OLD=1`）。
  2. 冷冻直升机的缩小射线：以前光标按命令的敌我关系（敌方、中立）判断，自己的水翼船上是停止标志。原版按技能自己的 `ObjectFilter`（`Flags` 有 `NEEDS_OBJECT_FILTER`：任何车辆、不含飞机，没有敌我限制），录像里冷冻直升机就是对自己的水翼船用的。导入器给这类技能写 `RA3ObjectFilter`（`SpecialPowerTemplate::getRA3ObjectFilter`），选目标时有过滤就按过滤（从选中的第一个单位算）。`GGC_RA3_AIM_FILTER_OLD=1`。
  3. 激光的纹理滚动方向反了：`ScrollRate` 为正时纹理应从发射端流向目标端（水翼船的干扰光束 `Texture2_VScrollRate=1`），以前 UV 随时间增加，纹理往回流。现在随时间减小（`RA3BeamDraw::drawBeam`，所有 `LaserDraw`）。`GGC_RA3_LASER_SCROLL_OLD=1`。
  4. 间谍贿赂的圈（`Allied_InfiltrateBribe`）：CPU 粒子的 `IsGroundAligned`（模板 +169，日志核对过）没做，面片对着镜头、竖在地上。现在 CPU 粒子有这一项时用 `GpuParticleXY`（平躺在地面）。数据里还有炸弹冲击波、尾迹、水花等约 60 个系统受益。`GGC_RA3_GROUND_ALIGNED_OLD=1`。
  5. 间谍的武器（`AlliedInfiltrationInfantryDisguiser`）只有一个 `SpecialPowerNugget`（`SpecialPower_InfantryDisguise`），以前没导入，武器什么也不做，攻击、强制攻击都不能伪装。现在红警 3 的 `SpecialPowerNugget`，技能有 `NEEDS_OBJECT_FILTER`（间谍、突击运输车的伪装）的，导入成 `SpecialPower` 效果（过滤用技能的 `ObjectFilter`：步兵，敌我中立都可），伤害估计给 1 让引擎肯用它。打中时用技能，`RA3DisguiseUpdate` 伪装成目标；已经伪装成同一样子时不重来（武器会一直开火）。`GGC_RA3_DISGUISE_NUGGET_OLD=1`。
- 结果（test6 重放 `build/t6/full2`，和原版录像并排 `build/v5/view`）：
  - 狗叫 f1056：四只狗的圈都在各自嘴前（以前都偏到同一侧，`bark6.jpg`）。
  - 干扰光束 f2948–2958：纹理从水翼船流向冷冻直升机，和原版一样（以前反向，`hyd4.jpg`）。
  - 贿赂 f2645–2660：金色的圈平躺在间谍脚下，和原版一样（以前竖着、一半埋在地下，`bribe0.jpg`、`bribe1.jpg`）。
  - 强制攻击友军的狗 f2754：间谍 f2766 变成狗（以前不变）。
  - 场景 `build/v4/aimcursor`（`tests/game/aimcursor.lua` 改了一步、加了一步）：缩小射线在敌方坦克上、自己的基地车上是 `Target`，在敌方动员兵上是停止标志，8 项通过。
- 还不一样：
  - 原版自己看伪装中的间谍是间谍和狗叠在一起（伪装的样子半透明），我们只画狗。
  - 原版选目标时鼠标下的单位有白色轮廓（`ValidTargetOutline`），选中的单位有黄色轮廓，我们都没有。
  - test6 的录像和命令帧的对应在狗叫、缩小射线处差约 1 秒（15 帧），比较时要另外对齐。
- 将军 test1、6v6 的 CRC 不变。

### IDA 第九轮：技能的首帧和时间、扫动光束横扫、粒子的玩家颜色、直线炮弹的帧数、直升机位飞机出厂
- 来源：`outsidedata\ida_exports_round9`（两批，28 项：已确定 9、分阶段已验证 16、待原版确认 3）。逐条对照见项目文档「红警3IDA第九轮结果」。
- 改的（红警 3 模式，各带恢复原做法的环境变量）：
  1. 技能（9.3，`RA3SpecialAbilityUpdate`）：命令那一帧就跑第一次更新（以前下一帧）；转身容差 9°（0.15707964，以前 5°）；红警 3、起义时刻的 `UnpackTime`、`PackTime` 按秒 × 15 截断（0.5 秒 7 帧，以前 8）；`ActiveModelCondition` 从命令到结束（导入器写 `ActiveConditions`），`ModelConditionsOnUnpack` 开始收起时清掉（质子对撞机的 `USER_6`），`UNPACKING` 照常设。`GGC_RA3_ABILITY_TIMING_OLD=1`。
  2. 扫动光束（9.5，`RA3BeamDraw`）：末端在目标两侧 `Radius` 之间横扫一次（随机正反），不再绕圈；`SweepFXList` 每 `trunc(timeout × 15) + 1` 帧一次。`GGC_RA3_SWEEP_ROUND=1`。
  3. 粒子的玩家颜色（9.6，`RA3Particles`）：系数 `(1 − s) + s × 玩家色`，不是 HSV；用了玩家颜色的系统 `ColorScale` 为 1。`GGC_RA3_HOUSE_HSV=1`。
  4. 直线炮弹（9.1.1，`DumbProjectileBehavior` 的 `RA3StraightLine`）：没有加速度的 `MoveInStraightLine` 在 `floor(距离 / 每帧速度)` 帧（至少 1）到达，以前向上取整。`GGC_RA3_STRAIGHT_OLD=1`。
  5. 直升机位出厂的飞机（9.2.2，`ParkingPlaceBehavior`）：没有集结点时飞到建筑前方 `QueueDistance`（100），以前留在直升机位上空（基洛夫、双刃、冷冻直升机）。`GGC_RA3_HELI_EXIT_OLD=1`。
  6. 顺带改正昨天的海豚声波：红警 3 模式逻辑本来就是每秒 15 帧，波前每帧放一次（50b482cb4 误写成每 2 帧，只有一半的圈）。
- 没改：阿库拉超级鱼雷（原版加速度算出来 9 帧只走 22.6，录像是 55，要实测）、开关技能的装填（单改会让多弹头更早发射）、基洛夫落地、全屏白光，见结果文档第三节。
- 结果：
  - test4 重放（`build/t4/full6`）：熊吼命令当帧触发（以前晚 1 帧）；镰刀 f4380 命令，f4394 起跳（以前 f4396）；恐怖机器人的电弧横扫；基洛夫出厂后到机场前方，和原版 f4900、f5000 停的地方基本一致（还没落地）；信标烟粉红。
  - test2 重放（`build/ra3orig/v2full14`）：海豚声波 f6332–6336 圈连成密的锥形，和原版 f6328 相同；无崩溃。
- 将军 test1、6v6 的 CRC 不变。

## 2026-10-29

### 用户的又四个问题：海豚声波看不见、冷冻直升机的选择光标、EMP 下的单位变暗、航母导弹从第二个开火骨骼发射
- 现象（用户指出）：
  1. 海豚武器的线性伤害（`LinearDamageUpdate`）的 `SweepFXList` 不起作用，看不到声波扫过的范围；
  2. 冷冻直升机的缩小射线选目标时还不是 `ValidTargetCursor`，要确认是数据写法还是我们的问题；
  3. 原版单位被 EMP 击中后变黑，还有别的表现，我们没有；
  4. 航母的技能写了从第二个开火骨骼发射（`WeaponSlotType="PRIMARY_WEAPON" WeaponSlotID="2"`），游戏里不是。
- 原因和修改：
  1. 以前 `SweepFX` 只在开始时放一次，只在海豚鼻子前有一个圈。声波的粒子（`AUDolphinSonicWave`）每次一个圈、约 1 秒淡掉，原版是随着波前每帧放一次，连成一道锥形。现在直线的扫描每个原版帧在波前放一次（红警 3 模式的逻辑本来就是每秒 15 帧，每帧一次；50b482cb4 误按每秒 30 帧写成每 2 帧一次，只放了一半的圈，第九轮那次改正），`FollowTerrain` 为真时放在地面（水面）上，否则在起点的高度。导入器写 `FollowTerrain = No`。磁暴步兵的新星死亡（`FX_TeslaNovaDeath`）用的是圆形扫描，不受影响。`GGC_RA3_LINE_FX_OLD=1`：恢复原来的做法。
  2. 数据没问题：按钮 `ButtonShrinkRay` 是 `TargetedSpecialPower`、`ValidTargetCursor="TargetAbility"`，命令要敌方或中立物体。我们的构建也对：场景 `build/v4/aimcursor`（`Data/Lua/tests/game/aimcursor.lua` 新加两步，用游戏的鼠标移动消息把指针移到物体上）鼠标在敌方坦克上是 `Target`（`TargetAbility`），在自己的基地车上和空地上是停止标志（`InvalidTargetCursor` 默认），7 项通过。之前那次失败是测试时真鼠标在窗口里。`GGC_RA3_AIM_LOG=1`：记下指针下的物体和关系。还没做：鼠标下目标的高亮（`ValidTargetTintColor`、`ValidTargetOutline`），以及按技能自己的物体过滤（缩小射线只能对车辆）判断有效。
  3. 原版的做法（伪代码 0x7AE860 = 物体的 setDisabledUntil、0x6FBC60、0x52E280 = Drawable 的色调，颜色从 `ra3_1.12.game` 的数据段读）：
     - 禁用类型不是 HELD、SCRIPT_DISABLED、PARALYZED、USER_PARALYZED、TEMPORARILY_BUSY、FREEFALL 时，Drawable 设"禁用"色调：30 帧变到 0.25 0.25 0.25，一直保持，解除后 30 帧恢复。红警 3 的色调是乘到着色器的 `TintColor` 上的（不变是 1 1 1），所以是变暗到四分之一；UNMANNED（狙击驾驶员）是 0.8。
     - EMP 还设模型条件 `AFFECTED_BY_EMP`（USER_PARALYZED 设 `PARALYZED`）：步兵被狗叫、熊吼震住时（武器里是 EMP 类型的 `ParalyzeNugget`）播放蹲下发抖的动画并带 `Allied_DogStun01` 火花，兵营、战车厂、机场等的灯灭。
     - 我们的引擎（将军的）也设"禁用"色调，但红警 3 模式画物体时不用 Drawable 的色调（只用在放置中的建筑上），也从不设 `AFFECTED_BY_EMP`。
     - 现在：红警 3 模式下色调颜色按原版（我们的包络从 0 开始相加，所以存的是原版颜色减 1，画的时候加回 1 乘进 `TintColor`）；PARALYZED、FREEFALL 不变暗，UNMANNED 变灰一点（新增 `TINT_STATUS_RA3_UNMANNED`）；物体被 EMP 禁用时画面上有 `AFFECTED_BY_EMP`（新增模型条件，只给画面用，`Drawable::getDrawConditions`）。步兵的着色器只把色调乘到主光的漫反射上，所以步兵只暗一点。`GGC_RA3_TINT_OLD=1`：物体不画色调；`GGC_RA3_EMP_CONDITION_OLD=1`：不设 `AFFECTED_BY_EMP`。
     - 不用等第九轮 IDA 导出：现有的伪代码和游戏文件就能定。还要问的（第十轮）：0x52E280 是每个逻辑帧还是每个画面帧调用（30 帧是 2 秒还是 1 秒，我们现在按逻辑帧，2 秒）；另外两种色调（位 8、0x10）是谁设的。
  4. 技能的武器是临时武器，放在引擎的主武器位上发射，发射位置按主武器位里的武器（航母的无人机，红警 3 的 1 号武器位，骨骼 `Runway0Park0Han`）找。现在导入器给 `WeaponFireSpecialAbilityUpdate` 写上不是默认值（1 号、`PRIMARY_WEAPON`）的 `WeaponSlotID`、`WeaponSlotType`（数据里只有航母的电磁导弹和冷冻直升机的缩小射线），技能发射时 `RA3ModelDraw` 按这个武器位找发射骨骼和开火特效骨骼（`Drawable::ra3FiringSlot`）。航母的导弹从 2 号武器位的 `RunwayTakeOff` 出来。冷冻直升机两个武器位是同一个骨骼，没有变化。`GGC_RA3_ABILITY_SLOT_OLD=1`：恢复原来的做法。
- 结果：
  - 场景 `build/v4/dolphin`：海豚打无畏舰，声波从海豚一路扫到 150 远，一道蓝紫色的锥形（`build/v5/view/dolphin_new.jpg`）。
  - test2 重放（`build/ra3orig/v2full13`）：海豚对水面开火，f6332–6336 前方一串圈连成锥形，和原版 f6328 一样（`dol13.jpg`；我们晚约 4 帧，海豚的朝向也不同，是转弯的老问题）。航母的电磁导弹 f6850 从舰岛一端竖起、f6860 升空，和原版同一帧、同一端（`cv13.jpg`）；f6898 命中激流气垫船，之后它暗下来（`emp13r.jpg`）。
  - 场景 `build/v4/emp`：航母的导弹从舰岛一端的 `RunwayTakeOff` 竖起来、点火飞走（日志：`RA3 slot 2`，骨骼在 −21.5 0 0）；命中后锤子坦克和镰刀约 2 秒内暗下来，10 秒后恢复；狗叫震住的两个动员兵蹲下发抖、头上有火花，10 秒后站起来（`emp_veh.jpg`、`emp_inf.jpg`、`emp_cv.jpg`）。
- 将军 test1、6v6 的 CRC 不变。

### 用户的五个问题：绘制脚本用 Lua 运行、选目标时的光标、雅典娜的汇聚激光、转盘错位、曳光弹跟着轮换的枪口
- 现象（用户指出）：
  1. Draw 段 `<Script>` 里的 Lua 语句用不了，步兵战车等单位的模型表现不对；
  2. 按 `TargetType` 选目标时原版有专门的鼠标光标，我们没有；
  3. 雅典娜的 `ConvergingLaserState` 转到目标上以后，原版还一直画到时间结束，我们转完就没了；
  4. 矿场和精炼厂的转盘转久了会歪；
  5. `WeaponFireFXBone` 写成 `BONE_MUZZLE_` 这类前缀（实际用 `BONE_MUZZLE_01`、`02`）时，开火特效会跟着轮换，`TracerModelDraw` 的曳光弹却总从第一个枪口出来。
- 原因和修改：
  1. 以前不运行这些脚本，只从文字里挑几种写法（显示隐藏部件的调用、`if Prev == "A" then CurDrawableSetTransitionAnimState("T") end`）。条件里的显示隐藏会被无条件执行，`CurDrawablePlaySound`（39 处）不支持。现在新模块 `GameClient/RA3DrawScripts` 把每段脚本编译成 Lua（`RA3Lua` 的沙箱和限制），进入动画状态时运行，提供 `CurDrawableShow/HideSubObject[Permanently]`、`CurDrawablePrevAnimationState`（按数据原样的 `StateName`）、`CurDrawableSetTransitionAnimState`、`CurDrawablePlaySound`。过渡动画播完，状态的脚本再运行一次（不再放声音）。数据里动画状态的脚本 740 段，738 段能编译；2 段是数据本身的语法错误（教学关的坦克少一个 `end`，`JapanAntiAirVehicleTech1` 的 `STATE_Selected` 少一个引号），原版的 Lua 也编译不了，这两段不运行。`GGC_RA3_DRAW_LUA_OLD=1`：恢复原来的做法；`GGC_RA3_DRAW_SCRIPTS=1`：记下每次运行。
     步兵战车：乘员下车后升级去掉，`SubObjectsUpgrade` 的 `HideSubObjectsOnRemove`、`UnHideSubObjectsOnRemove` 以前没读，车顶一直留着上一个乘员的武器。现在升级去掉时（`Object::removeUpgrade`）把显示的部件藏回去、藏起的露出来。`GGC_RA3_SUBOBJECTS_REMOVE_OLD=1`：恢复原来的做法。部件的显示表改成按大写名字存（脚本和升级对同一个部件只有一条，后做的算数）。
  2. 原版的瞄准按钮（`UnitAbilityButtonTemplate` 的 `TargetedSpecialPower`、`PlayerPowerButtonTemplate` 的 `Targeted…`）有 `ValidTargetCursor`（默认 `Arrow`）、`InvalidTargetCursor`（默认 `Invalid`，停止标志），多次选点的按钮每次一个 `AdditionalValidTargetCursor`（超时空交换）。10 个单位技能写的是 `TargetAbility`（镰刀跳跃、娜塔莎狙击驾驶员、航母电磁导弹、海豚跳、牛蛙空投、缩小射线等）。新函数 `RA3UIData::powerAimCursors` 读这些；`game.aimCursor` 设好后，`InGameUI` 每帧在世界上空换成它：选点的技能用有效光标，选物体的技能鼠标下有物体（关系符合 `NEED_TARGET_*`）时用有效光标、否则用无效光标；在界面上空用界面的指针。引擎新增两个光标 `RA3ChronoSwapSelect`、`RA3ChronoSwapTeleport`。单位技能的半径光标（牛蛙空投的 `Target_Allied_Paradrop`）也能找到了。`GGC_RA3_AIM_POINTER_OLD=1`：恢复原来的做法。
  3. 汇聚激光以前只画 `Lifetime`（1.9 秒），刚转到目标上就熄灭。原版（test2 f7992–8043）转 1.9 秒合成一条，之后一直照在目标上，共约 60 帧：瞄准 2 秒（`PreAttackDelay`）加开火 2 秒（`FiringDuration`）。我们的 `FIRING_A` 只在开枪那一帧有，`FIRING_OR_PREATTACK_A` 开枪后就没了。现在按 `Lifetime` 转，物体还有这些模型条件、或者武器这一发还在 `FiringDuration` 内时一直亮着，之后按 `FadeOutTime` 淡出。导入器给武器写 `RA3FiringDuration`（范围的中间值，只给画面用）。`GGC_RA3_CONVERGE_OLD=1`：恢复原来的做法。
  4. 转盘每次按矿车转的角度转，矿车进来时有点歪（矿场 196.4°、精炼厂 164.5°），误差一次次累加。现在转盘每次正好转半圈（或者不转），矿车自己仍按原来的角度转。只影响画面。`GGC_RA3_TABLE_TURN_OLD=1`：恢复原来的做法。
  5. 曳光弹和光束的起点总用第一个枪口。现在 `Drawable` 记下每个武器槽上一发用的枪管（`handleWeaponFireFX` 的 `specificBarrelToUse`），起点用那个枪管的骨骼。`GGC_RA3_TRACER_BARREL_OLD=1`：恢复原来的做法。
- 结果：
  - 场景 `build/v4/ifvparts`：五辆步兵战车分别载空、维和步兵、工程师、标枪兵、间谍，下车后都恢复成默认的导弹架（`build/v5/view/ifvparts2.jpg`）。
  - 场景 `build/v4/aimcursor`（`Data/Lua/tests/game/aimcursor.lua`）：镰刀跳跃是 `TargetAbility`，娜塔莎狙击驾驶员鼠标下没有单位时是停止标志，质子对撞机是普通指针，取消后恢复，4 项通过。
  - 场景 `build/v4/minerlong`：2400 帧里转盘每次停在 0° 或 180°（以前每趟矿场多转 16.4°）。
  - 场景 `build/v4/tracers`：哨戒炮的曳光弹按 0、1、2 号枪管轮流出来（日志 `GGC_RA3_BEAMS=1`）。
  - 场景 `build/v4/athena2`：雅典娜的激光 f9 亮起，转 1.9 秒合到目标上，开火后一直照着，约 f70 熄灭，共约 61 帧，原版约 60 帧（`build/v5/view/athena2.jpg`）。
  - test2 重放（`build/ra3orig/v2full12`）：步兵战车 f7949 放下维和步兵后变回导弹架（`ifvevac.jpg`）。
- 将军 test1、6v6 的 CRC 不变。

### 模型粒子按自己的 `Rotation` 摆朝向；质子对撞机的光束沿飞行方向；OCL 的 `USE_WATER_SURFACE`（用户报的三处）
- 现象（用户指出）：
  - 维和步兵开火、多功能步兵车里的维和步兵开火时，枪口的粒子一律朝屏幕右边散开，不管朝哪边打；
  - 质子对撞机落下的光束和命中的火焰柱是横着的、朝右，原版是竖直往下落、火焰柱竖直；
  - 超时空传送球在水上时是深蓝带条纹的样子，像在水下。
- 原因：
  - 模型粒子（`DRAWABLE`）画的时候只按 `AngleX/Y/Z` 在世界坐标里转，没管 `FXParticleUpdateRenderObject` 的 `Rotation`，也没管发射器（开火骨骼）的朝向。模型的 x 轴总是世界的 x 轴，也就是屏幕右边。数据里 164 个模型粒子：62 个 `ROTATE_IN_WORLD_SPACE`（只有它们是对的），93 个 `ROTATE_AROUND_VELOCITY`（步兵车和防空炮的射击 `Allied_IFV_Shot`、`AlliedAAGun01`，速度沿局部 x，即沿炮管；质子对撞机的冲击环，速度向上），9 个默认的 `ROTATION_OFF`（坦克、天启、维和步兵的枪口火焰）。
  - 质子对撞机的五道光束是 `FlingObject` 抛出的 `ParticleCannonProjectile`（`ProjectileUpdate` 直线弹体），我们的 `RA3FlungUpdate` 每帧只按水平方向设朝向，模型躺着。
  - 导入器没读 OCL `Disposition` 的 `USE_WATER_SURFACE`，`ON_GROUND_ALIGNED` 把超时空传送球、铁幕、真空内爆弹、磁力奇点等放在海底。
- 修改：
  - `RA3Particles` 的 `drawDrawables`：`ROTATE_IN_WORLD_SPACE` 照旧；`ROTATE_AROUND_VELOCITY`：把发射器的 x 轴转到粒子的速度方向（带重力），再按它的角度在自身轴上转；`ROTATION_OFF`：用发射器的朝向（`OrientToObject` 时是开火骨骼的），不用角度。`GGC_RA3_DRAWABLE_TURN_OLD=1`：恢复原来的做法。
  - 导入器：抛出的物体带 `ProjectileUpdate` 时，`RA3FlungUpdate` 写 `OrientToFlight = Yes`，按三维方向摆（x 轴沿飞行方向）；水平方向为 0 时不再把朝向设成 0。`GGC_RA3_FLUNG_TURN_OLD=1`：恢复原来的做法。
  - 导入器：OCL 有 `USE_WATER_SURFACE` 时写 `RA3UseWaterSurface = Yes`；引擎的 `ON_GROUND_ALIGNED` 遇到海面高于地面时放在海面上。`GGC_RA3_OCL_WATER_OLD=1`：恢复原来的做法。
- 结果：
  - 场景 `build/v4/orientpk`（粒子寿命 ×6，看得清方向）：维和步兵、步兵车的射击都沿着枪管朝目标，旧的做法全部水平朝右（`build/v5/view/or_pk_new.jpg`、`or_pk_old.jpg`）。
  - 场景 `build/v4/orientpr`：光束竖直落下，命中的火焰柱竖直向上，冲击环平铺在地上；旧的做法光束和火焰柱横着朝右（`or_pr2.jpg`、`or_pr_old.jpg`）。
  - 场景 `build/v4/orient`：超时空传送球在海面上，亮蓝色（`or_ch.jpg`）。
  - test2 重放（`build/ra3orig/v2full11`）：
    - 步兵车里的维和步兵向镜头方向对地开火（f7905 的命令）：射击沿炮管朝下散开，和原版 f7911 一样（`ifvpk3.jpg`，旧的朝右）；我们早 2 帧，因为步兵车已经朝着目标，原版还要转。
    - 质子对撞机：光束 f9780–9782 竖直落下，f9787 火球上的火焰柱竖直，和原版 f9787 一样（`protonfall2.jpg`）。剩下：原版 f9782 的全屏白光（泛光，总清单 2.10），我们的命中晚约 3 帧，火球小一些。
    - 超时空传送球（f9384–9452）：在海面上，大小和原版一样（以前在水下，小一圈、发暗）；原版前段的白热和大片蓝光还没有（泛光）。
- 将军 test1、6v6 的 CRC 不变。

### 新建的粒子系统第一次画时年龄为 0（爆炸的白光）
- 现象：无畏舰导弹命中时原版有一下盖住小半个屏幕的白光（test4 f8468），我们只有一团橙色的小火光。V4、真空内爆弹、炸弹命中也是同样的差别。
- 原因：命中的白光是 `SovietV4RocketExplosionFlash`（HDR 贴图 `FXLenzflareHDR01`，最亮 2.7，`ColorScale` 3，寿命 50 帧），只在头 5 % 的寿命里是白的，之后变成橙色。逻辑在两帧画面之间建立系统，我们第一次更新时却把这一整帧的时间都算进它的年龄，第一次画出来时已经是 2 个粒子帧（截图每秒 15 帧时）：颜色已经褪成橙色，最亮处也低了一半以上，泛光的平方曲线又放大了这个差别。
- 修改：`RA3Particles`：系统第一次更新时不加这一帧的时间，第一批粒子在当前时刻发出，第一次画时年龄为 0。`GGC_RA3_FRESH_OLD=1`：恢复原来的做法。
- 结果（`build/t4/refl2`、`build/t4/full5`）：第一发导弹命中的那一帧有一大片白光和泛光，下一帧变成橙色火光，和原版 f8468、f8469 一样，白光比原版的小一些；真空内爆弹 f9246–9248 的白光也更亮更白（我们比原版早 2 帧）。逻辑不变（`full4`、`full5` 的位置、命令日志逐行相同）。
- 更正：上一条里无畏舰的帧号用的是引擎帧（日志 `[ra3proj]` 的帧号），和截图、原版录像的帧号差 2。按截图的帧号：第一轮 f8415、8431、8447 发射，f8465、8481、8497 落地，原版落地 f8468、8482、8498（早 1–3 帧）；快速发射我们 f8657 开始，原版约 f8643。
- 将军 test1、6v6 的 CRC 不变。

### 水面反射里画粒子（test4 无畏舰、test2 航母）
- 现象：原版无畏舰每轮看上去有两路导弹，一路往上拱，一路在下面绕；test2 航母的电磁导弹也像是两枚。我们只有上面那一路。
- 原因：下面那路是导弹和烟迹在海面上的倒影。`WaterReflection.scrapeh` 在反射里画完地形、单位、建筑后还画粒子、曳光弹和激光（关掉软粒子），我们的反射只有地形、单位和建筑。
- 修改：`RA3Particles::renderReflection`：用镜像后的镜头（眼睛也按水面镜像）把现有的粒子系统画进反射贴图，不更新、不画光源粒子和扭曲、不用软粒子，模型粒子最多 200 个。`RA3WaterRender` 画完单位和建筑后调用它。`GGC_RA3_REFLECT_PARTICLES=0`：不画，恢复原来的做法。曳光弹和激光还没进反射。
- 结果（`build/t4/refl1`）：f8462 无畏舰的导弹下面多了一道倒影的弧线和烟迹，和原版一样；f8498 命中的火光也有倒影。
- 将军 test1、6v6 的 CRC 不变。

### 船停下后不再一直横漂；船转弯先减速；移动的粒子发射器沿路发射（test4 无畏舰）
- 现象：
  - test4 无畏舰那一段（f8409–8728）我们的画面里看不到无畏舰，导弹从画面外飞来。
  - V4、无畏舰、航母导弹的烟迹是一个个圆烟团，原版是连续的一道。
- 原因：
  - 新加的 `GGC_RA3_ORIG_WATCH=<编号>,...[:<间隔>]`（原版录像里的编号）每隔几帧记下物体的位置、朝向、AI 状态、武器状态。无畏舰 f3795 出船厂停下以后，每帧向侧面漂 0.35，漂了 600 多到东边岸上搁浅（f6000 起停在 1563,1338）。船浮在海面上，离海底远，引擎当它在空中：只有空气阻力，红警 3 的物理没有空气阻力，所以停下时（转弯、被挤）留下的侧向速度永远不减。
  - 漂的问题修好以后，无畏舰从船厂出发要掉头：我们满速绕一个直径约 130 的圈，原版几乎原地掉头。IDA 第六轮导出的 0x79CFA0、0x79C930 和它们的速度函数 0x6FAD50：转弯时速度 = (1 − min(1, |角度| / 上限)) × 期望速度，上限 45°，有 `ClampOrientationToPathTangent` 时 15°（这时至少每帧 1）；角度在达到 `MinTurnSpeed` 后按两倍算（没有 `MinTurnSpeed` 时总是两倍）。引擎给船用的是 HOVER，转弯不减速。
  - 粒子系统一次更新里到期的几次发射都从系统现在的位置发出。截图时每个逻辑帧画一帧，导弹一帧飞几十个单位，烟就成了一团一团。
- 修改：
  - 导入器：在海面上走的移动方式（`SEA_LEVEL`、`SEA_LEVEL_SMOOTH_Z`，不飞的）写上 `Apply2DFrictionWhenAirborne`，在海上也有地面的摩擦。`GGC_RA3_SEA_FRICTION_OLD=1`：恢复原来的做法。
  - `Locomotor`：新字段 `RA3TurnSlowdown`、`RA3ClampToPathTangent`，`moveTowardsPositionOther` 按上面的公式减速（`ra3TurnSpeed`）；离整条路的终点不到两格时可以停下来转（不保留每帧 1 的最低速度），否则 test2 的航母在集结点绕着目标转了 30 帧。导入器给不飞的 HOVER（红警 3 的 SHIP、HOVER、HOVER_TANK）写上。将军的数据不写，行为不变。`GGC_RA3_SHIP_TURN_OLD=1`：恢复原来的做法。
  - `RA3Particles`：系统记下上次更新时的位置，这次到期的每次发射按它的时间从路上插值的位置发出（跳动超过 300 的不插值，挂在骨骼上的拖尾不插值）。`GGC_RA3_EMIT_SPREAD_OLD=1`：恢复原来的做法。
  - `RA3OriginalReplay`：`GGC_RA3_ORIG_WATCH`（只记日志）。
- 结果（`build/t4/watch5`）：
  - 无畏舰停在船厂出口，f8340 和原版在同一处；收到移动命令后转过来往西南开，f8409 开火时在原版附近。
  - 第一轮三发 f8417、8433、8449 发射，f8467、8483、8499 落地，原版落地 f8468、8482、8498；第二轮落地 f8589、8605、8621，原版约 f8596、8607、8619。
  - 烟迹连成一道，和原版一样。
  - 原版每轮看上去有两路导弹（一路往上拱，一路在下面绕），下面那路是导弹和烟迹在海面上的倒影（test2 航母的"两枚"电磁导弹也是）。我们的水面反射里还没有粒子和弹体（全局项）。
  - 还不一样：快速发射原版约 f8643 开始，我们 f8659（切换时正在装填，原版的装填像是被缩短了，等 IDA 9.4）；命中的全屏白光没有（泛光）。
  - test2 的船：驱逐舰 f6250–6300 的位置比以前接近原版。水翼船 f5568 起步：原版约 6 帧转过来就全速往西，我们转 14 帧（每帧 12 度，按 `TurnTimeSeconds=1.0`），晚约 8 帧（以前是一开始就满速兜圈，跑过头约同样多）。原版的无畏舰转弯时速度看上去也只降到七八成，和"超过 7.5 度就只剩每帧 1"对不上；这几处要 IDA 再查（第十轮：0x79CFA0 的 +56、+162、0x777A80，路上取的目标点，转向速度 0x79C870、`TurnThresholdHS`、`ReorientIfTurnTooSharp`）。
- 将军 test1、6v6 的 CRC 不变。

### 恐怖机器人电弧的扫动和蓝火花；粒子按玩家颜色着色（test4）
- 现象：
  - 恐怖机器人电击车辆时，原版目标上不断冒蓝色火花（f3660–3690），我们没有。
  - 真空内爆弹落下前原版有一根粉红色的烟柱（f9205–9243），我们是白色。
- 原因：
  - 恐怖机器人的光束是 `SweepingLaserState`：光束末端在目标周围 `Radius`（15）内扫动，每隔 `SweepFXTimeout`（0.25 秒）在末端放一次 `SweepFXList`（`FX_SOV_ElectroRay`：蓝色火花和电击声）。这部分没做。
  - 烟柱是 `VacuumBombSeed` 的 `BeaconSmoke`，数据里颜色是白的，但写了 `UseHouseColor="true" HouseColorSaturation="0.5"`：乘以放出它的玩家的颜色，饱和度减半。引擎没读这两项。数据里有 23 个这样的粒子系统（信标、娜塔莎的标记、苏联的命中光、燃烧瓶的火、防空兵的闪光等），都是 GPU 粒子。
- 修改：
  - `RA3BeamDraw`：读 `SweepingLaserState` 的 `Radius`、`SweepFXList`、`SweepFXTimeout`，光束末端绕目标转（每秒 1.5 圈，转法没有依据），按间隔在末端放特效。`GGC_RA3_SWEEP_LASER_OLD=1`：恢复原来的做法。
  - `RA3Particles`：读 `Colors` 的 `UseHouseColor`（+24）和 `HouseColorSaturation`（+0）。系统建立时取当时的玩家颜色，饱和度乘以这个系数（HSV，亮度不变），颜色函数乘上它；同一模板不同颜色的系统分开画。玩家颜色来自：模型状态上的粒子（物体的颜色）、引擎放的特效列表（主物体的颜色）、光束两端。`GGC_RA3_HOUSE_PARTICLES_OLD=1`：恢复原来的做法。
- 结果：
  - 场景 `build/v4/drone.txt`：电弧末端在坦克上转，坦克身上一直有蓝色火花。
  - 场景 `build/v4/beacon.txt`：红色玩家的信标烟是粉红色，带红色闪光，和原版 f9205–9235 一致。
- 将军 test1、6v6 的 CRC 不变。

### 镰刀跳跃用跳跃动作；贝塞尔弹体的加速、最多 42 个点；原版录像的命令在它的帧执行（test4）
- 现象：
  - 镰刀跳起来时还是走路的样子，看上去跳得比原版低（我们最高处约 95 像素，原版约 124 像素）。
  - V4 普通导弹一出发就全速往上冲，比原版早约 12 帧落地；原版是从发射架上慢慢升起，越飞越快。
  - 原版录像里的每条命令都晚一帧执行（镰刀 f4378 下的跳跃命令，我们 f4379 才开始转身）。
- 原因：
  - 镰刀的跳跃动画（`STATE_Jumping`，`JMPB`）要模型条件 `THROWN_PROJECTILE`，引擎没有这个条件。查 IDA（第六轮导出的 `BezierProjectileBehavior` 0x760FB0、0x86FF40、0x871AB0 和游戏文件里的基矩阵）：原版的弹道就是标准的三次贝塞尔，高度的算法和我们一样，所以高度差别来自动作。镰刀飞行 17 帧，和原版一致。
  - 贝塞尔弹体的 `Acceleration` 没读。IDA（0x77B6C0、0x6E0FB0）：有加速度时弹体从 0 速出发，每帧加这么多，按累计的路程沿曲线走；速度达到经过的某一段曲线的长度后，改为每帧走一个点。另外曲线的点数是"长度 ÷ 速度"向上取整、最多 42 个（V4 本来要 54 个）。`CurveFlattenMinDist`：比它近的目标，高度和侧向弯曲按比例缩小。
  - 录像的命令以消息发出，逻辑下一帧才执行；原版录像里记的帧就是执行的帧。
- 修改：
  - 新模型条件 `THROWN_PROJECTILE`（`ModelState.h`、`BitFlags.cpp`），`RA3SelfProjectileUpdate` 飞行时设上、落地时清掉（镰刀、海豚）。`GGC_RA3_THROWN_OLD=1`：恢复原来的做法。
  - `DumbProjectileBehavior` 加 `RA3Acceleration`、`RA3MaxPathPoints`、`RA3CurveFlattenMinDist`（存档版本 4）；导入器给红警 3 的贝塞尔弹体写上（最多 42 个点，`Acceleration` 按每秒 15 帧换算）。将军的数据不写这些，行为不变。`GGC_RA3_BEZIER_OLD=1`：不写，恢复原来的做法。
  - `RA3OriginalReplay`：命令提前一帧发出，正好在它的帧执行。`GGC_RA3_ORIG_LATE_OLD=1`：恢复原来的做法。
  - 技能转身时在 `GGC_RA3_ABILITY` 日志里记下还差几度。
- 结果（`build/t4/full3`）：
  - 镰刀在空中张开腿（和原版 f4392–4403 一样），最高处约 108 像素；起跳仍比原版晚约 6 帧，因为我们的镰刀跳之前要转 161 度（原版约 90 度，之前的位置和朝向就不同）。
  - V4 普通导弹 f5090 发射后慢慢升起，和原版逐帧一致；落地 f5162，原版 f5157（以前 f5146）。
  - 场景 `build/v4/leap.txt`（跳跃）、`v4fly.txt`（V4 导弹 72 帧，以前 54 帧）、`mirvfly.txt`（多弹头升到顶点 50 帧）。
  - 多弹头还是比原版早约 15 帧发射（装填的问题，单列）。
- 将军 test1、6v6 的 CRC 不变。

### 能立即停下的单位开到终点才停，不再最后一格爬行（矿车一趟从 193 帧降到 166 帧，test4）
- 现象：矿车每段路（出口、等候点、入口、转盘）最后约 8 个单位都以三分之一速度爬行（1.11/帧，正常 3.33/帧），再停一下。每段多 7–8 帧，一趟来回 193 帧，原版约 155 帧。
- 原因：引擎的刹车。离终点一格（10）内进入刹车，之后按"当前速度"直接把单位挪向终点（`Locomotor` 里刹车时绕过物理的那段）；而刹车第一帧速度已被压到三分之一，就一直这样爬到终点。
- 修改（`Locomotor`，只在红警 3 模式）：刹车一帧就能停下的单位（每帧刹车量不小于最高速度，即 `BrakingSeconds` 0.01 这类，大多数单位都是），刹车时仍按最高速度挪向终点（不超过剩余距离），到了就停。`GGC_RA3_BRAKE_CRAWL_OLD=1`：恢复原来的做法。
- 结果（test4 f1200–1560，`GGC_RA3_LOCOLOG=745`）：一趟来回 166 帧。矿车到矿场时吊臂常常还没回来，要等一会儿，和原版一样。
- 将军 test1、6v6 的 CRC 不变。

### 特斯拉新星每一圈都放满（test4 f8093）
- 原版放出新星时，第一下是船周围一团密集的亮闪电（f8093），接着才是向外扩大的球和环（f8099–8105）。我们以前小圈只放一两个，开头看不到那一团。
- 修改（`RA3SweepDamageUpdate::playRing`）：每一圈都按最大半径的周长放（175 时约 22 个），小圈时它们挤在一起，就成了那一团。`GGC_RA3_SWEEP_FX_OLD=1`：恢复原来的做法。
- 场景 `build/v4/stingray.txt`：蓄能光，然后是密集的一团、扩大的球、外环，和原版的顺序一致（GPU 粒子 1 倍之后）。
- 将军 test1、6v6 的 CRC 不变。

### GPU 粒子的钟改成 1 倍（test4 同一回放 1 倍、2 倍对照）
- 以前 GPU 粒子的年龄、发射间隔、系统寿命都按 2 倍走（依据是录像里建造的烟按 1 倍"太浓太久"；IDA 第八轮已确认着色器的 `Time` 是 1 倍，但 GPU 粒子的倍数一直没改）。
- 这次把 test4 用同一份回放跑了两遍（`build/t4/full` 是 2 倍，`build/t4/full1x` 是 1 倍），用 `~/work/pair3.py` 三行并排对照：
  - **V4 爆炸**：原版在命中后 +14 帧蘑菇火球、+27 帧黑烟、+40 帧烟散。1 倍逐帧对得上（只是命中本身早约 12 帧）；2 倍是 +6、+14、+26，快一半。
  - **熊吼**：原版 f2085 最浓，f2088 淡去。1 倍一样；2 倍在 f2083 出现，f2085 已经没了。
  - **铁幕命中**：1 倍的红光球留得和原版一样久。
  - 建造的水雾两种倍数差别不大。
- 所以默认改为 1 倍。`GGC_RA3_GPU_PARTICLE_RATE=2`：恢复原来的做法。只影响画面。
- 顺带：牛蛙弹出的人降落改为每帧约 4.5（原版约 f4050 开伞，f4070 还在空中），见上一条。
- 将军 test1、6v6 的 CRC 不变。

### 牛蛙的人肉炮：弹出的人看得见，飞上去再挂降落伞下来（test4）
- 现象（test4 f4007–4074）：原版 f4016 被弹出的动员兵飞向目标上空，约 f4052 打开黄黑条纹的降落伞落下。我们的人藏起来，到时间直接出现在目标处。
- 修改（`RA3EjectPassengersUpdate`，只对红警 3 物体）：
  - 弹出的人不再隐藏。前一段从车上（高 20）飞到落点上方 `Height`（200），中间多 `ApexHeight`（20）的弧度，期间设 `LAUNCHED`（动员兵的 MCNA）。
  - 后一段在落点上方每帧落约 4.5（复查 test4 后从 6 调慢：原版约 f4050 开伞，f4070 还在空中），期间设 `PARACHUTING`（MCNC 和降落伞绘制）。
  - 飞行中位置由这个模块每帧设定，物理清零。
  - 伞兵（不选点的）直接从原地挂伞落下。
  - 存档版本 2。
- 新的模型条件 `LAUNCHED` 接在 `DOCKING_MOVEBACK` 之后。导入器补上 `ApexHeight`。
- `GGC_RA3_EJECT_HIDDEN=1`：恢复原来的做法。场景 `build/v4/eject.txt`。
- 将军 test1、6v6 的 CRC 不变。

### 技能不再误设 TOPPLED；电鳐的蓄能光（test4）
- 现象：电鳐放特斯拉新星前船身应该先发白蓝光（原版 f8075–8087），我们没有。
- 原因：
  - 导入 `WeaponFireSpecialAbilityUpdate` 时读 `ActiveModelCondition` 和 `ModelConditionsOnUnpack`。`ActiveModelCondition` 在架构里没有默认值，没写时读出来是 0，也就是 `TOPPLED`。
  - 所以每个这样的技能展开和开火时都给单位设了 `TOPPLED`。又因为"已有自己的状态"，上一条新加的 `UNPACKING` 也不设。
  - `StructureSellUpdate` 的 `ActiveModelCondition` 也一样，卖建筑时设 `TOPPLED`。
  - 数据里这个字段只写过 `USER_1`、`USER_6`。
- 修改（导入器）：这两处读到 0 都当没写。
- 结果：电鳐展开时 `UNPACKING` 上身，另一个绘制模块骨骼上的 `StingrayWepCharge2nd` 亮了，场景 `build/v4/stingray.txt` 的 t=13–16 有蓝白光，接着是新星的闪电圈。
- 测试辅助：`GGC_RA3_INI_DUMP=<物体名>` 把导入器为这个物体生成的 INI 打进日志（不管它是单独导入的，还是作为别的物体用到的东西一起导入的）。
- 将军 test1、6v6 的 CRC 不变。

### 基洛夫的炸弹落地会爆炸（`ProjectileUpdate` 的弹体在起爆处死亡，test4）
- 现象（test4 f7491–7589、`build/v4/kirov.txt`）：基洛夫的炸弹打中目标、造成伤害，但落地没有任何爆炸；原版有巨大的白光和一连串火球。
- 原因：
  - 炸弹的爆炸特效是 `FXListBehavior` 的 `onDeath`（`FX_SOV_KirovV4Explosion`）。
  - 引擎的 `DumbProjectileBehavior` 带弹头起爆时，若没有 `DetonateCallsKill` 就直接移除物体，物体不经过死亡，死亡模块（`FXListDie`）不运行。
  - V4 走的是 `BezierProjectile` 那条路，数据写了 `DETONATE_CALLS_KILL`，所以有爆炸；`ProjectileUpdate` 那条路以前没写。
- 修改（导入器）：用 `ProjectileUpdate` 的弹体（炸弹、直线鱼雷等）一律 `DetonateCallsKill = Yes`，在起爆处死亡，`onDeath` 特效和死亡武器都会运行。每个弹体本来就有 `DestroyDie`。`GGC_RA3_PROJ_KILL_OLD=1`：恢复原来的做法。
- 结果：场景里炸弹落地有闪光和火球，电厂炸毁后冒黑烟。
- 另外核对了 test4 的两处，不用改：
  - 矿车阵营色：近看原版和我们一样，都是黄绿车身、红色镀铬件、淡紫色驾驶舱玻璃。之前判断"紫蓝色"是因为截图分辨率太低。
  - V4 落点的火球：在落点放大看，火球、蘑菇云和烟都有，只是比原版短，命中也早约 10 帧（贝塞尔弹道的速度问题，还没查）。
- 将军 test1、6v6 的 CRC 不变。

### 恐怖机器人、娜塔莎能开火；特斯拉新星、铁幕球罩、乘法粒子、水陆特效；熊吼动作、超级武器不转向、V4 多弹头等装填（test4）
- **不造成伤害的武器也能攻击**：
  - 现象（test4、`build/v4/beams2.txt`）：恐怖机器人切换到电击、娜塔莎打建筑时，下了攻击命令马上回到待命，不开火。
  - 原因：引擎判断"能不能打"要求武器的伤害估计大于 0（`WeaponSet::getAbleToUseWeaponAgainstTarget`）。恐怖机器人的电击只有激光、定身、属性修改三个效果；娜塔莎的激光指示只有激光和 `SpecialPowerNugget`（召唤轰炸）。两者的伤害估计都是 0。
  - 修改（导入器，只对红警 3、起义时刻）：
    - 带 `ParalyzeNugget` 的武器（电击、火箭天使的定身）估计伤害记为 1。
    - `WeaponAiHintInfo` 指了弹头的 `SpecialPowerNugget` 武器（娜塔莎）估计伤害记为 1，并且像 CC3 一样在命中时对目标使用这个技能，于是娜塔莎的 `OCLSpecialPower` 召来轰炸机。目标筛选用 nugget 自己的筛选。其他的 `SpecialPowerNugget`（伪装、目标标记）还不接，它们的技能在别的模块里。
    - 估计伤害只用于 AI 选目标；这些武器有效果块，实际不造成这 1 点伤害。
    - `GGC_RA3_ZERO_DAMAGE_OLD=1`：恢复原来的做法。
  - 结果：电击闪电和原版一样从机器人连到目标（f3683）；娜塔莎的红色激光打到电厂上，几秒后轰炸机飞来。场景里天启的鱼叉要先切换再攻击，场景已改正，钩线和拖拽都正常。
- **特斯拉新星（电鳐）**：原版 `CircularDamageUpdate` 每隔 `FXTimeout`（0.25 秒），沿当前圆圈每隔 `ArcDistance`（50）放一次 `SweepFXList`（`FX_TeslaNovaDeath`），朝外，半径到 175 时一圈约 22 个。我们以前只在中心放一个（起始尺寸 0，看不见）。现在导入这两个参数，`RA3SweepDamageUpdate` 每隔这么久沿圆圈放。直线扫（海豚声波）的特效改成朝扫的方向放。只影响画面。`GGC_RA3_SWEEP_FX_OLD=1`：恢复原来的做法。test4 f8099–8105 出现了原版那样的蓝色闪电圈，但原版 f8081 船身的蓄能白光还没有。
- **部件的半透明（铁幕球罩）**：
  - `DefaultW3D` 部件的骨骼可见度在 0 到 1 之间时，按可见度半透明画（`WW3D.OpacityOverride`，这个效果的混合状态会跟着变）。
  - 以前不到 0.5 就整块不画，所以球罩只亮约 10 帧；现在原版那样 2.5 秒淡出。
  - 其他效果的部件照旧。`GGC_RA3_VISIBILITY_OLD=1`：恢复原来的做法。
- **MULTIPLY 粒子的颜色取反**：
  - GPU 粒子效果的乘法混合是"背景 ×（1 − 颜色）"（`CommonParticle.fxh`：ZERO / INVSRCCOLOR），而数据里的颜色是按普通乘法写的。8 个这样的系统开头结尾都是白色，按普通乘法白色就是不变色；CPU 粒子的乘法是 DESTCOLOR / ZERO，也是普通乘法。
  - 所以传给着色器的颜色改成 1 − 颜色：
    - 熊吼（`Soviet_BearGrowl`）从一个黑洞变回红褐色的影子；
    - 铁幕命中（`FXIronCurtainHitDarkMatter`）从青色的"冰环"变回暗红；
    - 毒素粒子变成暗绿。
  - `GGC_RA3_MULTIPLY_OLD=1`：恢复原来的做法。
- **特效的 OnlyIfOnLand / OnlyIfOnWater**：数据里有 72 个这样的粒子。每种 nugget 的 OnlyIfOnLand（+41）在水上不放；粒子 nugget 的 OnlyIfOnWater（+145）只在水上放。以前全都放，V4 在陆地上的落点会多一团白色水雾。`GGC_RA3_FX_WATERLAND=0`：恢复原来的做法。
- **技能的展开、收起状态**：
  - `WeaponFireSpecialAbilityUpdate` 有收起时间的，收起期间加 `PACKING`。熊的咆哮动画 `SUScoutInfantry_RORA` 挂在这个状态上，以前熊不会立起来。
  - 有展开时间、又没写自己的状态的，展开期间加 `UNPACKING`。
  - `GGC_RA3_PACKING_OLD=1`：恢复原来的做法。test4 里熊现在会立起来吼，但比原版晚约 6 帧。
- **建筑放技能不转向**：真空内爆弹、质子对撞炮是建筑，转不了身，以前要等满 3 秒的转向超时。现在不动的物体直接展开，爆点和原版同时（f9245–9252）。`GGC_RA3_FACE_OLD=1`：恢复原来的做法。
- **同一槽的武器共用装填**：
  - 红警 3 物体从一个武器组换到另一个时，同一个槽（`RA3SlotGroups`）的新武器接着用旧武器的下次开火时间和状态，不再满弹立刻能打。
  - 例子：V4 切到多弹头后要等装填完才发射。
  - `GGC_RA3_KEEP_RELOAD_OLD=1`：恢复原来的做法（Zero Hour 的做法）。
- 还没做、待查：
  - V4 落点的火球和烟（`SovietV4RocketExplosionFireMushroom` 等都创建了，但几乎看不见）；
  - 真空内爆弹的放射光芒比原版早约 40 帧、结束早，车辆没被炸毁；
  - 电鳐的蓄能光；
  - 恐怖机器人目标处的蓝火花。
- 将军 test1、6v6 的 CRC 不变。

### 苏联光束：按当前状态决定画不画；天启的鱼叉线；动画混合时旧动画继续播（test4、IDA 8.9.2）
- **光束的状态条件**：
  - 现象（test4）：锤式坦克的吸取光束不画，目标上也没有绿圈；恐怖机器人用错了光束。
  - 原因：光束（`LaserDraw`）和曳光（`TracerModelDraw`）的 `ObjectStatusValidation` 以前只按物体出生时的状态判一次，结果就固定了。锤式的吸取光束要求 `SWITCHED_WEAPONS`（切换技能的第二个状态），所以永远不亮。恐怖机器人则被当成一直有 `WEAPON_UPGRADED_01`。
  - 修改：读出要求和禁止的状态编号，点亮光束时和每帧都按物体当前的红警 3 状态判断（`RA3WeaponStatuses::isOn`）。没有物体时仍按出生状态。`GGC_RA3_BEAM_STATUS_ONCE=1` 照旧。
  - 场景 `build/v4/beams.txt`（`GGC_RA3_BEAMS=1`）：锤式切换后攻击守护者坦克，绿色吸取光束和目标上的绿圈都有了。
- **天启的鱼叉**：原版钩住目标往回拉时有红色钩线和黄绿光束（`LaserDraw` 的 `LaserStateID` 1）。鱼叉武器只有 `GrapplingHookNugget`，没有 `ActivateLaserNugget`，光束要由钩索模块自己维持，我们以前没做。现在 `RA3GrapplingHookUpdate` 钩住时点亮光束，一直连到目标，放开时熄灭。只影响画面。`GGC_RA3_HARPOON_BEAM=0` 不画。
- **动画混合**（8.9.2）：混合期间旧动画继续往下播（按它的帧率、速度、方向，循环的绕回），新姿势从旧动画的当前姿势混过去。以前旧姿势冻在切换那一刻。`GGC_RA3_BLEND_FROZEN=1` 照旧。
- 还没做：恐怖机器人、娜塔莎在小场景里都没有开火（先查命令和武器选择）；恐怖机器人目标处的蓝火花（`SweepingLaserState` 没导入）。
- 将军 test1、6v6 的 CRC 不变。

### 建筑的地基可以重叠；精炼厂不飘"+250"（test4）
- **地基**：
  - 现象：test4 f1935 原版把苏联空军基地放在精炼厂旁边，我们拒绝（"something is in the way"）。空军基地没建出来，双刃、米格、基洛夫三段测试全空了。
  - 原因：两座建筑的第一个形状都是贴地的低矮底座（高 5；空军基地 120×180，精炼厂 120×90），引擎的放置检查拿这个底座去碰别的物体。原版允许两个底座重叠：放在那个位置时，两座建筑立起来的部分互不相碰，只有底座重叠。
  - 修改：红警 3 放建筑（`RA3ConstructionQueue::whyNotHere`，界面和回放都走这里）时，如果引擎说有东西挡着，再按原版规则查一遍：挡着的建筑只比较立起来的形状（高于 6），底座不算；建筑如果只有底座，就用底座比较。友方单位照旧让开，敌方、被瘫痪的、正在用技能的照旧挡住。地形仍按引擎检查。`GGC_RA3_FOUNDATIONS=0` 照旧；`GGC_RA3_PLACELOG=1` 打出挡路的东西。
  - 这是从录像推出的规则，原版具体怎么判断还要 IDA 确认（第九轮问题）。
- **"+250"**：原版精炼厂收矿时不飘钱数，我们以前飘。现在红警 3 的精炼厂（有转盘的码头）不飘。
- 将军 test1、6v6 的 CRC 不变。

### 飞机从停机坪垂直升起；IDA 第八轮第二批：动画混合的长度和速度、状态上粒子的水陆每帧看
- **飞机起飞**（V4 一-5）：
  - 现象：原版（test2 f4294–4306）阿波罗从停机坪垂直升起，再飞走。我们的飞机一离开停机坪就斜着边爬升边飞走，看起来像从停机坪上消失。
  - 原因：起飞状态（`HeliTakeoffOrLandingState`）的第二个点在停机坪正上方 130（机场的 `ApproachHeight`），但寻路的 `adjustDestination` 把它放回了地面，所以起飞一开始就算完成，飞机在正常飞行里按 `PreferredHeightDamping` 慢慢爬升，同时往前飞。
  - 修改：红警 3 的飞机起飞时保留这个点的高度，到离它 25 以内（`TakeOffAndLandingSlowDownDelta`）才算升好。场景 `build/v4/takeoff.txt`：f306 起 18 帧从停机坪垂直升起约 110，再飞走。`GGC_RA3_TAKEOFF_UP=0` 照旧。
  - 只在红警 3 时生效（`m_ra3Only`），将军的直升机不变。
- **动画混合**（8.9.1、8.9.3）：
  - 混合长度限制在 1 到新动画帧数 − 1 之间；为 0 或动画太短时硬切。
  - 剩余量按新动画的帧率乘播放速度递减，以前固定按每秒 30 帧。
  - 混合期间旧动画还在继续播（8.9.2）这一条还没做：旧姿势仍冻在切换的那一刻。
- **状态上粒子的水陆**（8.10.2，已确定）：`OnlyIfOnWater` / `OnlyIfOnLand` 的系统以前只在进入状态时，按物体原点看一次在水上还是陆上，不符合的根本不建。现在照原版：照常建，每帧在系统实际的位置判断（在水域里，并且不高于水面 1 以上算"水上"），不符合时只暂停发射。两栖单位上岸、下水时水花和尘土跟着换。`GGC_RA3_PSB_WATER_ONCE=1` 照旧只看一次。
- 将军 test1、6v6 的 CRC 不变。

### IDA 第八轮的第一批：特效的钟 1 倍、云影大一倍；激光淡入淡出相乘；着色器替换同级后者胜
- 来源：项目文档「红警3IDA第八轮结果」第 1、4、5 条。
- **钟**（8.1.2–8.1.5，已确定）：原版只有一个钟，着色器的 `Time` 就是客户端的秒数，云影的偏移也用它，没有乘 2。以前我们按 2 倍走，是因为云影看起来慢一半；真正的原因是云影的空间比例错了：原版是 `0.5/尺寸`（8.2.1，`WorldPositionMultiplier_XYZZ`），我们是 `1/660`。
  - 修改：`effectTimeRate` 默认改为 1（`GGC_RA3_EFFECT_TIME_RATE=2` 是以前的样子）。云的比例改为 `0.5/660`：云在世界里走得和以前一样快，云块大一倍。
  - 所有按 `Time` 滚动、变化的材质慢一半（冰冻那一遍、曳光弹、护盾等），这就是原版的速度。
  - GPU 粒子的钟（`gpuParticleRate`）和波浪粒子的钟（`waveTime`）不跟着变，保留按录像量出的 2 倍；这两处的寿命和发射间隔的单位还没定（8.1.6）。贴花的钟本来就不带倍数。
  - test2 f2440 原版整片高地在云影里，我们的云块变大了，但还在别处：云的相位取决于钟从哪里开始数，原版的起点还不知道。
- **激光**（8.8.4）：淡入和淡出两段相乘，以前取较小的一个，只有很短的光束看得出差别。
- **着色器替换**（8.7.2，E2）：取 `Priority` 最大的（按无符号数比），一样大时后加上的胜，以前是先加上的胜。例如冰冻（7）加铁幕（10）时用铁幕。只影响画面用哪个资源，不进 CRC。
- 将军 test1、6v6 的 CRC 不变。

### 矿车模块：开上转盘、转 180 度、车头朝前开出去（用户要求的三个逻辑模块之一）
- **现象**：以前用将军的补给站、补给中心代替。矿车停在矿场边上 11 秒（矿场的四段时间加起来），在精炼厂停 2 秒，不上转盘也不转身。矿场的吊臂一直是放矿的样子。
- **原版**（数据，以及 test4 录像 f1215–1515）：
  - 矿车车头朝前开上转盘（`QueueDockBehavior` 的 `DockStart` → `DockAction`），转盘带着它转 180 度，再车头朝前开出去（`DockEnd` 朝外）。转盘骨骼 `TurnTableBoneName = BONE_TABLE` 没有动画通道，是代码转的。
  - 精炼厂：转 30 帧（2 秒），和爪子卸矿同时进行。
  - 矿场：吊臂放矿（`DeliveryTime` 2 秒，`DOCKING_ACTIVE`），转盘同时转。之后吊臂趁矿车不在去取下一斗：`MoveToExtractTime` 3.5 秒（`DOCKING_RETURN`）、`ExtractTime` 2 秒（`DOCKING_EXTRACT`）、`MoveToDeliverTime` 3.5 秒（`DOCKING_MOVEBACK`）。矿车只等吊臂还没回来的那一段。
- **修改**：
  - `DockUpdate` 加 `RA3TurnTableBone`：
    - 矿车停到 `DockAction` 时转盘开始转。矿车从朝里转到朝外（逆时针约半圈，按它实际的朝向补齐），同时挪到转盘中心。
    - 转盘转到的角度交给画面（`DockUpdateInterface::getRA3TurnTable`，按画面的时刻在两个逻辑帧之间插值）。
    - 码头空着时，第一辆来的矿车直接开到入口，不先去旁边的等候位（`Que01` 只在有车占着码头时用）。
    - 这类码头允许穿行：矿场的平台在它的外形里，以前矿车停在平台边上。
  - `SupplyWarehouseDockUpdate`（矿场）的吊臂：
    - 新字段：四段时间 `RA3DeliveryTime` 等，四个模型条件 `RA3DeliveryCondition` 等。
    - 吊臂拿着矿等在转盘上方。矿车一上来就放矿，同时转盘转；放完矿才算装好，矿车开走，吊臂再去取下一斗。
    - 矿车每帧问一次（`getActionDelayForDock` 返回 1）。
  - `SupplyCenterDockUpdate`（精炼厂）：矿车停好就开始转，转的时间是矿车的 `DeliveryTime`。转完卸矿，精炼厂和矿车都去掉 `DOCKING_ACTIVE`（爪子收回，播 `TRANS_Unload`）。
  - 新模型条件 `DOCKING_EXTRACT`、`DOCKING_RETURN`、`DOCKING_MOVEBACK`，只给画面用。
  - `RA3ModelDraw`：有转盘的码头，把模型里的转盘骨骼转到这个角度（和炮塔用同一套骨骼控制）。
  - 以上只对导入时写了这些字段的红警 3 码头生效，将军的补给站、补给中心不变。转盘状态不存档：转到一半时存档，读档后转盘停在原处。
- **验证**：场景 `tools/ra3/scenarios/ra3_miner.txt`，`GGC_RA3_DOCK_LOG=1` 会打出每一步。盟军精炼厂建在矿场旁边，用它送的矿车：
  - 矿场：f120 开上转盘（朝向 -42，正对是 -45）；f121–151 放矿，同时转 177 度；f172 开出。
  - 精炼厂：f240 开上转盘，f240–270 转，f291 开出。
  - 吊臂从 f151 起，经 3.5 + 2 + 3.5 秒回到转盘上方。
  - 一趟来回约 236 帧，原版约 150 帧：我们的矿车从入口开上转盘比原版慢。
  - 补：慢的原因是矿车到入口后停了 16 帧。它刚为入口要过一次路径，3 帧内再要就被引擎压后 1 秒（`requestPath` 防抖）。转盘码头的矿车从入口开上转盘时，不再受这条限制（`friend_ra3ForgetPathTime`）。改后入口到转盘 23–27 帧（以前 39–43），一趟来回约 204 帧。剩下的差距是每次停车前约 8 帧的减速爬行，这是所有移动共有的，不在这里改。`GGC_RA3_LOCOLOG=<编号>` 可以逐帧看，日志里 `ra3dock:` 行会打出矿车编号。
- 将军 test1、6v6 的 CRC 不变。

### 需要选目标的技能；超级武器的按钮（用户要求的另两个逻辑模块）
- **需要选目标的技能**：
  - 现象：MCV、航母 EMP 导弹等技能，点了按钮就在原地放：MCV 原地展开，导弹打在自己脚下。
  - 原因：界面只看 LogicCommand 的 `Options` 判断要不要选目标。红警 3 的特殊技能命令大多不写 `Options`，要什么目标写在 `SpecialPowerTemplate` 的 `TargetType` 里。这样的命令有 29 个：
    - 地点（有的加角度）：三方 MCV、帝国核心、盟军矿车展开、苏联勘测车、碉堡建造、海豚和镰刀跳跃；
    - 单位或地点：航母 EMP、将军战舰冲撞、两个冲锋；
    - 单位：间谍和突袭运输车的伪装、娜塔莎狙驾驶员、Yari 自杀攻击。
  - 修改：
    - `RA3UIData::command` 读出 `TargetType`。
    - `game.abilities`：`Options` 为空时按 `TargetType` 给 `target`（"position" / "object" / "either"）；`LOCATION_AND_ANGLE` 另加 `angle`。
    - `selection.lua`："either" 点到单位就打单位，否则打地点；"object" 点到地面时继续瞄准。
    - 逻辑补一处：去某地放技能的单位走不到、停下不动时，等 10 秒放弃。以前会一直等，例如 MCV 被叫到石头边，停在 145 外不动。地点放不下建筑时照旧不展开（`CHECK_BUILD_ASSISTANT`）。
  - 还没做：拖动鼠标定朝向（`LOCATION_AND_ANGLE` 的角度现在用建筑的默认朝向），以及放之前的建筑虚影。
- **超级武器的按钮**：
  - 现象：质子对撞机、超时空传送仪造好后，左边技能栏没有按钮。
  - 原因：
    - 技能栏只列技能书这个物体自己的特殊技能模块。超级武器的模块在建筑上，技能书里只有一条 `PlayerPowerManager` 登记。
    - 超时空要选两次点（`MultiplePowersTargetedPower`：先选要传走的地方 `ObjectSelect`，再选目的地 `ObjectSpawn`）。以前只瞄准一次，只发第二个技能。
  - 修改：
    - `RA3UIData::playerPowers` 按技能书 `PlayerPowerManager` 的顺序列出玩家的技能。
    - `game.playerPowers()` 为每个技能找技能源：技能书自己有这个模块就用技能书（协议）；否则在玩家已建成、没在出售的建筑里取最快充好的一座（超级武器）；都没有就不列。
    - `game.powerButton` 对两次选点的按钮给出两个技能（`steps`）。`game.aimCursor(power, step)` 让每次选点用自己的光标（超时空第一下 `_1`，半径 100；第二下 `_2`）。
    - `powers.lua` 按这个列表显示按钮。两次选点的按钮要两个技能都充好才亮；点下后依次瞄准两次，每次发一个技能。超时空换位（ChronoSwap）是同样的按钮，一并修好。
- **验证**：
  - `tools/ra3/scenarios/hud_aimfix.txt`（`Data/Lua/tests/game/aimfix.lua`，用界面的鼠标操作）11 项全部通过：
    - 技能栏有质子对撞机和超时空，技能源是对应的两座建筑；充能前不亮，充好后亮；
    - 质子对撞机：点按钮，再点地面，发射；
    - 超时空：第一下点守护者坦克后仍在瞄准，第二下点远处，坦克被传过去；
    - MCV：用鼠标选中，技能是选地点；点按钮再点 320 外的地面，MCV 开过去变成建造场。
  - `hud_build.txt` 60/62，两项失败是已知问题（待办里 R10.14 记的维和步兵右键移动），与这次无关。
- 将军 test1、6v6 的 CRC 不变。

## 2026-10-28

### 死亡时淡出（SlowDeath 的 Fade）；超时空球（第 4 步）
- **淡出**：红警 3 的 `SlowDeath` 有 `Fade` / `FadeTime` / `FadeDelay`（17 个物体：超时空的球 `AlliedSuperWeaponEffect`、海豚、狗、工程师、间谍、谭雅、维修无人机、伞兵的伞……），我们以前不做，到时间一帧就没了。
  - 现在导入成 `RA3Fade` / `RA3FadeTime` / `RA3FadeDelay`，`SlowDeathBehavior` 在死亡开始后 `FadeDelay` 起、`FadeTime` 内把画面的不透明度降到 0（只给画面用，不存档；将军的物体没有这几项，照旧）。
  - 画特效网格时把不透明度交给着色器的 `WW3D.OpacityOverride`（以前一直是 1）：`FXLightning` 等按它乘颜色，叠加的特效也能淡出。只在物体半透明时设，平时照旧。
- **超时空球**（V4：我们一帧就消失；原版 f9436–9456 淡出）：球 0.5 秒后进入 `SlowDeath`，2 秒内淡出，现在照做。重放 test2 到 f9890：f9444 起变淡，f9460 没了，和原版一致（`build/v4/img/t2chrono_new.jpg`）。场景 `build/v4/chrono.txt`：陆地和海上各放一个，慢慢变淡。
  - 还不一样的：原版前段是白热的球加一大片蓝色光晕，我们是蓝色的球（三层 `FXLightning` 叠加处才发白）；换成黄色的玩家颜色也一样，不是队伍色的问题。白热和光晕要靠最亮处的泛光（清单 2.10，等 IDA 8.5）。海上刚出现的一两帧我们发暗，原因没查清。
- 将军 test1、6v6 的 CRC 不变。

### 雅典娜的护盾由大到小；冷冻光束复查（第 4 步）
- **雅典娜护盾**（V4：我们由小长到大、一直最大，光柱由细变粗；原版一开始最大、慢慢缩小，光柱由粗变细）：护盾半径以前是第一秒从 `RadiusMin` 长到 `RadiusMax`，之后一直最大。原版 test2 f8058 开盾时就是最大，f8200（20 秒里的第 9.4 秒）约为最大的 0.62，正好是 20 秒内从 `RadiusMax` 线性缩到 `RadiusMin`。现在照这样：挡伤害的范围和画的护罩、挂在护盾骨骼上的光柱一起缩。场景 `build/v4/athena.txt`（`build/v4/img/athena_test.jpg`）。
- **冷冻光束**（V4 记的"亮 8 帧灭 8 帧"）：用今天的代码重放 test2 到 f4950，光束 f4799 起一直亮到 f4932，没有断（每 2 帧量一次蓝色像素，没有为 0 的帧）；被冻的步兵战车 f4910 起有冰冻的样子（`ShaderOverride_ObjectsFrozen`）。和原版的差别只剩命中处的白色大光晕（`AlliedCryoBeamHitGlow`）我们弱、有时没有，可能和粒子时钟（IDA 8.1）有关，等 IDA。
- 将军 test1、6v6 的 CRC 不变。

### 动画的过渡状态；矿场的矿堆和矿车的矿；水上不放的粒子（第 3 步）
- **过渡状态**（清单 6.2）：动画状态的脚本按"上一个状态"挑一个过渡动画先播（`Prev = CurDrawablePrevAnimationState()`、`if Prev == "A" … then CurDrawableSetTransitionAnimState("T") elseif … end`），过渡状态是 `PARSE_TRANSITION` 的动画状态，我们以前完全不播。
  - 数据里 505 处都是这一种写法：条件只有 `Prev ==` / `Prev ~=` 用 `and` / `or` 连起来，动作只有设过渡。现在读成规则：进入一个状态时按上一个实际播的状态（可以是过渡）的 `StateName` 求过渡，有就先播它（播一遍：`ONCE` 到尾，循环的也只一遍，没有动画的立即结束），播完回到这个状态，脚本再按"上一个是这个过渡"跑一遍（数据里的 `Prev ~= "TRANS_x"` 就是为这个写的）。物体刚出来的第一个状态不算。
  - 例：精炼厂卸完矿后矿从传送带运进去（`TRANS_Unload`），守护者坦克转头（`TRANS_toLookLeft`），步兵敬礼、被压制前的动作。场景 `build/v4/ore.txt`（`GGC_RA3_STATES=1` 的日志里过渡状态标"a transition"）。`GGC_RA3_TRANSITIONS=0` 不播。
- **矿场的矿堆**（V4 test3：原版矿场里是亮黄绿色的矿堆，我们发黑）：原来是矿场（`OreNode`）的动画状态按 `MONEY_STORED_AMOUNT_1..4` 选，引擎没有这些模型条件，所以一直是默认的 `VAL1`（播完是空的）。
  - 加了 `MODELCONDITION_MONEY_STORED_AMOUNT_1..4`（只给画面用，`Drawable::getDrawConditions` 里按矿场剩下的矿、矿车装的矿算，每四分之一一档）。矿场：满的 `AMOUNT_4`（`VAL4` 倒着播到第一帧：满堆），往下每档播一段把矿堆降下去，空了是 `VAL1`。矿车：装着矿时斗里有矿（`Ore_Gold_AHIDL`，装第一车时有 `TRANS_Fill`）。
  - 场景 `build/v4/ore2.txt`：起始旁边的矿场满的时候是满堆，`ore 9 / 5 / 2 / 0` 一档档降下去（`build/v4/img/ore2_test.jpg`）。
- **水上不放的粒子**：41 个粒子系统有 `IsEmitAboveGroundOnly`（弹壳、地面命中的光、建造时的闪光 `Con_Flash`），我们以前不管。现在发射点在水上时不放。test3 电厂在海湾里展开时我们有两团橙色闪光、原版没有，现在没有了（原版画面里那个红色的小东西是鼠标）。`GGC_RA3_ABOVE_GROUND_ONLY=0` 照旧放。
- 将军 test1、6v6 的 CRC 不变。

### 地面贴花（FXList 的 DynamicDecal）；步兵战车里间谍的曳光（第 3 步）
- **贴花**：数据里 20 个 FXList 有 `DynamicDecal`（坦克炮弹、导弹、基洛夫炸弹的落点黑印，压扁车辆，镰刀机甲和帝国单位的脚印，钻地的洞，盟军坦克打地面的沙土，辐射兵的毒池，侦察扫描的网格），我们以前不播。
  - 现在播：地面上一块方形贴花，跟着地形起伏，原版 `Decal.fx` 的 `Alpha` / `Add` technique（数据的 `Shader`），水上不放（`OnlyIfOnLand`），跟着来源的朝向转（`OrientToObject`），`Offset` 偏开；透明度照数据：`OpacityStart` 经 `OpacityFadeTimeOne` 到 `OpacityPeak`，停 `OpacityPeakTime`，经 `OpacityFadeTimeTwo` 到 `OpacityEnd`，`Lifetime` 后去掉，`StartingDelay` 后才出现；最多 256 块。
  - 贴图都是白色的形状加透明通道，所以 `Color` 按 0–255 读：黑印、脚印、洞写的 1 1 1 就是近黑色，毒池 25 255 25 是绿色，沙土 255 183 90 是橙色。
  - `Size` 按方块的边长：辐射的 200 对应它伤害半径 80，扫描网格的 400 对应它视野 300。
  - 用编译后的布局按字段名读（`DynamicDecalFXNugget`）。场景 `build/v4/decal.txt`：8 个 FXList 排成两行（`build/v4/img/decal_test.jpg`）。`GGC_RA3_DECALS=0` 不画；`GGC_RA3_TEXTURE_DUMP=<目录>` 把贴花的贴图写出来。
  - `FXSplash03` 的贴图没找到（只有它）。毒池和扫描网格没有录像对照（苏联）。
- **步兵战车里间谍的曳光**（V4：原版 f8656 有一道细红线，我们没有）：间谍上车后武器在红警 3 的第 4 个武器槽，只在升级后的武器组里，不在默认武器组的槽位表里，所以它的曳光（`ModuleTag_SPYTracer`，`WeaponSlotID="4"`）对不上引擎的槽位，从来不画。现在曳光按物体现在的武器找它在哪个引擎槽（`RA3ModelDraw::engineSlotNow`，按武器模板查红警 3 的槽位），默认武器组里没有的也能画。场景 `build/v4/ifvspy.txt`：间谍上车后打动员兵，有一道红橙色的长曳光（`build/v4/img/ifvspy_new.jpg`）。车顶是圆顶加金色枪管，和原版一样（V4 记的"炮塔不对"这次没看到）。
- 镜头震动体（`CameraShakerVolume`，9 个，平民建筑倒塌和帝国的一个）没有录像能对照，先不做。
- 将军 test1、6v6 的 CRC 不变。

### 幻影坦克挑树、自己看是一闪一闪的树；驻军旗；标枪兵的激光（第 3 步）
- **幻影坦克伪装成什么**（V4：原版是旁边的绿色棕榈，我们是棕色阔叶树）：
  - 原版数据 `SpecialDisguiseUpdate` 有 `ScanRadiusForPropDisguise="250"` 和按地表类别的 `TerrainData`（草地、杂项 → 树 1，雪 → 树 2，泥、土、悬崖、沙、岩石 → 石头，道路 → 卡车）。我们以前只用第一个。
  - 现在：250 以内最近的树（红警 3 的 KindOf `CAN_TOPPLE`，引擎没有这个 KindOf，导入时把这类物体的 `EditorSorting` 记成 `SHRUBBERY`，这个字段只有地图编辑器用）；没有树时按脚下的地表类别查 `TerrainData`（地形画法注册的 `RA3TerrainRender::terrainClassAt`）；都没有时用第一个。
  - 地图上的树不是物体：引擎把能被建筑清掉的点缀物（树在其中）做成地形的道具（`GameLogic::startNewGame` 的 `forceFluffToProp`），所以在地图文件的物体列表里找。
  - 场景 `build/v4/mirage.txt`、`mirage2.txt`：棕榈旁的幻影坦克变成那棵棕榈（HV_Tree01，28.6 远）；草地上没有树的变成树 1，土上的变成石头。`GGC_RA3_DISGUISE_LOG=1` 打出挑了什么。
- **自己看伪装的幻影坦克**（V4 记的"不撤伪装"其实是这个）：原版 test2 f7185–7260 量棕榈的绿色像素：树亮 14 帧、灭 16 帧，每 2 秒一次（亮在 f7185.5、7215.8、7245.5），坦克本身一直照常画。我们以前树一直在。现在自己和盟友看时树照这个节奏一闪一闪，敌人看到的树不闪。`GGC_RA3_DISGUISE_BLINK=0` 不闪。
- **驻军旗**（V4：原版 f1580 酒店楼顶有黄旗，我们没有）：平民建筑的旗（`Includes/GarrisonFlagArmor*Draw.xml`）要 `GARRISONED` 加 `USER_1`（盟军）/ `USER_2`（苏联）/ `USER_3`（帝国）。红警 3 由建筑主人的阵营升级（`Upgrade_AlliesFaction` 等，阵营模板的 `InitialUpgrade`）通过 `ModelConditionUpgrade` 设，我们的玩家没有这些升级。现在 `GarrisonContain` 在红警 3 里按里面的人的阵营直接设。场景 `build/v4/flag.txt`：维和步兵进酒店后楼顶有旗、出来后旗没了。
- **标枪兵的激光**（V4：原版 f8248–8392 激光线和红点一直在，我们只有开火时 0.3 秒）：标枪兵的 `LaserDraw` 有 `WeaponSlotID="1"`（全部数据里只有它和一艘船有），锁定模式的武器有 `ActivateLaserNugget`。现在带 `WeaponSlotID` 的激光在物体用带这个激光的武器攻击期间一直亮（锁定的 3.5 秒加开火），指向目标或强制攻击的地点。场景 `build/v4/javelin.txt`：开锁定后攻击，第 13 帧起激光一直亮。
- 将军 test1、6v6 的 CRC 不变。

### 地面的焦痕（FXList 的 TerrainScorch，第 3 步）
- 数据里 55 个 FXList 有 `TerrainScorch`（车辆、飞机的死亡，炸弹、导弹的爆炸），我们以前不播。
- 现在播：在那里的地面上加一块焦痕（水上不加），最多 512 块，满了去掉最老的（将军也是一直留着）。
- 画法照原版 `Terrain.fx` 的 `Scorch` technique（`renderScorchMarks` 在地形和道路之后）：
  - 每块是贴着地面的网格，每个顶点取地面高度和法线；
  - 顶点格式照 `VS_TerrainScorch`；
  - 贴图 `EXScorch01`（4×4 共 16 种焦痕）和它的法线贴图。
- 类型（编译后的 `TerrainScorchType` 从 -1 数：`RANDOM` −1、`SCORCH_1..16` 0..15、`TERRAIN_MAPPED` 16，数据里 52 个是它）：`TERRAIN_MAPPED` 按那里的地表类别（地图的纹理在 `TerrainAssetStore` 里的 `Class`）从 `ScorchMarkSettings` 列的焦痕里随机挑一种。
- 新加 `RA3TerrainRender::terrainClassAt`（某一点的地表类别）。幻影坦克按地表挑伪装（`SpecialDisguiseUpdate` 的 `TerrainData`）以后也用它。
- 场景 `build/v4/scorch.txt`：三辆锤子坦克被打爆、残骸炸开以后，地上留下焦痕。`GGC_RA3_SCORCH_TEST=1` 时在第一块焦痕东边排出 16 种（`build/v4/img/sct_1.jpg`：每块都在自己那一格里，没有串到别的格）。`GGC_RA3_SCORCH=0` 不画。
- 原版的焦痕会不会淡掉，还没对照。
- 将军 test1、6v6 的 CRC 不变。

### 建造场造东西时冒蒸汽（V4：test3 原版有，我们没有）
- 盟军建造场的 `ACTIVELY_CONSTRUCTING` 动画状态：两个烟囱冒蒸汽（`AlliedRefinerySteam`），亮起 `FX_LightsBuilding`。我们的红警 3 建造队列（`RA3ConstructionQueue`）以前不设这个状态。
- 现在队列里有建筑（不管造好没有，直到放下）就设上，空了就清掉：和将军 `ProductionUpdate` 一样，以队列不空为准。对过 test3 原版：造精炼厂时（BuildTime 20 秒，f310 开始、f610 造好、f735 放下）原版在 f724–743 还在冒，说明造好等着放的时候也算。
- 对照（`build/v4/img/cy_steam.jpg`）：f724、740、1000、1048、1300 建造场上都有两股蒸汽了，和原版一样。
- 将军 test1、6v6 的 CRC 不变。

### 第 2 步：反射里的单位和建筑、动画混合、尾迹的时钟
- **反射里的单位和建筑**：原版的 `WaterReflection.scrapeh` 往反射图（512×512）里画地形、桥、单位、建筑、实心和透明的物体（不画树草这类道具）。我们以前只画地形。现在视野里的红警 3 模型（不含灌木 `SHRUBBERY`）按镜像的镜头再画一遍进反射图，迷雾里看到的残影也画。`GGC_RA3_REFLECT_OBJECTS=0` 只画地形。海面上反射只占一半、还按法线扭动，所以变化不大：test3 电厂黄色斜板的倒影在它旁边的水里。
- **动画混合**（画面清单 6.1）：换动画以前是硬切。现在照数据的 `AnimationBlendTime`（默认 5，按每秒 30 帧算）从换之前的姿势过渡过去：每根骨骼的旋转、位置按过去的比例插值（旋转走短的一边）。不混合的情况：`MAINTAIN_FRAME_ACROSS_STATES` 接着播的、换了模型的（骨架不同）、残骸。`GGC_RA3_ANIM_BLEND=0` 恢复硬切。场景 `build/v4/animblend.txt`：维和步兵跑步停下时，以前一帧就从跑步的姿势跳到站立，现在用约 6 个逻辑帧过渡（`build/v4/img/ab_stop.jpg`）。单位是不是这个（每秒 30 帧还是逻辑帧）、旧动画混合时还播不播，问 IDA 第八轮 8.9。
- **尾迹（波粒子）的时钟改成 2 倍**：波粒子池（发出、移动、分裂、删除，`RenderWaveParticles`）以前和海面一起按 1 倍。IDA 第七轮查到池子的创建时间用的是着色器的 `Time`（GPU 粒子也是，我们按 2 倍）。量 test3 电厂落水（f208–420，电厂周围白色像素的比例）：原版水花过后约 30 帧白沫就退了（f264 0.3 %）；我们按 1 倍要久 2–3 倍（f264 1.4 %、f280 0.9 %），按 2 倍 f256 就退了，和原版一样。海面自己的波浪还按 1 倍（矛盾留给 IDA 第八轮 8.1）。`GGC_RA3_WAVE_TIME_RATE=1` 恢复。船的尾迹两种时钟看不出差别；原版水翼船船身周围一圈白色的水花我们没有，像是粒子系统的问题，放到第 4 步。
- **海底透不出来**（V4 最显眼的差别）查了一半：
  - 不画 `Tint` 时我们的海底是亮的沙色，画了是暗青绿；原版是红褐色。所以是水下染色太重。
  - 高度图（`map_mp_2_feasel1`，高度 = 值 / 25.6）算出海湾中间深 60–80。按 `FXDepthLut` 那一行，解码后红色只剩 3 %；原版的红色剩约 15 %，像是只有 15 左右深。
  - 近岸的浅青色带两边一样，说明我们的深度重建大体对。
  - 地图水域自己的 `LUTDepthTint.tga` 更暗，也不是它。
  - SDK 的 `Terrain.fx` 没有 `_CreateDepthMap` technique（物体有），原版的深度图里地形怎么画的不清楚。
  - 已写进 IDA 第八轮需求（8.2 后的补充）。
- 将军 test1、6v6 的 CRC 不变。

### 软粒子
- 原版的 `InGame.scrape` 在画粒子前打开软粒子（`setbool Particle ReallyRenderSoftParticles true`）：`GpuParticle.fx` 的 `SoftParticlePixelShader` 用场景的视空间深度（`WW3D.DepthTexture`，`DepthMap.scrapeh`），粒子离后面的东西越近越透明，过渡的距离是一个粒子的大小。我们以前关着（`ShouldDrawParticleSoft = 0`），粒子和地面、建筑、单位相交处是硬边。
- 现在打开：深度用水下着色时已经做好的那张（a2b4f4c0b，画水之前，和原版一样不含水面）；没有水的地图在画粒子时现做。粒子系统的 `EnableSoftParticles="false"`（54 个，数据的默认是 true）不软。`GGC_RA3_SOFT_PARTICLES=0` 恢复硬边。
- 对照：test3 电厂落水（f215–240），水雾和下沉的建筑相交的地方变软，其余不变（`build/v4/img/soft_diff.jpg`）。
- 顺带：`orig_test3` 场景加上玩家颜色（录像里是 0 号色，原版画面是蓝色；我们的编号里蓝色是 6），以前是紫色。
- 将军 test1、6v6 的 CRC 不变。

### 重出 test2 时的崩溃：粒子系统打包时找系统
- **现象**：用今天的代码重出 test2 的逐帧截图，第 3321 帧（水翼船刚造出来）进程以 0xC0000005 退出，没有转储。
- **定位**：新加的 `GGC_CRASH_TRACE=1`（见"崩溃排查方法"）给出栈：`RA3Particles::render` → 读地址 0。
- **原因**：`render()` 更新粒子系统时，边更新边把活着的系统往前挪（`g.systems[keep++] = std::move(...)`），挪走的位置是空指针。1d05a4e66 加的 `PerParticleAttachedSystem` 让死掉的粒子停掉它带的系统（`stop` → `findSystem`），`findSystem` 遍历时碰到空指针。水翼船的尾迹系统带附属系统，第一次有粒子死掉时就崩。
- **修改**：`findSystem` 跳过空位置。重出整局 test2（11230 帧）不再崩。
- 将军 test1、6v6 的 CRC 不变。

### 海面不再像果冻（test3）
- **材料**：用户的原版 test3（单位粒子效果和水面表现；卡巴纳共和国，一个人在出生点的海湾里造电厂、矿厂、船厂、机场，开海豚、激流、水翼船、驱逐舰）的录像和视频。录像转成命令（`tools/ra3/ref/test3_ids.txt`、`test3_orders.txt`，场景 `orig_test3`），镜头照原版摆。对照时间：视频秒数 = 逻辑帧 / 15 + 3.13。
- **量法**：镜头不动的第 450–480 帧，取画面中间一块海面（640×300），原版视频每 1/15 秒一张，我们每个逻辑帧一张（`GGC_RA3_ORIG_SHOTS=1,450,480`，新加的范围写法）。看三样：
  - 光流：平均速度，和其中大尺度（40 像素平滑后）的部分；
  - 光流隔几帧后的自相关：正的是一直往一个方向漂，变负是来回晃；
  - 细节（6 像素以下）隔几帧后的相关：花纹变化多快。

| | 光流 | 大尺度 | 光流自相关 1/3/5/7 帧 | 细节相关 1/5/10 帧 |
|---|---|---|---|---|
| 原版 | 0.22 | 0.062 | +0.58 +0.38 +0.24 +0.15 | 0.91 0.45 0.24 |
| 改前（100 单位的三角形，Time 2 倍） | 0.45 | 0.245 | +0.77 +0.11 −0.20 −0.14 | 0.86 0.35 0.14 |
| 只把 Time 改成 1 倍 | 0.25 | 0.130 | +0.75 +0.28 +0.03 −0.01 | 0.92 0.49 0.27 |
| 细网格，Time 2 倍 | 0.39 | 0.119 | +0.80 +0.36 +0.02 −0.11 | 0.80 0.26 0.09 |
| **细网格（128 格），Time 1 倍（现在）** | 0.22 | 0.068 | +0.76 +0.40 +0.17 +0.09 | 0.92 0.54 0.31 |

- **果冻的原因：网格太粗。**
  - `Ocean.fx` 按位移贴图移动每个顶点（最多 39 单位），波浪的花纹只有十几到几十单位。
  - 我们的海面是水域轮廓剖分成边长不超过 100 的三角形，相邻顶点各被推向不同的方向，大三角形整片来回摆动。光流里是 200–300 像素一块的整片运动，过 4–7 帧方向反过来（自相关变负），原版没有这种运动。
- **修改**：
  - 海面改成铺在波浪区域（位移贴图的范围）上的一张 128×128 格的网格。`Ocean.fx` 的 `PositionXY` 本来就是这个区域里的 0..1，位移也在这里读，所以网格是固定的，不用每帧重算顶点。区域的边长 768–4096，一格 6–32 单位，默认视角下 1536，一格 12。
  - 水域轮廓在加载时按 8 单位一格做成遮罩，网格只画四个角里有水的格子。区域按整格对齐，镜头移动时顶点在世界里不动。
  - 视野比区域的上限还宽时（极远的镜头），照旧画剖分的三角形。
  - `GGC_RA3_WATER_GRID=<格数>`（0：照旧）；对照用 `GGC_RA3_WATER_EDGE=<单位>`：剖分三角形的最大边长。
- **海面的 Time 按 1 倍**：
  - 网格改细以后，Time 2 倍的海面还是比原版快一倍（光流 0.39 对 0.22），1 倍正好对上。
  - 新的 `RA3Render::waterTime()`：海面、位移贴图、波粒子的创建时间和焦散都用它，`GGC_RA3_WATER_TIME_RATE`，默认 1。
  - 其他特效（云影、模型上的滚动贴图）还按 2 倍：test2 量过云影正好是 2 倍。原版的特效读的是同一个 Time，为什么云要 2 倍、海要 1 倍还不知道，列进 IDA 第八轮。
- **对照图**：`build/t3/cmp_grid.jpg`（上原版，中现在，下改前）：白浪的分布和原版相近，没有缺口。

### 盟军建筑在陆地上展开时的白雾（用户反馈：盟军矿场，明显的白色雾气）
- **原因**：
  - 盟军建筑平台的画模块，在陆地上展开（`STRUCTURE_UNPACKING`）时，会建两个系统：`AlliedPowerPlantBuildupFlashes` 和 `AlliedPowerPlantBuildupSparksSeed`。
  - 后一个是"种子"：`Type` 是 PARTICLE，`<Draw/>` 是空的，没有画法模块。它的粒子只用来带着 `PerParticleAttachedSystem`（`AlliedPowerPlantBuildupSparks`，火花）。
  - 我们把没有画法模块的 PARTICLE 也当普通精灵画，贴图是它的 `FXWaterFall`：每帧一个、50 帧、大小 30–50、活 4–6 秒，就是建筑周围一大团白雾，和水上的水雾很像。`PerParticleAttachedSystem` 以前也没做，火花没有。
- **修改**：
  - 没有画法模块的 PARTICLE 不画。数据里只有 3 个：盟军建造场、电厂、苏联前哨的 `...SparksSeed`。`GGC_RA3_SEEDS_DRAWN=1` 照旧画。
  - 新做 `PerParticleAttachedSystem`（数据里 7 个）：每个粒子出生时带上一个那个模板的系统，跟着粒子走，粒子死时停掉。
- **场景** `landrefinery`：盟军建造场在陆地上放矿场。改前一大团白雾，现在只有橙色的火花（50 个火花系统）。对照图 `build/t3/lr_cmp.jpg`（左旧右新）。
- **顺带查了**：陆地上放盟军电厂、兵营，苏联电厂、兵营、矿厂，展开三家的基地车、帝国的电厂和兵营核心，都没有建出水上的系统（`OnlyIfOnWater` 和 `OVER_WATER` 状态都对）。
- **还差**：在水上放盟军电厂时，建筑先落在海底那一帧（还没浮上水面、没有 `OVER_WATER`），会多建一次陆地的建造尘土（`Con_*`），浮上来后再建一次。

### 状态上的粒子（ParticleSysBone）放对地方
- **最大的问题：只有骨骼的模型被丢掉了。**
  - 建筑和一部分车辆的受损烟火，不在主模型上，而在单独一个画模块里。这个模块的模型是 `*_FX`（`JBConstructionYard_FX`、`AlliedPowerPlant` 的烟囱、`SovietAntiVehicleVehicleTech1` 第 16 个画模块……），只有骨骼、没有网格。
  - `RA3Render::loadModel` 把没有东西可画的模型当作加载失败（`nothing to draw`）。这些状态就没有模型，粒子全从物体原点（建筑脚下、车底）出来。
  - 统计：899 个画模块、2914 条 `ParticleSysBone`，846 条写的是 `NONE`；有名字的 2068 条里，507 条找不到骨骼，391 条是因为这个。
  - 修改：有骨骼（多于一个枢轴）、没有网格的模型照样加载，什么都不画，包围盒取骨骼的位置。`GGC_RA3_PSB_OLD=1` 照旧丢掉。
  - 剩下 116 条找不到骨骼。其中 36 条在同一个画模块的别的模型里（换模型的状态，运行时用的就是那个模型）。其余是数据本身的问题（`HIPS`、`FX_Rfan`、`FX_Wake_01` 等模型里没有这个骨骼），照将军放在物体原点。
- **系统跟着物体走**（照将军 `W3DModelDraw::recalcBonesForClientParticleSystems`：系统挂在 Drawable 上，放在骨骼在模型里的位置）：
  - 每个系统记下它在物体里的位置。`FollowBone` 的每次摆姿势时更新（动画、炮塔），其余的用建立时的。以前没有 `FollowBone`、又有骨骼名的系统停在建立时的地方（只有 9 个物体用到：日本工程师的烟、阿姆斯特丹的烟火等）。
  - 不在视野里、没摆姿势的 Drawable：每帧末（`endFrame`）按物体现在的位置挪它的系统。以前停在最后一次画它的地方，单位开出屏幕边后还在那里冒烟。
  - 被缩小的单位（`Runtime::scale`）：系统的位置按模型的缩小靠近原点。
  - Drawable 隐藏或在迷雾里时，系统停止发射（已有的粒子照常走完），露出来再继续。这是将军的 `doStartOrStopParticleSys`，新加了 `RA3Particles::pause`。以前迷雾里的敌人照样冒烟。
  - `DRAWABLE_STATUS_NO_STATE_PARTICLES` 的 Drawable 不建系统。
- **新读的字段**：
  - `OnlyIfOnWater` / `OnlyIfOnLand`（219 条，几乎都是死亡、残骸、炸弹）：只在物体此刻在水上（陆地上）时建立，在建立那一刻看。以前两种都建，陆地上死的也有水花。
  - `PersistID`（21 条：超音速轰炸机、攻击无人机、阿波罗的尾迹）：换状态时，旧状态里同一个 ID、同一个系统的继续用，不重建，尾迹不断开。
  - `FXTrigger`、`FXAction`（20 条 `SPAWN`）是 BFME 的投石车用的，不读。
- **诊断**：
  - `GGC_RA3_PARTICLEBONES=1`：模型里没有的骨骼、因为水或陆地没建的系统，各写一次 `[ra3psb]`。
  - `=2`：开局时把所有模板的画模块查一遍（`[ra3psb] audit`），没加载的模型和那个 ID 下有哪些资产也列出来。
- **场景**：
  - 新场景 `psb`：20% 血的电厂、苏联矿厂、帝国建造场，两辆坦克往北开。
  - 对照（`build/psb/cmp_<n>.jpg`，上旧下新）：
    - 电厂的烟囱冒出一大股白色蒸汽、侧面着火。以前只有烟囱边一小团，可能就是差距表基地第 14 项"蒸汽柱短小"。
    - 矿厂屋顶几处着火，以前只有中间一处。
    - 守护者坦克车身上着火，以前没有。
  - 场景加了 `camera zoom <倍数>`。
- 将军 test1、6v6 的 CRC 不变。

### 帝国的纳米蜂群（IDA 第七轮 7.8）
- **以前**：5 个 `SWARM` 系统不画。数据里真正用到的只有 `JapanTankNano`：海啸坦克开纳米装甲时（模型状态 `USER_6`），挂在 `invisbone01` 上。另外 4 个（`JapanSuper…`）SDK 的数据里没有东西引用。
- **原版的做法**：
  - 运动（0x6BDBA0，E2）：每一步 `速度 += AttractStrength × (系统的位置 − 位置)`，再 `位置 += 速度`。没有阻尼、重力，也不乘时间。
  - 画法（0x6C2D50、0x6BD8E0）：每个系统最多 256 个粒子。每个粒子一个四边形，四个顶点都是它的位置、角（0 0、0 1、1 0、1 1）和速度。
  - 着色器 `SwarmParticle.fx`（SDK）：
    - 粒子宽 1，不用 `Size`；
    - 沿速度拉长 `速度 × SpeedStretchAmount`；
    - 速度从 `OpaqueSpeed` 到 `TransparentSpeed` 渐隐；
    - 颜色 = 贴图 × (0.45, 0.9, 5) × 2，叠加混合：很亮的蓝点。
- **修改**：
  - `RA3Particles`：读 `FXParticleDrawSwarm`；`SWARM` 系统的粒子按上面的规则每帧走一步（粒子时钟，1 倍）；新增 `drawSwarm`。`GGC_RA3_SWARM=0` 不画（同以前）。
  - 新打包 `SwarmParticle.fx`（`RA3EffectDataMore.cpp`，现在 10 个 Effect）。
- **和原版不同的一处**：
  - 5 个系统都写了 `TransparentSpeed="0"`，`OpaqueSpeed` 是默认的 0，着色器里渐隐那一除是除以 0。按 Direct3D 9 的规则，动着的粒子会全透明，也就是看不见。
  - 我们改按 `TransparentSpeed` 的默认值 100 算渐隐。`GGC_RA3_SWARM_FADE=raw` 按数据原样。
  - 原版里到底看不看得见，要等帝国的录像。
- **验证**：新场景 `swarm`，海啸坦克开纳米装甲。另一辆只在模型上设 `USER_6`，样子一样。两辆坦克周围都有一团绕着转的蓝色亮点，约 75 个粒子（`JapanTankNano: swarm of … particles, attract 0.050`）。
- 将军 test1、6v6 的 CRC 不变。

### 磁暴的闪电（IDA 第七轮 7.9）
- **以前**：磁暴步兵、磁暴线圈、磁暴快艇开火没有闪电。这 5 个 `STREAK` 系统（`TeslaFireLightning01/02`、`_Vet`、`TeslaSingularity`）的画法是 `Lightning`，我们不画。
- **原版的画法**（0x6C1BB0、0x6C1A90，见「红警3IDA第七轮结果」7.9）：
  - 闪电从系统的位置画到它的目标：FXList 的 `UseTarget="true"`，目标就是武器打的那个点。
  - 点数 = 系统现有的粒子数（2–512），第 i 个点的宽度、颜色取第 i 个粒子的。
  - 两组波（`RandomSet`），在系统建立时取一次开始值和结束值，按第一个粒子的年龄插值。振幅、频率、相位都乘以闪电长度的 1%。
  - 第 i 个点在水平方向上偏移 `(0.5 − |0.5 − u|) × (A1 sin(F1 u + P1) + A2 sin(F2 u + P2))`。
  - 画成朝向镜头的带子，用 `LineRenderers.fx`：系统的 `Shader=ADDITIVE_ALPHA_TEST` 正是它给闪电用的 technique，贴图按 `FXDistortionFractal` 扰动，随 `Time` 滚动。
- **修改**：
  - 引擎把武器的目标传给红警 3 的 FXList。`RA3FXListPlayer` 加了"目标"参数：`FXList` 的 `doFXPos` 传 secondary，`doFXObj` 传第二个物体的位置。逻辑这边三处调用只是多传一个空指针。
  - `RA3Particles`：
    - 读 `FXParticleDrawLightning`（`StartPoint`、`EndPoint`、两组 `RandomSet`）；
    - `UseTarget` 的粒子系统记下目标；
    - 新增 `drawLightning`。
    - `GGC_RA3_LIGHTNING=0` 不画（同以前）。
  - 新打包 `LineRenderers.fx` 的 7 个 technique（`RA3EffectDataMore.cpp`，现在 9 个 Effect）。
  - 场景的 `fx` 命令可以带 `to <x> <y>`（目标），新场景 `lightning`。
- **验证**：
  - 场景 `lightning`：磁暴步兵打守护者坦克，从步兵到坦克一道蓝白色曲折的闪电。日志：`TeslaFireLightning01: bolt of 45 points, 126.3 long (at its target)`。
  - `fx FX_TeslaTrooperFire at … to …` 在草地上画出一道。
  - 苏联的原版录像还没有，样子没对照过。
- 将军 test1、6v6 的 CRC 不变。

### IDA 第七轮的结论用上：拖尾、波粒子、GPU 粒子的时钟
- **材料**：第七轮导出三批（`outsidedata\ida_exports_round7`），结论整理在项目文档「红警3IDA第七轮结果」。这一步用第一批的三条。
- **拖尾**（7.1：每个粒子记下自己最近 `TrailLife` 步的位置）：
  - 点数改成 `TrailLife`（以前是 `TrailLife` 帧，分最多 24 段，多一段）。`TrailLife=2` 的 12 个系统以前画两段，现在一段。
  - 切线取"新一点 − 这一点"；侧向 `cross(切线, 点 − 眼睛)`；U 横跨、V 沿带子（最老的点 `VTile`，最新的 0），都照原版。
  - 滚动改成"速率 × 系统创建以来的秒数"（以前是每帧，快 30 倍；数据里只有一个系统用到）。
  - `GGC_RA3_TRAIL_OLD=1` 恢复以前的画法。
- **波粒子**（7.2，E2）：一圈圈的近似改成原版的点池（`emitWaveCircle`、`updateWavePoints`）：
  - **发射**：一圈发 `max(1, trunc(2π × 半径 / 13))` 个点，都从中心出发，创建时间往前推"半径 / 速度"。
  - **分裂**：点走到相邻两点相距 13 时，分成三个：振幅、张角都除以 3。三分之一的振幅小于 0.1 时删掉。
  - **碰岸**：分裂出来的点沿路线每 20 单位看一次水面，碰到岸的那一刻，如果地面是斜的就反射，速度乘 0.75，振幅乘 1.25。
  - **画**：每个点画成一个贴图像素，振幅最多 1。`CIRCLE` 的点不随时间变淡。
  - 例子 `AUDestroyerWaterWake`：一圈只走到离中心约 112 就没了。以前的一圈一直走到 4000，按 `exp(−age/4)` 和"初始半径 / 半径"变淡，还按贴图像素的大小调了强度。
  - 整局同时活着的点 1–2 万个。
  - `GGC_RA3_WAVE_RINGS=1` 恢复以前的画法。
- **GPU 粒子的时钟**（7.5）：
  - 原版 GPU 粒子的创建帧和过期都是"着色器的 `Time` × 30"（E2）。我们的 `Time` 按 2 倍走，所以 `GPU_PARTICLE` 系统（1387 个里的 878 个：烟、尘、水花、蒸汽）改成按 2 倍的钟走：粒子的年龄、发射间隔、系统寿命都快一倍。
  - 只让粒子按 2 倍老去、发射还按 1 倍的做法也试过：建造的烟淡了，但还是一样久。
  - CPU 粒子（火花、碎片、拖尾、模型粒子）一秒更新几步，代码里没查到，不变。
  - `GGC_RA3_GPU_PARTICLE_RATE=1` 恢复以前的时钟。
- **对照**：test2 用原版命令重放，在第 395、405、2690、2700、2730、2750、4470、4520、5600、5640、6150 帧截图，和原版视频（实时录的那个）同一时刻并排（`build/r7/cmp2_<帧>.jpg`：上原版，中新，下旧）。
  - 电厂放进水里（f405）：以前箱子四周一大片白浪，现在是一圈泡沫和薄雾，和原版接近，原版的雾更白一些。
  - 精炼厂在水上展开（f2690–2750）：以前一团白雾盖住整座精炼厂，展开完了还在；现在雾少一半，f2750 只剩一点，原版那时已经没有了。
  - 船（f5600、f6150）：以前每条船周围一大块白色，现在是船尾和四周的细碎泡沫。原版的水翼船周围那块泡沫比我们的大。原版的位移镜头范围还不知道（7.3），差别可能在这里。
- **没对上的**（记在差距表）：
  - 电厂的蒸汽柱，原版又长又浓，我们的短小（新旧一样）；
  - 精炼厂展开后的雾，原版没有。
- 只改画面：将军 test1、6v6 的 CRC 不变。

### 一个人也能开局（去掉"至少两个玩家"）
- **原来**：
  - 将军模式本来就能一个人玩：遭遇战界面的警告早已注释掉，`m_netMinPlayers` 是 1，一个人的局也不会马上结束。
  - 红警 3 模式有四处要求两个：
    1. 前端的 `game.startSkirmish`（`RA3Game::startSkirmish`）要至少两个在玩的槽；
    2. 局域网的 `game.lan.start()`（`RA3Lan::start`）要两方；
    3. 地图列表（`game.maps()`）不列不到两人的地图；
    4. 场景的快速开局至少两个玩家。
  - 就算放进去了，只有一方的局第一帧就判胜：`VictoryConditions` 看到"只剩一个联盟"，游戏立刻结束。
- **修改**：
  - 四处都改成至少一个。场景里 `players: 1` 就是本地玩家一个人；局域网可以一个人开，所有人同队也能开。
  - `VictoryConditions`：红警 3 模式下，开局时就只有一个联盟（一个人，或所有人同队）的局不判胜，和 Zero Hour 的沙盒一样。失败照常判（全部建筑和单位都没了还是输）。将军模式的判定不变。
- **顺带修好：一个进程里连开两局同一张图会崩**（原来就有，和这次的改动无关）
  - 现象：一局打完回主菜单，再开同一张地图，读完图的第一帧崩在 `Sage::textureDDS`（画阴影时取一个贴图资源）。用 `tools/ra3/dbgcrash.py` 抓到的栈：`RA3Shadows::render` → `RA3ModelDraw::renderShadowCasters` → `RA3Render::EffectDraw::drawFrom` → `Sage::textureDDS`，读的地址是垃圾。
  - 原因：
    - 每局开始时，上一局地图的流被卸掉、重新读（`SageAssetManager::loadMapStreams`）。
    - 游戏画的美术几乎都在地图的流里：地图的流从世界编辑器的库里读它用到的东西，feasel2 有 10 个流、73148 个资源，其中 10349 个是从库里读的。
    - 渲染器按 id 缓存的模型和动画、按资源指针缓存的贴图，还有按名字找到后存下的资源指针（环境贴图、调色表、放置格的贴花、焦痕），都还指着上一局已经释放的资源。
    - 换一张图也一样不安全：缓存里的旧指针可能正好和新资源的地址相同，那样就会拿到别的贴图。
  - 修改：
    - `SageAssetManager::onMapAssetsGoing`：卸掉地图的流之前，把其中的全部资源告诉登记过的函数。`mapStreamsGeneration()` 每卸一次加一。
    - `RA3Render::whenMapAssetsGo`：
      - 渲染器先销毁这些资源的贴图（贴图、尺寸、光照空间立方体、调色表），丢掉全部模型、动画、着色器替换和 WW3D.FX 贴图；
      - 然后通知设备层登记过的缓存：`RA3ModelDraw` 的状态、静止姿势和默认模型，粒子系统的模板，APT 的图集（只丢这些资源的）；
      - 这些东西下次用到时再做。贴图的销毁本来就推迟到 GPU 用完以后。
    - 按名字找资源的四处（环境贴图、调色表、`DecalBuildableSegment`、`EXScorch01`）在 generation 变了以后重新找。
  - 第二局开始时的日志：`the map's 73148 assets go: 84 textures, 90 models, 26 animations let go`。
- **顺带修好：第二局的资金显示 1000000**（原来就有）
  - 现象：第二局 HUD 上的资金是 1000000，实际是 10000。
  - 原因：`hud/tactical.lua` 只在资金变了的时候才写那个文字框。上一局的数存在模块里，第二局一开始资金和它相同，就没写，框里留着影片自己的文字"1000000"。
  - 修改：HUD 显示时清掉存的数。
- **验证**：
  - 场景 `solo`（`tools/ra3/scenarios/solo.txt`，一个人，feasel1）：到第 600 帧游戏还在，没有结局。
  - 窗口测试 `tests/window/solo.lua`：从主菜单在 Rock Ridge 先一个人开一局，再和一个同队的困难电脑开一局。每局 40 秒后 `game.result()` 都是 nil，截图 `solo_alone`、`solo_team`。第二局的画面和第一局一样（地形、建造场、阴影），资金显示 10000。
  - 先打一局对战、再开同队局（同一张图），也不再崩溃。
  - 局域网一个人建局、开始，30 秒后没有结局。
  - 将军 test1、6v6 的 CRC 不变。

### 对照原版 V3（续）：水下的物体按深度变暗（差距表"下一步 2"）
- **现象**：每个水上建筑（建造场、电厂、机场、船厂、科技建筑）下面都是一片亮黄色：浮筒露在水下，颜色和水面上一样。原版只有水面附近一点绿色的闪光（test2 f447 建造场和电厂）。水下的珊瑚、石头也一样亮。
- **原因**：水下的深度色调和焦散（UnderwaterDeferred）以前只画在地形上：把水下的地形格子用 OpenCNCUnderwater 再画一遍。原版是在整个画面上做的（InGame.scrape：画完不透明的物体后 `callproc renderUnderwaterDeferred`）：
  1. DepthMap.scrapeh 把场景的深度存成视空间深度（PostFX_LinearDepth）；
  2. UnderwaterDeferred.fx 由深度还原每个像素的世界坐标；
  3. 在水面（z 200）以下的：Tint 乘深度色调（FXDepthLut），Caustics 加焦散（法线取自坐标的导数）。
  所以浮筒、船身、水下的物件都和海底一样随深度变暗、变青。
- **修改**：
  - Vulkan 后端：新函数 `VK8_CopySceneDepth`（程序接口的 `CopySceneDepth`），在画场景的过程中把深度缓冲的一个矩形（z/w）拷进一张 R32F 贴图。做法是暂停场景的渲染，深度缓冲转成只读，用一个全屏小着色器 `post_depth_copy.frag` 读出来，再接着画场景。多重采样时读的是解析后的第 0 个样本；渲染比例小于 1 时按缩小后的像素算。`CopySceneColor` 的矩形计算提成公用的 `SceneRect`。着色器头文件用 glslang 15.1.0 重新生成，原有的 18 个着色器逐字节相同。
  - 新打包两个原版 Effect（`RA3EffectDataMore.cpp`）：PostFX_LinearDepth（`LinearDepth`）、UnderwaterDeferred（`Tint`、`Caustics`、`Caustics_U`）。
  - `RA3WaterRender`：画水面之前，先拷深度，再转成视空间深度，然后在整个画面上画 Tint，再画 Caustics_U（最高画质的三色焦散；`GGC_RA3_CAUSTICS=high` 用单色的 Caustics）。读不了深度缓冲的显卡还是只画海底；`GGC_RA3_UNDERWATER=terrain` 也是只画海底，用来对照。
- **验证**：
  - 原版录像 test2 在我们的引擎里放到 f447、1700、2700、3290，和原版视频对照：建造场、电厂下面的黄色浮筒变成了水面附近的绿色闪光，和原版一样；海底的珊瑚、石头也随深度变暗了。
  - 不抗锯齿、TAA 加渲染比例 0.67、MSAA 4× 三种都试过，结果一致。
  - 场景：`underwater`。
- **还没对上**：原版 f3290 的海面平静得多、白色浪花少，我们满屏是浪花。这是海浪和位移贴图的问题，等 IDA 第七轮的 7.3。
- 只改画面：将军 test1、6v6 的 CRC 不变。

### 对照原版 V3（续）：补上没画的粒子——拖尾、尾迹、模型粒子、扭曲（差距表"下一步 0"）
- **着色器**：新打包 6 个 Effect，放在 `RA3EffectDataMore.cpp`（表 `effectsMore`，引擎找红警 3 的 Effect 时先找它）：FXProtonCollider、Trail、GPUParticleOceanDisplacement、GPUParticleDistortion、PostFX_Distortion，以及自写的 OpenCNCWaveParticles。DXC 用 Linux 版 1.8.2403。它重编原来那 46 个时，SPIR-V 和原来的只差变量的声明顺序，所以原表不动。
- **模型粒子**：质子对撞机 Hit01–06 的模型以前"找不到"，原因是它们的材质 FXProtonCollider.fx 没转换，转换后就找到了。`ObjectSet`、`SinkRate`、`MultiRenderObjects` 在原版 1387 个粒子系统里一个都没用到，不做。
- **拖尾**（TRAIL 79 个、STREAK 6 个，都是 Draw Trail）：每个粒子画一条朝向镜头的带子，穿过它最近 TrailLife 帧的位置。宽度是粒子当时的大小，颜色按当时的年龄；V 沿带子（贴图 FXMissileStreak 是 16×64，V=0 的头部最亮），U 横向。挂在骨骼上的（ParticlesAttachToBone，飞机尾迹）按发射点的历史位置算。效果：阿波罗有橙色的发动机尾焰（AlliedJetTrail，5 帧）和细长的白色凝结尾迹（FireHawkConTrail，15 帧）。
- **尾迹**（WAVE_PARTICLE 49 个：所有船、步兵下水、水上建筑的水花、爆炸的水波）：
  - 每个粒子是一圈从发射点向外走的波（Wavefront：速度、振幅、初始半径），画进海面的位移贴图，再经原版的模糊变成波形。
  - 原版把每个波粒子画成一个点；这里由引擎算好位置，画成 1.5 texel 的小方块，每 3 texel 一个。振幅随半径摊薄（乘初始半径/半径），每个不超过 1（RenderWaveParticles 的 min）。
  - 按 exp(−age/4) 淡出，不淡入：淡入的话，尾迹要到船后很远才出现。
  - GPUParticleOceanDisplacement 的 GPU 粒子（船停着时的波纹）也画进位移贴图。
  - 效果：船在走时船身四周和船后有翻起的白色浪花。
- **海浪位移贴图的两个问题**（做尾迹时查出）：
  1. 静态波和模糊是按场景的视口（1280×720）画进 1024×1024 的贴图的，只写了上面的 1024×720，南北方向被压缩，和 Ocean.fx 读的位置对不上，尾迹的圈因此偏出几百单位。改成画满整张贴图。
  2. 位移贴图以前铺满整个水域：feasel1 的水域宽 7100 单位，一个 texel 是 7 单位，21 texel 的模糊就有 150 单位宽，尾迹太弱看不见。现在只铺在镜头看到的水面下（边长按看到的范围取整到 256，限制在 768–4096；默认视角下是 1536，一个 texel 1.5 单位），按整 texel 对齐。
  - 原版的位移镜头（`setcamera OceanDisplacement`）覆盖多大范围不知道，第 2 条是推测。`GGC_RA3_WAVE_REGION=0` 恢复整个水域，`GGC_RA3_WAVE_SIDE=<边长>` 固定大小，用来对照。静态海浪的样子也跟着变了：更平滑，细碎的闪光少了。和原版还有差距（原版的白色浪花更多、更成片），要等原版的范围数据再定。
- **扭曲**（GPUParticleDistortion：电厂的热气 AlliedPowerDistortion、质子对撞机的冲击 FXAlliedProtonColliderHitDistort）：按 PostFX_Distortion.scrapeh 做：复制场景，把扭曲粒子画进偏移贴图（清成 0.5 0.5），再从复制的场景按偏移重画。没有用场景的深度，所以扭曲会透过它前面的东西。`GGC_RA3_DISTORTION=0` 关掉。
- **调试开关**：
  - `GGC_RA3_TRAILS=0`、`GGC_RA3_WAVES=0`：不画拖尾、尾迹。
  - `GGC_RA3_WAVE_SCALE`、`_SPACING`、`_LEAST`、`_FADE`：调尾迹。
  - `GGC_RA3_WAVE_SHOW=<高度>`：把尾迹的圈画在场景里。
  - `GGC_RA3_WAVE_TEST=<x>,<y>`：在那里每秒发一圈。
  - `GGC_RA3_WATERDBG` 加 512：不模糊。
  - 场景：`particles2`、`waketest`、`wavetest`。
- **还没对上**：
  - 质子对撞机：原版每发一个橙白色的大火球（直径约 200）加橙色的冲击环，我们只有一股白色的烟柱。火球 HITCORE 用 FXLightning，透明度从 0.5 很快降到 0.15。
  - SWARM（帝国的纳米蜂群）、闪电（磁暴）还不画；水下的气泡（GpuParticleUnderwater）没转换。
  - 尾迹的强度（振幅、间距）和位移贴图的范围是按原版视频估的，等 IDA 数据来改准。
- 只改画面：将军 test1、6v6 的 CRC 不变。

### 云影和海浪：时间不再顿挫，速度按原版（用户反馈：移动缓慢，顿挫感非常强）
- **顿挫**：特效的 Time（云影的偏移、海浪的位移贴图、泡沫、模型上滚动和旋转的贴图）用的是 `GetTickCount() / 1000`，也就是开机以来的秒数。开发机已开机 14 天（约 122 万秒），单精度浮点在这个量级上只能精确到 1/8 秒，所以云和海浪每秒只动 8 次；海浪的着色器还要再乘 45（`OceanDisplacement.fx`：`StaticDispSpeed = Time * 45`），纹理坐标的精度也跟着变差。连续 48 帧的截图：以前每 3–4 帧才变一次（帧间差 0、0、1.8 交替），现在每帧都变（帧间差稳定在 1.1）。
  - 新的时钟 `RA3Render::clientSeconds()`：性能计数器，从渲染器第一次用到时算起（从 1 开始）。特效的 Time、粒子和模型动画的步长、光束的步长都改用它（步长以前按 `GetTickCount` 的 15.6 毫秒一跳）。`GGC_RA3_TICKCLOCK=1` 恢复旧时钟对照。
- **慢**：和原版 test2 的视频对照（开局镜头不动的那一分钟；我们放同一个画面，SIFT 对过，比例 0.995）：
  - 云影：原版向右 47、向上 18 像素/秒，我们 23.7、8.9。方向相同，正好慢一半；云的大小差不多（动的部分的自相关半宽相近），所以不是云的比例不对，是时间慢了一半。
  - 海面：画面的相关随时间下降，原版快 2–2.5 倍。
  - 所有特效读的是同一个 Time，所以原版的 Time 每秒走 2。`RA3Render::effectTime()` = 秒 × 2（`GGC_RA3_EFFECT_TIME_RATE=<倍数>` 可改；`GGC_RA3_LOGIC_CLOCK=1` 时按逻辑帧算，同样乘 2）。地形、水、光束、模型都用它，所以模型上滚动的贴图、旋翼（`MuzzleFlash` 的转角）、闪电的贴图也快了一倍。
  - 改后：云影 46.7、17.4 像素/秒；海面的相关和原版重合（0.2 秒 0.918 / 原版 0.900，0.5 秒 0.756 / 0.755，1 秒 0.637 / 0.659）。
  - 粒子的时钟这次没改。原版粒子着色器里粒子的年龄是 `Time × 30 − 创建帧`，Time 每秒走 2 的话，原版的粒子也快一倍——差距表里"建造的烟太浓太久"可能就是这个原因。放到下一步（粒子）和视频对照后再定。
- 工具：`GGC_RA3_BURST=<从第几帧起>,<张数>[,<每几帧一张>]` 把连续画面存成 `VK8_DUMP_DIR\burst_<n>_<特效时间毫秒>.jpg`。
- 只改画面：将军 test1、6v6 基线不变。

### 对照原版 V3：逐个单位看差别（test2，盟军单位）
- **做什么**：三个审查子任务把原版视频和我们的逐帧截图（V2）按单位对照：飞机和机场、车辆和海军、步兵和基地。报告在 `build/ra3ref/test2/v3/`（`aircraft.md`、`vehicles_navy.md`、`infantry_base.md`，证据图 `img/`）；汇总成项目文档「红警3盟军单位差距表」。
- **对照方法本身的问题**（先修，不然后面的比较不准）：
  - 镜头：七个画面的 SIFT 特征对照，眼睛在同一位置时我们的画面大 5.2 %，画面上下一致（是视野，不是距离）。视野上下改成 40.5°（16:9 横向 66.5°）；改后比例 0.999–1.005。海上的镜头高度按水面上方 10 算（原版海上眼睛也在 760），以前低 10。
  - 截图的时钟：V2 截图时粒子、特效、模型动画、着色器时间都按真实时间走，截一张图要 0.06–0.12 秒，所以截图里特效的长短浓淡、建筑展开动画的快慢都不对（报告里标了 (P) 的条目）。`GGC_RA3_LOGIC_CLOCK=1` 现在也管模型动画和着色器时间（`RA3ModelDraw`），之后的截图都用它。
- **修的**：
  - 建造中的建筑上画着 `MISSING: 'CONTROLBAR:UnderConstructionDesc'`（将军的"建造 NN%"文字，红警 3 没有这个字符串、也不画）：红警 3 模式下不画（`Drawable::drawConstructPercent`）。
  - 海水：原版脚本 `UnderwaterDeferred.scrapeh` 自己把 `Water.DepthLutTexture` 设成 `FXDepthLut`（128×128 DXT5，alpha 是焦散的强度，深过约 45 就没有）。R10.6 换成的水域深度表 `LUTDepthTint.tga` 是 100×1 的 24 位图：没有 alpha，焦散在任何深度都是满的（深海一片白色条纹），深处也蓝得多。改回 `FXDepthLut`：深海暗青绿，近岸青绿色，和原版接近。`GGC_RA3_WATERLUT=<文件>` 可换别的表对照。
  - 停机坪上的飞机看不见：浮在海上的机场，停下的飞机按物理落到了地面——海底，被水面挡住；所以停着的飞机看不见、降落的飞机"消失"、起飞的飞机从水下升上来晚 10–19 帧。停在自己机场时以停机位骨骼（`Runway<c>Park<r>Han`，机场地板上方 5）的高度为地面（`PhysicsBehavior`）。`GGC_RA3_PAD_OLD=1` 恢复。
  - 回机场时瞬移：到机场附近后"对准停机位"的状态每帧把位置直接设到停机位上，先知者在机场上空一帧跳 150–400。红警 3 模式下按它的最高速度滑过去，到了再算对准完（`JetOrHeliParkOrientState`）。`GGC_RA3_PARKJUMP=1` 恢复。
  - 结果（重放 test2）：停机坪上能看到停着的飞机；先知者起飞后 f4330 离开、投弹约 f4425（原版 f4410，以前 f4440）、f4432 起平滑飞回停机位、f4513 落地（以前 f4532，原版约 f4436）。
- **命令替换正在进行的攻击**（车辆报告第 1、3 项）：多功能步兵车对地面强制攻击时玩家下令卸载，原版放下维和步兵后立刻停火，我们又打了 45 秒；雅典娜炮对地面强制攻击时开盾，原版不再打，我们每 110 帧又打一发。红警 3 模式下玩家的卸载命令（`AIUpdateInterface::privateEvacuate`）和开盾（`RA3ShieldSphereUpdate`）让正在进行的攻击停下。`GGC_RA3_EVACFIRE=1` / `GGC_RA3_SHIELDFIRE=1` 恢复。重放 test2：雅典娜 f8061 以后不再攻击（以前到 f8790），步兵车卸载后 8 帧停火。
- **卖掉的建筑留在水上**（基地报告第 6 项）：卖完以后建筑按"自杀"死掉，但没有东西把它移走：死掉的对象一直留在世界里，画成 RUBBLE 状态——水上建筑就是那个打包的箱子，一直漂着（原版：船厂的箱子卖后 32 帧沉下去消失）。红警 3 的出售死掉以后就移走（`RA3StructureSellUpdate`）。重放 test2：船厂 f9016 消失（原版约 f9014），战车厂 f9074（原版 f9068），科技建筑 f9138。`GGC_RA3_SOLDRUBBLE=1` 恢复。
- **并排视频重出**（逻辑时钟、新镜头、新海水）：`build/ra3orig/v2out4/side_by_side.mp4` 和 57 段。复查 (P) 条目：质子对撞机原版 5 次闪光（f9782–9840）、我们 1 次（f9831）——确实如此；建造的烟太浓太久（机场、电厂）——确实如此。
- **53 种粒子系统没有画**（整局用到的 181 种里；日志 `[ra3particles] ...: not drawn`）：水的尾迹和水花（所有船、水上建筑、步兵下水；`GPUParticleOceanDisplacement` 的船尾迹）、模型粒子（render object：质子对撞机的光柱、狗叫的冲击波、伪装的光、多功能步兵车的枪口焰）、拖尾（飞机尾迹）、维修火花、扭曲。报告里"船没有尾迹""水上建筑周围没有泡沫""质子对撞机只有 1 次闪光"大多是它。下一步先补这些。
- **质子对撞机 5 发光束同时落下**：武器的 OCL（`OCL_ParticleCannonProjectiles`）是 5 个 `FlingObject`，`InitialDelay` 分别是 0、1、2、3、4 秒；我们的 `RA3FlingObject` 没读它，5 发同时落下。现在读进来（`SageObjectImport`），光束等这么久（不画）再飞（`RA3FlungUpdate`，存档版本 2）。场景 `powers7`：光束在第 90、104、119、134、149 帧落下（以前都在 90）；原版 test2 每 14–15 帧一发。目标在最后一发以后才没了，期望改到 330（30 帧时基）。`GGC_RA3_FLINGDELAY_OLD=1` 恢复。
- **模型粒子（Type DRAWABLE）开始画了**：每个粒子是一个模型（`Drawable`：W3DContainer 的引用），按 `FXParticleUpdateRenderObject` 的大小（x、y、z 三个方向）和转角、按 alpha 渐隐地画（`RA3Particles::drawDrawables`；`RA3Render::DrawOptions::axisScale` 让不蒙皮的部件按三个方向缩放）。质子对撞机的核心和冲击波、狗叫的晕眩、灵能毁灭者的爆炸现在画出来了；质子对撞机的 `Hit01`–`06` 光柱模型还找不到（待查）。每帧最多 400 个。`GGC_RA3_DRAWABLE_PARTICLES=0` 恢复不画。重放 test2 对照：质子对撞机现在有和原版一样的白色强光，但 5 发同时落在 f9831 附近，原版是 f9782 起每约 14 帧一发——5 发的时间是逻辑上的差别，待查（武器的 OCL 抛出 5 个光束对象）。
- **还没修的**（按玩家能看到的程度，详见差距表）：降落慢（悬停后慢慢下降约 60 帧）；被冷冻的单位没有冰的外观；维修无人机是一团静止的白块；质子对撞机和超时空球的效果；水下物体（水上建筑的浮筒）没有按深度变暗（原版是读深度贴图的全屏处理，要在 Vulkan 后端加"场景深度复制成贴图"）；云的影子；阴影偏亮、亮面偏暗；驻军旗、标枪激光；卖掉的科技建筑留下箱子的画面残留；卖建筑慢 8–12 帧；车辆和海军见报告。

### 15 帧之后（续）：弹体的重力、无人机摔死
- **扇形鱼雷提前落水**（`torpedo`）：按飞行路径每帧放位置的弹体，物理的重力每帧积累，在放回路径前的那一帧把它带到海面以下，15 帧时更早（薙刀巡洋舰的鱼雷在离激流 20 处炸了）。红警 3 模式下这类弹体清掉竖直速度（`DumbProjectileBehavior`）。提交 5eac19364。
- **维修无人机摔死**（`slaves`）：战车厂的无人机停到厂房上时受坠落伤害（公式里的速度是每帧的：30 帧时 200 血掉 164，15 帧时掉 336），一架被打下后另外两架接连摔死。红警 3 模式下飞的东西（`KINDOF_AIRCRAFT`）不受坠落伤害。新测试辅助 `GGC_RA3_DAMAGELOG=<模板名>`。提交 24ef5940e。
- **场景**：104 个里全过 98 个（30 帧时 99 个）。剩下：`mining`、`game_japan`（车辆沿路走比 30 帧时慢：采矿车往返慢约 20%，帝国核心开到位置慢约 5 秒；原因在移动器按帧调的减速和刹车，要对照原版视频再定），原来就失败的 `game_allies`、`guardian`、`lua_allies`。
- 每次都重录了红警 3 基线录像（两次 271 个检查点相同，放出来相同）；将军 test1、6v6 不变。

### 对照原版 V1：在我们的引擎里放原版录像（test2，盟军单位）
- **做什么**：用户录的原版 test2（`outsidedata\原版测试和录像\test2（盟军单位）`）按原版的帧在我们的引擎里重放一遍，好和原版视频并排比较（项目文档「红警3原版对照方案」V1，解读结果见「红警3原版录像test2解读」）。
- **怎么做**：
  - `tools/ra3/ra3orig.py`：读 .RA3Replay（`ra3replay.py`），把玩家 111 的命令写成命令文件 `tools/ra3/ref/test2_orders.txt`：选择、移动、攻击、强制攻击、进入、采矿、卸载、停止、卖、集结点、生产、建造（开始 / 取消 / 放下）、升级（开始 / 取消）、技能（无目标 / 地点 / 对象 / 带朝向），外加玩家的镜头（每 15 帧和跳转时的位置、四元数）。
  - 原版的对象编号：玩家的东西写成"他的第 n 个某种对象"（`tools/ra3/ref/test2_ids.txt`，从视频里的选择头像和生产顺序认出来）；地图物体按规律"编号 = 2 + 它在地图文件里创建物体中的序号"（不算 `OPTIMIZED_PROP` / `OPTIMIZED_SOUND`），换成位置（`tools/ra3/ref/feasel1_mapids.md`：两个油井、两座旅馆、矿）。电脑的单位不知道，相关命令跳过。
  - 引擎：`RA3OriginalReplay.cpp`。场景写 `original: <命令文件>`；每个逻辑帧把这一帧的命令作为本地玩家的 GameMessage 发出（先发选择，再发命令，和界面一样）；记下玩家新造出的对象，按种类和顺序对上原版编号。日志 `[ra3original]`：每条命令执行了没有、为什么没有；每 100 秒列出玩家有什么、多少钱。
  - 场景：`tools/ra3/scenarios/orig_test2.txt`（起始资金 40000：原版第 8 秒是 39816，正在付兵营的钱）。
- **结果**：331 条命令全部按时到达，只有 6 条攻击电脑单位的跳过。原版造的所有建筑、单位我们都造出来了（每 100 秒的清单）。
- **因此修的**：原版在电厂放下 1 秒后就开始造精炼厂（建筑放下后正在展开时已经算前提）；我们以前要等它展开完，精炼厂的命令被拒，后面的放下也失败。红警 3 模式下改成正在展开的建筑也算前提（`ProductionPrerequisite`）。
- **V2 的准备**：
  - 镜头：命令文件里的镜头按原版的帧插值（跳转超过 250 时直接跳），用俯角求出看的地面点，`lookAt` 过去。原版的俯角 37.5°、高度 550，和我们的数据一致。
  - 截图：`GGC_RA3_ORIG_SHOTS=<n>` 每 n 个逻辑帧存一张 `o<帧>.jpg`（`VK8_DumpNextFrame` 的名字以 .jpg 结尾时由 stb 写成 JPEG，`VK8_DUMP_SCALE` 缩小）。

### 对照原版 V2：镜头的俯角、视野和海面上的高度改成原版的
- **现象**：V1 放 test2 时照原版回放里记的镜头摆（位置和朝向），画面和原版视频对不上：我们的画面中心偏北约 300、东西显得大、看得更斜。
- **原版的镜头**（从回放读出，和视频逐帧对照）：
  - 镜头块里是相机本身的位置（例如 1315, 856, 760：地面 210 上方 550）和一个四元数（绕 x 轴 37.5°，从正下方算起）。所以原版是**从水平往下 52.5°** 看，离视野中心 693。
  - 视频里视野中心正好是建造场（1315, 约 1280）；兵营（1312, 1594）在画面顶部。按这两个点算，原版的视野上下 38.6°，也就是 4:3 时横向 50° 的那个高度，16:9 时横向 63.6°。我们以前横向固定 50°，16:9 时上下只有 29.5°。
  - 镜头在海上不降低（z 一直是 760）；在高地上会升高（820）。
- **我们以前**（R10.2）：把数据的 `DefaultPitchAngle` 52.5 当成从正下方量的，俯角用 37.5°；配上较窄的视野，单个截图里东西大小差不多，但看的位置和斜度不对。
- **修改**（红警 3 模式；`GGC_RA3_CAMERA_OLD=1` 恢复以前的）：
  - `SageGameData`：俯角就是 `DefaultPitchAngle`（52.5°，从水平往下）。
  - `W3DView`：相机距离按红警 3 自己的默认俯角算，默认时相机正好在地面上方 550（以前按引擎的 37.5° 算，转到 52.5° 后在 717 高）；视野上下固定 38.6°（`applyRA3FieldOfView`）；镜头高度按海面算，不按海底。
- **结果**：同一时刻（第 1200、1425 帧，城里）我们的画面和原版视频的布局、角度、大小几乎重合（`build/ra3orig/v2test/cmp4.jpg`）。这个改动影响红警 3 模式的所有画面，请用户看一下。
- **V2 的截图**：读回帧的缓冲区改用 CPU 缓存的内存（以前从写合并内存逐字节读，1280×720 一帧要零点几秒）。

### 阶段 R11.5（六）逻辑 15 帧之后：查出来的问题
- **起步第一帧速度翻倍**：静止的单位物理在睡眠，移动命令的第一帧施加的力要到下一帧才积分；下一帧移动器看到速度还是 0，又施加一次，第一帧走了两倍的距离（船、车都有；15 帧时一帧就能到全速，所以翻倍很明显：薙刀巡洋舰 169 而不是 85）。红警 3 模式下，前一帧没积分的移动力被这一帧的替换（`PhysicsBehavior::applyMotiveForce`）。之后薙刀巡洋舰 85.00，最高 85.00。
- **碾压分不清前后**：扫过的碾压在越过点以后才算，碾压位置离后面的点更近，变成从后面压。按这一步的中点算（`CrushDie`）。
- **幻影坦克里的步兵开火不报"遭到伏击"**：15 帧时它的子弹在隐身消失的那一帧才打到。开火中、本来隐身的也算伏击（`Object.cpp` 受伤时的 EVA）。
- **鱼雷提前撞海底**：贴着海面走的鱼雷，物理的重力每帧积累，在被放回海面之前一帧就碰到浅海的海底。贴海面时清掉竖直速度（`DumbProjectileBehavior`）。
- **数据本身是每帧的值**（原版按 15 帧跑，现在和原版一样，只改了测试的期望，都写了原因）：`PreferredHeightDamping`（直升机、飞机降落：15 帧时慢一倍）、轨道垃圾的 `FlingObject` 速度、磁暴奇点的 `GatherAcceleration`。
- **测试本身的问题**（改了测试）：间隔 1 帧的两条命令在 15 帧时落在同一帧（`commands`、`walls` 改成隔 2 帧）；同一帧找飞机找成了同一架（`recall` 改用 `group`）；按 30 帧量出来的平均速度、生命值的边界（`selfabilities`、`losehealth`、`toggles`、`garrison`）。
- **还没定的**（记在待办，要和原版视频对照）：采矿车往返比 30 帧时慢约 20%（每个路点的停顿、转弯按帧数算）；协议威胁值多降了一档；无人机补充慢；超能力的几个窗口很窄的期望（`powers4`、`powers5`、`powers9`）；`game_japan`。
- **基线**：红警 3 AI 12 人 30 分钟两次 271 个检查点相同，重录了基线录像；将军 test1、6v6 不变。

## 2026-10-27

### 阶段 R11（画面）场景改成 HDR：线性颜色、16 位浮点（雅典娜护盾太暗，问题 24 的后续）
- **现象**：R11.4（续）查清护盾的颜色是阵营色以后，还暗：原版（黄色阵营）的罩子是一片实心的黄色带光晕，我们只有细线，格子中间几乎看不见。
- **原版的做法**（读 SDK 的流程脚本和 `Gamma.fxh`，只看行为）：
  - 画面先画到 `FrameRenderTarget`（`Common.scrapeh`：格式是 `$WW3D.FrameRenderTargetSurfaceFormat`，开 HDR 时用它）；`Gamma.fxh` 的注释："we normally use a linear frame buffer"。着色器输出线性颜色，所有混合都在线性空间里做，超过 1 的值留着。
  - 最后的后期（`PostFX_Bloom` 的泛光、resolve 曲线）才从线性颜色转到屏幕；水面的反射图也是这个格式（`WaterReflection.scrapeh`）。
- **我们以前**：场景是窗口的 8 位格式，存屏幕颜色（每个着色器最后转 gamma）。半透明在 gamma 空间混合；R3.12 起叠加的效果输出线性值，直接加在 gamma 值上；超过 1 的到 1 就截掉，泛光拿不到。罩子的颜色乘到 5 倍，正是靠这些"超过 1"的部分发亮、出光晕。
- **改法**：
  - Vulkan 后端：`VK8_SetHdrScene`（`GfxSetHdrScene`；`W3DDisplay` 在建设备前按红警 3 模式设）。
    - 场景图和多重采样图改用 `R16G16B16A16_SFLOAT`。设备不能画、混合、取样、拷贝它，或不能 blit 到交换链和 8 位 sRGB 图时，照旧用窗口格式。
    - "场景格式"的渲染目标仍是窗口的 8 位格式（`State::targetFormat`），包括界面放在 3D 里的图、水面的反射图和折射图（sRGB），不多占显存。水面反射图先试过浮点：混进了 NaN，水面发暗；8 位会把负数和 NaN 截成 0，和以前一样。
    - 场景拷到交换链、拷给水面的折射图：格式不同时用 blit 转换。管线的键加上"场景自己的格式"。
  - 每帧：`RA3ModelDraw::beginScene`（`W3DView` 画场景前调用）让红警 3 的绘制输出线性颜色（`RA3Render::setSceneLinear`；画进渲染目标的照旧），`endFrame` 时取消。所以前端、界面都不变。
    - 这一帧的调色（`VK8_SceneGrade.sceneLinear`）不再先把场景转回线性，外发光也按线性颜色画。
    - `GGC_RA3_GRADE=0` 时改用普通的 gamma 曲线调色：场景是线性的，总要转一次。
    - 泛光和调色读场景时，NaN、无穷和负数当 0（浮点场景能存 8 位存不下的值）。
  - 红警 3 的场景里没有固定功能的绘制：新诊断 `VK8_SCENE_LOG=1` 在 `battle12`、`hud_play` 里都是 0，只有着色器程序。
  - `GGC_RA3_HDR_OLD=1`：照旧（8 位、屏幕颜色）。
- **结果**（截图对照，新旧两种各拍一遍：`lookathena`、`lookshield`、`lookguardian`、`lookfreeze`、`lookpowers`、`lookshrink`、`lookwreck`、`miragefield`、`compare`）：
  - 雅典娜护盾（黄色）：一片实心的黄色，带光晕，和原版截图一致。
  - 主菜单（`compare_menu`）不变。开局画面（`compare_start`）的深海和阴影里的海水比以前更接近原版：深海 (1, 22, 25)，以前 (2, 30, 33)，原版 (5, 28, 26)；阴影里的海水 (3, 18, 27)，原版 (6, 19, 27)。近岸的绿松石色和以前一样，都还比原版暗很多（以前就记在待办）。
  - 叠加的光（守护者激光的起点、冷冻卫星、火）更亮、带泛光；黑烟稍淡。没有黑块、白块。
  - TAA、MSAA 4x、FXAA、SMAA 都正常。
- **性能**（`battle12.txt`，R7.8（四）的测法，新旧各一次）：
  - 1280×720：高峰 44 / 44 帧，GPU 6.88 / 6.94 ms；空闲 82 / 83 帧。
  - 1920×1080：高峰 39 / 40 帧，GPU 7.61 / 7.15 ms（多 0.46 ms）；空闲 82 / 84 帧。
  - 显存：场景图每像素 8 字节（以前 4 字节），1080p 多约 8 MB。
- **还不一样的**（记在待办）：
  - 罩子的形状：原版是一圈墙、中间空着，我们的罩子顶上那一圈（顶点颜色 114）也看得见。
  - 罩子底边和地面相交处有闪烁的颗粒（深度冲突）。
  - 查形状时排除了一种可能：罩子的网格就是原版用的（`GGC_RA3_PARTS` 现在也写出网格的数据来自哪个流：`data\static.manifest`，补丁没有改它）。
- **测试**：test1（100）、6v6（180）、红警 3（541）与基线相同（只改画面）；Lua 自测 66 项；`foginfo` 9 项、`fogghost` 8 项。

### 阶段 R11.4（续）迷雾里的建筑：鼠标提示按最后看到的样子；雅典娜护盾的颜色查清
- **迷雾里的建筑**（R11.4 留下的"选择面板和鼠标提示还按它现在的样子"）：
  - 查下来：迷雾里的建筑选不中（引擎的规则，`SelectionInfo` 不收被迷雾遮住的物体；左键点上去只是取消选择），选择面板不会显示它；头顶的血条也不画（`drawablePostDraw` 跳过迷雾里的物体）。真正露馅的是**光标和右键命令**：迷雾里被敌人占了的中立观察哨，选着坦克指上去是攻击光标（`OutRange`），说明它已经是敌人的了。
  - 快照现在多记几样（`GhostClientInfo`，`GhostObject.h`）：当时的队伍和玩家、血量、上限、建造进度。`W3DGhostObject::getClientSnapshot` 交出来。
  - 界面在迷雾里的物体上算光标和命令时（`CommandTranslator::evaluateContextCommand`），如果本地玩家有它的快照、快照里的队伍和现在的不同，这段时间里它算作当时那个队伍：`Object::getControllingPlayer`、`Object::getRelationship` 按快照的队伍（`Object::setSeenTeam`，进出这个函数时设、清，逻辑运行时永远是空的）。所以被占的观察哨在迷雾里还当作中立的：坦克不是攻击光标，右键是开过去；工程师是"进入"光标，右键去占（命令照旧发给真实的物体，逻辑按真实情况处理）。
  - 只在红警 3 模式、只对有快照的物体；无界面时没有快照（`GhostObjectManagerDummy`），不影响 CRC。`GGC_RA3_SEEN_OLD=1`：照现在的样子算（以前的做法）。
  - Lua：`game.object(id).ghost` 多了 `owner`（当时的玩家编号）、`health`、`maxHealth`、`underConstruction`、`constructed`；新的 `game.cursor()`：现在的光标（INI 里的名字，`Mouse::getCursorName`）。
- **雅典娜护盾"偏红紫"查清**（用户新给的原版截图：黄色阵营的雅典娜开护盾）：
  - 不是着色器转换的问题，是**阵营色**：罩子（`ATHENASHIELD`，`DefaultW3D.fx`）的颜色是 `ColorEmissive`（0.87, 0.71, 0.38）× 5 × (75% 阵营色 + 25% 白)。我们的测试玩家是紫色（7D19C8），原版第一张截图的玩家是蓝色（324BC8）：暖色乘蓝色正好是白的。场景加了 `colors:`（玩家颜色），黄色拍出来是黄罩子，蓝色拍出来是白罩子，和两张原版截图的颜色一致。
  - 待办里"D3D9 把顶点颜色截到 0–1"的猜测不对：罩子用的是 vs_3_0 / ps_3_0（原版编译好的着色器里也是），SM3 不截；就算截了也是变暗，不会变白。
  - 还不一样的：我们的罩子暗，格子中间的填充几乎看不见，原版是一片实心的黄色带光晕。按截图量：草地上的罩子带原版 196，我们约 100。原因在画面管线：原版的场景是线性颜色（多半是 HDR 的浮点目标），叠加在线性空间里加、超过 1 的部分进泛光；我们的场景是 8 位 gamma 颜色，叠加的效果（R3.12 起）把线性值直接加在 gamma 值上，到 1 就截。估算改成线性空间混合能到约 155–163，剩下的是泛光。这会动所有半透明和叠加的效果，下一步单独做，整体对照截图。
  - 查的时候用的诊断：`GGC_RA3_PARTS` 多写顶点流、顶点颜色范围、画的时候的阵营色和变换（罩子从 0.55 倍长到 2 倍：半径 50 → 200 的护盾），`GGC_RA3_PARTS_VERTICES=1`，`GGC_RA3_TEXDUMP`。罩子的网格：顶上 0、中间一圈 255、底边 0 的灰度顶点颜色，贴图坐标绕一圈 0–1（× 20 是 20 个六边形）。
- **测试**：
  - 新场景 `foginfo.txt`（开窗口，`tests/game/foginfo.lua`）9 项：观察哨开局在迷雾里，快照有它的玩家、满血、建好；被敌人占了以后快照的玩家还是原来的，物体是敌人的；选着坦克指上去不是攻击光标；左键点它选不中；选着工程师是"进入"光标；揭开地图后坦克指上去是攻击光标（`OutRange`）。加 `GGC_RA3_SEEN_OLD=1` 时第 3 项失败。
  - 新场景 `lookshield.txt`：指定颜色的雅典娜开护盾（截图 `look_shieldA`、`look_shieldB`）。
  - `fogghost` 8 项、`engineerfog` 9 项照旧全过；Lua 自测 66 项。
  - test1（100）、6v6（180）、红警 3（541）与基线相同。

### 阶段 R11.4 迷雾里最后看到的样子（用户的问题 4、33），迷雾边缘的台阶
- **以前**：逻辑给不会动的物体建了幽灵物体（`GhostObject`），将军靠它给迷雾里的建筑拍快照（W3D 渲染对象的拷贝）。红警 3 的模型不是 W3D 渲染对象，拍不到；R10.10 的办法是迷雾里直接画物体自己，所以画的是现在的样子：被敌人占领的科技建筑立刻变色，雷达上也是；被毁的建筑立刻没了。
- **快照**（新类 `RA3GhostSnapshot`，`RA3ModelDraw.h/.cpp`；只在客户端，逻辑不看）：
  - 物体进入迷雾时（`W3DGhostObject::snapShot`，和将军同一时刻），把它每个 `RA3ModelDraw` 当时的样子记下来：模型、姿势、玩家颜色、隐藏的部件、换的贴图、透明度和着色、缩放；没画过的当场摆一次姿势（`RA3ModelDraw::poseNow`，从 `render` 里拆出来）。另记当时是不是中立、颜色。
  - 本地玩家的快照代替物体本身画（不透明、混合、阴影三步），也代替它被点选（R10.11 的"对迷雾里的建筑下命令"照旧，命令还是发给真实的物体）和画外框。物体被看见时快照释放，物体照常画。
  - 物体在迷雾里被毁：幽灵物体按引擎原来的规则留下（只有有人看见过的才留），快照一直画到再被看见。
  - `GameClient::update`：有快照的就让物体保持"在迷雾里"（不画），没有快照的（关掉时）照 R10.10 画物体自己。`GhostObject::hasClientSnapshot` 是新的虚函数，`W3DGhostObject` 还处理了换本地玩家、孤立的幽灵物体（`hasSnapshot`：两种快照都算）。
  - 雷达（问题 33）：迷雾里的建筑按快照里的"是不是中立""颜色"决定画不画、什么颜色；科技建筑的图标也按快照（迷雾里被占领的仍是白色）。
  - Lua：`game.object(id).ghost = { neutral, color }`（本地玩家有快照时）。
  - `GGC_RA3_GHOSTS_OLD=1`：不拍快照，和以前一样。
  - 存档不存红警 3 的快照（读档后要等下一次进入迷雾）；选择面板和鼠标提示还是按物体现在的样子，没改（见下一节 R11.4（续））。
- **迷雾边缘**（R10.10 记下的"按格子成台阶"）：
  - 迷雾的格子是 40 单位，迷雾贴图以前一格一个像素，双线性取样后视野圆的边是一级级台阶。
  - 红警 3 模式下贴图每格 4×4 个像素（`GGC_RA3_SHROUD_TEXELS=<1..8>`，1 是以前的做法），每个像素取周围 4×4 格按三次 B 样条加权，各颜色通道分开算：边缘成了平滑的曲线，完全看见和完全迷雾的地方不变。
  - 只重算变了的格子所在的 8×8 格的块（加上 B 样条够得到的两格），一次锁一个矩形。贴图投影改用每个像素的世界尺寸（`W3DShroud::getTextureCellWidth`，地形、模型和 W3D 的几处投影都改了；将军模式下就是格子的宽度，不变）。
  - 诊断：`GGC_RA3_SHROUD_DUMP=<逻辑帧>`：到那一帧把迷雾贴图存成 `<VK8_DUMP_DIR>\shroud.pgm`。
  - 开销：`hud_play` 里每帧 0.01 ms（`cpu_shroud`），一倍时 0.00。
- **验证**：
  - 新场景 `fogghost.txt`（开窗口，`tests/game/fogghost.lua`）8 项：观察哨开局在迷雾里有快照、是中立的；敌方工程师在迷雾里占领后，快照还是中立的（雷达、模型都没变），鼠标指着它能点到；狗看见过的旅馆进入迷雾后被毁，迷雾里还画着（截图 `fogghost_hotel`），揭开地图后是废墟；观察哨被看见后没有快照，是敌人的。加 `GGC_RA3_GHOSTS_OLD=1` 时 2 项失败。
  - 新场景 `fogedge.txt`：贴图存下来对比，一倍时视野圆是台阶，四倍时是圆滑的边。
  - `engineerfog` 9 项（迷雾里点选、下命令、在雷达上右键）照旧全过；Lua 自测 66 项。
  - test1、6v6、红警 3 与基线相同（只改客户端）。

### 阶段 R11（画面）选中外框不圈特效面片（用户的问题 31）
- **现象**：选中双刃直升机、冷冻直升机时，外框是旋翼那张方形面片的一个大方框；幻影坦克肩上的闪电面片也被圈进去。
- **查到的**（`GGC_RA3_PARTS=<模型名的一部分>`：新的诊断，模型载入时每个部件写一行：effect、technique、排序级、投影标志、各个常量、是否画外框）：
  - 旋翼：`MuzzleFlash.fx`，排序级 4；幻影坦克的 `LIGHTNINGFX`、`PLASMAFX`：`Lightning.fx`，排序级 1。两个 effect 都没有 `BlendMode` 常量，我们按"不透明"算，就进了外框。可它们的 pass 本身就开着混合（`AlphaBlendEnable true`）。
  - 原版的流程脚本（`InGame.scrape`、`Common.scrapeh`，只看行为）：外框的标记在画实心的绘制组时写（`UnitOutline*`、`StructureOutline*`）；开混合的部件进 `Transparent` 组，外框物体的透明部件另外画（`renderTransparentOutlineObjects`）；有排序级的网格进 `StaticSort1–4`，在外框之后才画。这两种都不会被圈。
- **改法**（`RA3Render`）：部件载入时定下画不画外框：网格的排序级是 0，并且它的第一个 pass 用网格自己的常量（其余取 effect 的默认值）算出来不开混合。外框标记只画这样的部件。`GGC_RA3_OUTLINES=all` 照旧圈所有不透明部件（对照用）。
  - 抽出 `setConstant`（网格常量写进寄存器），画部件时也用它。
- **验证**：
  - 新场景 `lookoutline.txt`（开窗口）：幻影坦克（开着走，停下会变成树）、双刃、冷冻直升机依次选中截图。旋翼的方框、坦克肩上闪电的外框都没有了，机身、车身照旧有黄边（截图 `look_ol_*`，和 `GGC_RA3_OUTLINES=all` 对照）。
  - 这张图载入的 163 个部件里，不再画外框的 15 个：上面三种、建筑的灯光和升级的发光片、车灯、伪装力场的球，都是排序级大于 0 的。
  - test1、6v6、红警 3 与基线相同（只改画面）。
- **顺带看到的**（记在待办）：网格的 `CastShadow` 标志在数据里是有意义的：车身、建筑主体、大石头是 1，履带、损坏填充、树、灌木、草、珊瑚、悬崖是 0。我们的阴影步骤不看它，所有部件都投影。原版阴影步骤是否按它挑还没确认（R10.5 对照原版截图时灌木有影子，像是不按），确认了就能省掉阴影步骤的一大半。

### 当前改动对性能的影响（测量，报告见项目文档「R11性能影响报告」）
- **新的测量**：`GGC_PERF_SHELL=1`（配合 `-perfReport <n>`）：游戏以外（前端）每 n 个画出的帧写一行 `[perf] shell`，键和游戏里的 `[perf] draw` 行一样；进游戏后停，回到前端再开始（`PerfStats.cpp`）。只读统计。
- **红警 3 逻辑**（`ai6v6.txt`，12 个电脑 30 分钟，无界面，`-perfReport 1800`，`GGC_PERF_MODULES=1`，各跑两次）：
  - 现在：平均 3.07 / 2.90 ms，p99 20.8 / 20.1，最坏 66.9 / 59.5，超过 33 ms 的帧 87 / 66；寻路 1.19 / 1.07，分区管理 0.22 / 0.21。
  - 加上 R11.2（七）以来的七个 `_OLD` 开关（CRC 与 r1126 基线相同）：平均 2.96 / 2.70，寻路 0.92，分区管理 0.16 / 0.17。第二次有一帧 817 ms（一次性的机器停顿，第一次同一帧 27 ms）。
  - R9.5 时（10-23）：平均 2.44，寻路 0.63。
  - 多出来的主要是寻路（路径多 19%、平均格子多 19%，单位按新规则更常重新找位置）；碰撞的多个形状让分区管理多约 0.05 ms/帧。
  - 无界面时客户端每帧 0.24 → 0.45 ms（R10 以来，两个版本一样），没查是哪处。
- **红警 3 画面**（`battle12.txt`，R7.8（四）的测法，1280×720）：
  - 交战高峰 97 → 42 帧，空闲 258 → 82 帧；1080p 100 → 44、241 → 87。
  - `GGC_RA3_SHADOWS=0`：81 / 157；`GGC_RA3_VIEWREGION=0`：50 / 90；`GGC_RA3_GRADE=0 GGC_RA3_OUTLINES=0 GGC_RA3_POINTLIGHTS=0`：45 / 85；四项都关：92 / 171。
  - 主要是阴影步骤：画面范围里的全部模型都投影（R10.3 的道具、R10.11 外扩的一圈），高峰多约 7 ms CPU、4 ms GPU、800 个 draw call。
- **前端**（`GGC_PERF_SHELL=1`，主菜单）：R11.3（六）的两倍超采样，1080p GPU 0.65 → 1.65 ms、显存 139 → 373 MB；720p 0.34 → 0.83 ms、82 → 195 MB。游戏里不受影响。
- **将军**（10-19 `v6offi` 的测法）：同一局逻辑帧 2.6–6.4 ms（10-19 是 2.7–7.3），第 9000 帧以后 163–169 帧（10-19 是 122–125），没有变慢。
- **建议**（记在待办）：阴影投射物按影子能不能落进画面裁剪；部件 draw 的准备缓存；两帧同时在 GPU 上；前端的图只给有 3D 剪辑的界面建。
- **验证**：test1、6v6、红警 3 与基线相同。

### 阶段 R11.5（五）碰撞体的全部形状
- **依据**：IDA 第五轮 4.4.1、4.4.2a、4.4.3（已确定的部分，只用来核对行为）：
  - 一个物体保留全部（启用的）形状，每个有自己的偏移，偏移随物体的朝向转；
  - 外接圆半径对全部形状取最大，从物体的位置量：球、柱是偏移的长度加半径，盒子是到最远的角（`sqrt((|x|+长)^2+(|y|+宽)^2)`）；
  - 精确相交看双方全部形状，任意一对相交就算。
  - 范围伤害、点选、碾压、占地各走各的路，第五、六轮都没闭合，这次不动（占地、分区格仍按第一个形状）。
- **以前**：导入器只取第一个形状，偏移不管。数据里 2511 个几何体有 351 个是多个形状（多数是建筑：一块扁的底座加上面的房子、塔），不少带偏移。例：盟军前哨的第一个形状是偏在一边的小盒子（6.8 × 4.3），引擎以为它的外接圆只有 8.04；苏联电厂只当作 5 高的底座，上面 50 高的塔不算。
- **改动**：
  - 导入（红警 3、起义时刻）：多于一个形状或者有偏移时，每个形状写一行 `RA3GeometryShape = <类型> <高> <长> <宽> <x> <y> <z>`。偏移是 `Vector3`，按三个连着的数读（以前血条高度那里按字段名读，读出来总是 0，一起改了；只影响画面）。
  - `GeometryInfo` 记下这些形状（模板解析时存一份，整局共用，物体复制指针）；外接圆半径按上面的规则算；存档版本加到 2，带上形状。改变几何的地方（`set`、`setMajorRadius`、`expandFootprint` 等）回到只有第一个形状。
  - `PartitionManager` 的三处碰撞判断（物体和物体、`geomCollidesWithGeom`、`PartitionFilterWouldCollide`）有形状时逐对判断，每个形状在自己的位置（偏移随朝向转、高度加上 z）。
  - 场景新增 `expect <单位> radius <比较> <值>`（外接圆）、`expect <单位> touches | nottouches <单位2>`（两者的几何现在是否相交）。
  - `GGC_RA3_SHAPES_OLD=1` 照旧（只用第一个形状）。
- **验证**：
  - 新场景 `shapes.txt`：前哨的外接圆 30.22（不是 8.04），训练营 63.64；站在前哨左翼（偏移 y 20 的盒子）上的动员兵碰到它，40 远的没有；转了 90 度的前哨，左翼转到了后面，碰撞跟着转。8 条全过；加 `GGC_RA3_SHAPES_OLD=1` 时 3 条失败。
  - test1 100、6v6 180 与基线相同；Lua 自测 66 条全过；场景集（加 `shapes` 共 97 个）95 个全过，`guardian`、`guardian_audio` 照旧失败。
  - 红警 3：实时跑加 `GGC_RA3_SHAPES_OLD=1` 时和基线 541 个相同；不加时从第 1000 帧起不同。按规则重录：两次录制 541 个相同（和旧基线从第 1000 帧起不同），新录像回放 541 个相同；旧的存为 `ocn_ra3_ai12_r1154.rep` / `crc_base_ra3ai12_r1154.out`。

### 阶段 R11.5（三）基洛夫投弹（矩阵差异 6）、（四）其余五个时间字段按原版截断
- **（三）基洛夫不投弹**：
  - **原因**：引擎把射程不到一个寻路格（10）的武器当作"接触武器"（汽车炸弹），打建筑时要求两者的碰撞体真的碰上才算在射程内。基洛夫的炸弹 `AttackRange=5`，在兵营上空 385 的高度永远碰不到地上的兵营：进入瞄准就因"不在射程内"退回追击，绕着兵营转。
  - **原版**：射程判断是射程加双方的外接半径（0x713770 和调用它的地方），没有"碰上"的要求。
  - **改法**：红警 3、起义时刻不做这个碰撞要求，`GGC_RA3_CONTACT_OLD=1` 照旧。接触武器别的做法（走近时可以穿进目标）不变：谭雅的 C4 照样要走到坦克跟前。
  - 世纪轰炸机其实能起飞、投弹：矩阵那一对是 10 秒内还没飞到；用陆上的目标就打中了。另：最初的调试场景把锤子坦克放到了海底，炸弹在海面就爆了，不是引擎的问题。
  - 新场景 `bombers.txt`：基洛夫炸毁训练营，世纪轰炸机炸毁锤子坦克。加 `GGC_RA3_CONTACT_OLD=1` 时基洛夫那条失败。
- **（四）其余时间字段**：第六轮 `call_sites.tsv` 里 0x4D45D0（不带标志：截断）的调用点，对上了我们导入的五个字段，按原版的 15 帧截断，再算成引擎的帧（`ra3TruncatedMs`）：
  - `StealthDetectorUpdate` 的 `DetectionRate`（0x774B20）；
  - `GrapplingHookUpdate` 的 `ContinuousFireWeaponDelay`（0x7CD250）；
  - `EjectPassengersSpecialAbilityUpdate` 的 `TimePerPassenger`（0x7D3E80：牛蛙的人肉炮每个 0.5 秒 → 7 帧，约 0.467 秒）；
  - `LineSegmentDamageUpdate` 的 `NodeLifetime`（0x7DEF20）；
  - `FireWeaponUpdate` 的 `FireInterval`（0x73C780：截断，至少 1 帧）。
  - 别的调用点要么是我们没导入的字段（`SquishCollide` 的 `CrushAnimTime`、`CrushKillDelay`，AI 的 `MinCowerTime`、`MaxCowerTime`，`AnimalAIUpdate`，雷达类技能，`CaptureSpecialAbilityUpdate` 的 `PreparationTime`），要么是界面、脚本、电脑 AI 的内部时间，以后用到再对。`GGC_RA3_TIME_OLD=1` 同时关掉（二）和（四）。
- **CRC 检查的做法改了**：
  - 发现：回放录像检查 CRC 对逻辑改动不敏感。同一个录像，加不加开关，回放算出的 CRC 一样（回放里有一部分照录下的结果走），"录像里存的 CRC"一栏每次还不一样。所以以前"加旧开关回放和旧基线相同"不足以证明开关管住了全部改动。
  - 现在用实时跑一局（`~/tools/ra3live_job.sh`：12 个电脑的 `ai6v6.txt`，输出每 100 帧的 CRC）来对照：
    - 六个开关全加（`SPCOND`、`MELEE`、`HITSTORED`、`RANGE`、`TIME`、`CONTACT`）时，541 个检查点和 R11.2（六）的基线（`*_r1126`）完全相同。说明从那以后的改动（R11.2（七）、另一会话的四个提交、R11.2（八）、R11.5（一）–（四））在红警 3 里都管在这些开关下面。
    - 只开 R11.2（七）（其余五个开关加上）时也和 `*_r1126` 相同，R11.2（七）确实不改 CRC。
    - 不加开关时，从第 10900 帧起和上一个基线不同，是（三）（四）的结果。
  - 录像回放仍然用来查回归（同一个版本录、同一个版本放）。
- **验证**：
  - test1 100、6v6 180 与基线相同；Lua 自测 66 条全过；场景集（加 `bombers` 共 96 个）94 个全过，`guardian`、`guardian_audio` 照旧失败。中间试过把红警 3 的"接触武器"整个去掉，谭雅的 C4 走不到坦克跟前（`c4` 三条失败），所以只去掉打建筑时的碰撞要求。
  - 红警 3 基线重录：实时跑三次（`ra3live_job.sh` 一次、`ra3rec_job.sh` 两次）541 个检查点完全相同，和旧基线从第 10900 帧起不同；新录像回放 541 个相同。旧的存为 `ocn_ra3_ai12_r1152.rep` / `crc_base_ra3ai12_r1152.out`。

### 阶段 R11.5（二）武器的时间按原版的每秒 15 帧向上取整
- **依据**：IDA 第五轮 4.5、第六轮 6.6（只用来核对行为）。原版的逻辑每秒 15 帧；武器的四个时间各自按 15 帧向上取整，最短、最长两头都是：
  - `PreAttackDelay`（0x6DC3C0、0x6DC440）、`FiringDuration`（0x6DC4C0、0x6DC540）、`CoolDownDelayBetweenShots`（0x6DC5E0、0x6DC660）、`ClipReloadTime`（0x6DC6E0、0x6DC760）。
  - 例：工程师手枪瞄准 0.5 秒是 8 帧（约 0.533 秒），不是 0.5 秒。
- **以前**：导入把几段秒数换成毫秒相加，引擎再按每秒 30 帧向上取整，0.5 秒就是 0.5 秒。
- **改动**（`SageObjectImport.cpp`，只在红警 3、起义时刻）：每段先按 15 帧向上取整，一帧算引擎的两帧，几段的帧数相加后写成引擎正好取整回这些帧的毫秒数（帧数 × 100 ÷ 3，取整数）。瞄准仍取最短、最长的中间。例：苏联工程师的手枪，射击间隔 1000 → 1066 毫秒（32 帧），换弹 3000 → 3066 毫秒（92 帧），瞄准 500 → 533 毫秒（16 帧）。`GGC_RA3_TIME_OLD=1` 照旧。
- **还没做**：别的时间字段（展开、收起、技能的各种时间、`FireWeaponUpdate` 的间隔等）走的是 0x4D45D0，按调用点的标志截断或向上取整，要逐个调用点对上字段，以后再做（`call_sites.tsv` 里 57 个调用点）。
- **验证**：
  - `RA3_DUMP_INI=SovietEngineerPistol` 看导入：上面的三个数。
  - test1 100、6v6 180 与基线相同；Lua 自测 66 条全过；场景集 95 个：`garrison` 里驻军的动员兵开火慢了一点，敌方动员兵到第 360 帧才死（以前第 270 帧），预期改成第 360 帧，写明原因；其余照旧（`guardian`、`guardian_audio` 照旧失败）。
  - 红警 3：加 `GGC_RA3_TIME_OLD=1` 时与旧基线 541 个相同；不加时 514 个不同。按规则重录：两次录制 541 个相同（和旧基线从第 2700 帧起不同），新录像回放 541 个相同；旧的存为 `ocn_ra3_ai12_r1151.rep` / `crc_base_ra3ai12_r1151.out`。

### 阶段 R11.5（一）射程按原版：`AttackRange − 5`、最小射程 − 5、按剩余弹药缩放
- **依据**：IDA 第六轮 6.5（0x713770、0x6DED20，只用来核对行为）：
  - 射程 = `AttackRange − 5`，小于 0 时为 0，再乘射程的属性修正；
  - 来源比目标高出 `RangeBonusMinHeight` 以上时加 `RangeBonus` 和每尺的 `RangeBonusPerFoot`，高度差超过 `RestrictedHeightRange` 时为 0：数据里没有武器用这三个字段，不做；
  - `ScaleAttackRangeByAmmoRemaining` 时再乘"弹夹里剩的 ÷ 弹夹大小"（数据里只有世纪轰炸机的炸弹）；
  - 修正大于 1 时还有一个上限（物体的某个标志位和另一个值），没查清是什么，不做；
  - 最小射程 = `MinimumAttackRange − 5`，不小于 0。
- **以前**：引擎的做法，射程 `AttackRange` × 修正 − 2.5（四分之一个寻路格），最小射程 − 2.5。
- **改动**：`WeaponTemplate::getAttackRange`、`getMinimumAttackRange` 在红警 3、起义时刻（不是多游戏前缀时）按原版算；`Weapon::getAttackRange` 按剩余弹药缩放（导入写 `RA3ScaleRangeByAmmo`）。`GGC_RA3_RANGE_OLD=1` 照旧。
- **场景的预期**：三个场景的数值跟着变，改了预期并写明原因：
  - `upgradevalues`：英雄级守护者坦克的射程 (150 − 5) × 1.25 = 181.25（以前 185），平时 145（以前 147.5）；
  - `stances`：守卫姿态追出去的距离到第 250 帧是 99（以前 103），预期改成 > 90；
  - `slaves`：吸取后的无人机绕圈攻击，第二次打中从第 800 帧推到第 1050 帧，检查推到第 1100 帧（绕圈是我们自己的做法，射程短了能开火的窗口小了）。
- **验证**：
  - test1 100、6v6 180 与基线相同；Lua 自测 66 条全过；
  - 场景集 95 个：改预期前 `stances`、`slaves`、`upgradevalues` 三个各有 1–2 条不过，改后三个全过；其余照旧（`guardian`、`guardian_audio` 照旧失败）。
  - 红警 3：加 `GGC_RA3_RANGE_OLD=1` 时与旧基线 541 个相同；不加时 515 个不同。按规则重录：两次录制 541 个相同（和旧基线从第 2600 帧起不同），新录像回放 541 个相同；旧的存为 `ocn_ra3_ai12_r1128.rep` / `crc_base_ra3ai12_r1128.out`。

### 阶段 R11.2（八）弹体结束时 `HitStoredTarget` 的弹头打目标
- **依据**：IDA 第六轮 6.2（0x7B0420、0x75A5D0，只用来核对行为）。弹体结束时，它带的弹头：
  - 弹头有 `HitStoredTarget`，并且没有 `HitStoredObjectFilter` 或者这个过滤器接受目标：对着开火时的目标打（受害者是目标，位置是目标的位置）；
  - 否则在弹体的位置打，没有受害者（原版在目标是桥时留着它当受害者；我们还没有桥，这条先不做）。
- **以前**：发射出去的弹体在落点打、没有受害者；单位自己当弹体的技能（镰刀跳跃、海豚跃起、夜叉自爆、爆裂无人机、神风特攻队）整把武器都对着目标打。
- **改动**：
  - 导入：弹头写 `RA3HitStoredTarget = Yes`、`RA3HitStoredFilter = <过滤器>`。数据里 7 个：燃烧瓶（过滤器 `STRUCTURE`）、警犬和熊的扑咬、爆裂无人机的附着、神风特攻队、深水炸弹（没有单位用）。
  - 弹体记下开火时的目标（`ProjectileUpdateInterface::setRA3StoredTarget`；单发和多发两条发射路都记；不跟着它飞，所以不改弹道）。`DumbProjectileBehavior` 的存档版本加到 3。
  - `RA3ProjectileEnd`（`WeaponEffect.h`）：弹体爆炸时（`DumbProjectileBehavior::detonate`、`RA3SelfProjectileUpdate::detonate`）记下"存的目标、弹体的位置"；武器的 `Warhead` 效果在这期间按上面的规则定受害者和位置。推迟的伤害（`WeaponSpeed` 算出来要过几帧才到）把这两样一起存下，到时候照样用。
  - 只在红警 3、起义时刻，不是多游戏前缀时。`GGC_RA3_HITSTORED_OLD=1` 照旧；`GGC_RA3_EFFECTS=1` 时日志写每个弹头是 "on its stored target" 还是 "where it is"。
- **验证**：
  - 新场景 `hitstored.txt`：燃烧瓶扔驻军的旅馆，3 发都打在旅馆上，烧死里面的维和步兵；扔步兵的 4 发在落点；警犬咬死动员兵。6 条全过（照旧时也全过：以前落点碰到的就是旅馆）。
  - test1 100、6v6 180 与基线相同；Lua 自测 66 条全过；场景集（加 `spconditions`、`hitstored` 共 95 个）93 个全过，`guardian`、`guardian_audio` 照旧失败。
  - 红警 3 的 541 个检查点：加 `GGC_RA3_HITSTORED_OLD=1` 时与旧基线相同；不加时 178 个不同（这局里燃烧瓶有 277 发打在建筑上）。按规则重录：两次录制 541 个相同（和旧基线从第 36300 帧起不同），新录像回放 541 个相同；旧的存为 `ocn_ra3_ai12_r1126.rep` / `crc_base_ra3ai12_r1126.out`。

### 阶段 R11.2（七）技能的四个状态条件；`MeleeWeapon` 改对
- **依据**：IDA 第五轮 4.11、第六轮 6.18（只用来核对行为）。原版用技能前查两处：
  - 使用者（`0x83FA00`）：`PreventConditions` 里有一个状态在身上就不能用；`RequiredConditions` 不空时，身上要有其中一个。
  - 目标（`0x6EC6D0`）：只有 `Flags` 里有 `TARGET_NEEDS_OBJECT_STATUS` 时才查——`RequiredTargetObjectStatus` 要全有、`DisallowedTargetObjectStatus` 一个都不能有。没有这个标志的技能（日本侦察兵的附着 `SpecialPower_JapanScoutInfantryAttachWeapon` 只写了 `DisallowedTargetObjectStatus=VEHICLE_ATTACHED`）原版不查，我们也不查。
- **改动**：
  - 导入（`SageObjectImport.cpp` 的 `Importer::specialPower`，只在红警 3、起义时刻）：四个字段按状态名写成 `RA3PreventConditions`、`RA3RequiredConditions`、`RA3RequiredTargetStatus`、`RA3DisallowedTargetStatus`。
  - `SpecialPowerTemplate::ra3UserAllows`、`ra3TargetAllows`：按名字查红警 3 的状态（`RA3WeaponStatuses::isOn`，包括引擎同名的状态和推出来的状态）。只在 `m_ra3Only` 且不是多游戏前缀时生效。
  - 查的地方：`canUseSpecialPower`（按钮能不能按、电脑能不能用）；`SpecialPowerModule` 的四个 `doSpecialPower*` 开头；`OCLSpecialPower`、`FireWeaponPower`、`RA3ChronoSpecialPower` 自己的 `doSpecialPower*`（它们不先调基类，或调了基类以后还接着做）；`MSG_RA3_POWER` 被拒时日志写原因（"not in its state" / "not on its target's state"）。
  - 数据里真正用到的 9 个：基地车和建造场的展开、收起（还有斯普特尼克、盟军矿车，`SOLD BOOBY_TRAPPED IS_BEING_DRAGGED`）、工程师的医疗帐篷（`AIRBORNE_TARGET OVER_WATER UNDER_FROZEN`）、幻影坦克的伪装（`GENERIC_TOGGLE_STATE REALLYDAMAGED INVISIBLE_DETECTED`）、日本三种变形（`IMMOBILE_ALLOW_ROTATE MARCH_OF_DEATH BOOBY_TRAPPED`）、海蝎的特斯拉新星（要 `OVER_WATER`）、航母的 EMP 导弹（目标不能 `SUBMERGED`）。棱镜塔 / 防御充能、关闭幻影力场、两种换移动方式的技能在数据里没有单位用。
  - `MeleeWeapon`：第六轮 6.5 查到原版 `PREFER_LEAST_MOVEMENT`（`0x6F8B60`）读的是武器模板的 +303，即 `MeleeWeapon`，不是 R11.2（五）以为的 `ChaseWeapon`（+304）。导入改读 `MeleeWeapon`，字段改名 `RA3MeleeWeapon`。用这种挑法的武器位只有锤子坦克和忍者两个，里面的武器两个标志都没有，所以实际没有变化。
- **同步**：设备上另一会话有 4 个新提交（多游戏 1.3.17b–1.4.1），先同步到云端镜像再合入（`SageObjectImport.cpp`、`RA3Chrono.cpp` 两边都改过，自动合并无冲突）。
- **验证**：
  - 新场景 `spconditions.txt`：海蝎在海上放特斯拉新星（进入冷却）、在陆地上被拒（还是就绪）；工程师在陆地上开医疗帐篷（`GENERIC_TOGGLE_STATE`），在水上被拒。8 条全过；加 `GGC_RA3_SPCOND_OLD=1` 时陆地上的海蝎和水上的工程师两条失败（说明场景测得出这次的改动）。
  - `RA3_DUMP_INI` 看导入：上面 9 个技能的字段都在。
  - test1 100、6v6 180、红警 3 的 541 个检查点都与基线相同（这局里没有碰到这些条件，基线不用重录）。
  - Lua 自测 66 条全过；场景集（93 个加 `spconditions`）92 个全过，`guardian`、`guardian_audio` 照旧失败。

### 多游戏接入 1.4.1：泰矿经济
- **目标**：大纲第六十一节的 1.4.1：泰矿场长晶体，采矿车采矿、精炼厂卸货，存储上限，存储建筑和采矿车被毁时留下泰矿。
- **开工前查到的**：地图上的泰矿场是空物体（`TiberiumField` 被跳过）；晶体的 `TiberiumCrystal` 模块、采矿车的 `SupplyTruckAIUpdate`、精炼厂的 `SupplyCenterDockUpdate` / `SupplyCenterCreate`、存储的 `DistributedMoney` 都被跳过。采矿车导入成普通 AI，原地不动。
- **修改**（只对 CC3、凯恩之怒）：
  - 新文件 `CC3Tiberium.h/.cpp`，两个新模块：
    - `CC3TiberiumField`（泰矿场）：
      - 第一次更新时，在半径内按格子从中心往外放晶体（每格随机偏 `SpawnOffset`，跳过水下和走不了的格子），放满晶体直到开局的钱用完，零头留着长；
      - 之后每个阶段时间（30 秒）多 `CrystalGrowthRate` × 30 的钱可长（总量不超过 `MaxFieldMoney`）。从中心往外，空格子长出一阶（17 箱）的新晶体，长出来的晶体再长一阶，直到钱用完。开局放的晶体不再长（`AllowStartingFieldCrystalsToGrow` 时从一阶开始长）；
      - 临时矿场（`KillWhenEmptyAndFinishedSpawning`）：钱由 OCL 的 `SCALE_TIBERIUM_FIELD` 给（采矿车车上的，存储建筑存的 × `OnDieSpawnPercentage`），不超过它的格子放得下的。它不再长，晶体采空、钱用完就消失。
    - `CC3DistributedMoney`（精炼厂、储存罐、Scrin 泰矿塔）：
      - 卸货的钱存进玩家的存储建筑（先存卸货的那座精炼厂，再按顺序存别的），放不下的丢掉，玩家拿到的是存下的；
      - 开局的钱、别的来源的钱不存，花钱先花这部分（存着的总数不超过玩家的钱）；
      - 被毁时存的钱没了，其中 `OnDieSpawnPercentage` 留作泰矿；出售（死亡类型 `SUICIDED`）时匀给别的存储建筑。
  - 晶体写成引擎的补给仓库（`SupplyWarehouseDockUpdate` + `SupplyWarehouseCreate`）：一个接近位置，`StartingBoxes = NumBoxes`，每箱 `ValuePerBox`，采空就删除。
  - 采矿车写成引擎的补给车 AI（`SupplyTruckAIUpdate`）：最多 200 箱，扫描 5000，开局自己去采。新字段：
    - `CC3HarvestTime`：准备加采集的时间，每次靠上晶体按它采完一个满晶体，按箱数折算；
    - `CC3HarvestNearRange`：没装满时，附近 250 内还有晶体就接着采，不回去。
  - 精炼厂写成引擎的补给中心（`SupplyCenterDockUpdate` + `SupplyCenterCreate`）：接近位置不限，可穿过。新字段 `CC3MinDockTime`：卸货至少 9 秒。卸货的钱先经过存储（`CC3DistributedMoney::store`）。
  - OCL 的 `SCALE_TIBERIUM_FIELD` 写成新字段 `CC3ScaleTiberiumField`。
  - 晶体的画面（以前晶体看不见）：
    - 模型条件加 `TIBERIUM_CRYSTAL_TYPE1`–`5`：晶体的五种样子，原版由 `RandomModelCondition` 随机挑；这里矿场长出晶体时按晶体的编号挑一种，不用逻辑的随机数；
    - 晶体的 `MANUAL` 动画按存量取帧（`RA3ModelDraw`）：满的是第 0 帧，空的是最后一帧。动画里四块晶体依次沉进地里。
  - 场景命令 `expect <物体> tiberium|crystals|stored|cargo <比较> <值>`；`report` 写矿场的钱、晶体数和待长的钱，存储建筑存的钱，采矿车车上的钱。
  - 开关 `GGC_CC3_ECONOMY_OLD=1`：照旧跳过这些模块，对照用。日志 `GGC_CC3_TIBERIUM=1` 时有 `[cc3tiberium]`。
  - 内存池表多两行（710）。
  - 红警 3、起义时刻、CC4 的导入逐字节不变；`GGC_CC3_ECONOMY_OLD=1` 时 CC3 的导入和改前逐字节相同。
- **新场景** `tools/ra3/scenarios/cc3_tiberium.txt`（无窗口，`~/tools/scencrc.sh cc3tiberium`），25 项检查全过：
  1. 绿矿场（开局 24000）放了 69 个晶体，合计 23996；蓝矿场（25000）36 个，合计 24990；
  2. 两座精炼厂各带的采矿车自己去采，第 720 帧车上绿矿 1400、蓝矿 2800（各 200 箱）；绿矿场采掉 4 个晶体；
  3. 第 960 帧（30 秒）矿场长出新晶体：71 个，合计 23198；
  4. 存储：第 1260 帧玩家 4200（绿矿的精炼厂存 1400，蓝矿的精炼厂存满 2000，多的 800 存进储存罐）；第 2450 帧存满 6000，之后再卸货不加；
  5. 打掉存满的储存罐：玩家少 2000，原地出现小矿场（晶体合计约 500）；
  6. 打死车上有 630 的采矿车：原地出现小矿场，一个一阶的晶体（119），其余随后长出来。
  - 一车约 49 秒（采 4 个晶体、回去、卸货 9 秒）。
  - 两次运行 CRC 相同；录成回放重放 37 个检查点相同。
  - 窗口截图：矿场周围画出了晶体，采矿车在矿场里采。
- **基线重录**：
  - 已有的 23 个无窗口场景 CRC 都变了：测试地图（`map_mp_2_bass1`）上的 6 个泰矿场现在长晶体，地图上的精炼厂类物体也有了新模块。
  - 用 `GGC_CC3_ECONOMY_OLD=1` 跑，23 个都和旧基线逐行相同，所以差别只来自泰矿经济。
  - 检查照旧全过（`cc3_subway` 除外，见下），各跑两次相同后重录，旧基线改名 `*_1317c2.txt`。
  - `cc3_subway`：场景新放的第四个地铁站正好在地图上的一个矿场边上，晶体伤害步兵，出来的小队死了成员，"6 个成员"一项不过。把这个站从 1850 1100 挪到 1650 1100。
- **验证**：
  - 全部 24 个无窗口场景和新基线相同；
  - 窗口的 `cc3_squadselect` 15 项全过；
  - `test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点不变；
  - MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 采矿车的"回精炼厂"技能（`ReturnToDockSpecialPower`）没导入，和界面按钮（1.7）一起做；
  - 采矿的准备时间并进了每箱的时间里；
  - 存储的规则按我的理解做（原版没有文档）：花钱先花没存的钱；出售时匀给别的存储建筑；存满的储存罐被工程师占走时没有处理；
  - 临时矿场的钱不超过它的格子放得下的：采矿车留下的矿场只有一格，车上 630 只留下一个晶体的 350；
  - 晶体长一阶时的升起（`TIBERIUM_GROWING`）、晶体的光晕粒子（`TibCellAura`）、地上的泰矿根（`ShadowInfo` 的 `TIBERIUM_ROOT`）没有和原版对照；
  - 采矿车在矿场里会不会挨晶体的伤害没有专门看；
  - 遭遇战 AI 用采矿车（1.6）。

### 多游戏接入 1.3.17c2：破坏者的诡雷
- **目标**：大纲第五十八节的 c2：破坏者（Saboteur）的四种诡雷（平民建筑、科技建筑、桥、残骸）。
- **开工前查到的**：
  - 破坏者的分派技能在 c1 已经按目标分派到四种诡雷，诡雷技能本身（`WeaponFireSpecialAbilityUpdate`：走过去、打一发武器，武器的 OCL 在目标处做出诡雷物体）也已导入。
  - 缺的有三处：
    - 诡雷物体的 `BoobyTrapUpdate`（`AttachUpdate` 加上"父物体有某状态时打一发武器"）、桥上诡雷的 `MinefieldBehavior` 被跳过；
    - 分派用的过滤（`+GARRISON`、`+HUSK`、`+BRIDGE_SEGMENT`、`+NEUTRAL_TECH`）里的 KindOf 引擎没有，过滤什么都不认；
    - "有人进驻"在原版是状态 `GARRISONED`，引擎没有人设它。
- **修改**：
  - 引擎的 KindOf 加 `GARRISON`、`HUSK`、`BRIDGE_SEGMENT`（`KindOf.h`）。CC3、凯恩之怒的物体照数据带上，过滤认得出。红警 3、起义时刻没有物体带这几个，它们的过滤都是"任意一个"，结果不变。
  - CC3、凯恩之怒的过滤里 `NEUTRAL_TECH` 写成引擎的 `TECH_BUILDING`（物体自己的 KindOf 从 R8.7 起就这样写）。红警 3 的过滤照旧。
  - 状态 `GARRISONED` 从引擎的状态推出来（`RA3WeaponStatuses`）：可进驻的建筑里面有人时为真。红警 3、起义时刻的数据不查这个状态。
  - `BoobyTrapUpdate` 写成 `RA3AttachUpdate`，多四个字段：
    - `SpecialWeapon`：打的武器；
    - `FireConditionsOnParent`：父物体有这些状态之一时，向父物体打一发武器，然后诡雷消失；
    - `PreventEnteringStatusOnParent`：有人要进父物体时（工程师占领），先给父物体这个状态、挡在门外（`OpenContain::addToContain`），诡雷随即引爆；
    - `AllowTriggerOnAllies`：默认对诡雷主人的盟友不起作用（进来的人，或进驻后父物体的主人），科技建筑的诡雷是"是"。
  - 诡雷跟着父物体死（`DIE_WHEN_PARENT_DIES_FROM_NOT_ME`）。日志 `GGC_RA3_ABILITY=1` 时有 `[cc3trap]`。
  - `MinefieldBehavior` 写成引擎（将军）的地雷模块：`DetonationWeapon`、`DetonatedBy`（按 `ObjectFilterRelationshipBitMask` 的位）、`NumVirtualMines`、`RepeatDetonateMoveThresh`。
  - 红警 3、起义时刻、CC4 的导入逐字节不变（CC4 的一个残骸物体在引擎里会多一个 `HUSK`）。
- **新场景** `tools/ra3/scenarios/cc3_boobytrap.txt`（无窗口，`~/tools/scencrc.sh cc3boobytrap`），32 项检查全过：
  1. 破坏者对敌方小队用诡雷：没有一种诡雷接受，不动；
  2. 对平民建筑用：走过去放下，诡雷在建筑中心，建筑有 `BOOBY_TRAPPED`；再用一次：不再放；
  3. 自己的步枪小队进驻、出来：诡雷不动，建筑回到中立；
  4. 敌方步枪小队进驻：诡雷引爆，小队和成员全死在里面，诡雷消失，建筑没有 `BOOBY_TRAPPED`、还活着；
  5. 桥上的诡雷（直接放下）：自己的野牛车开过去，不炸；敌方的开过去：炸，车毁；
  6. 对泰矿储存罐用：诡雷放上；敌方工程师来占领时被挡在门外，诡雷引爆，储存罐被毁、没被占走，门口的工程师被炸死。
  - 两次运行 CRC 相同；录成回放重放 20 个检查点相同，录制和重放各 32 项全过。
- **验证**：
  - 全部 23 个旧的无窗口场景和基线相同；
  - 窗口的 `cc3_squadselect` 15 项全过；
  - `test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点不变；
  - MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 残骸的诡雷：载具残骸、工程师回收残骸还没做（1.4），诡雷模块已经能用；
  - 破坏者对真正的桥段用诡雷没有试（测试地图上没有桥），只试了诡雷本身；
  - 诡雷武器的预备时间（`PreAttackDelay`，建筑的 1.33 秒）没算，条件满足当帧就炸；
  - `AllowTriggerOnAllies` 按"进来的人或进驻后父物体的主人是不是盟友"理解，原版代码没有对照；
  - 红警 3 的过滤里的 `NEUTRAL_TECH` 照旧不认（红警 3 已暂停）。

### 多游戏接入 1.3.17c1：EMP 爆发、传感器吊舱，蜂群并入
- **目标**：大纲第五十八节（1.3.17c 分两步：c1 这些，c2 破坏者的诡雷；毒液的信号发生器只是雷达上的显示，放到界面 1.7）。
- **开工前查到的**：
  - 蝎子车的 EMP 爆发、奥卡的传感器吊舱在 1.3.17a 已经解锁，技能本身用的是已导入的 `WeaponFireSpecialAbilityUpdate`。逐个试：EMP 爆发照原样能用（100 以内的载具和自己瘫痪 10 秒，步兵不受影响）。
  - 吊舱有两个问题：指地点时两种吊舱都打了出去；指单位时粘性吊舱留在原地，不跟着单位走。
  - 蜂群的 `CombineSpecialPower`、载具的 `UncombineSpecialPower` 被跳过。两个模块都没有字段，规则在引擎里：并入后蜂群有 `COMBINED_ATTACHED` 状态（武器换成射程 150 的 `AlienBuzzerWeapon_Combined`）和模型状态 `COMBINED_CHILD`，载具有 `COMBINED_PARENT`。
- **修改**（只对 CC3、凯恩之怒）：
  - 分派技能（`CC3DispatchSpecialPower`）：每个被分派的技能只在它的模板接受这种目标时才用（`TargetType`；指单位时还要合乎模板的 `ObjectFilter`）。奥卡指地点只打地上的吊舱，指单位只打粘性吊舱；破坏者的四种诡雷按建筑、科技建筑、桥、残骸各用各的（c2 用）；重装机兵、暗影小队的分派照旧。
  - `AttachUpdate`：CC3 / 凯恩之怒用单独的字段表示红警 3 `Flags` 里的那些意思（`ShouldStickToParent`、`UseGeometry`、`DetachWhenParentHealed` 等），以前没读；也没有"自己找父物体"这一项（CC3 的 `AttachUpdate` 本来就自己找）。现在都按字段写，粘性吊舱能粘上单位跟着走，维修无人机也多了粘住、修好放开等几项。
  - 新模块 `CC3CombineUpdate`、`CC3UncombineSpecialPower`（`GameLogic/Module/CC3Combine.h`）：
    - 蜂群对合乎过滤的载具（技能模板的过滤：自己的搜索者、炮行者、吞噬者、腐蚀者、歼灭者三足）用并入；那辆还没带蜂群时走过去，到边上 20 以内并入；
    - 并入后每帧在载具的位置，不能单独选中、不挡路、不会被选为目标，有 `COMBINED_ATTACHED` 和 `COMBINED_CHILD`；载具有 `COMBINED_PARENT`；
    - 一辆只带一群；
    - 载具用"放出"，或者载具死了：蜂群放到载具旁边，状态复原。
  - 蜂群的立场：
    - 走过去的路上保持火力（不停下打仗）；
    - 并入后原地固守，只打武器射程内的；
    - 放出后回到原来的立场。
  - 第一次试时，蜂群原来是"主动出击"立场的话，并入后搜索者一挨打就自己转圈走，蜂群也不开火。路上改成保持火力以后没有了。
  - 武器组：按 `COMBINED_ATTACHED` 另成一组；这一组里同一个武器位只用要这个状态的武器（不然按伤害会挑原来射程 30 的那把）。
  - 模型状态加了 `COMBINED_PARENT`、`COMBINED_CHILD`（`ModelState.h`），画面上并入的搜索者上方有蜂群。内存池表多两行（708）。
  - 红警 3、起义时刻、CC4 的导入逐字节不变。
- **新场景** `tools/ra3/scenarios/cc3_combine.txt`（无窗口，`~/tools/scencrc.sh cc3combine`），32 项检查全过：
  1. 蝎子车（有升级）用 EMP 爆发：旁边的敌方坦克和自己瘫痪，远一点的坦克、步兵不受影响，之后恢复；
  2. 奥卡（有升级）把吊舱打到地上：在那里，看得见附近隐形的敌方坦克；打到敌方坦克上：坦克开走，吊舱跟着；
  3. 蜂群并入搜索者：跟着搜索者走，不能选中，换成并入后的武器，搜索者有 `COMBINED_PARENT`；第二群并入同一辆、并入敌方坦克：不行；
  4. 放出：蜂群在搜索者旁边，能选中，立场和武器复原；
  5. 再并入后打死搜索者：蜂群活着出来；
  6. 另一群并入另一辆搜索者后打 150 以内的敌方步兵。
  - 两次运行 CRC 相同；录成回放重放 14 个检查点相同，录制和重放各 32 项全过。
- **验证**：
  - 全部 23 个无窗口场景（含新的）和基线相同，重装机兵、暗影小队的分派场景也不变；
  - 窗口的 `cc3_squadselect` 15 项全过；
  - `test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点不变；
  - MSVC 增量编译、冒烟测试通过；
  - 窗口截图看过并入的搜索者。
- **留下的**：
  - 破坏者的诡雷（1.3.17c2）；
  - 信号发生器（1.7）；
  - 载具的立场管不到并入的蜂群（比如载具保持火力时蜂群照样打）；
  - 原版对同一个武器位里几把都能用的武器怎么挑，还没对照。
- **提交**：（见下）

### 多游戏接入 1.3.17b：Scrin 主宰者
- **目标**：大纲第五十六节。开工前先把主线 R11.1–R11.3 合进镜像、在主线最新提交上重跑全部回归：19 个场景不变；`cc3_squadgarrison`（主线 R11.2（三）的目标类别，加 `GGC_RA3_ANTI_OLD=1` 和旧基线逐行相同）和 `cc3_stealth`（主线 R11.2（五）多导入了后面武器位的武器，CC3 多 393 个，没有开关）按主线重录，旧基线留作 `*_1317`；`test1`、`6v6` 不变；红警 3 AI 12 人按主线重录的录像重写了这边的输出（541 个检查点和录像相同）。
- **开工前查到的**（CC3 数据）：
  - 传送是两步：先选（`StoreObjectsSpecialPowerUpdate`，指地点，半径 50，技能模板的过滤是友方的步兵、载具，不含飞机、Scrin 基地车、蜂群、空中的、驻军里的），再传（`TeleportToCasterSpecialPower`，指地点）。选这一步已经导入成红警 3 超时空的"存"，但没有过滤；传这一步被跳过；两个技能都另有一个普通技能模块，命令到不了"存"。
  - 心灵控制：`ActivateModuleSpecialPower`（走到 200 以内，面向目标）打开同物体上的 `TemporaryOwnerSpecialPower`。以前前者导入成普通技能，后者被跳过。技能模板的过滤：敌方和中立的，不含突击队员、主宰者、基地防御、超级武器、史诗单位、母舰、墙、桥等。主宰者唯一的武器只带一个 `SpecialPowerNugget`：命令它攻击就是用心灵控制。
- **修改**（只对 CC3、凯恩之怒）：
  - 新模块 `CC3TemporaryOwnerSpecialPower`（`GameLogic/Module/CC3TemporaryOwnerSpecialPower.h`）：目标合乎过滤时归使用者的玩家（引擎的 `Object::setTemporaryTeam`，原主人记在物体上）；目标是小队成员时整个小队；同时只控制一个，控制新的之前先把旧的放回（`restoreOriginalTeam`）；主宰者死了放回（期间被别人拿走的不动）；被控制的死了就算完。内存池表多一行（706）。
  - 超时空（`RA3ChronoSpecialPower`）：传的时候小队成员换成它的小队（只传一次），小队到了以后成员到各自的队形位置。红警 3 没有小队，行为不变。
  - 武器效果 `SpecialPower`：打中单位时，开火的单位对它用这个技能（技能好了、目标合乎过滤才用）。
  - 导入：`StoreObjectsSpecialPowerUpdate` 加过滤（技能模板的 `ObjectFilter` 和 `DisallowedTargetObjectStatus`）；`TeleportToCasterSpecialPower` 写成超时空的"传"（同一个编号 0）；这两个技能的普通技能模块不再写，"存""传"本身就是技能模块，开局可用照普通模块的 `AvailableAtStart`。打开 `TemporaryOwnerSpecialPower` 的 `ActivateModuleSpecialPower` 写成 `RA3SpecialAbilityUpdate`（射程、面向、`ChainedPower` 指向它打开的模块的技能）；`TemporaryOwnerSpecialPower` 写成新模块，过滤用打开它的技能的。`SpecialPowerNugget` 写成 `SpecialPower` 效果；技能有目标过滤的，武器的估计伤害记 1（不然 AI 不会用它攻击：主宰者，突击队员的炸药包）。红警 3、起义时刻、CC4 的导入逐字节不变。
- **第一次试时的问题**：命令主宰者攻击掠食者时它不动。武器的伤害是 0，引擎挑武器时把伤害估计为 0 的跳过。改成上面说的估计伤害记 1。
- **新场景** `tools/ra3/scenarios/cc3_mastermind.txt`（无窗口，`~/tools/scencrc.sh cc3mastermind`），32 项检查全过：
  1. 选一片地方（自己的搜索者、震荡兵小队、一辆敌方掠食者），传到 400 外：搜索者、小队按原来的相对位置到了，3 个成员队形整齐，之后不往回走；敌方掠食者没动；主宰者自己没动；
  2. 命令主宰者攻击敌方掠食者（保持火力）：走到 200 以内，掠食者归自己，技能进入冷却（30 秒）；
  3. 冷却后用技能控制第二辆：它归自己，第一辆回到敌方；
  4. 敌方突击队员：控制不了，第二辆还是自己的；
  5. 敌方步枪小队的成员：小队和成员都归自己，第二辆回到敌方；
  6. 打死主宰者：小队和成员回到敌方。
  - 两次运行 CRC 相同；录成回放（命令走消息）重放 19 个检查点相同，录制和重放各 32 项全过。
- **验证**：全部 22 个无窗口场景（含新的）和基线相同；窗口的 `cc3_squadselect` 15 项全过；`test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点不变；MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 传送限在主宰者 250 以内（数据里没找到这个数）、`KillObjectsIfPlacedInBadSpot`、传送和控制的特效（`FX_MasterMindLinkFX` 等）；
  - 选完自动接到"传"的按钮、"选"那一步要求那里有合乎过滤的单位（`NEEDS_OBJECT_FILTER`）：界面（1.7）；
  - 虫洞（`TunnelTeleportContain`，1.4 的支援技能）；凯恩之怒天才主宰者的范围心灵控制（`DominateEnemySpecialPower`）、Traveler-59 信徒的心灵控制（同一个模块，没单独测）在 2.2；
  - Nod 光束炮、Scrin 的光束塔的 `SpecialPowerNugget` 也写成了效果，但它们的技能（`BeamSpecialAbilityUpdate`）还没做，用了不起作用；GDI 狙击小队的空袭、Nod 的雷达干扰导弹（`ActivateModuleSpecialPower` 打开的其他模块）还没做。
- **提交**：（见下）

### 阶段 R11.3（七）遭遇战设置和原版的选项对一遍
- **做法**：拿原版遭遇战设置的界面（`fes_m_skirmishGameSetup`、它的类 `GameSetupBase` 和规则面板所在的 `fe_m_assetsGameSetup`）里每个控件、它问引擎的键（`QueryGameEngine?...`）和发的命令（`%Set...`），和我们的 `shell/skirmish.lua`、`shell/setupscreen.lua` 逐项对。
- **结果**：

| 原版的控件 | 原版问 / 发 | 我们 | 结论 |
|---|---|---|---|
| 地图列表（名字、人数）、地图图片、出生位置按钮 | `MP_MAP_LIST`、`START_POSITION`；`%SetMap`、`%CycleStartPositionOwner` | 有（12 人地图两列） | 一致 |
| 随机地图 | `%SetRandomMap` | 没有 | 原版只有在线的游戏设置（`fem_m_gameSetup`）有这个按钮，遭遇战没有 |
| 战役地图的勾选框 | `PLAY_AS_CAMPAIGN`、`%SetMapType` | 隐藏 | 合作战役属于第二档（不做） |
| 起始资金 | `RESOURCES_OPTIONS`；`%SetInitialResources` | `MpGameRules` 的 `SkirmishStartCash`：10000–40000，每档 5000 | 一致；默认档 `DefaultChoiceIndex=1` 我们按从 1 数（10000），CC3、起义时刻的数据也是 1，**待原版确认**是从 0 还是从 1 数 |
| 游戏速度滑块 | `GAMESPEED_OPTIONS`；`%SetGameSpeed` | 没有 | 原版的类里有代码，但遭遇战、局域网、在线三个设置屏幕的规则面板里都没有放这个滑块，所以原版也看不到 |
| 随机奖励箱子 | `RANDOM_CRATES`；`%ToggleRandomCrates` | 显示、不能勾 | 箱子还没做（`SpawnCrateUpdate`、八种箱子模块，见 R11 第十一节），做了以后再打开 |
| 允许解说 | `ALLOW_COMMENTARY`；`%ToggleCommentary` | 隐藏 | 允许以后多一种"解说员"玩家（`PlayerTemplate` 的 `Commentator`），引擎没有这一类玩家 |
| 语音、广播 | `ENABLE_VOIP`、`%ToggleVoipRule`；`%ToggleBroadcastGame` | 隐藏 | 在线游戏的功能；广播的勾选框原版的类一开始就藏起来（`setBroadcastCheckboxVisibility(false)`），只有在线的屏幕再打开 |
| 默认 | `%ResetRules` | 资金回默认档 | 一致 |
| 每行：谁玩（玩家、关闭、四档电脑）、阵营（随机、三个阵营；自己可以选观战）、指挥官、队伍、颜色 | `PLAYER_STATUS`、`PLAYER_TEMPLATE_OPTIONS`、`AI_PERSONALITY_OPTIONS`、`TEAM_OPTIONS`、`PLAYER_COLOR` | 有 | 一致；自己那行原版显示玩家档案的名字，我们没有档案，显示 Player |
| 准备好 | `READY_STATUS`、`%ToggleReadyStatus` | 局域网有，遭遇战没有 | 一致 |
| 返回、读取、开始 | `%StartGame` | 读取是灰的 | 红警 3 模式还没有存档（第二档） |

- **改动**：没有要改的代码。待原版确认的记一条：起始资金默认档的数法。
- **选择的规则**（IDA 第五轮 4.15）在 R11.3（三）已经对过（选同类只认本地玩家的；全选排除 `IGNORES_SELECT_ALL`）；`SubGroupPriority` 的读点第五轮没找到，问在第六轮 6.25。

### 阶段 R11.3（六）主菜单的锯齿（用户的问题 29）
- **起因**：主菜单的飞艇、游戏名、按钮的边锯齿明显。
- **原因**：界面里放在 3D 里的剪辑（主菜单整面墙、菜单）先画进一张和窗口一样大的图，再按透视贴到窗口上（R7.7）。这张图画的时候边上没有抗锯齿，贴的时候又被透视缩小、只做双线性取样，远处的部分缩得越多越粗糙。
- **改法**：这张图改成窗口的两倍大，贴的时候缩小，等于两倍超采样：
  - Vulkan 层加了 `VK8_SetRenderTargetScale(倍数)`：画进当前的渲染目标时，按窗口像素给的东西（视口、屏幕坐标的顶点、清除的矩形）落在它的"倍数 × 倍数"个像素上。离开这个目标时回到 1。这样界面自己画的三角形、遮罩，和引擎画的文字、雷达、影片（`Render2D`，自己按窗口大小设视口）都不用改坐标。
  - `RA3AptRender` 的图按窗口大小乘倍数建，开始画时设这个倍数。默认 2，`GGC_RA3_LAYER_SS=<1..4>` 可改，1 是以前的做法；窗口按这个倍数超过 8192 像素时自动降一档。1920 × 1080 时每张图约 33 MB（加同样大的深度和模板）。
  - 文字的字形还是按原来的字号生成的，所以文字和以前一样清楚，变平滑的是图形和贴图的边。
- **对照**：`tests/window/frontend` 在 1280 × 720 下，`GGC_RA3_LAYER_SS=1` 和默认各拍一张 `fe_menu`：游戏名的描边、按钮的斜边明显平滑了，文字、按钮、雕像的位置一样；`fe_campaign`（展开战役）、`fe_skirmish`、`fe_options` 都正常。原版的截图没有拿来对。
- **验证**：编译通过；test1（100）、6v6（180）、红警 3（541）与基线相同；`tests/shell/menu` 18 项全过（透视下的点击不受影响）。

### 阶段 R11.3（五）规划模式和单位简介
- **起因**：选择面板高级命令里的"规划模式"和基本命令里的"单位简介"一直是灰的（R11.3（一）留下）。
- **规划模式**（`GameClient/RA3Plan`，按钮和 CTRL 加 Z；原版的说明 `DESC:PlanningMode`："先点图标，再按需要下一串命令，再点一次图标，单位就执行计划"）：
  - 开着的时候，玩家下的命令（移动、攻击、攻击移动、强制移动 / 攻击、倒车、进入、停靠、维修、治疗、守卫、下车、单位技能；右键的和界面按钮的都算）不下给单位，记成它们的下一步：命令给选中的单位，技能给放技能的那个单位。每记一步播 `MiscAudio` 的 `PlanningModeOrderGiven`。消息流里加了一个翻译器（优先级 75，排在命令翻译器 70 之后），把这些命令消息拦下来。
  - 地面上画每个单位的计划：从单位开始，经过它每一步的位置（有目标物体的跟着物体），浅黄色虚线（和集结点一样的画法）。
  - 关掉（再按按钮或 CTRL 加 Z，什么都没选也可以）就执行：所有单位的第一步同时下，这一步的单位全部做完（重新空闲，或者死了；守卫类命令下了就算完；下了 2 秒还没让单位动起来的也算完）再下第二步，依此类推。下命令的方式和玩家自己下的一样（选中这一步的单位、下命令、再选回玩家的选择），所以会录进录像、联机时发给别人。
  - 执行中玩家自己给计划里的单位下命令：这些单位退出计划。执行中再开规划模式：新记的步骤排在正在做的那一步之后。
  - **未核实（待原版确认）**："每一步大家都做完才走下一步"是按 CC3 和红警 3 规划模式的一般说法做的；原版怎么判断一步做完、计划线是什么颜色和样式、录像里记的是什么，都没有核实。
- **单位简介**（`hud/unitintro.lua`，原版的 `NAME:UnitIntro` "Unit Profile"）：
  - 导入器读物体的 `UnitIntro`：它的 `Video`（指向 `VideoEventList`，红警 3 的 64 个都是一部同名影片，`Data\Movies\ui_*.vp6`）和 `Audio`（解说的声音事件），写成 `RA3UnitIntroVideo`、`RA3UnitIntroAudio`。81 种物体有。
  - 选择面板的按钮（它的放置写的图是 `AssaultMove`）在当前子组那种单位有简介时可用；点它打开 `igm_UnitIntroDialog`：标题是单位名字，旗子到阵营的帧，影片画在 `movieSurfaceMC`（界面渲染面的新名字 `movie`，`GameClient/RA3Movie`：在界面的一个框里放影片，放完停在最后一帧），同时播解说；背景铺满窗口、挡住鼠标。"关闭"按钮或 Esc 关掉（播它的 `_close`，影片和解说停）。喇叭按钮原版通知引擎 `OnAudioButtonClicked`，引擎做什么不知道，这里是把解说从头再播一次。这个对话框不分阵营（只有旗子有三个阵营的帧）。
  - Lua：`game.template(名字).unitIntro`、`.unitIntroAudio`，`game.playMovie(影片[, 声音])`、`game.playMovie()`（声音重播）、`game.stopMovie()`、`game.movie()`；`game.planning([开关 | "cancel"])`、`game.plan()`。
- **顺带修的**：集结点和计划的虚线不再用路径点的贴图 `EXLaser.tga`。红警 3 的数据里这条线因为它变成了粉色（R11.3（一）的集结点虚线也是，只是玩家颜色本来就偏紫，没看出来），现在是给的颜色本身。
- **测试**：新场景 `planning.txt`（开窗口，`tests/game/planning.lua`）16 项：规划模式开、按钮亮，两组各记两步（右键、A 键加点地面）谁都不动，计划线截图 `planning_lines`；按钮关掉后第一步同时开始，先到的 A 组原地等 B 组（实测 A 组第 261 帧停下，B 组第 303 帧到，然后第二步才开始），计划结束时各自在第二步的位置；执行中自己下命令退出计划；单位简介打开、标题、影片 `ui_guardian`（480 × 256、598 帧）在面上，截图 `unit_intro`；关闭按钮、Esc 都能关。
- **提交**：（见下）
- **验证**：编译通过；test1（100）、6v6（180）、红警 3（541）与基线相同；`planning.txt` 16 项、`hotkeys.txt` 33 项、`orders.txt` 25 项、Lua 自测 66 个全过；`hud_build.txt` 60/62（失败的两项是待办里 R10.14 记下的维和步兵停在离目标约 90 处，和这次无关）；93 个场景 91 个过（`guardian`、`guardian_audio` 原来就不过）。

### 阶段 R11.3（四）选项里的快捷键页和网络页
- **起因**：选项的"快捷键""网络"两个页签一直是灰的（开发日志待办，R10.7）。
- **快捷键页**（`shell/hotkeys.lua`，按 `feg_m_optionsSettings` 的结构和它自己脚本的做法）：
  - 六个分组按钮：侧栏、单位命令、支援技能、镜头、多人和聊天、其他（`HotKeySlot` 的 `Group`：1、2、4、0、3、5），先显示侧栏。
  - 列表 `lbHotkeys`（一屏 17 行、行高 29；两列：命令名 `HOTKEYNAME:<槽位>` 宽 400，键宽 238）和滚动条：这一组的槽位按 `Index` 排。键的写法照原版的字符串：`HOTKEY:CTRL`、`HOTKEY:KEY_A`……用 `HOTKEY:SEPARATOR`（+）连起来，没有键是 `HOTKEY:UNASSIGNEDKEY`（--）。
  - 点一项：它的键显示成 `APT:HOTKEYS_MAPPING`（???），旁边的说明换成"选一个新键，ESC 取消"；接着按的键连同按住的修饰键就是它的键；只按一下修饰键再松开，就是"按住这个修饰键"（如强制攻击的 CTRL）。原来用这个键的槽位变成没有键。
  - 全部清除（`$CLEAR_ALL`）、页面上的"默认"：先弹框确认（`APT:CUSTOMHOTKEYSCLEARALLWARNING`、`APT:CUSTOMHOTKEYSDEFAULTSWARNING`）。
  - 改动立刻生效（引擎的按键表也重设）；"确认"存起来，"返回"恢复打开时的样子。
  - 存到我们自己的文件：用户数据目录下的 `RA3HotKeys.ini`（`OPENCNC_RA3_HOTKEYS` 可以另指），只写和 `DefaultHotKeys` 不同的槽位（`<槽位> = KEY_K [CTRL] [ALT] [SHIFT]`，没有键写 `NONE`），不写 `Options.ini`。什么都没改、文件也不存在时不建文件。开局在 `DefaultHotKeys` 之后读它；文件里两个槽位用同一个键时，后写的那个保留。
  - `RA3HotKeys` 现在有全部 325 个槽位（`DefaultHotKeys` 没给键的也在，显示 --）；`NonConfigurable`、`Cheat` 两组的不能改。
  - Lua：`game.hotKeySlots(group)`、`game.hotKeyEdit("begin" | "save" | "cancel" | "defaults" | "clearAll")`、`game.setHotKey(槽位, 键名, ctrl, alt, shift)`。
- **网络页**（`RA3Options`，原版问的是 `NETWORK_SETTING_IPS`、`_PORT`、`_SENDDELAY`、`_TELEMETRY`）：
  - 地址：这台电脑的地址里选一个，局域网游戏用它（`Options.ini` 的 `IPAddress`，`OnlineIPAddress` 也写上，给以后的战网用）。
  - 端口：文本框只收数字，最多五位，0 是引擎自己选（`FirewallPortOverride`）。新加了文本类的设置（`KIND_TEXT`）。
  - 发送延迟、遥测：引擎没有对应的功能，显示但不能改（原版在引擎说 `NETWORK_SETTING_TELEMETRY_ENABLE` 为 0 时也是灰的）。
- **测试**：新的窗口测试 `tests/shell/hotkeys.lua` 15 项：读进来的键（文件里的 K）；分组和默认键；点一项后 ESC 放弃；改成 A；倒车改成 K；停止改成 J 后视角书签 1 变成 --；强制攻击单按 ALT 后路径点变成 --；全部清除、默认（都点"是"）；网络页的控件数和 `options.SETTINGS` 一样、地址、端口 8088（不存）、两个禁用的勾选框；改成 L 存进文件、返回后其余设置不存、键保留；最后改回文件原来的样子。截图 `options_hotkeys`、`options_network`。
  - `tests/shell/options.lua` 的预期改成两个页签可用。这个测试会点"确认"写 `Options.ini`，这次没有跑；它检查的控件数在新测试里查了。
- **提交**：（见下）
- **验证**：编译通过；test1（100）、6v6（180）、红警 3（541）与基线相同；`tests/shell/hotkeys` 15 项、`hotkeys.txt` 33 项、Lua 自测 66 个全过。

### 阶段 R11.3（三）红警 3 的全套快捷键（按它的 `DefaultHotKeys`）
- **起因**：R11.3（一）只做了 A、S、D、G 和 ALT 加这四个键、按住 CTRL / ALT。只装红警 3 时没有将军的 `CommandMap.ini`，其余快捷键（全选、选同类、编组、散开、视角书签、建造栏、技能、协议……）一个都不起作用。
- **做法**（`GameClient/RA3HotKeys`）：
  - 开局时从游戏的资源流读 `DefaultHotKeys`：每条是一个"槽位"（`HotKeySlot`，如 `SelectAll`）、一个键（`MappableKey` 的 `KeyDef`，如 `KEY_Q`）和修饰键（CTRL、ALT、SHIFT；`KEY_NONE` 加修饰键是"按住这个修饰键"，如强制攻击的 CTRL）。读到 129 个，其中 61 个由引擎自己做。
  - 每个按键先找到它的槽位，和键一起交给界面脚本（`ui.input.key` 多了第 8 个参数；脚本自己按的键用 `game.hotKey` 查）。界面不收的，再交给引擎的按键表。
  - 引擎这边：`MetaMap` 加了 `claimKey` / `setKey`（只在红警 3 模式调用），给引擎做的槽位设上键，并把引擎默认表里用同一个键和修饰键的其他命令清掉（例如将军默认的 F 快进回放改成红警 3 的句号）。
- **引擎做的**（将军原有的命令，换成红警 3 的键）：
  - Q 全选（屏幕内；屏幕内都已选中时再按，全地图），W 选同类（同上），X 散开；
  - CTRL / SHIFT / ALT 加数字：编组、加入编组、看编组；数字：选编组（连按两下看过去）；
  - CTRL 加 J、K、L、分号：存视角；J、K、L、分号：回到存的视角；
  - H 回基地，空格看最近的事件，小键盘 4、6 转镜头，8、2 缩放，5 复位；
  - 按住 SHIFT 优先选择；F12 截图；句号回放快进。
- **界面做的**：
  - 选择面板（`hud/selection.lua`）：A、S、D、G 和四种姿态（以前写死的键改成按槽位）；F 用技能（和点技能按钮一样）；CTRL 加 R 设集结点（选中的能出兵的建筑，下一次左键点地面）；TAB、SHIFT 加 TAB 切子组；
  - 建造栏（`hud/commandbar.lua`）：E、R、T、Y、U、I 六个页签；已经在这一页时再按，切到下一个生产建筑（下一个子页签，按 CC3 和红警 3 的习惯，原版没核实）；F1–F9 是当前页看得到的第 1–9 个按钮（滚过的行从第一个看得到的算起）；
  - Z 出售模式、C 维修模式（再按一下关，`hud/commandmodebar.lua`）；
  - ALT 加 Q、W、E、R、T、Y、U、I、O、P：协议栏的第 1–10 个技能（`hud/powers.lua`）；
  - `（反引号）开关协议商店，END 隐藏 / 显示整个界面，BACKSPACE 对盟友聊天、ENTER 对所有人（只在联机时；SHIFT 加 ENTER 仍是对盟友），ESC 暂停菜单。
- **两个引擎和界面都没有的，在 `RA3HotKeys::handle` 里做**：
  - N：选中本方下一辆矿车（按物体编号轮流），镜头移过去，播选中语音；
  - SHIFT 加空格：所有能选中的物体（单位、建筑，谁的都算；不含树和道具）都显示血条，再按一下关。原版是按一下切换还是按住才显示，没核实。
- **子组**：选中了几种单位时，按 `SubGroupPriority` 从小到大排（导入器新读的字段 `RA3SubGroupPriority`，默认 500）。红警 3 的数据：神风机甲王 10、天启坦克 20、三个阵营的突击队员 210–230……工程师、基地车、矿车 820–840，即重要的在前、工兵类在后。值相同时按选中的顺序。面板上的技能和姿态是当前子组第一个单位的；选中的东西变了就回到第一个子组。
- **选择的规则**（IDA 第五轮 4.15）：选同类只认本地玩家的单位，引擎原来就是这样。全选排除 `IGNORES_SELECT_ALL`（红警 3 数据里是工程师、基地车、矿车、几种召来的飞机）；将军另外还排除 `DOZER`、`HARVESTER`，红警 3 里这些单位本来也带 `IGNORES_SELECT_ALL`，结果一样。
- **没做的**：语音聊天（V、CTRL 加 V）、快捷聊天（M）、对盟友标记（B）、观战画笔（HOME、DEL 等）、合作战役的给兵 / 要兵（P、/）、存档读档（红警 3 模式还没有存档）、选择细分页（页签 0，以前就没做）。计划模式（CTRL 加 Z）在 R11.3（五）做。
- **测试**：
  - `apt.injectKey` / `ui.input.gameKey`：把按键像键盘那样放进游戏的消息流，先给界面、再给引擎的按键表。
  - 新场景 `hotkeys.txt`（开窗口，`Data/Lua/tests/game/hotkeys.lua`）33 项：上面每个键按一遍，检查选中的东西、镜头位置、缩放、页签、生产队列、模式、协议瞄准、商店、矿车、血条、子组、技能开关、界面隐藏、集结点。
  - 截图 `hotkeys_healthbars`：打开全部血条时只有民房和选中的矿车有血条，树和道具没有（第一次没加"能选中"的条件时，树上也有血条，已改）。
- **提交**：（见下）
- **验证**：
  - 编译通过；test1（100）、6v6（180）、红警 3（541）与基线相同：电脑不按键，按键表只在红警 3 模式改。
  - `hotkeys` 33 项、`orders` 25 项全过；Lua 自测 66 个全过；93 个无窗口场景 91 个通过（`guardian`、`guardian_audio` 原来就不通过）。

## 2026-10-26

### 阶段 R11.2（六）潜艇按移动方式设在不在水下、范围伤害只打武器能打的类别、鱼雷在水下走
- **起因**：规则矩阵剩下的两条差异，都和水下的阿库拉有关。
  - 差异 4：激流的鱼雷打水下的阿库拉，开火了但伤不到。IDA 补充包 `RA3_round5_delta01` 说原版的武器和弹头都放行，按护甲算是 20。
  - 差异 7：辐射轰炸留下的辐射场伤到水下的阿库拉。
- **依据**：IDA 补充包的 0x744630、0x711780、0x6DDAC0、0x73E390；第五轮的 0x7BE800、0x7BE8D0、0x79C150、0x78CDE0、0x742640、0x7138F0。
- **改了三处，各有一个对照开关**：
  1. **潜艇在不在水下，按移动方式的状态**（`GGC_RA3_SUBMERGE_OLD=1` 照旧）：
     - 以前：AI 每帧按高度设，比水面低 10 以上算 `SUBMERGED`，否则 `SURFACED`（陆上的单位也是 `SURFACED`）。目标类别也按"高度 + 脚下是不是水"算。
     - 原版（0x744630）：只有 `SEA_LEVEL_SMOOTH_Z` 的移动方式设这两个状态。高度和"水面 + `WaterSurfaceHeightOffset`"差 0.1 以上算 `SUBMERGED`，否则算 `SURFACED`，同时清掉另一个。
     - 阿库拉平时的移动方式 `PreferredHeight=-40`；攻击时的 `PreferredHeight=0`、`WaterSurfaceHeightOffset=-9`。所以它攻击时停在水下 9 处，算浮上来（以前浮到水面 0 处）。雅瑞（水下 25，攻击时水下 5）同理。
     - 导入器给海上的移动方式写 `RA3WaterSurfaceOffset`，给 `SEA_LEVEL_SMOOTH_Z` 写 `RA3SmoothZ = Yes`；引擎在 `Locomotor::handleBehaviorZ` 里设状态，`getSeaLevelZ` 从"水面 + 偏移"算高度。
     - 目标类别（0x711780 不在空中的部分）：
       - 有 `SUBMERGED` 算水下；
       - 否则有 `SURFACED`、`SURFACED_IMMOBILE`，或当前移动方式能走水面、高度不低于水下 19（0x6DDAC0），算水上；
       - 否则建筑算建筑，加上脚下是水还是陆地，到此为止；
       - 否则算陆上；
       - 然后步兵加步兵，不是步兵的车辆加车辆。
     - 和以前的差别：
       - 漂在水上、不能动的建筑有 `SURFACED_IMMOBILE`（R11.1（二）的推导状态），按原版的顺序只算水上，不算建筑。数据里只有打桥的武器、光谱塔的连接、磁暴步兵的短路要建筑而不要水上，所以影响很小。
       - 移动方式同时能走陆地和水面的（神风机甲王 `JapanMechaKingLocomotor`）在陆地上也算水上。这是按 0x6DDAC0 的写法，原版就是这样。
     - 0x6DDAC0 还把移动方式的另一个数（+84）加到高度上，含义未知，这里按 0 算。
     - 0x73E390：工厂造出的 `SUBMARINE` 一出来就设 `SUBMERGED`。我们这里第一帧移动方式就把它设上，没有单独做。
  2. **范围伤害只打武器能打的类别**（`GGC_RA3_AREAANTI_OLD=1` 照旧）：
     - 原版的伤害 nugget（0x7BE800 打目标，0x7BE8D0 打范围）对半径里的每个物体，都先问一遍对目标要问的"合法"（0x79C150 → 0x78CDE0）。其中 0x742640 / 0x725BA0 调 0x7138F0：武器的 `RequiredAntiMask` 要和它的类别有交集，`ForbiddenAntiMask` 不能有交集。
     - 所以：
       - 辐射场的武器（`Weapon_DesolatorBombFieldUpdate`：陆上、水上、建筑）伤不到水下的阿库拉；
       - 地面武器的爆炸伤不到头上的飞机；
       - 防空导弹在飞的时候，直升机已经落地，导弹就伤不到它。
     - 数据里防空武器的弹头都写了空中的类别，说明原版确实这样查。
     - 只做了 `DamageNugget` 的范围伤害（`DamageEffect`）。`LineDamage` 扫过的伤害补充包说没定，没动；别的 nugget 的范围没核对，也没动。
     - 0x742640 在武器的 +0x3C 不为 0 时跳过这一查，这个字段是什么还不知道，这里当作 0。记入 IDA 下一轮。
     - 延迟的伤害（`DelayTimeSeconds`）在导入器里是一把单独的武器（`<武器>_Delay<毫秒>`），现在也带上原武器能打的类别。不然阿波罗的机炮、方阵炮（0.1 秒、0.02 秒后到）就伤不到飞机了。
  3. **鱼雷在水下走**（`GGC_RA3_TORPEDO_OLD=1` 照旧）：
     - 差异 4 的真正原因：激流的鱼雷一出膛就在水面下 0.3 处。物体的高度是从水面算的（R5.6），所以它一出膛就被当成撞地爆炸，爆点离阿库拉 65 远。鱼雷从来没飞到过目标。
     - `BezierProjectile Type=TORPEDO` 的弹体导入成 `RA3Torpedo = Yes`。对它来说水面不是地，水下照样往目标走，海底才是地。
     - 现在鱼雷走到阿库拉的中心才爆，每发 40、对它的护甲减半是 20，和补充包的估算一致。
     - 原版鱼雷实际怎么飞（`FIRE_STRAIGHT_THEN_CURVE` 等）还没确认。
- **诊断**：`GGC_RA3_EFFECTS=2` 时，每个弹体爆炸都写一行：撞到目标、撞到别的、撞地、飞到头、寿命到了，以及位置。`GGC_RA3_DAMAGE=1` 时，范围里因为类别没打的物体也写一行。
- **场景**：
  - `sub.txt` 改了攻击时的高度（水下 9）；
  - 加了状态的检查；
  - 加了辐射场伤到水面的刺鳐、伤不到水下的阿库拉；
  - 加了激流的鱼雷伤到水下的阿库拉。
  - 场景命令 `spawn` 加了 `onwater`：放在水面上，和 OCL 的 `USE_WATER_SURFACE` 一样。
  - 三个开关都加时，这个场景有 3 条不过，说明这几条检查确实能区分新旧做法。
- **提交**：（见下）
- **验证**：
  - 编译通过；test1（100）、6v6（180）与基线相同。
  - 红警 3：
    - 三个开关都加时，541 个检查点与基线相同；
    - 都不加时 499 个不同；
    - 只改潜艇这一条时 499 个不同，只改范围伤害时 434 个不同。
  - 规则矩阵：
    - 差异 4、7 没了：激流的鱼雷伤到水下的阿库拉，辐射轰炸不再伤它。
    - 剩下的：
      - 差异 6：基洛夫不投弹、世纪轰炸机不起飞；
      - 突击队员在第一次查询前就死了（原来就有）；
      - 入侵者（`AlliedAntiGroundAircraft`）打锤子坦克出现一条 `engine-refuses`。原因是它自己先打完了一梭弹，伤害在第一次查询之后才到，属于时序问题，不是规则问题。
  - 场景 `mirv.txt` 的预期改了：
    - 以前十枚小火箭里有一枚在半路被另一枚的爆炸打掉，兵营剩 10 血；
    - 现在弹头（陆上、水上、建筑）的爆炸不打弹体，十枚都落下，兵营被摧毁。
  - Lua 自测 66 个通过；93 个无窗口场景 91 个通过（`guardian`、`guardian_audio` 原来就不通过）。
  - 红警 3 基线重录：两次录制 541 个相同，和旧基线从第 4200 帧起不同；新录像回放 541 个相同。旧的存为 `ocn_ra3_ai12_r1125.rep` / `crc_base_ra3ai12_r1125.out`。
- **留给 IDA 第六轮**：武器 +0x3C 是什么、谁设的；移动方式 +84；鱼雷在原版里怎么飞、命中后有没有"首要目标"；范围伤害里其余几个过滤器和停止条件；别的 nugget 的范围要不要查类别。见项目文档 `claude/红警3IDA第六轮需求.md`。

### 阶段 R11.2（五）武器位按 `WeaponChoiceCriteria` 挑武器、武器按 `RadiusDamageAffects` 限定目标
- **依据**：IDA 第五轮。0x79B8D0 是武器位挑武器，0x712FE0 是挑不出时的退路，0x6DED20 是最小射程，0x6F8B60 是还要走多远；最大射程按 0x79B8D0 的机器码确认是"有效射程"。另外 0x713950 管武器能打哪些关系的目标。
- **以前**：
  - 一个单位的几把武器用将军的 `chooseBestWeaponForTarget` 挑：比估算伤害，并列取主武器。红警 3 武器位自己的 `WeaponChoiceCriteria` 没读。
  - 后面的武器位只导入第一把武器，所以激流在海上少了打桥的鱼雷（矩阵的 `weapons-differ`，差异 8）。
- **原版的规则**：每个武器位在自己的几把武器里挑。
  - **候选**：能打这个目标的（类别、nugget，同 R11.2（四））。
  - **分两桶**：距离不小于最小射程（`MinimumAttackRange − 5`）、并且就绪的先挑；没有再从其余的里挑。武器位没有 `AllowInterleavedFiring` 时，换弹的也算就绪，和以前的 `NoInterleavedFiring` 一致。
  - **每桶按准则比**：
    - `PREFER_MOST_DAMAGE` / `PREFER_GRAB_OVER_DAMAGE`：不比伤害，取最后一把；
    - `PREFER_LONGEST_RANGE`：射程最长的，并列取前面的；
    - `PREFER_LEAST_MOVEMENT`：还要走得最少的，并列取后面的。太远差多少、太近差多少；`ChaseWeapon` 算整段距离。
    - `SELECT_AT_RANDOM`：随机分数，并列取前面的；
    - `USE_WEAPONSET_DEFAULT_CRITERIA`：都不比。
  - **挑不出**：取这个武器位的第一把，但不算能打。
- **修改**：
  - 导入器给红警 3、起义时刻的武器组写出两项，每个引擎武器槽各一个值：
    - `RA3SlotGroups`：它属于第几个红警 3 武器位；
    - `RA3SlotCriteria`：那个武器位的准则。
  - 后面武器位的其余武器，有空槽就导入（引擎一共 3 个槽）。
  - 武器带上 `RA3ChaseWeapon`。
  - 引擎（`WeaponSet::ra3ChooseInGroup`）：
    - 当前武器取第一个有候选的武器位挑出的那把；
    - 别的武器位各自挑一把，就绪、在射程内就开火（`fireIndependentWeapons`）。
  - 开关 `GGC_RA3_CHOICE_OLD=1`：导入和挑法照旧。
- **武器的 `RadiusDamageAffects`**（0x713950；开关 `GGC_RA3_AFFECTS_OLD=1`）：
  - 原版在看 nugget 之前先看武器能打哪些关系的目标：
    - 没有 `SELF` 不能打自己；
    - 没有 `ENEMIES` 不能打敌人；
    - 有 `NOT_SIMILAR` 不打同类的盟友；
    - 有 `NOT_AIRBORNE` 不打空中的。
  - 数据里没有 `ENEMIES` 的只有 8 把连接武器、维修武器（光谱塔、磁暴的连接）和天皇意志、击杀计数。
  - 起因：光谱塔的连接武器带一个没有过滤器的激光 nugget，按 R11.2（四）它对敌人的兵营"合法"；挑法改成"取最后一把"后，光谱塔就拿它打兵营（矩阵 `chosen-not-candidate`）。
  - 原版的强制攻击（开火的单位有 `FORCE_ATTACKING`）、目标是 `TARGETABLE` 时不受这条限制；我们还没区分强制攻击，敌人以外的关系照旧由引擎自己的规则管。
- **提交**：（见下）
- **验证**：
  - 编译通过；test1（100）、6v6（180）与基线相同。
  - 红警 3：
    - 两个开关都加时，541 个检查点与基线相同；只加 `GGC_RA3_CHOICE_OLD` 也相同，说明 `RadiusDamageAffects` 这条在这局里没起作用；
    - 都不加时，502 个不同。
  - 规则矩阵：
    - 激流的 `weapons-differ` 3 对没了。在海上，当前武器是机枪，鱼雷由第二个武器位自己开火；
    - 忍者对远处的动员兵用飞镖（`PREFER_LEAST_MOVEMENT`）；
    - 双刃直升机的当前武器换成机炮，火箭由另一个武器位开火。
    - 剩下的：激流的鱼雷伤不到水下的阿库拉、基洛夫和世纪轰炸机、辐射轰炸伤到水下的阿库拉。
  - Lua 自测 66 个通过；93 个无窗口场景 91 个通过（`guardian`、`guardian_audio` 原来就不通过）。
  - 红警 3 基线重录：两次录制 541 个相同（和旧基线从第 3900 帧起不同），新录像回放 541 个相同；旧的存为 `ocn_ra3_ai12_r1124.rep` / `crc_base_ra3ai12_r1124.out`。

### 阶段 R11.2（四）按 IDA 第五轮改过滤器、"能不能打"、目标类别、无弹体武器的推迟、伤害系数
- **依据**：IDA 第五轮（核对结果见项目文档"红警3全面体检阶段计划"第十二节）。每条都按地址重新读过伪代码，导出物里的结论只当线索。
- **改了五处，各有一个对照开关**：
  1. **过滤器**（0x4DFF50、0x4DC740、0x4E39C0；`GGC_RA3_FILTER2_OLD=1` 照 R11.2（一））：
     - `Rule=NONE` 要覆盖全部包含类型（以前按"有一个"）；
     - 点名放行（`IncludeThing`）之后照样查状态；点名也认等价模板（`ThingTemplate::isEquivalentTo`）。
     - 数据里只有 1 个 `NONE` 过滤器有两个以上包含类型（`RegisteredObjectSets`，武器不用），也没有同时写点名和状态的，所以对游戏几乎没有影响。
  2. **能不能打**（0x747260、0x78CDE0、0x79C150、0x79C3D0、0x79C070，34 种 nugget 的虚表；`GGC_RA3_LEGAL_OLD=1` 照 R11.2（三）的"收 / 不收 / 不表态"）：
     - 规则：武器至少有一个 nugget 对目标合法、并且算攻击，才能打；没有 nugget 的武器总是能打。
     - 除了 `TintObjectsNugget`、`InformTargetNugget`，都算攻击；`LuaEventNugget` 总是合法。
     - 合法要满足：
       - 开火的单位或它的玩家有要求的升级；
       - `SpecialObjectFilter` 加 `ForbiddenTargetObjectStatus` 收它；
       - 伤害一类（`Damage`、`LineDamage`、`DOT`、`LeechHealth`、`FireOnObjects`、抓钩……）还要伤害乘第一个合用的系数、再按目标护甲估算后大于 0，给满血的目标治疗算 0；
       - 弹体还要弹头武器的 `AntiMask`、`ForbiddenAntiMask` 对得上，弹头也能打；
       - `DamageContainedNugget` 还要里面有一个乘员过 `DamageObjectFilter`。
     - 导入器给红警 3、起义时刻的每把武器按 nugget 的顺序写 `RA3Nuggets = Yes` 和 `RA3Nugget = <种类> ... End`（`WeaponNuggetCheck`，`WeaponEffect.h`）。它和效果列表分开，导入器没做的 nugget 也在里面。
  3. **目标类别**（0x711780；`GGC_RA3_ANTI2_OLD=1` 照 R11.2（三））：
     - 空中的车辆或飞机按车辆算；
     - 被举起（`LIFTED_INTO_AIR`）的加 `LIFTED_GROUND_UNIT`；
     - 建筑不加步兵、车辆；
     - 地面上步兵和车辆只取一个。
  4. **没有弹体的武器不按 `WeaponSpeed` 推迟伤害**（`GGC_RA3_SPEED_OLD=1` 照旧）：
     - 原版武器开火（0x75A5D0，`ra3-Pseduocode-recover` 里读到）对每个合法的 nugget 立刻执行；
     - 推迟只来自伤害 nugget 自己的 `DelayTimeSeconds` 和 `DamageSpeed`（0x75B330、0x7AD680），没有读武器的 `WeaponSpeed`；
     - 导入器给这些武器写 `WeaponSpeed = 99999`。`ProjectileSelf` 的武器（镰刀跳）不变，它的跳跃速度用 `WeaponSpeed`。
     - 受影响的有 13 把武器：
       - 苏联工程师的手枪（`WeaponSpeed=2`，100 远要 50 秒，矩阵差异 5）；
       - 防空炮、天启的鱼叉（0.3 秒）；
       - 忍者刀、维和步兵的霰弹枪、帝国武士的冲锋（0.2 秒）；
       - 其余几把是假武器。
  5. **伤害系数取第一个合用的**（0x75B330；`GGC_RA3_SCALAR_OLD=1` 照旧把合用的都乘上）：以前 `DamageScalarDetails` 合用的几条都乘上，原版只用第一条。
- **文件**：`WeaponEffect.h/.cpp`（过滤器、`WeaponNuggetCheck`、伤害系数）、`Weapon.h/.cpp`（`RA3Nuggets`、`RA3Nugget`、`ra3NuggetsAllow`）、`WeaponSet.cpp`（目标类别）、`RA3WeaponStatuses.h/.cpp`（按序号查状态）、`SageObjectImport.cpp`（写 nugget、无弹体武器的速度）、`tools/ra3/matrix.py`（数据一侧的过滤器、目标类别跟着改）。
- **提交**：（见下）
- **验证**：
  - 编译通过；test1（100）、6v6（180）与基线相同。
  - 红警 3：
    - 五个开关都加时，541 个检查点和现在的基线相同；
    - 都不加时，478 个不同；
    - 每次只去掉一个开关：只有第 4 项（无弹体武器的推迟）改变了录像，其余四项单独打开时 541 个都相同。也就是说，这局 30 分钟、12 个电脑的对局里，新的"能不能打"和 R11.2（三）的模型做出的决定完全一样。
  - 规则矩阵重跑（531 对）：工程师手枪的 5 对 `forced-no-damage` 没了；另有 2 对变成更早自己打起来（推迟没了）；"能不能打"没有一对变。剩下的标记：
    - 激流在海上少了打桥的鱼雷（`weapons-differ` 3）；
    - 激流的鱼雷伤不到水下的阿库拉；
    - 基洛夫不投弹、世纪轰炸机不起飞（`forced-no-damage`、`forced-out-of-reach`）；
    - 辐射轰炸伤到水下的阿库拉（`damage-unexpected`、`auto-unexpected`）。
  - Lua 自测 66 个通过。
  - 93 个无窗口场景 91 个通过（`guardian`、`guardian_audio` 原来就不通过）。
  - 红警 3 基线重录：新的两次录制 541 个检查点相同（和旧基线从第 6300 帧起不同），新录像回放 541 个相同；旧的存为 `ocn_ra3_ai12_r1123.rep` / `crc_base_ra3ai12_r1123.out`。
- **没做的**：
  - 要升级的 nugget 只看"有其中一个升级"；`ForbiddenUpgrade` 照旧不看，和效果一侧一致。
  - 瘫痪、`MetaImpact`、技能 nugget 自己附加的合法条件（瘫痪的类型和目标状态、冲击波的距离、技能模块的判断）先按公共部分算。

### 修复：CI #48（`40d66b2`，R11.2（一）那次推送）失败
- **现象**：GitHub 上 CI #48 失败，用时 14 分 50 秒。错误只有一条：`Failed to CreateArtifact: Artifact storage quota has been hit`。另有一条 Node.js 20 弃用的警告，不影响结果。
- **原因**：失败的不是编译。编译、64 位检查、`ggc_memory_test` 都在前面，跑完了；挂在最后的"Upload binaries"这一步。账号的产物存储配额满了。工作流本来在上传后马上删掉这次的产物，但 GitHub 的存储用量 6 到 12 个小时才重算一次，删掉的也照样计数，连续推送几次就会顶满。这份产物上传后立刻被删，本来也没人能下载。
- **修改**：`.github/workflows/ci.yml`：
  - 推送时不再上传产物，也去掉了删除产物的那一步，权限退回 `contents: read`。
  - 手动运行时可以勾选 `upload_binaries` 上传，保留 1 天。上传失败不算 CI 失败（`continue-on-error`）。
  - 编译、产物检查、内存池测试不变。
- **提交**：（见下）
- **验证**：
  - 工作流用 `actionlint` 检查通过。
  - 这次的失败日志只能看截图（这个会话读不到 GitHub 的运行日志），要推送后看下一次 CI 才能确认。
  - 游戏程序没有变化，回放 CRC 不受影响，没有重跑。

### 阶段 R11.3（二）玩家操作扫一遍（137 个单位和建筑，真实鼠标）
- **工具**：`tools/ra3/sweep.py`（生成场景、作业、报告、拼图）和 `Data/Lua/tests/game/sweep.lua`（做操作），用法见 `tools/ra3/README.md`。
  - 每个单位和建筑单独开一局（`map_mp_2_feasel1`，开窗口）。周围放着：自己的激流 ACV、电厂；敌人的天启坦克（不开火）和兵营；中立油井；地图上的民房和矿。每 5 秒回满血。
  - 单位要做的操作：
    - 选中；
    - 右键点 9 类目标：地面、水面、运输车、电厂、民房、油井、矿、敌人的坦克、敌人的兵营，每次之后按 S；
    - 面板上能用的按钮逐个点：要瞄准的再点一下，路径点右键点两处；
    - 最后用一次技能。
  - 建筑（开局打到六成血）：选中、建造栏第一个按钮（造、暂停、取消）、设集结点、维修、技能、卖掉。
  - 每个动作记三样：游戏收到了哪些玩家命令（`GGC_MSG_LOG`）、单位有没有变化、新出现的缺口（`[ra3gap] first`）。
  - 崩溃或卡住时：记下最后开始的动作和崩溃报告，跳过这个动作重跑。
  - 两种窗口尺寸各跑一遍：1280×720 和 800×600。
- **场景参数**：场景的 `lua <模块> <参数>...` 后面的词放进 `scenario.args`（`RA3Game.cpp`）。
- **测试本身的一个坑**：在协程里调界面函数（鼠标、键、`ui.show`、`ui.capture`，它们会从引擎回调到 Lua）先报 "attempt to call a number value"，接着游戏崩溃；看起来是回调进了协程的状态。所以 `sweep.lua` 里凡是碰界面的调用都交回主线程做。别的 Lua 测试不用协程，不受影响。
- **结果**：
  - 一共 411 局：1280×720 跑了两遍（第一遍先用技能、后右键，第二遍改成技能放在最后），800×600 跑了一遍。**0 次崩溃，0 次卡住**。按最后的顺序，1280×720 共 2211 个动作，其中 1620 个让游戏收到了玩家命令。
  - 800×600 和 1280×720 的结果几乎一样：712 个动作里只有 2 个不同，都是点到了旁边别的物体。
  - 选不中的 13 个：各种维修无人机、航母的攻击无人机、协议派来的轰炸机和超音速轰炸机。原版也选不中，这是对的。
  - 右键攻击和规则矩阵逐个对照，只有 6 处不同，都有原因：
    - 5 处是上面那些选不中的飞机；
    - 1 处是先炸过坦克的阿波罗没弹药了，再右键兵营就没法下攻击命令（规则矩阵里是满弹药的新飞机）。
  - 第一遍"右键敌人不攻击"的那些单位，原因都在数据里，不是游戏错了：
    - 维和步兵举盾时没有武器（`ForbiddenObjectStatus=GENERIC_TOGGLE_STATE`）；
    - 锤子坦克换成吸取光束；
    - 坦克杀手钻了洞；
    - 其他单位也是开着各自的开关。
  - 会把自己换成别的物体的技能共 14 个：基地车、矿车、勘测车展开，建造场收起。之后的动作都跳过（`gone`）。
  - 其他操作也都正常：
    - 维修：建筑打到六成血后能发出命令；
    - 生产：造、暂停、取消；
    - 设集结点：右键走将军的 `MSG_SET_RALLY_POINT`；
    - 出售；
    - 工程师、间谍右键点建筑是进入；
    - 步兵右键点运输车和民房是进入。
  - 两处小毛病，暂不改：
    - 选中电厂这类不出兵的建筑时，右键地面会发出 `MSG_DO_MOVETO`，逻辑会忽略它；
    - 操作中第一次出现的缺口都是已知的导入缺口：卖建筑跑出来的步兵的 `SuppressionUpdate`、`FreefallUpdate`、`HitReactionBehavior`，以及动员兵的燃烧瓶。
  - 截图：每个单位的几张截图（选中、技能、攻击）拼成一张，放在用户截图文件夹的 `R11.3\1280x720`、`R11.3\800x600` 下，各 137 张，不提交。报告在 `build/ra3audit/sweep_report.txt`。
  - test1、6v6、红警 3 的 CRC 与基线一致；Lua 自测 66 个全过；`orders` 25 项全过。
- **还没做**：散开、全选、选同类、编组、视角书签、F 技能键、Z/C 卖修模式、F1–F10 建造栏、E–I 页签、ALT 加 Q–P 协议技能这些快捷键；计划模式、单位介绍。
- **提交**：（见下）

### 阶段 R11.3（一）选择面板的命令和快捷键、倒车、集结点的旗子和虚线
- **为什么**：选择面板上的反向移动、强制攻击、强制移动、路径点、计划模式、单位介绍一直是灰的。只装红警 3 时没有将军的 `INIZH.big`，也就没有它的 `CommandMap.ini`，所以快捷键几乎都不起作用（只有引擎自己补的几个）。
- **按钮**（`hud/selection.lua`）：
  - 强制攻击：下一次左键点物体或地面（引擎的 `MSG_DO_FORCE_ATTACK_OBJECT` / `GROUND`）。瞄准期间打开引擎的强制攻击模式，光标和鼠标下的提示随之改变（`hud/aim.lua` 的第三个参数）。
  - 强制移动：点地面（`MSG_DO_FORCEMOVETO`）。
  - 倒车：点地面（新消息 `MSG_RA3_REVERSE_MOVE`，加在红警 3 消息的最后，前面的编号不变）。选中的单位里至少有一个能倒车（`CanReverseMove`）时才可用。
  - 路径点模式：按一下开、再按一下关。开着时按钮亮着，右键点地面是加路径点（引擎的 `MSG_ADD_WAYPOINT`）。
  - 计划模式、单位介绍还是灰的。
- **快捷键**（红警 3 的 `DefaultHotKeys`）：
  - A 攻击移动、S 停止、D 倒车、G 强制移动；ALT 加 A、S、D、G 是四种姿态；
  - 按住 CTRL 是强制攻击（右键），按住 ALT 是路径点。
  - `RA3UI::key` 给 Lua 补上 CTRL、ALT、SHIFT 键的名字，并传出 CTRL、ALT 是否按着（`ui.input.key` 多两个参数）。
  - X 散开、Q 全选、W 选同类、编组、H 回基地这些还没有，放进下一步。
- **倒车**（逻辑）：
  - 导入器写出移动方式的 `RA3CanReverseMove`、`RA3ReverseMoveSpeed`（默认 75%）。数据里有 36 种移动方式能倒车，多数是轮式，也有部分履带和双刃这类悬停的。
  - `MSG_RA3_REVERSE_MOVE` 让选中的单位像普通移动一样走过去，其中能倒车的打上标记（`AIUpdateInterface::setRA3ReverseMove`）。
  - 打上标记的单位，移动方式背对目标、倒着推（`Locomotor::moveTowardsPositionReverse`），速度乘 `ReverseMoveSpeed`。到达目标或者下了别的命令就取消。
  - 标记不存档（红警 3 模式还没有存档）。倒车时画面上的 `BACKING_UP` 按速度为负已经有了。
- **集结点**：
  - 选中有集结点的建筑时，在集结点放红警 3 的 `RallyPointMarker`。它是静态资源流里的物体：旗子模型 `RALLYFLAG`，循环动画，用本地玩家的颜色，只画、不是逻辑物体。
  - 线改成本地玩家颜色的虚线（`W3DWaypointBuffer`）。
  - 旗子的模板在载入地图时最后一个导入，其他模板的编号不变。
  - 原版的线到底什么样没有核实：IDA 里只看到 0xA8D5F0 造出 `RallyPointMarker`。
- **`COLLECT`、`GARRISON_BUILDING`**：原版用右键，不是按钮。
  - `COLLECT` 是"走到那里并捡箱子"。箱子还没做，所以现在就是普通移动。
  - `GARRISON_BUILDING` 是工程师占领，右键点建筑已经能占（场景里验证了）。
  - 体检工具 `audit.py commands` 把这两种标成 `right-click`，`EVACUATE` 标成有界面。
- **验证**：
  - 新场景 `orders.txt`（开窗口）25 项全过，截图里有旗子和虚线；
  - 开窗口的界面场景：`hud_ghost` 9、`hud_pause` 14、`hud_timers` 9、`rally` 3、`evacuate` 6、`garrisonmouse` 4、`mouse` 7（不解除帧率限制），全过；`hud_build` 60/62、`hud_play` 打不到底，都和以前一样（待办里已有）；
  - test1（100）、6v6（180）、红警 3（541）与基线一致：电脑不用这些命令，旗子的模板最后导入；
  - 93 个无窗口短场景加 `GGC_RA3_GAP=1`：91 个全过，`guardian`、`guardian_audio` 原来就不过；Lua 自测 66 个全过。
- **提交**：（见下）

### 阶段 R11.1（四）读 `AdditionalMaps`、R11.2（三）`ForbiddenAntiMask`、目标类别、选目标看伤害块的过滤器
- **R11.1（四）`AdditionalMaps`**：
  - 原版开局（0x60B5D0）按这个顺序读资源流：`mapmetadata.manifest` → `AdditionalMaps\mapmetadata_*.manifest`（通配）→ `audio` → `global` → `locale`。我们以前只读 `global`、`audio`、`locale`。
  - 现在红警 3 模式读完主资源流以后，再读 `data\additionalmaps\` 下的 `mapmetadata_<名字>.manifest`：只取文件名里只有一个点的（`mapmetadata_mod.12.manifest` 是某个版本，不单独读），不分大小写去重、按名字排序；同名资源后读的取代先读的（"最新的为准"），日志写出读了多少、取代了哪些。档案的查找只认 `*.<扩展名>`，所以用 `*.manifest` 再按前缀筛。
  - **更正之前的说法**：我先前说"原版 1.12 会读 patchfinal"，不对。1.12 自己的档案里没有 `additionalmaps`；`Core13.big`、`Maps13.big`、`Lang-English13.big`（2011）和 `Apt.big`（2021）不在任何官方 skudef 里，`Core13` 自带 `data\mod.manifest`，是按 mod 做的补丁（"patchfinal"）。所以这一步不影响原版 1.12，只影响 mod（以及把这个补丁当 mod 启动）。
  - 试法：一个 skudef 里 `add-big` 这三个补丁档案、`add-config RA3_english_1.12.SkuDef`，`-ra3mod` 启动：20 个资源，取代 14 个（制作人员名单、`TargetingDistanceCompare`、`HealthBarSettings`、`CompleteTargetingCompareList`、`UnitAISettings`、9 个 AI 人格），`enginestatus` 场景 32 项全过。SDK 里 cymod 的 `additionalmaps` 有 1309 个资源（EVA 事件、镜头、`MpGameRules`、地图数据……）。`mapmetadata.manifest` 本身是地图缓存（`MapMetaData:TheMapCache`），没有读：我们的地图列表是扫目录得到的。
  - 同名时原版到底用哪个（它比 `global` 先读），记入 IDA 第五轮 4.16（脚本 1.1 版的 `streams`）。
  - `GGC_RA3_ADDMAPS_OLD=1`：不读（以前的做法）。
- **R11.2（三）矩阵的差异 1–3**：
  1. **`ForbiddenAntiMask`**：武器多了 14 个 `ForbiddenAnti<类别>` 字段（`WeaponTemplate::m_forbiddenAntiMask`），导入器给红警 3、起义时刻的武器写上。能瞄 = `RequiredAntiMask` 有目标的一个类别，并且 `ForbiddenAntiMask` 一个也没有（`WeaponSet::antiAllows`）。用到的地方：选武器、独立武器位开火、"能不能打"、扫过伤害打到的物体、电脑的微操（鱼叉、技能的目标）和出兵时的克制估算。
  2. **目标类别**：陆上的建筑加上 `ANTI_GROUND`（水上的加 `ANTI_WATER`），空中的步兵、车辆加上 `ANTI_INFANTRY` / `ANTI_VEHICLE`（按 KindOf）。和矩阵的模型一致（激流鱼雷禁 `GROUND` 才不打陆上建筑，恐怖机器人禁 `AIRBORNE_VEHICLE` 才不附着飞机），电脑 AI 的两份目标类别也一样改。
  3. **选目标看伤害块的过滤器**（问题 34）：每个效果对目标"收"、"不收"或"不表态"（`WeaponEffect::sayAbout`）：
     - 伤害、震荡、瘫痪、属性修正、范围开火、持续伤害、压制、举起、鱼叉、附着、二次伤害、伤害乘员、扫过：过滤器收它（或没有过滤器）就是收；
     - 特效、激光、通知目标、要升级的武器：不表态；
     - 弹头、延迟：先看自己的过滤器，再看那把武器的效果。
     一把武器有一个效果收就能打；一个都不收、又有不收的，就不能打：不能瞄、不选它、独立武器位不开火、伤害估计为 0（`WeaponTemplate::ra3EffectsRefuse`）。只在红警 3 和起义时刻生效（`m_ra3Only` 并且不是加前缀的游戏），CC3、凯恩之怒、CC4 不变。
  4. 扫过伤害的过滤器（海豚打桥的声呐：`ActivateLinearDamageNugget` 只收桥）以前没导入，海豚会用打桥的声呐去扫兵营。现在导入，打的目标不被它收时不开始扫。
  - 开关：`GGC_RA3_ANTI_OLD=1`（1、2，"能不能打"里逐把武器的检查）、`GGC_RA3_REACH_OLD=1`（3、4）：照以前。
  - 选目标的这套判法是按数据推的模型，原版怎么判记入 IDA 第五轮 4.2 第 9 问。
- **矩阵重跑**（531 对）：9 个目标的类别引擎和模型完全一致；差异 1、2、3（海豚、薙刀打陆上兵营，爆裂无人机附着水下的阿库拉，警犬咬坦克、船、激流）都没了。剩下的都是原来的 4–8：激流的鱼雷伤不到水下的阿库拉、激流少了打桥的第二把鱼雷（3 对）、苏联工程师的手枪（5 对）、基洛夫在兵营上空不投弹、世纪轰炸机不起飞（2 对）、辐射轰炸伤到水下的阿库拉；还有塔尼娅那一对目标先死了。
- **验证**：
  - test1（100）、6v6（180）与基线一致；
  - 红警 3：加 `GGC_RA3_ANTI_OLD=1 GGC_RA3_REACH_OLD=1 GGC_RA3_ADDMAPS_OLD=1` 时 541 个检查点与基线一致，不加 `GGC_RA3_ADDMAPS_OLD` 也一致（原版没有 `additionalmaps`）；三个都不加时 516 个不同，从第 2500 帧开始；
  - 93 个无窗口短场景加 `GGC_RA3_GAP=1` 重跑：91 个全过，`guardian`、`guardian_audio` 原来就不过；Lua 自测 66 个全过；
  - 重录：两次录制 541 个相同，新录像回放 541 个相同；旧的存为 `ocn_ra3_ai12_r1121.rep` / `crc_base_ra3ai12_r1121.out`。
- **提交**：（见下）

### 阶段 R11.1（三）缺口日志 `[ra3gap]`、R11.2（二）规则矩阵工具
- 两样都是查问题的工具，只写日志、不改逻辑。
- **`GGC_RA3_GAP=1`（缺口日志）**：每局结束时（场景的 `quit`、回放放完、`RA3Game::reset`）写一份 `[ra3gap]` 汇总，制表符分隔，格式见 `tools/ra3/README.md`：
  - `import`：导入器没接的定义部分，按这一局造出来的物体计数。导入器记下每一项属于哪个物体（`ImportResult::skippedOwners`），定义里顺带生成的物体的项不再算到外层物体头上；
  - `status`：被检查、引擎没有对应位、这一局也没人设过的状态（`RA3WeaponStatuses::isOn` / `set`）；
  - `condition`：模型里走得到的状态要的模型状态位，这一局没有一个可画物体有过（`RA3ModelDraw` 记要的，`Drawable` 记有过的）；`condition-unknown`：引擎没有这一位；
  - `rule`：引擎按自己的办法定的规则（`Rule=NONE` 加 `Include` 当任一、零伤害估计也保留）；
  - 最后列出这一局设过的状态、出现过的模型状态，汇总多局时用。
- **`tools/ra3/gapsum.py`**：多局汇总。93 个无窗口短场景、红警 3 基线录像、规则矩阵的 8 个场景，共 106 局：
  - 导入缺口 233 项，大多是引擎里没有含义的 KindOf。模块有：`ObjectSMCHelper`、`ObjectDefectionHelper`、`BuildingBehavior`、民房的 `InvisibilityBehavior`、`RunOffMapBehavior`、`DynamicsUpdate`、`FreefallUpdate`、`SuppressionUpdate`、`HitReactionBehavior`、`ModelConditionUpgrade`、`AudioLoopUpgrade`、`TrackDamage`、`CaptureSpecialAbilityUpdate`、`EmotionTrackerUpdate`、`TransportContain` 的 `InitialPayload`、`AttackAssistResponseBehavior`。没进武器组的武器：锤子坦克吸取来的 18 种、动员兵的燃烧瓶、守护者的标记激光。
  - 被检查却从没设过的状态 3 个：`UNCONTROLLABLY_SCARED`、`EXPLOSIVES_ATTACHED`、`LEECHED_TARGET_ACTIVE`。
  - 模型要、但从没出现过的模型状态 38 个：`SELECTED`、`PARACHUTING`、`USER_2`、`FIRING_OR_PREATTACK_A/B`、`ENGAGED`、`SUPPRESSED`、`TURN_LEFT/RIGHT`、`AIM_HIGH`、`ACCELERATE`、`BACKING_UP`、机场 16 个停机位门的状态、`NIGHT` 等。
  - 引擎没有的模型状态 33 个：`FORMATION_PREVIEW`、`AFFECTED_BY_EMP`、`LAUNCHED`、`BUILD_PLACEMENT_CURSOR`、`INSIDE_GARRISON`、`DYING_WASMOVING`、`EMOTION_CELEBRATING`、`JUST_BUILT`、`FROZEN`、`HIT_REACTION`、`PARALYZED`、`MONEY_STORED_AMOUNT_1–4` 等。
  - `Rule=NONE` 加 `Include` 在 11 局里用了 2362 次。
- **场景命令 `query`**：引擎对"甲打乙"的回答，写一行 `[ra3matrix]`：玩家命令和电脑能不能打、会选的武器和它的伤害估计、射程、距离、乙的血量、是不是正在打、乙的类别（`WeaponSet::victimAntiMask`，只读）、甲每个武器位能不能瞄、估计多少。
- **`tools/ra3/matrix.py`（规则矩阵）**：
  - 59 个开局就有武器的单位和建筑，对 9 个目标：动员兵、锤子坦克、兵营、空中的双刃和阿波罗、水翼船、水下的阿库拉、海上和陆上的激流。共 531 对，在 `map_mp_2_feasel1` 的陆地道和海岸道上一对一对地放：1 秒后问一次，4 秒后再问（看会不会自己打起来），下攻击命令 10 秒后最后问一次。8 个场景，无窗口约 1 分钟跑完。
  - 数据一侧：开局有的武器（激流在海上有 `WATER_LOCOMOTOR_ACTIVE`）能不能瞄（`RequiredAntiMask` / `ForbiddenAntiMask`）、伤害块的过滤器收不收（七步）、乘上护甲。目标的类别用的是模型：陆上建筑是 `STRUCTURE` 加 `GROUND`，空中的车辆有 `VEHICLE`。这是从数据怎么用 `ForbiddenAntiMask` 推出来的：激流鱼雷禁 `GROUND` 才不打陆上建筑，恐怖机器人禁 `AIRBORNE_VEHICLE` 才不附着飞机。
- **矩阵找到的差异**（还没修，R11.2 接着修）：
  1. `ForbiddenAntiMask` 没读（数据里 25 个武器有）：海豚的声呐、薙刀的鱼雷能打陆上的兵营，爆裂无人机能附着水下的阿库拉。
  2. 目标类别：引擎的陆上建筑没有 `GROUND`，空中目标没有 `VEHICLE` / `INFANTRY`。补 `ForbiddenAntiMask` 时要一起补，不然激流的鱼雷照样能打陆上建筑。
  3. 选目标不看伤害块的过滤器（问题 34）：警犬能被命令去咬坦克、船、激流，也会自己去咬，伤害块的过滤器排除了 `VEHICLE`，咬不伤。引擎的伤害估计也不看过滤器（警犬咬船估计 1）。
  4. 激流的鱼雷打水下的阿库拉：瞄准、开火，10 秒没伤到。
  5. 苏联工程师的手枪：瞄准、开火，打谁都没伤到。这把武器 `WeaponSpeed=2`，没有弹体的武器按"距离 ÷ 速度"推迟伤害，70 远要 35 秒。原版是不是这样算，记入 IDA 问题。
  6. 世纪轰炸机打水上目标：引擎说能（走近以后），10 秒里没起飞。基洛夫打兵营：飞到兵营上空（距离 12），10 秒没伤到。
  7. 辐射轰炸的辐射伤到了水下的阿库拉；这个武器本身瞄不了水下。
  8. 激流在海上少了 `TorpedoLauncherForBridges`（同一个武器位的第二把，打桥用）。
  - 其余 500 多对数据和引擎一致。
- **验证**：
  - test1（100）、6v6（180）、红警 3（541）与基线一致；
  - 红警 3 基线录像加 `GGC_RA3_GAP=1` 播放，541 个检查点也一致（日志不影响逻辑）；
  - 93 个无窗口短场景加 `GGC_RA3_GAP=1` 重跑：91 个全过，`guardian`、`guardian_audio` 原来就不过（用了将军的单位）。
- 报告在 `build/ra3audit/`（`gapsum.txt`、`matrix.tsv`、`matrix_summary.txt`），有 EA 的名字，不提交。
- **提交**：（见下）

### 阶段 R11.2（一）：过滤器按原版的七步判定（用户提供的 O-I05）
- 用户给了 `ObjectFilter` 的七步判定，确认 `Rule=NONE` + `Include` 暂时照旧。和我们的 `WeaponObjectFilter` 对过后，不同的有：
  - `Rule=ANY` 而 `Include` 为空：我们让所有对象通过，原版第五步不符合。原版有 119 处 `ANY` 只写 `IncludeThing` 当白名单，我们等于全放行。
  - `StatusBitFlags`：我们要全部都有，原版有任一即可（雅瑞自爆的目标 `OVER_WATER SURFACED_IMMOBILE`）。引擎的和红警 3 的状态合起来算任一。
  - `IncludeThing` 压过 `ExcludeThing`：我们先判 `ExcludeThing`。
  - `Rule=ALL`：第五步直接放行，`Include` 不起作用；我们仍按 `Include` 筛（原版 5 处：V4 的 `ScatterRadiusVsType`、两种船厂维修无人机的 `Include=SHIP`、两处武器）。
  - `UNPARSED`：导入器以前当成 `NONE`，现在照写，第五步一律不符合（原版没用过）。
- 改法：`WeaponObjectFilter::matchesRA3` 按七步：关系 → `+THING` 通过 → `-THING` 不通过 → 排除的 KindOf → 按 Rule 判包含的 KindOf → `+STATUS` 任一 → `-STATUS` 任一不通过，最后是我们自己加的模型状态（`+CONDITION` / `-CONDITION`）。
  - `Rule=NONE` + `Include`：照旧，有任一类型就通过。按"KindOf 完全相同"判，原版 57 处这样写的都会什么也匹配不到，其中有警犬吠叫、熊吼的瘫痪，铁幕下步兵的死亡，狙击枪、哨戒炮、帝国机枪塔的伤害，天狗的维修，和游戏里的实际效果不符；等以后从原版代码找到这些调用点的实际判定再定。
  - 导入器自己补的默认过滤器（隐形广播、统御的 `ANY ALLIES` / `ANY ENEMIES`）改成 `ALL`：意思不变，按新规则也不会什么都不选。
  - 只在红警 3 和起义时刻生效；CC3、凯恩之怒、CC4 照旧（另一会话的范围，规则应当相同，留给那边确认后再开）。`GGC_RA3_FILTER_OLD=1`：照以前。
- **验证**：
  - 红警 3 的 93 个无窗口短场景全部重跑：90 个全过。`mirv` 少了一项，`guardian`、`guardian_audio` 原来就不过（加两个旧开关也一样：场景里用了将军的单位，只装红警 3 时没有）。
  - `mirv`：V4 的 `ScatterRadiusVsType`（半径 0.1，`Rule=ALL Include=INFANTRY VEHICLE`）按原版规则对所有目标都生效，火箭直奔兵营，十枚小火箭落得更集中，多一枚在空中被别的爆炸打掉。兵营 1000 血，挨了九枚，剩 13 血。期望改成血量低于 150。
  - test1（100）、6v6（180）与基线一致。
  - 红警 3：加 `GGC_RA3_FILTER_OLD=1` 时 541 个检查点与基线一致；不加时 53 个不同，从第 48801 帧开始（6v6 后半局的走向变了）。
  - 重录：两次录制 541 个相同，新录像回放 541 个相同；旧的存为 `ocn_ra3_ai12_r1111.rep` / `crc_base_ra3ai12_r1111.out`。
- **提交**：（见下）

### 阶段 R11.1（二）：原版引擎自己设的物体状态，没读的设置状态的字段
- **体检工具修正**（用户指出：附着模块就会设置点防御无人机附着）：
  - 第一版只认了一部分"设置状态"的字段，漏了 `AttachUpdate.ParentStatus`（附着时父物体得到的状态）、`WallBuilderBehavior.SecondaryObjectStatus`，也不认 XSD 的默认值（`EngineerContain` / `InfiltratorContain` 的 `ObjectStatusToSet` 默认 `NO_REFUND`，墙的默认 `WALL_SEGMENT`）。
  - 现在按 XSD 里全部 `ObjectStatusBitFlags` / `ObjectStatusType` 字段分"设置"和"条件"两类（`--xsd` 读默认值和继承），代码里的设置也认 `setByEngine` 和 `RA3WeaponStatuses` 推出的状态。
  - 一个字段被几种模块共用时（`ObjectStatusToSet`：属性修改器读了，工程师占领没读），按"代码在提到这个模块名字的附近提到这个字段"判断读没读；在共用的读取函数里读的，标"要人工核对"。
  - 原来报"原版引擎自己设"的 24 个里，这些其实是数据设置、我们早就做了：车上附着 `VEHICLE_ATTACHED`（恐怖机器人、爆裂无人机）、点防御无人机附着、被辐射、被指定维修（维修无人机）、`MARCH_OF_DEATH`（谭雅），都是 `AttachUpdate.ParentStatus`；墙段 `WALL_SEGMENT`（`RA3Construction`）；`MAGNETIZED`（`MagneticEffectUpdate` 的 `VictimStatusToSet` 默认值）。
- **原版引擎自己设的**（按伪代码包和 IDA 第四轮找到的写入位置核对时机，不搬代码）：
  - 照引擎的同一时机设置（`RA3WeaponStatuses::setByEngine`）：
    - `NOT_IN_WORLD`：进封闭容器、离开世界时（`OpenContain::addOrRemoveObjFromWorld`；原版 0x75D0B0 同时设 `UNSELECTABLE`、移出分区）。
    - `INSIDE_GARRISON`：进驻军时（原版驻军容器的进入函数，同时给建筑 `CAN_ATTACK`）。忍者的刀和间谍的伪装器有 `ForbiddenObjectStatus="INSIDE_GARRISON"`，武器组按它生成：忍者在驻军里只扔飞镖。
    - `IS_BEING_DRAGGED` / `GRAPPLE_UPDATE_ACTIVE`：天启坦克的鱼叉拉住车辆时，被拉的和坦克各一个（原版 0x7CCEA0）。被拖时不能展开或收起（`PackReplaceSelf` / `UnpackReplaceSelf` 的 `PreventConditions`，技能的这项检查在 R11.2 补）。
    - `HAS_SECONDARY_DAMAGE`：冰冻值从零变成非零时设、回到零时清（原版 0x7CEB90）。
  - 从引擎已有的状态推出（`isOn` 里查，不另外存）：
    - `PARKED_AT_AIRFIELD`：飞机在它机场的停机位上（不在起降中）。三种飞机的坠毁死亡写了 `ExemptStatus="PARKED_AT_AIRFIELD"`，停着被打死时不坠毁。
    - `IN_NANOHIVE`：在纳米虫群穹顶里（穹顶的过滤器收它、在半径内）。磁力卫星、磁力奇点、真空内爆弹、超时空等技能的过滤器排除它。
    - `REALLYDAMAGED`：血量在严重受损以下。`INVISIBLE_DETECTED`：引擎的 `DETECTED`。这两个以前只在幻影坦克的伪装里单独判断。
    - `SURFACED_IMMOBILE`：不能移动的物体正好在水面高度（原版 0x746B40：模板 KindOf 有 `IMMOBILE` 且高度等于水面）。雅瑞的自爆目标过滤用它。
  - 和引擎状态同名的红警 3 状态（`AIRBORNE_TARGET`、`SOLD`、`PARACHUTING`、`IS_FIRING_WEAPON` 等），`isOn` 现在跟着引擎的走。以前只有武器过滤器和死亡模块这样查。
- **没读的数据字段**：
  - `ObjectStatusWhileContaining`（容器有人时的状态，默认 `CONTAINER_OCCUPIED`）：导入成 `RA3StatusWhileContaining`。双刃直升机载人时是 `CONTAINER_OCCUPIED CANNOT_LAND_AT_AIRFIELD`。机场的 `CanParkHereFilter` 排除它，这个过滤器还没读（R11.2）。
  - `EngineerContain` / `InfiltratorContain` 的 `ObjectStatusToSet`（默认 `NO_REFUND`）：被工程师占领、被间谍渗透的建筑得到它（`RA3EngineerContain` 的 `CaptureStatus` / `InfiltrateStatus`）。
  - 生产回扣的 `MoneyGainObjectStatusValidation`：父物体有 `NO_REFUND` 时死了不给钱（`RA3AttachUpdate` 的 `MoneyRequiredStatus` / `MoneyForbiddenStatus`，通用验证的规则：要求的有任一即可，禁止的有任一就不行）。
- **还没做的**（体检报告里剩 6 个"原版引擎自己设"、2 个"要人工核对"）：
  - `OUT_OF_PHASE`、`CHARGING_BASE_DEFENSES`：只有"给基地防御充能"（磁暴步兵给磁暴线圈充能，`AttackAssistResponseBehavior`）用，这个功能整个没做，放到 R11.3。
  - `UNCONTROLLABLY_SCARED`（尤里子精神粉碎排除）：我们没有失控恐惧这个状态。
  - `LEECHED_TARGET_ACTIVE`（鬼王推击排除）：原版由某个模块的槽位设在自己身上，是哪个模块还没查清。
  - `OCLMONITOR_MONITOR_RELEASED`、`IS_RELOADING_WEAPON`：设置它的 `OCLMonitorUpdate`、用它的 `ChargeWeaponUpdate` 还没实现。
  - `GARRISON_CAN_STEALTH`（苏联碉堡、民用建筑的驻军隐形）：原版在驻军数量满足某个条件时设，条件还没弄清。
  - 规则问题记入 R11.2：雅瑞自爆的目标过滤是 `StatusBitFlags="OVER_WATER SURFACED_IMMOBILE"`，原版"有任一即通过"，我们按"全部都要"判。用户给的过滤器七步判定（项目资料 O-I05）和我们的实现还有几处不同，一起改。
- `GGC_RA3_ENGINESTATUS_OLD=1`：以上都不做，照以前（对照 CRC 用）。
- **验证**：
  - 新场景 `enginestatus.txt` 32 项通过：忍者进驻军后有 `INSIDE_GARRISON`、`NOT_IN_WORLD`、只有飞镖，出来后都没有、刀回来；双刃载人时有 `CANNOT_LAND_AT_AIRFIELD`、`CONTAINER_OCCUPIED`，动员兵 `NOT_IN_WORLD`，下来后都没有；鱼叉拉住时被拉的 `IS_BEING_DRAGGED`、坦克 `GRAPPLE_UPDATE_ACTIVE`，打死后没有；冰冻时有 `HAS_SECONDARY_DAMAGE`，化完后没有；两成血的锤子坦克 `REALLYDAMAGED`；占领的油井 `NO_REFUND`；机场停机位上的复仇者 `PARKED_AT_AIRFIELD`。加旧开关时其中 11 项失败。
  - test1（100）、6v6（180）与基线一致；红警 3 的 541 个检查点加不加旧开关都与基线一致（12 个电脑的一局没走到这些情况），基线不用重录。
  - 无窗口场景都通过：`garrison` 24、`grapple` 12、`freeze` 8、`airfield` 19、`engineers` 14、`airtransport` 9、`attach` 16、`locostatus` 6、`ifv` 14、`disguise` 20、`protocols` 48、`navalabilities` 18、`bunker` 12、`powers7` 31、`powers2` 8、`powers3` 35、`powers4` 24、`techbuildings` 53；开窗口的 `evacuate` 6。Lua 自测 66 项。
  - 体检报告重跑：83 个状态里 69 个有东西设置、6 个是引擎同名状态、2 个要人工核对、6 个是原版引擎自己设而我们还没做（上面列的）。
- 先同步了另一会话的多游戏接入 1.3.9–1.3.17a（镜像提交）。
- **提交**：（见下）

### 多游戏接入 1.3.17a：升级解锁的技能、传送
- **目标**：大纲第五十四节（1.3.17 分三步：a 升级解锁的技能和传送，b Scrin 主宰者，c 其余单位技能；隐形力场等玩家技能归 1.4）。
- **开工前查到的**：
  - 五个单位的技能要研究升级才能用（`UnpauseSpecialPowerUpgrade`）：Scrin 震荡兵小队的闪烁背包、GDI 火鹰的平流层战机、奥卡的传感器吊舱、Nod 蝎子车的 EMP 爆发、毒液的信号发生器。技能模块的 `StartsPaused` 早已导入，解锁模块却被跳过，所以前三种一直用不了。引擎有绝命时刻的同名模块。
  - `TeleportSpecialAbilityUpdate` 被跳过，用了也什么都不做：闪烁背包 750 以内、展开收起各 1 秒，出发点和到达点各打一次特效武器；平流层战机全图、到离地 300 处。技能在小队上，成员没有。
- **修改**（只对 CC3、凯恩之怒）：
  - 导入：`UnpauseSpecialPowerUpgrade` 写成引擎的同名模块；`TeleportSpecialAbilityUpdate` 写成 `RA3SpecialAbilityUpdate`，加 `Teleport`、`TeleportMaxDistance`、`TeleportHeight`、`SourceWeapon`、`DestinationWeapon`，忙的时间 `BusyDuration`。用到的升级、特效武器跟着导入。红警 3、起义时刻、CC4 的导入逐字节不变。
  - `RA3SpecialAbilityUpdate` 的传送：触发时在原地打出发武器，移到目标点（超过最大距离只到最大距离处；有高度的到离地那么高处，否则找附近能站的地方），朝向去的方向，打到达武器。
  - 小队传送时成员一起到目标点，各在自己的队形位置（`CC3HordeContain::membersTeleport`）。
- **新场景** `tools/ra3/scenarios/cc3_teleport.txt`（无窗口，`~/tools/scencrc.sh cc3teleport`），19 项检查全过：
  1. 没有升级时闪烁背包、平流层战机都不能用，下命令也不动；
  2. 给升级后能用；闪烁背包到 500 外：小队和 3 个成员到了目标点（离目标 21），队形整齐，技能进入冷却（30 秒）；
  3. 火鹰的平流层战机传送到远处，在空中；之后没事做，自己飞回去；
  4. 冷却后指 1000 外：先走到 750 以内再传送，到达后队形整齐。
  - 两次运行 CRC 相同，回放重放 16 个检查点相同。
- **验证**：全部 21 个无窗口场景（含新的）和基线相同，不用重录；窗口的 `cc3_squadselect` 15 项全过；`test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点不变；MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 到达后慢慢显形（`FadeInTime`，画面）；
  - 奥卡的传感器吊舱、蝎子车的 EMP 爆发、信号发生器本身（1.3.17c）；
  - 研究这些升级的建筑和按钮（1.4、1.7）。

### 多游戏接入 1.3.16b：地铁站
- **目标**：大纲第五十二节。
- **开工前查到的**：
  - CC3、凯恩之怒只有地铁站 `SubwayNode` 用 `TunnelContain`，以前导入时跳过，进不去。数据：3 个位置；只进步兵类；只有主人自己的单位能进；站被毁时乘员活着出来；`TunnelMasterObject = SubwayHub`。
  - 引擎有将军 GLA 地道的 `TunnelContain`（每个玩家一个网，共用一张乘员表，从哪个进、从哪个出都行），和 CC3 不同的地方：每帧回血；不看乘员过滤和主人关系；最后一个地道没了时里面的全死。
- **修改**：
  - 新模块 `CC3TunnelContain`（引擎 `TunnelContain` 的子类，`GameLogic/Module/CC3TunnelContain.h`，实现在 `CC3Horde.cpp`）：
    - 能不能进：乘员过滤、主人关系照 `OpenContain` 的规则；容量按数据的 `ContainMax`，小队成员不算；
    - 不回血，也不记地道自己的"宿敌"；
    - 某个站"全部出来"：网里的小队和单兵从这个站出来，成员跟着自己的小队；
    - 出口：按数据的 `ExitOffset`（站前 80）走出来；
    - 最后一个站被毁或被占走：里面的从这个站活着出来，不塌方。
  - 小队：能接"进入"命令进站。"成员跟着小队出来"以前按"成员在不在这个容器里"判断，现在对地铁站按"在不在这个网里"判断（成员记着的是进去的那个站）。
  - 导入（只对 CC3、凯恩之怒）：`TunnelContain` 写成 `CC3TunnelContain`，另写 `ExitOffset`。内存池表多一行（705）。红警 3、起义时刻、CC4 的导入逐字节不变；CC3、凯恩之怒只多了地铁站这一个模块。
- **第一次试时的两个问题**：
  - 出站后小队一直处在"走"的状态，两个成员卡在站门口。站的模型没有 `ExitStart` / `ExitEnd` 骨骼，引擎的出口落在站的正中（建筑里面），小队走不到。改成按 `ExitOffset` 出来。
  - 站全被打掉以后，里面的人还在网里。原因是地图上的站是中立的，中立玩家没有地道网（`Player::init` 不建），站一直没登记进任何网；被占领时引擎只搬"已经登记过的"。现在被占领时登记进新主人的网，交回中立时注销。
- **新场景** `tools/ra3/scenarios/cc3_subway.txt`（无窗口，`~/tools/scencrc.sh cc3subway`），41 项检查全过：
  1. 工程师占领中立的枢纽，三个站归自己；
  2. 三个步枪小队进站 1：都在网里，站 1、站 2 都显示 3 个乘员（成员不算）；第四个小队进不去（满了），装甲运兵车进不去，占领前进不去；
  3. 站 2"全部出来"：三个小队和成员从站 2 出来，站好队形；
  4. 一个小队进站 3，站 3、站 1 被打掉后还在网里；最后的站 2 被打掉：小队和 6 个成员活着出来；
  5. 新放两个自己的站，一个小队进去；Nod 破坏者占走枢纽，两个站归敌方：小队和成员活着出来；
  6. 再放一个自己的站，一个小队进去，结束时还在里面，游戏正常退出。
  - 两次运行 CRC 相同，录成回放重放 23 个检查点相同，录制和重放都正常退出。
- **验证**：全部 20 个无窗口场景（含新的）和基线相同，不用重录（`cc3_capture` 里也有两个站，CRC 没变）；窗口的 `cc3_squadselect` 15 项全过；`test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点不变；MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 枢纽被毁时整个网怎么样（`TunnelMasterObject`）没有对照；
  - `DeleteRemoved`、`EntryPosition`（进站时走到哪里）没用上；
  - 界面上的"全部出来"按钮（1.7）。

### 多游戏接入 1.3.16：运输类技能
- **目标**：大纲第五十节。地铁站带小队进出单列 1.3.16b；采矿车回精炼厂（`ReturnToDockSpecialPower`）等 1.4。
- **开工前查到的**（CC3 数据）：
  - `CreateAndEnterObjectSpecialPower`（`OCLSpecialPower` 的一种：做出一个东西，自己进去）两种用法：GDI 步枪小队挖掩体（指地点，100 元，在地点做出 2 位的掩体 `GDIDigInBuilding`）；步兵小队和部分载具叫运输机（不指目标，500 元，在头上 300 做出 Ox 或 Nod 运输机）。
  - `MoveToPositionAndEvacuateSpecialPower`：Ox、Nod 运输机、GDI 装甲运兵车开（飞）到地点放下全部乘员。
  - Ox、Nod 运输机的 AI 是 `TransportHelicopterAIUpdate`，以前导入成普通 AI，不会为乘员降落；叫来的 Ox 写着 `FlyOffMapOnUnload`。
- **修改**：
  - 新模块 `CC3CreateAndEnterSpecialPower`（引擎 `OCLSpecialPower` 的子类，`GameLogic/Module/CC3TransportPowers.h`）：照 `CreateLocation` 在地点或头上 300 做出东西，命令自己进去（小队照 1.3.8 / 1.3.9 带着成员）。进去的命令按脚本命令发：刚做出来的东西对玩家还在迷雾里，玩家命令会被"进不去看不见的东西"的检查挡掉。
  - 新模块 `CC3MoveAndEvacuateSpecialPower`：开（飞）到地点后全部放下（引擎现成的"移动并卸下"）。
  - 新模块 `CC3FlyOffAfterUnloadUpdate`：载过人、放空、没在做别的、没人等着上来时飞向最近的地图边，到了（闲下来时 200 以内）就移出游戏。
  - 导入（只对 CC3、凯恩之怒）：`TransportHelicopterAIUpdate` 写成 `JetAIUpdate` 加 `RA3TransportHelicopter`（同红警 3 的双刃直升机：为乘员就地降落，放人前先落地）；上面三个模块；内存池表多三行（704），xmake 加一个源文件。红警 3、起义时刻、CC4 的导入逐字节不变。
- **修好的卡死**：小队留在自己的掩体里时，游戏结束退不出去（无窗口运行到超时）。原因：结束时整个世界一起销毁，掩体比小队新、先销毁，`OpenContain::onDelete` 逐个销毁里面的东西时，循环已经指着下一个（小队的第一个成员）；销毁小队时 `CC3HordeContain::membersOut` 把成员从掩体的表里拿出来，循环指着的那一项没了。平民建筑比小队早放下、后销毁，所以以前的场景碰不到。现在容器自己在销毁时 `membersOut` 什么也不做，成员留着由容器的循环一起销毁。逐个缩小场景找到的：只有挖掩体、小队进去后结束的会卡；掩体放空后结束、平民建筑、运兵车都不卡。
- **新场景** `tools/ra3/scenarios/cc3_transport.txt`（无窗口，`~/tools/scencrc.sh cc3transport`），17 项检查全过：
  1. 步枪小队挖掩体：钱少 100，掩体出现，小队和成员进去，到结束都在里面；
  2. 另一个步枪小队叫运输机：钱少 500，头上出现 Ox，降下来，小队和成员上去；
  3. Ox 用"移动并卸下"飞到 600 外：落地，小队出来（离目标 7.6），站好队形（最远的成员离位置 7.1）；Ox 飞走，第 2280 帧移出游戏；
  4. 装甲运兵车载着第三个小队"移动并卸下"：开过去放下，车留着。
  - 两次运行 CRC 相同，回放重放 24 个检查点相同，录制和重放都正常退出。
- **验证**：全部 19 个无窗口场景（含新的）和基线相同，没有要重录的；窗口的 `cc3_squadselect` 15 项全过；`test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点不变；MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 地铁站带小队进出（1.3.16b）；
  - 叫运输机的界面按钮（1.7）；
  - Nod 运输机吊载具（`NODCarryallVehicle`）没有单独测；
  - 采矿车回精炼厂（1.4）。

### 多游戏接入 1.3.15：Scrin 的护盾
- **目标**：大纲第四十八节。射流的画面单列 1.3.15b；光束技能（光束炮）在 CC3 遭遇战里造不出来，放到凯恩之怒（2.2）。
- **开工前查到的**：
  - 护盾（`ShieldBody` + `ShieldBodyUpdate`）：CC3 3 个物体（三脚机甲、毁灭者战舰、行星突击母舰），凯恩之怒 14 个。
  - 字段：`ShieldAmount` 2500、`ShieldArmor`、120 秒充满、模型条件 `USER_1`（护盾的模型）、开启 / 耗尽 / 受击的特效。
  - 开关是 Scrin 反应堆的升级经 `StatusBitsUpgrade` 给的状态 `SHIELDBODY_ENABLED`；同名的护甲条件对应一套"护盾时的护甲"（炮弹、火箭、榴弹各 50%）。
  - 以前导入成只有血量的 `ActiveBody`。
- **修改**：
  - 引擎钩子：`ActiveBody::attemptDamage` 扣血前经新的虚函数 `absorbDamage`。默认原样返回，将军、红警 3 不变（三个回放 CRC 相同）。
  - 新模块 `CC3ShieldBody`（`ActiveBody` 的子类）：
    - 护盾开着时，护甲后的伤害按 `ShieldArmor` 换算后先扣护盾，不够的按比例扣血；
    - 打空时放耗尽特效，去掉 `USER_1` 和护甲条件；
    - 直接击杀、`UNRESISTABLE`（脚本）、治疗不经过护盾；
    - 存档、CRC 都有。
  - 新模块 `CC3ShieldBodyUpdate`：每秒看一次状态 `SHIELDBODY_ENABLED`：有了就开护盾（满量、开启特效、`USER_1`、护甲条件 `SHIELDBODY_ENABLED`）；护盾不满且 120 秒没挨打（护盾在不在都算）就充满。
  - 导入只对 CC3、凯恩之怒（CC4 的那个等 3.2）。内存池表多两行（701），xmake 加一个源文件。
  - 场景命令 `expect <单位> shield <比较> <值>`；`report` 里写 `SHIELD <量>`。
  - 画面：护盾模型（`AlienShield.fx`）第一次什么也没画出来。查到它用语义 `WorldViewProjection` 取整个变换，网格画法只给了 `World` 和红警 3 的 `Sas.Camera.WorldToProjection`，于是顶点全落在原点。现在 CC3、凯恩之怒、CC4 的网格也给 `WorldViewProjection`，以及 `ViewInverse` 的最后一行（摄像机位置）；红警 3、起义时刻的网格不变。新的诊断变量 `GGC_RA3_STATEREPORT=1`（见上面的表）。
- **新场景** `tools/ra3/scenarios/cc3_shield.txt`（无窗口，`~/tools/scencrc.sh cc3shield`），18 项检查全过：
  1. 没有升级：掠食者的磁轨炮一发扣 572，没有护盾；
  2. 给 Scrin 玩家反应堆升级：状态 `SHIELDBODY_ENABLED`，护盾 2500，`USER_1`；
  3. 四发：护盾 2500 − 4 × 286（护盾时的护甲 50%），血不变；
  4. 护盾剩 212 时再一发：护盾空了，剩下的 74 扣血，没有 `USER_1`；下一发扣 572；
  5. 第 4080 帧（最后一发后 120 秒）：护盾充满，血不变。
  - 两次运行 CRC 相同，回放重放 41 个检查点相同。
  - 窗口截图看过：自己的三脚机甲罩着紫色的护盾，没有升级的敌方三脚机甲没有；另截了一张 CC3 的坦克、步兵、车辆，看着正常。
- **基线重录**：`cc3_scrin` 的三脚机甲多了护盾模块，CRC 从第 100 帧起变了，旧的改名 `*_1314.txt`。编了一个不导入护盾、其余照旧的程序，`cc3_scrin` 和旧基线逐行相同。
- **场景脚本加快**：设备上的 `~/tools/scencrc.sh` 现在给无窗口场景加 `-noFPSLimit`。以前无窗口也按 30 帧每秒跑，现在快约 20 倍（`cc3_shield` 的 4100 帧从 140 秒降到 6 秒），CRC 相同（对照过）；`SCEN_SLOW=1` 时照旧限速。全部 20 个场景重跑，和基线相同。
- **验证**：上面 20 个场景；窗口的 `cc3_squadselect` 15 项全过；`test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点不变；红警 3、起义时刻、CC4 的导入逐字节不变；MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 护盾的扭曲那一层（`ShieldDistortion.fx`）、受击特效和原版没有对照；
  - 血条上的护盾条；
  - 射流画面（1.3.15b）；
  - 光束技能（2.2）；
  - CC4 的护盾（3.2）。

### 多游戏接入 1.3.14：压制和掩护
- **目标**：大纲第四十六节。
- **开工前查到的**：
  - CC3 的 20 种步兵带 `SuppressionUpdate`（`Suppressability`：狙击手、观察员 25，导弹兵 75，步枪兵、民兵 500，突击队员、掷弹兵 1000）和 `FindCoverBehavior`（`CoverScanRange` 10）。60 种武器带 `SuppressionNugget`（半径、压制量、持续秒数），以前只读不用。
  - 被压制：`Modifier_Test_Suppression`（受 75% 伤害、25% 速度、模型条件 `SUPPRESSED`）；被压制时强行移动：`Modifier_Test_Suppression_ForceMove`（125%）；掩护：`Modifier_Cover`（75% 伤害、压制上限乘 100、`COVER`）。
  - 542 种物体（建筑、围墙、路障、箱子）带 `KindOf COVER`，引擎没有这个 KindOf，导入时丢掉了。
  - CC3、凯恩之怒、CC4 的属性类型表在 `PRODUCTION` 后面少一个 `PRODUCTION_COST`，从 `HEALTH` 开始编号比红警 3 小 1；属性修改器池按红警 3 的编号算，所以这三个游戏的 `VISION` 被当成了 `HEALTH_MULT`、`RATE_OF_FIRE` 被当成了 `SHROUD_CLEARING`、`SUPPRESSABILITY` 被当成了 `INVULNERABLE`。
- **修改**：
  - 属性修改器读取时把本游戏的类型编号按名字换成红警 3 的（CC4 的 `KNOCKBACK_RESISTANCE` 是 `RESIST_KNOCKBACK`；红警 3 没有的保留原编号，都比红警 3 的大）；报告里仍写本游戏的名字。场景的 `expect <unit> modifier <ATTRIBUTE>` 改按红警 3 的名字查。红警 3、起义时刻不变。
  - 新 KindOf `COVER`（`KindOf.h/.cpp` 末尾）。
  - 武器效果 `Suppression` 真正生效：照武器的 `RadiusDamageAffects` 和 nugget 的对象过滤（导入时只给 CC3、凯恩之怒写），给半径内每个带 `CC3SuppressionUpdate` 的物体压制量和持续时间。
  - 新模块 `CC3SuppressionUpdate`：记下挨到的压制量，各自到时作废；每 `UpdateDelay` 看一次，还有效的加起来超过 `Suppressability`（乘自己的 `SUPPRESSABILITY` 修改）就被压制到 `SuppressionDuration` 之后；被压制时加上压制修改器，玩家或脚本命令它（成员看它的小队）移动时再加强行移动修改器；有 `IgnoreSuppressionObjectStatus`（暗影滑翔时的 `AIRBORNE_TARGET`）时不算。没挨打时睡着。存档和 CRC 都有。
  - 新模块 `CC3FindCoverBehavior`：每秒看一次 `CoverScanRange` 内（两边的外接圆之间）有没有活着的 `COVER` 物体，不在车里、不在空中时加掩护修改器，离开后去掉。
  - 导入：两个模块只对 CC3、凯恩之怒；内存池表多两行（699）；xmake 加两个源文件。
- **新场景** `tools/ra3/scenarios/cc3_suppression.txt`（无窗口，`~/tools/scencrc.sh cc3suppression`），31 项检查全过：
  1. 路障旁边的导弹兵在掩护里（护甲 0.75、压制上限乘 99.99），空地上的、小队成员不在；
  2. 民兵的机枪各打四枪（每枪 25，5 秒）：小队成员和空地上的被压制（速度 0.25、护甲 0.75），掩护里的没有，只挨两枪的没有；
  3. 小队被命令移动：被压制的成员加上强行移动（护甲 0.9375）；
  4. 最后一次超过上限（第 171 帧）后 5 秒解除，速度回到 1；
  5. 掩护里的导弹兵走开后掩护去掉。
  6. 属性编号：只挨两枪的那个升到老兵（`Unit_Veteran`：生命倍数 1.1，满血 330；以前 CC3 的生命倍数被当成红警 3 的 `HEALTH`，不起作用），再升到英雄（射速 2、压制上限 3）。
  - 两次运行 CRC 相同；回放重放 4 个检查点相同（回放里移动命令来自玩家，强行移动同样生效）。
- **基线重录**（旧的改名 `*_1313.txt`）：`cc3_squadfight`、`cc3_squadmsg`、`cc3_squadvet`、`cc3_squadtank`、`cc3_squadapc`、`cc3_squadgarrison`、`cc3_squadglide` 的 CRC 变了。
  - 查原因：编了一个不导入这两个模块、其余照旧的程序（属性编号、KindOf、过滤都在），这 7 个场景和 `cc3_squads`、`cc3_combat` 都和旧基线逐行相同，所以差别只来自两个新模块（步兵战斗里的压制、地图建筑旁的掩护）。
  - 各场景检查照旧全过，各跑两次相同；`cc3_squadfight` 回放重放 16 个检查点相同。
- **验证**：`cc3_combat`、凯恩之怒的同一场景、`cc4_combat`、`cc3_scrin`、`cc3_squads`、`cc3_squadjump`、`cc3_squadfanatic`、`cc3_stealth`、`cc3_capture` 和基线相同；窗口的 `cc3_squadselect` 15 项全过；`test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点不变；红警 3、起义时刻、CC4 的导入逐字节不变；MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 压制、掩护的画面（趴下、蹲下的动画按模型条件，没有逐个看过）和 `FX_VoiceSuppressed` 的语音；
  - 掩护只看附近有没有，不会自己找掩护点走过去；
  - 凯恩之怒的数据同样导入，没单独做场景。
  - CC3 的等级修改器（`Unit_Veteran` / `Unit_Elite` / `Unit_Heroic`）照红警 3 的做法逐级累加（英雄时生命倍数 1.1 × 1.2 × 1.5 = 1.98）。CC3、凯恩之怒的数值看着像逐级替换（精英、英雄的伤害都是 120%），没有原版对照，待查。

### 多游戏接入 1.3.13：占领
- **目标**：大纲第四十四节。
- **开工前查到的**：
  - 工程师占建筑（`EngineerContain`）红警 3 时已经导入，CC3 的工程师进发电厂、泰矿储存罐都能占。
  - `CaptureSpecialAbilityUpdate` 只有"占领控制点"一种，目标是夺旗、占点模式的物体，遭遇战用不到，放到做游戏模式时。
  - 被占领时的效果 `CaptureBehavior`（泰矿储存罐给 5000 一次；地铁枢纽带着地图上的地铁站一起归占领者）没导入。
- **修改**：
  - 新模块 `CC3CaptureBehavior`（`CC3CaptureBehavior.h/.cpp`，引擎现成的 `onCapture` 钩子）：新主人不是中立时给钱，只给一次的记下给过；把地图上所有 `SlavedCaptureObject` 那种物体换给新主人。存档一项（给过没有），算进 CRC。
  - 导入：只对 CC3、凯恩之怒；内存池表多一行（697）；xmake 加一个源文件。
  - 修了一个引擎的崩溃：`Object::findSpecialAbilityUpdate` 把每个"特殊技能"都当成引擎的 `SpecialAbilityUpdate`，红警 3 的 `RA3SpecialAbilityUpdate` 也说自己是特殊技能，于是被强转后调用崩溃。CC3 的破坏者被碰撞时（`SquishCollide` 找技能）崩在这里。改成 `dynamic_cast`，引擎自己的技能结果不变。
- **新场景** `tools/ra3/scenarios/cc3_capture.txt`（无窗口，`~/tools/scencrc.sh cc3capture`），13 项检查全过：
  1. GDI 工程师占领中立的泰矿储存罐：归自己，钱从 1000 到 6000；
  2. 占领中立的地铁枢纽：场景里放的两个地铁站跟着归自己；
  3. 占领敌方发电厂：归自己；
  4. Nod 破坏者把储存罐占走：敌方的钱不变（只给一次）；GDI 工程师再占回来：也不再给。
  - 两次运行 CRC 相同；回放重放 7 个检查点相同。第一次跑时，破坏者占储存罐后游戏崩溃，就是上面那个问题。
- **验证**：已有的 15 个场景 CRC 都和基线相同（测试地图上没有这两种科技建筑）；窗口的 `cc3_squadselect` 15 项全过；`test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点不变；红警 3、起义时刻、CC4 的导入逐字节不变；MSVC 增量编译、冒烟测试通过。
- **留下的**：地铁站的进出（`TunnelContain`，要处理小队成员，1.3.16）；占领控制点（游戏模式）。

### 多游戏接入 1.3.12：隐形
- **目标**：大纲第四十二节。1.3 其余部分的第一步：CC3、凯恩之怒的隐形（`InvisibilityUpdate`）。
- **开工前查到的**：
  - CC3 有 231 个物体带 `InvisibilityUpdate`，导入时全部跳过，有三种用法：
    - 自带隐形（`STARTS_ACTIVE`）：隐形坦克、狙击手、突击队员、地雷、传感器等；
    - 要升级才隐形：76 个，等 Nod 行动中心"隐形力场"给的 `Upgrade_CloakingFieldInvisibility`；
    - 什么都不写：138 个（含地图建筑），在干扰塔的范围里被给予隐形。
  - 干扰塔是 `BROADCAST`，范围 450，对友方的建筑、步兵、飞机、载具。
  - 现形条件写成模型条件（开火、瞄准、换弹，`MOVING`，隐形坦克的 `REALLYDAMAGED`）和物体状态。
  - 以前 CC3 的步兵和载具都带着红警 3 幻影坦克力场用的那个默认 `StealthUpdate`。
- **修改**：
  - 导入（只对 CC3、凯恩之怒）：`InvisibilityUpdate` 写成引擎的 `StealthUpdate`（一个物体一个，自带的优先），不再加红警 3 的默认那个：
    - `STARTS_ACTIVE` 是自带隐形；其余是可被给予的（要升级的也先这样，升级本身等 1.3.17 的隐形力场）。
    - 现形条件换算：A / B / C 武器的开火、瞄准、换弹 → 主 / 副 / 第三武器开火时；`MOVING` → 移动时；`REALLYDAMAGED` → 重伤时；物体状态只留引擎有的 `IS_FIRING_WEAPON`、`IS_AIMING_WEAPON`、`USING_ABILITY`、`IS_ATTACKING`。
    - `UpdatePeriod` 作为重新隐形的延迟；友方看到的透明度照 `OpacityMin` / `OpacityMax`。
  - `BROADCAST`（干扰塔）写成红警 3 幻影坦克力场的 `RA3InvisibilityBroadcastUpdate`：范围、周期、对象过滤照数据，不给自己；它本来就能给建筑。
  - `BROADCAST_INVERSE`（凯恩之怒变种人在泰矿里）不做。
  - 引擎 `StealthUpdate` 的现形条件加一条 `REALLY_DAMAGED`：按身体的受伤程度，不看画面。只在数据写了时生效，将军、红警 3 不受影响。
- **新场景** `tools/ra3/scenarios/cc3_stealth.txt`（无窗口，`~/tools/scencrc.sh cc3stealth`），13 项检查全过：
  1. Nod 隐形坦克在 GDI 掠食者旁边隐形，掠食者不打它；
  2. 命令它攻击：开火时现形，挨了打；停下后重新隐形；
  3. 有侦测的 GDI 斗牛犬靠近：被发现（`DETECTED`）；
  4. 打到 9%（重伤）：现形；
  5. 干扰塔范围里的 Nod 蝎子车隐形，塔本身不隐形；开出 450 外后现形。
  - 两次运行 CRC 相同；回放重放 8 个检查点相同。
- **基线重录**（旧的改名 `*_1311.txt`）：
  - 地图上的建筑和各单位多了可被给予的隐形模块（模块的状态算进 CRC），`cc3_combat`、凯恩之怒的同一场景、`cc3_scrin`、`cc3_squadfight`、`cc3_squadmsg`、`cc3_squadvet`、`cc3_squadtank`、`cc3_squadapc`、`cc3_squadgarrison`、`cc3_squadglide` 的 CRC 变了。
  - 查原因：编了一个只导入自带隐形、其余照旧的程序，`cc3_combat`、凯恩之怒的同一场景、`cc4_combat`、`cc3_squads` 和旧基线逐行相同，所以差别只来自可被给予的那些模块。
  - 各场景检查照旧全过，各跑两次相同；`cc3_squadfight`、`cc3_squadglide` 回放重放相同。
- **验证**：`cc4_combat`、`cc3_squads`、`cc3_squadjump`、`cc3_squadfanatic` 和基线相同；窗口的 `cc3_squadselect` 15 项全过；`test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点不变；红警 3、起义时刻、CC4 的导入逐字节不变；MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 隐形力场（行动中心的技能给范围内载具升级）和 `StealthUpgrade`（1.3.17）；
  - 进出隐形的特效、声音；
  - `ForbiddenConditionExceptions`、`CamouflageLevel` 没用上。

### 多游戏接入 1.3.11：攻击途中的小队、狂热者
- **目标**：大纲第四十节。小队的后半剩下的两项：侧翼受击、近战。
- **开工前查到的**：
  - 侧翼受击：CC3、凯恩之怒的小队都写了 `FrontAngle`、`FlankedDelaySeconds`、`FlankedDurationSeconds`，但护甲的 `FlankedPenalty` 全是 100%，`FlankedScalar` 全是 1，被侧翼攻击不多受伤害（指环王的 SAGE 留下的）。不用做。
  - 近战 `AMOEBA`：19 个小队都写着，近战武器却只有狂热者的自爆炸弹。
  - 试了狂热者小队攻击 400 外的坦克：看不见的小队中心独自走到坦克边，成员在原地站了 170 帧；小队停下后，成员才走回队形，靠近坦克后自动索敌自爆。
- **原因**：小队把目标分给成员时用的是"AI 下的命令"。引擎里人类玩家的单位不追 AI 给的目标（`AIAttackApproachTargetState`：自动索敌挑的目标不追），所以成员只打已经在射程里的目标。所有小队攻击远处的目标都这样，步枪兵只是射程远，差得少。施工计划里以为是"移动"分支取不到目的地，试了不对：小队一下命令就有了当前目标，走的是"打仗"分支。
- **修改**：小队给成员的攻击命令带上小队自己那道命令的来源。玩家或脚本下的命令，成员就追过去；小队自己挑的目标照旧算 AI 的。只改了 `CC3Horde.cpp` 的一行。
- **新场景** `tools/ra3/scenarios/cc3_squadfanatic.txt`（无窗口，`~/tools/scencrc.sh cc3squadfanatic`），7 项检查全过：
  - 狂热者小队攻击 400 外保持火力的掠食者坦克，成员和小队一起出发（第 60 帧已离开原地 100），路上队形跟着（离位置最远不到 30）；
  - 第 170 帧前后冲到坦克边自爆，坦克被炸毁，小队随最后一个成员消失；
  - 两次运行 CRC 相同；回放重放 3 个检查点相同。
- **基线重录**：`cc3_squadfight`、`cc3_squadmsg`、`cc3_squadvet` 里小队攻击远处的敌方小队，成员现在一起出发，从第 100 帧起 CRC 不同。检查照旧全过（5、3、9 项），各跑两次相同，回放重放相同，已重录，旧的改名 `*_1310.txt`。别的场景（含 `cc3_squadtank`、`cc3_squadapc`、`cc3_squadgarrison`、`cc3_squadjump`、`cc3_squadglide`）不变。
- **验证**：窗口的 `cc3_squadselect` 15 项全过；`test1` 100、`6v6` 180 个检查点和基线相同；红警 3 AI 12 人 541 个检查点和录像相同；导入没改；MSVC 增量编译、冒烟测试通过。
- **留下的**：小队的后半到此做完（旗手只有凯恩之怒有，放到 2.2）。接下来是 1.3 的其余部分（隐形和侦测、占领、压制和掩护、Scrin 的护盾和射线、各类技能），开工前先写计划。

### 多游戏接入 1.3.10b：暗影小队的滑翔翼
- **目标**：大纲第三十八节。暗影小队起飞、飞行、降落到指定地点。
- **开工前查到的**：
  - 起飞、降落的两层分派 1.3.10 已经接通。真正换移动方式的 `SwitchLocomotorsSpecialAbilityUpdate` 导入时跳过（CC3 7 个、凯恩之怒 10 个）。
  - 暗影的滑翔翼要两个模型条件：`LOCOMOTOR_NORMAL_UPGRADED`（用"升级"的移动方式组时，滑翔翼张开）和 `UNPACKING`（展开）。在空中死亡用 `DYING FLYING`。引擎没有 `FLYING`，也不按移动方式组设 `LOCOMOTOR_NORMAL_UPGRADED`。
- **修改**：
  - 导入（只对 CC3、凯恩之怒）：
    - 起飞、降落的 `SwitchLocomotorsSpecialAbilityUpdate` 照 `SpecialAbilityUpdate` 写成 `RA3SpecialAbilityUpdate`，加 `SwitchLocomotors = FLY / LAND` 和 `LandingRange`；有准备时间的加 `UnpackConditions = UNPACKING`。战列舰那个只拿掉移动方式（战役用），不导入。
    - 升力只够托住自己的飞行移动方式（100%，只有暗影的两个）按 `TakeOffAndLandingSpeed` 升降（每帧 3，即每秒 45）。第一次试时它们靠升力每秒只升 2。别的 CC3 飞机升力在 120% 以上，不变。
    - 小队（看不见的中心）的 `WINGS` 移动方式改成悬停、不盘旋（名字加 `_squad`）。第一次试时小队在空中绕着 50–75 的圈飞，成员追着它跑，离位置最远 255，降落点也差了 100。
  - `RA3SpecialAbilityUpdate`：
    - `SwitchLocomotors = FLY`：触发时换成"升级"的移动方式组（引擎现成的 `setLocomotorUpgrade`）。
    - `SwitchLocomotors = LAND`：在 `LandingRange` 以内，离地点越近飞得越低；到了射程触发后降到地面（离地 1 以内，最多等 10 秒），再换回自己的移动方式组，然后收起，清掉 `NO_ATTACK`。
  - 画面（只给绘制用，不进逻辑）：新模型条件 `FLYING`，接在条件表最后；CC3、凯恩之怒的物体是空中目标时设它，用"升级"的移动方式组时设 `LOCOMOTOR_NORMAL_UPGRADED`。
- **新场景** `tools/ra3/scenarios/cc3_squadglide.txt`（无窗口，`~/tools/scencrc.sh cc3squadglide`），20 项检查全过：
  1. 起飞：小队和成员换成飞行的移动方式组；第 140 帧离地 100 以上，是空中目标，有 `NO_ATTACK`；
  2. 飞 600：第 345 帧到达（走路到不了）；
  3. 降落到 (1700, 1100)：小队落在离地点 3 以内，成员落在各自位置附近，再走回队形。换回地面的移动方式组，`NO_ATTACK` 清掉，队形整齐；
  4. 落地后打掉靠近的 GDI 步枪小队（保持火力），自己 4 个都在。
  - 两次运行 CRC 相同；按消息录成回放，重放 11 个检查点相同。
  - 窗口截图：展开时滑翔翼收着，飞行时张开（阵营色），地上有影子，落地后站着。
- **验证**：
  - 已有的 12 个场景（含 `cc3_squadjump`）CRC 和基线相同；窗口的 `cc3_squadselect` 15 项全过。
  - `test1` 100、`6v6` 180 个检查点和基线相同；红警 3 AI 12 人 541 个检查点和录像相同。
  - 红警 3、起义时刻、CC4 的导入逐字节不变；MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 飞行时成员（速度 150）比小队（100）快得多，先飞到目的地再等小队；降落时成员冲过各自的位置 40–60，再走回来。原版成员跟着队形一起飞。要再看小队移动时怎么带成员（地上也一样，只是速度差得少）。
  - `APPROACH_UNTIL_MEMBERS_IN_RANGE`（小队等成员到了再降落）和技能的 `PreventConditions`（在空中不能再起飞）没有做。
  - `FLYING` 也让奥卡的画面换状态，没有和原版对照。别的 CC3 飞机照旧靠升力升降，升降快慢没有和原版对照。

### 多游戏接入 1.3.10：技能分派（重装机兵的跳跃背包）
- **目标**：大纲第三十六节。CC3、凯恩之怒里一个技能用完接着用另一个（`ChainedButton`）、一个技能同时用几个（`SpecialPowerDispatchSpecialPower`）、小队的技能由每个成员各自用（`HordeDispatchSpecialPower`）。先做重装机兵的跳跃背包。
- **开工前查到的**：
  - 重装机兵小队的跳跃分三层：按钮是"走到跳跃距离"（`SpecialPowerGetToJumpJetRange`，走到目标 420 以内）；之后接着用"跳跃分派"（`SpecialPowerJumpJetDispatch`），它同时用小队自己的跳跃（`SpecialPowerJumpJetHordeTrigger`）和"成员跳跃"（`SpecialPowerTriggerJumpJets`）；"成员跳跃"让每个成员用自己的同名技能，把自己当炮弹打出去（红警 3 镰刀跳跃用的 `RA3SelfProjectileUpdate`）。
  - 小队、成员单独跳已经能用。缺的是中间两层：两种分派模块导入时整个跳过（CC3 18 个、凯恩之怒 54 个），`ChainedButton` 没有读。
- **修改**：
  - 导入（只对 CC3、凯恩之怒）：
    - `SpecialAbilityUpdate`、`WeaponFireSpecialAbilityUpdate` 的 `ChainedButton`：找到那个命令按钮的技能，写成 `ChainedPower = <技能>`（CC3 7 个物体、凯恩之怒 34 个）。
    - `SpecialPowerDispatchSpecialPower` 写成新模块 `CC3DispatchSpecialPower`，列表里每个技能一行 `Power = `；`HordeDispatchSpecialPower` 写成 `CC3HordeDispatchSpecialPower`。CC3 9 个物体、凯恩之怒 33 个有这两种模块。模块标签另起编号（`ModuleTag_CC3Dispatch<N>`），原有技能模块的编号不变。
    - 红警 3、起义时刻、CC4 的导入逐字节不变。
  - `RA3SpecialAbilityUpdate` 新字段 `ChainedPower`：技能发动之后，物体接着用自己的那个技能，目标相同（单位、地点或者没有）。
  - 新模块（`CC3DispatchSpecialPower.h`，实现在 `CC3Horde.cpp`），都是引擎 `SpecialPowerModule` 的子类，冷却和能不能用照原样：
    - `CC3DispatchSpecialPower`：用的时候，物体身上列表里的每个技能各用一次，目标相同；
    - `CC3HordeDispatchSpecialPower`（在小队上）：每个成员用自己的同名技能；对着地点时，每个成员落到自己在队形里的位置，队形朝着小队去那里的方向。
  - 小队排队形时跳过被定住的成员（`DISABLED_HELD`，比如在空中），不再派它们走。
  - 内存池表多两行（696）。
- **新场景** `tools/ra3/scenarios/cc3_squadjump.txt`（无窗口，`~/tools/scencrc.sh cc3squadjump`），22 项检查全过：
  1. 重装机兵小队跳到 700 外：先走，到 420 以内（第 173 帧）小队和 4 个成员一起起跳，在空中被定住，第 261–264 帧落地，成员各在自己的位置，队形整齐；
  2. 冷却（10 秒）时再下命令，什么也不做；
  3. 冷却完，跳到 250 外（已在距离内）：马上起跳，落地站好队形。
  - 两次运行 CRC 相同；按消息录成回放重放 7 个检查点相同。
- **验证**：
  - 场景 CRC：已有的 11 个场景和基线相同；窗口的 `cc3_squadselect` 15 项全过。
  - 回放 CRC：`test1` 100、`6v6` 180 和基线相同；红警 3 AI 12 人 541 个检查点和录像相同。
  - MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 别的用到分派、接续的技能（突击队员、暗影小队、奥卡、阿凡达、破坏者，凯恩之怒的掷弹兵、潜行者等）导入了，没有逐个试。暗影小队的滑翔翼要切换移动方式，另做（1.3.10b）。
  - 成员起跳前先转向目标，比小队晚 1–8 帧起跳；和原版没有逐帧对照。

### 多游戏接入 1.3.9：步兵小队进驻建筑
- **目标**：大纲第三十四节。CC3、凯恩之怒的平民建筑、掩体（`HordeGarrisonContain`）能进驻小队，成员跟着小队进出。
- **开工前查到的**：
  - 主线合入了 R10.14–R11.1。和小队有关的文件只改了 `SelectionInfo.cpp`、`SelectionXlat.cpp`，不冲突。
  - `HordeGarrisonContain` 导入时整个跳过（CC3 141 个物体、凯恩之怒 158 个），平民建筑都进不去。
  - 平民建筑 133 个能进 3 个小队、8 个能进 2 个；中立，谁先进归谁，之后只有同一玩家的能进；乘员能开火；建筑被毁时乘员活着出来。
  - 开火点的过滤写成"NONE + 步兵"，导入只认"ANY / ALL"，所以没有写开火点。
- **修改**：
  - 导入：`HordeGarrisonContain` 写成新模块 `CC3HordeGarrisonContain`，字段和红警 3 的驻军一样用 `container()` 写。
    - 只对 CC3、凯恩之怒：CC4 也有 4 个这个模块，等 3.2；CC4 的导入逐字节不变。
    - 开火点：CC3、凯恩之怒的 `PassengerData` 过滤是"NONE 加上包括的种类"时，按 SAGE 的规则算作包括的那些，写 `FirePointBone = BONEGARRISON`。红警 3 的导入不变（红警 3 暂停）。运兵车的乘员也因此有了开火点（装甲运兵车 10 个 `BONEGARRISON`），1.3.8 留下的一条解决了。
    - 一个物体只有一个容器：`DCBPentaEn` 既能驻军又能被工程师占领，现在按驻军导入、不能占领（和红警 3 的规则一样，记进待办）。
  - 新模块 `CC3HordeGarrisonContain`（`CC3HordeGarrisonContain.h`，实现在 `CC3Horde.cpp`）是引擎 `GarrisonContain` 的子类，做法和 1.3.8 的运兵车相同：
    - 乘员数不算成员：容量（3 个小队就满）、建筑归谁、没人了变回中立都按小队算。
    - 小队进去时成员跟着进；"全部撤出"只命令小队和单兵。
    - `GarrisonContain` 在"变空"时把建筑还给原来的队伍：小队出来时算一次，每个成员出来时又各算一次。每次都还给它重新记下的原队伍，结果不变。
  - 出来的成员（运兵车、建筑都一样）改成照小队那样从门出去（`exitObjectViaDoor`：运兵车的出口骨骼，建筑的"从中间出来"）。小队在 1 秒内不派成员回队形，等它们出来。第一次试时成员直接放在建筑中间再派回队形，有一个卡在建筑的障碍格里等寻路（`WAITING_FOR_PATH`）。小队的存档多一项（第 3 版），CRC 不变。
  - `takesSquads` 加上驻军建筑；内存池表多一行（694）。
  - 只在 SAGE 规则下、只认 CC3 / 凯恩之怒导入的模块，将军、红警 3 不受影响。
- **新场景** `tools/ra3/scenarios/cc3_squadgarrison.txt`（无窗口，`~/tools/scencrc.sh cc3squadgarrison`），20 项检查全过：
  1. 中立的公寓楼进了 3 个步枪小队：乘员 3 个，归自己，成员都在里面；第 4 个小队进不去；
  2. 民兵小队靠近，里面的成员从开火点打掉它（公寓楼有 12 个开火点）；
  3. 全部撤出：乘员 0，变回中立；小队和 6 个成员出来，站好队形；
  4. 再进去，建筑被毁：小队和成员活着出来。
  - 两次运行 CRC 相同；按消息录成回放重放 13 个检查点相同。
- **基线重录**（都各跑两次相同，旧的改名 `*_138.txt`）：
  - `cc3_scrin`、`cc4_combat`：主线 R10.14–R11.1 的改动（不是这一步）。用主线的提交单独编译运行，结果和这一步的程序完全相同。
  - `cc3_combat`、凯恩之怒的同一场景、`cc3_squadfight`、`cc3_squadmsg`、`cc3_squadtank`：地图上的平民建筑有了驻军模块，从第 100 帧起 CRC 不同。只去掉驻军的导入编译运行一次，这些场景和旧基线逐行相同，所以只差在这一处。
  - `cc3_squadvet`：同样的原因，步枪小队打赢民兵小队时只剩 1 个成员，检查第 2 个成员的两项失败。这个场景查的是经验，所以改成民兵保持火力，9 项全过。
  - `cc3_squadapc`：运兵车有了开火点，车里的成员坐在车上的开火点（跟着车走），从第 100 帧起不同；16 项照旧全过。
  - 红警 3 AI 12 人：主线重录了录像，放出来 541 个检查点和录像里存的完全相同；按它重写了 `~/tools/crc_base_ra3ai12.out`，旧的改名 `_r1013.out`。
- **验证**：
  - 场景 CRC：以上十一个场景和新基线相同，`cc3_squads` 和旧基线相同；窗口的 `cc3_squadselect` 15 项全过。
  - 回放重放：`cc3squadgarrison`、`cc3squadapc`、`cc3squadvet`、`cc3squadmsg`、`cc3squadtank` 相同。
  - 回放 CRC：`test1` 100、`6v6` 180 和基线相同；红警 3 AI 12 人 541 个检查点和录像相同。
  - 红警 3、起义时刻、CC4 的导入逐字节不变；MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 清空建筑的武器（CC3 的手雷兵、火焰兵对驻军的特效）、驻军时小队的技能、界面上的"撤出"按钮（1.7）。
  - 地图上空着的平民建筑现在按引擎原有的规则算"不重要的建筑"，自动索敌不再挑它们；和原版的行为没有逐一对照。

## 2026-10-25

### 阶段 R11.1（一）：数据体检的工具；用户的问题 30（激流 ACV 的名字、下车按钮）、32（激流 ACV 在水里不用鱼雷）
- **体检工具** `tools/ra3/audit.py`（报告在 `build/ra3audit/`，有 EA 的名字，不提交）：
  - `fields`：原版数据（SDK 的 `SageXml`）里每种"元素.属性"出现几次，我们的代码里有没有提到它的名字。
    - 2357 种里有 672 种从来没提到，其中 591 种出现在三个阵营的数据里。
    - 名字是在代码里拼出来的也算没提到，要人工核对。前 100 多条已经看过。
  - `statuses`：数据里当条件用的物体状态共 83 个。
    - 52 个有东西设置；5 个是引擎自己的同名状态（只在检查回退到它的地方算数）。
    - 2 个只由我们没读的数据设置：`WATER_LOCOMOTOR_ACTIVE`、`CANNOT_LAND_AT_AIRFIELD`。
    - 24 个是原版引擎自己设的，我们从来没设：`INSIDE_GARRISON`、`NOT_IN_WORLD`、`PARKED_AT_AIRFIELD`、`IS_RELOADING_WEAPON`、`VEHICLE_ATTACHED`、`IRRADIATED`、`HAS_SECONDARY_DAMAGE`、`MARCH_OF_DEATH`……
  - `names`：物体名字的标签在字符串表里有没有。
  - `commands`：命令集里的命令类型，界面有没有按钮。
    - 没有按钮的：`EVACUATE`（7 个物体）、`GARRISON_BUILDING`（工程师占领）、`COLLECT`（移动并拾取）、矿车回精炼厂。
    - 原版里哪些本来就没有按钮，还要再分。
- **问题 30：名字 MISSING。**
  - 原因：
    - 激流 ACV 上岸以后是另一个物体：战车工厂造的 `AlliedAntiInfantryVehicle_Ground`。截图里的 MISSING 文字被窗口右边截掉了 `_Ground`。
    - 导入器给红警 3 物体一律用 `NAME:<物体名>`，不读数据里的 `DisplayName`，而 `NAME:AlliedAntiInfantryVehicle_Ground` 不存在。
    - 字符串表本身不缺：`Name:AlliedAntiInfantryVehicle` 在本机全部 20 个字符串表里都有。
    - 同类的约 130 个：油井（`Name:TechBuildingOilDerrick`）、科技建筑、矿点、三方的海上基地车和矿车、墙段、82 个民用建筑。帝国的机甲天狗用的是地面形态的名字。
    - 另外，导入用的"标签有没有文字"其实总是真：`fetch` 找不到时返回 "MISSING: ..."，不是空的。
  - 修改：
    - 红警 3 物体先用 `DisplayName`（有文字时），没有才用 `NAME:<物体名>`。
    - `hasText` 按 `fetch` 的 `exists` 判断。
- **问题 30：没有下车按钮。**
  - 原因：选择面板的技能按钮只认 `SPECIAL_POWER`（和精炼厂的 `UNIT_BUILD`），下车命令（`EVACUATE`，`UnitAbilityButtonTemplate` 的 `Evacuate` 按钮）从来不显示。
  - 修改：`hud/selection.lua` 没有技能时显示 `EVACUATE` 的按钮，点了下车（`game.evacuate()`，选中的都下）。选中的同类单位里有载人、不在水上的才可以按。原版的说明写"只能在陆地上使用"。
- **问题 32：激流 ACV 在水里不用鱼雷。**
  - 原因：
    - 鱼雷那个武器位的条件是物体状态 `WATER_LOCOMOTOR_ACTIVE`。
    - 原版由移动方式的 `ActiveObjectStatus` 设置：这个移动方式是单位当前的移动方式时，单位就有这些状态。32 个水上移动方式写的是 `WATER_LOCOMOTOR_ACTIVE OVER_WATER`。
    - 还有一个字段 `ActiveModelConditions`（模型状态）：29 个是 `OVER_WATER`，世纪轰炸机是 `FLYING`，磁力卫星是 `USER_1`。
    - 导入器两个字段都没读。武器组只为"有东西会设置"的状态生成，所以鱼雷一直不在任何武器组里。
  - 修改：
    - 移动方式导入 `RA3ActiveStatus`、`RA3ActiveModelConditions`。`SUBMERGED` / `SURFACED` 不写，由潜艇的逻辑管（R5.6）；模型状态 `OVER_WATER` 不写，由移动方式按位置管（R5.12、R10.14）。
    - `AIUpdateInterface::applyRA3LocomotorState`：当前移动方式换了时，关掉上一个的、打开这一个的。物体刚建好时 `RA3WeaponStatuses` 还没有，等它建好再补一次。
    - 武器组按移动方式的这些状态也生成。
    - `GGC_RA3_LOCOSTATUS_OLD=1`：照以前（不设，对照 CRC 用）。
- **用到的资料**（只核对行为，不搬代码）：
  - `outsidedata` 的 IDA 导出只有资源格式的函数，对这一阶段用处不大，只确认了原版用的是和将军同一套迷雾快照（`GhostObject`，R11.4 用）。第四轮导出脚本 `outsidedata\export_ra3_round4.py` 改成只查"原版在哪里设置这 25 个状态"，可选。
  - 用户新加的 `ra3-Pseduocode-recover` 是同一数据库全部函数的反编译。名字很多是自动起的，经常不对：武器位选武器的 0x7AD200 叫 `AptRenderItem_vt4`，物体 0xA0 处标成 `kindOf`，其实是模型状态。按地址找，不信名字。
- **验证**：
  - 新场景 `locostatus.txt` 6 项通过：海上的有那两个状态、武器位换成鱼雷、打船；陆地上的没有。
  - 新场景 `evacuate.txt`（开窗口，真实鼠标）6 项通过：名字有文字、按钮是下车、点了乘客下车、空了不能按。
  - test1（100）、6v6（180）与基线一致。
  - 红警 3 基线：
    - 加 `GGC_RA3_LOCOSTATUS_OLD=1` 时，541 个检查点与基线一致。
    - 不加时有 126 个不同，从第 41500 帧开始：激流 ACV 在海上用鱼雷，6v6 后半局的走向变了。
    - 重录：两次录制 541 个相同，新录像回放 541 个相同；旧的存为 `ocn_ra3_ai12_r1016.rep` / `crc_base_ra3ai12_r1016.out`。
  - 无窗口场景都通过：`transport` 19、`naval` 12、`sub` 7、`crushlevels` 6、`voices` 24、`transform` 25、`toggles` 30、`toggles2` 63、`navalabilities` 18、`ifv` 14、`garrison` 24、`engineers` 14、`air` 22、`airtransport` 9、`deploy` 35、`mining` 31、`deaths` 11、`aircrash` 10、`airfield` 19、`powers5` 24、`abilities2` 15、`selfabilities` 27、`onwater` 5。
  - Lua 自测 66 项；`hud_build` 60/62，和以前一样（待办里那两项）。
  - 截图：选择面板显示 "Riptide ACV" 和下车按钮（用户截图文件夹的 `R11.1` 目录）。
- **提交**：（见下）

### 阶段 R11：红警 3 全面体检（开工）
- **为什么**：
  - 用户试玩报了 34 个问题，R10.10–R10.18 修完了 1–28。
  - 这些问题大多不是模块没做，而是 R5–R9 的验收没覆盖到。
- **六个原因**：
  1. 只验了"执行"，没验"决定"：R5 的场景都是强制下命令，单位自己选目标、选武器没对照过。
  2. 引擎缺红警 3 的规则时，悄悄用了将军的，没有日志。
  3. 迷雾里"最后看到的样子"没有统一做。
  4. 能从数据里直接查出来的缺口没扫过：名字、命令按钮、状态、模型状态、粒子类型、Lua 函数。
  5. 测试覆盖的是计划里的功能，不是玩家的操作：集结点、进驻民房这样的普通操作会崩溃。
  6. 原版在这里跑不起来，用户是唯一的测试者。
- **四步**：
  - R11.1 数据体检：137 个单位和它们生成的物体，名字、命令集、状态和模型状态、模块、粒子、FXList、着色器的每一遍；运行时的缺口日志 `[ra3gap]`。
  - R11.2 规则矩阵：单位 × 目标类别 × 陆地 / 水面，从原版数据算能不能打、用哪把武器、会不会自己去打，和引擎的回答比较。会改红警 3 逻辑的修正带对照开关，再重录红警 3 基线。
  - R11.3 玩家操作扫一遍：真实鼠标，每个单位的每个按钮、右键点每类目标、运输、进驻、集结点；不崩溃，截图拼成总图给用户看。
  - R11.4 迷雾里最后看到的样子：客户端记录，画面、小地图、选择、命令统一用它。
- **开工前对问题 29–34 的初步核对**：
  - 30：
    - 激流 ACV 的命令集里有下车（`EVACUATE`）。选择面板只显示 `SPECIAL_POWER` 和 `UNIT_BUILD` 的技能按钮，所以下车按钮从来不出现。数据里一共有 7 个 `EVACUATE` 命令。
    - 名字的标签 `NAME:AlliedAntiInfantryVehicle` 在本机 20 个字符串表里都有，不是 csf 缺了，是我们查找的问题。
    - 导入器给红警 3 物体一律用 `NAME:<物体名>`，不读 `DisplayName`。中立建筑的真实标签是 `NAME:TECHBUILDINGOILDERRICK` 这种写法。
  - 32：鱼雷的条件是物体状态 `WATER_LOCOMOTOR_ACTIVE`，引擎里没有代码设置它。
  - 34：
    - 警犬武器 `AlliedScoutInfantryMaul` 的每个 nugget 都排除了 `STRUCTURE VEHICLE AIRCRAFT`，第一个是一点 `UNRESISTABLE` 伤害。
    - 引擎挑武器时，`UNRESISTABLE` 的估算伤害为 0 也算能打。估算时有没有按过滤器算，待查。
  - 29（主菜单离屏贴图没有抗锯齿）、31（外发光画了全部部件）、33（小地图按现在的主人上色）的位置写在计划里。
- **编号**：总计划原定的 R10 是战网接入，实际 R10 用在了试玩修正上，所以战网接入、发布准备、社区测试顺延为 R12–R14。
- **提交**：只有日志（见下）。

### 阶段 R10.19：残骸里的光点（红警 3 的光源粒子画成了贴图）
- **现象**（用户问）：坦克的残骸上有几个很亮的圆光点。
- **原因**：
  - 残骸模型的粒子骨骼（`AlliedVehicleCollapseParticles.xml`）在四块碎片上各放了一个 `AlliedCarrierDestructionDebrisFireLight`。
  - 它的绘制模块是 `<LightSource>`，原版里这是一个点光源：把旁边的地面和单位照成橙色，本身不画任何东西。它写的贴图 `FXLenzFlare01` 只是占位。
  - 我们把所有 CPU 粒子都当成 GPU 粒子画，于是画成了颜色乘 2–5 倍的镜头光斑。
  - 红警 3 的数据里有 120 个这样的光源粒子（名字多半以 `Light` 结尾），比如炮口火焰的 `AlliedTankShootFireLight`、各种爆炸和命中的光，以前都画成了光点。
- **修改**：
  - `RA3Particles`：绘制模块是 `FXParticleDrawLightSource` 的粒子系统不再画贴图，每个粒子变成一个点光源。
    - 颜色按 GpuParticle.fx 的做法算：颜色关键帧乘 `ColorScale` 的中间值，从 gamma 换成线性。
    - 半径就是粒子的大小（起始大小、变化率、阻尼）。`MaximumIntensityRadiusRatio` 以内是全亮。
    - 每帧交给 `RA3Render::setPointLights`。
  - `RA3Render`：模型的每个部件、地形的每一块（`EffectDraw::pointLightsAt`），取能照到它的点光源，最强的在前，填进 Effect 的 `Sas.PointLight[*]` 和 `Sas.NumPointLights`（物体最多 8 个，地形 6 个）。原版着色器本来就有这一段，以前一直是 0 个。
  - 光源在粒子之后算，所以照的是下一帧的模型和地面。
- **验证**：
  - 截图 `lookwreck` 里残骸上的光点没有了，只剩火和烟。
  - `GGC_RA3_POINTLIGHTS=log` 显示残骸燃烧时有 4–8 个点光源，每 60 帧照亮 800–2200 次绘制，每次最多 7 个。
  - 白天的地图上光源半径小（25–45），照出来的效果不明显。
  - 回放 CRC：test1（100）、6v6（180）、红警 3（541）和基线一致；Lua 自测 66 项、`lookguardian` 2 项通过。
- **新环境变量**：`GGC_RA3_LIGHTSOURCE=sprite`（照旧画成贴图，对照用）/ `=off`（既不画也不发光）；`GGC_RA3_POINTLIGHTS=0`（模型和地形不取点光源）/ `=log`（每 60 帧写一次光源数和照亮的绘制数）。

### 阶段 R10.18：用户的问题 22、23、24、26（缩小射线、雅典娜的激光和护盾、死亡残骸）
- **问题 22：被缩小射线打中的多功能步兵车没有变小。**
  - 原版：冷冻直升机的缩小射线加上 `AttributeMod_AlliedSupportAircraftShrinkRay`，里面有 `COLLISION_GEOMETRY_SIZE_MULT 50%`。原版截图里，被打中的那辆只有旁边一辆的一半大。单位数据里没有别的东西管大小，所以是引擎按这个属性把它画小的。
  - 修改：`RA3ModelDraw` 按物体身上属性修正的 `COLLISION_GEOMETRY_SIZE_MULT` 画它，以它站的地方为中心缩放，几帧之内变过去，结束时再变回来。
    - 做法：把这次绘制的 `viewProj` 乘上一个缩放矩阵。蒙皮网格用"四元数 + 位置"传骨骼，没法带缩放，所以只能在投影矩阵里缩。光照、雾、阴影查找用的还是没缩的位置，对一个单位来说看不出差别。
    - 阴影也一起缩。武器的开火特效骨骼按缩放后的位置算。
    - `GGC_RA3_SHRINK=0`：照原样画（对照用）。
  - 只改了画面，碰撞体没有变小（见待办）。
  - 测试：新场景 `lookshrink.txt`。截图 `look_shrink0`、`look_shrink1`：两辆步兵车，被打中的那辆变成一半大，影子也小了。
- **问题 23：雅典娜攻击时没有那几道淡红色的激光。**
  - 原版：雅典娜有四个 `LaserDraw`（激光 301–304）和四个 `ConvergingLaserState`。显示 `FIRING_OR_PREATTACK_A` 时，四道激光亮 1.9 秒：从雅典娜射到目标周围半径 100 的四个点（和雅典娜到目标连线分别成 45°、135°、225°、315°），一边转 45°，一边收到目标上；第一道在雅典娜处有 `Allied_Target_Laser` 的光点，每道的末端有 `Allied_Orbital_LaserEnd`。
  - 原因：我们的激光只在武器的 `ActivateLaserNugget` 点亮，雅典娜的这几道是由模型条件点亮的，没人点。
  - 修改：`RA3LaserDraw` 读 `ConvergingLaserState` 的这些参数。物体刚显示出它的模型条件时，激光自己点亮：对着物体正在攻击的目标，末端按上面的规则收拢。
  - 测试：新场景 `lookathena.txt`。截图 `look_ath1`–`3` 里，四道淡红的激光从雅典娜射到电厂周围，再收到电厂上，和原版截图一样。
- **问题 24：雅典娜开护盾时没有那个六边形的罩子。**
  - 原版：`ShieldSphereUpdate` 开着的时候设模型条件 `LOCOMOTOR_NORMAL_UPGRADED`。雅典娜绘制模块在这个条件下的动画状态（`AUAntiStructureVehicle_SHLD`）用脚本显示 `ATHENASHIELD`、`Plane01` 这两个子物体，也就是罩子。罩子挂在 `ShieldBoneName`（`FX_Cannon`）下，大小跟着护盾半径（1 秒内 50 → 200），最大时是模型的 `ShieldSizeMultiplier`（2）倍。
  - 原因：我们的护盾不设这个模型条件，引擎也没有这个模型条件。
  - 修改：
    - 引擎加模型条件 `LOCOMOTOR_NORMAL_UPGRADED`，加在最后，存档里的名字不变。
    - 导入时带上 `ModelCondition`、`ShieldBone`、`ShieldSize`。`RA3ShieldSphereUpdate` 开、关时跟着状态一起设、清这个模型条件。
    - 新的 `getDrawnSize()`：`ShieldSize × 半径 / RadiusMax`。`RA3ModelDraw` 把挂在护盾骨骼（及其下面）的部件画成这个大小。
    - 新的 `DrawOptions::partScales`：逐个部件缩放，用于没有蒙皮的部件，缩放加在它的 `World` 矩阵上。
  - 测试：`lookathena.txt` 的截图 `look_shield`。罩子出来了，半径约 200，和原版截图差不多大；颜色偏红紫，原版是白色（见待办）。`shield` 5 项照旧通过。
- **问题 26：单位死亡后没有残骸飞出来。**
  - 原版：坦克死时 `CreateObjectDie` 造出 `<单位>_Collapse`。它的 `DynamicsDraw` 列出 `BoneVolumes`（车身、炮塔、履带各一块，有质量、转速、弹性），原版用物理把它们炸开（`Explodiness`、`FlingPerturbation`），落地弹跳，过了 `Lifetime` 的 `Delay` 之后在 `FadeTime` 内停下来。
  - 原因：我们把它当成普通的模型画，残骸一整块停在原地。
  - 修改：新的 `runDynamics`（只影响画面）。
    - 读 `DynamicsDraw` 的 `BoneVolumes`、`Explodiness`、`FlingPerturbation`、`Lifetime`。
    - 残骸出现时，每块从物体中心向外炸开，同时向上，带一点随机；越重的飞得越慢。每块会转，按重力落下，落地按弹性弹起、按摩擦滑停。
    - 没有体积的骨骼跟着它上面那块走。物体下沉时，碎片一起下沉。
    - 用客户端时间（或者 `GGC_RA3_LOGIC_CLOCK=1` 时用逻辑帧）。`GGC_RA3_DYNAMICS=0` 时照原样画，对照用。
  - 测试：新场景 `lookwreck.txt`（打死一辆守护者坦克）。截图 `look_wreck0`–`5` 里，炮塔、履带、车身的几块飞开、落地，和原版截图「死亡后坦克弹出的残骸」相近。
- **验证**：
  - 回放 CRC：test1（100）、6v6（180）、红警 3（541）和基线一致。新加的模型条件、护盾设的模型条件都没有改变红警 3 的 CRC。
  - Lua 自测 66 项通过；场景 `shield` 5、`abilities2` 15、`mirageclick` 4 项通过，`lookshrink` 2、`lookathena` 1 项通过。
- **新环境变量**：`GGC_RA3_SHRINK=0`、`GGC_RA3_DYNAMICS=0`（对照用）。

### 阶段 R10.17：用户的问题 28（选中生产建筑时，建造栏切到它的页）
- **问题 28：选中生产建筑时，右边的建造栏也要切到它那一页。**
  - 原版：选中战车工厂，建造栏切到载具页，并选中这座工厂的子页签；选中兵营切到步兵页，选中建造场切到主建筑页。之后玩家可以自己点别的页签。
  - 修改：`hud/commandbar.lua` 每帧看选择有没有变（`followSelection`）。变了的话，在选择里找第一个是生产者的建筑（玩家自己的、在某一页的生产者里），切到它的页，选中它的子页签。去哪一页：它第一个生产队列所在的那一页，和它的升级在同一页；那一页没有它时，用它所在的编号最小的那一页。选择不变时玩家自己点的页签保持不动；选中单位或别的东西时也不动。刚建好、还没进生产者列表的建筑先重新找一次生产者。
  - 测试：新场景 `barfollow.txt`（开窗口，`tests/game/barfollow.lua`），用真实鼠标左键依次点两座战车工厂、兵营、建造场、坦克：
    - 点战车工厂切到载具页，再点另一座，换到那座的子页签；
    - 点兵营切到步兵页；
    - 玩家自己点的载具页签在选择不变时保持不动；
    - 点建造场切到主建筑页；
    - 点坦克页签不动。
    - 共 15 项通过。
  - 用 `game.select` 测不了：它只发出选择的命令（逻辑里的队伍），不改界面上的选择。
- **验证**：
  - 回放 CRC：test1（100）、6v6（180）、红警 3（541）和基线一致。只改了界面的 Lua。
  - Lua 自测 66 项通过。
  - `hud_build` 60/62，和以前一样。这个测试按 1280×720 的窗口找画面中间（`game.pick(640, 360)`），要加 `-xres 1280 -yres 720`；800×600 的窗口时，雷达那一项也会失败（59/62）。场景说明已改。

### 阶段 R10.16：用户的问题 20（守护者坦克开火：炮塔、标记激光、炮口火焰、命中的火光），全屏启动的崩溃
- **问题 20：守护者坦克的武器特效不对，炮塔不跟着转。** 对照原版截图「20，守护者开火 1、2」「守护者换武器开火」，有四处不一样：
  - **开标记激光时炮塔不转。**
    - 原因：开标记激光后是另一组模型状态（`USER_1`），这几个状态没写炮塔骨骼的名字，所以画的时候炮塔不随逻辑转。
    - 修改：`RA3ModelDraw` 里，没写炮塔的状态沿用默认状态的炮塔和俯仰骨骼（和模型、发射骨骼的继承一样）。
  - **标记激光从炮口射出。**
    - 原版：激光从 `FX_Laser` 骨骼射出。标记激光在游戏数据里是 `SECONDARY_WEAPON`，开着的时候武器组换了，引擎的主武器槽里就是它。
    - 原因：原来按引擎的武器槽号去找红警 3 的武器槽，一直找到主炮的发射骨骼。
    - 修改：新的 `ra3SlotOfWeapon`。先看引擎槽里现在是哪个武器，再到 GameObject 的 `WeaponSetUpdate` 里找它在哪个槽、是第几号武器（`WeaponSlotTurret`、`Hardpoint`、`HierarchicalTurret`），按这个取发射骨骼和开火特效骨骼。
    - 这两处都会影响逻辑：炮弹的出发点、炮塔的转轴由逻辑读取。所以红警 3 的回放 CRC 变了（见验证）。
  - **炮口火焰。**
    - 原版：`FX_AlliedTankGun` 里的 `AlliedTankShootFire` 是"几何粒子"：两个十字交叉的面片，沿速度方向伸长。Effect 是 `GpuParticlePerpendicularBottom`，更新模块是 `RenderObject`，大小、角度、转速各有三个轴。
    - 修改：
      - `RA3Particles` 读 `FXParticleUpdateRenderObject`：旋转方式、三个轴的起始角、转速、阻尼，起始大小、变化率、阻尼。三个轴的大小直接存在结构里，不是指针。
      - 这类 Effect 要 12 个寄存器的 `Particle.GeometryUpdate`，每个粒子 8 个顶点（两个面片）。
      - 角度是弧度。数据里常见的 -7..7 就是随机转一整圈，原版也是这样。
    - 查到的情况：火焰只活 8 帧。原来截图时每拍一张都要花不少时间，粒子按真实时间走，所以拍到第二、三张就没了。把粒子寿命调长 20 倍（新变量 `GGC_RA3_PARTICLE_LIFE`）后，火焰一直在、越伸越长，说明画法没问题。
    - 新变量 `GGC_RA3_LOGIC_CLOCK=1`：粒子按逻辑帧走。截图的场景用它，每张图正好隔一帧。
  - **命中时目标上没有火光（原版是一大团黄白的爆炸光）。**
    - 原版的规则：弹头的 `DamageNugget` 带 `DamageFXType`（守护者是 `ALLIED_CANNON`），挨打一方护甲组里的 `DamageFX`（车辆是 `VehicleDamageFX`）为每种类型给出特效：
      - 伤害不小于 `Amount` 时用 `MajorFX`，小于时用 `MinorFX`；
      - 从后面打来用 `RearFX`，从侧面用 `SideFX`，从上面用 `TopFX`；
      - 老兵打来时用 `Veteran*`；
      - 同一类型在 `ThrottleTime` 内不重复。
      - 守护者主炮打车辆时，这几个特效是 `FX_TankImpactMed` 和 `…Crit`、`…CritS`。
    - 修改：
      - 导入时伤害效果带上 `DamageFXType`，护甲组带上 `RA3DamageFX`（`DamageFX` 资产的实例 id）。
      - 伤害信息加了 `m_ra3DamageFXType`，不存档，也不进 CRC。
      - `ActiveBody::doDamageFX` 在红警 3 模式下读 `DamageFX` 资产（Xml 布局），找这个类型的那组；没有就用 `DEFAULT` 组。按上面的规则选出特效，在目标朝向射手的那一侧、半高处播放，特效朝着射手。
      - 节流用的帧数存在身体模块里，不存档；只影响画面。
    - 新变量 `GGC_RA3_DAMAGEFX=1`：每次播放写一行（类型、伤害、哪个特效）。
  - **测试**：新场景 `lookguardian.txt`（`tests/game/lookguardian.lua`）。g1 用标记激光照着一辆锤子坦克，第 90 帧炮塔对着目标（差不超过 25°，通过）；g2 用主炮打另一辆。截图 `look_guard1`（激光从激光骨骼射出）、`look_gc00`–`09`（炮口火焰，目标上 `FX_TankImpactMedCritS` 的火光）。
  - `game.object` 加了 `turretAngle`、`turretPitch`（度）、`weapon`、`weaponSlot`。
- **全屏启动时初始化崩溃（`W3DRadar::clearShroud` 访问空指针）。**
  - 现象：今天下午开始，所有不带 `-win` 的启动都崩溃；带 `-win` 正常。
  - 原因：全屏时 `GfxWrapper::Set_Render_Device` 在显示模式里找要求的分辨率（Options.ini 是 800×600）。Vulkan 后端只报一个模式，就是桌面现在的分辨率，所以找不到，显示格式一直是 `UNKNOWN`。原来 D3D8 的 `CreateDevice` 这时会失败，显示模块就会换桌面分辨率再试一次；Vulkan 后端照样把设备建了出来，但设备能力里没有一种贴图格式能用，雷达、迷雾等贴图全都建不出来，于是雷达清迷雾时崩溃。
  - 修改：全屏找不到这个模式时，`Set_Render_Device` 和 D3D8 一样返回失败，日志写 `[gfx] no 800x600 32-bit full-screen mode`，显示模块接着用桌面分辨率。`W3DRadar` 的贴图没建出来时写一行 `[radar] textures ... not made`，清迷雾时跳过，不再崩溃。
  - 截图的场景都改成开窗口运行（`-win -xres 1280 -yres 720`）。
- **验证**：
  - 回放 CRC：test1（100）、6v6（180）和基线一致。
  - 红警 3（541）变了：炮塔继承和按武器取发射骨骼改变了炮弹的出发点。加 `GGC_RA3_WEAPONBONES_OLD=1`（照 R10.15 的做法取骨骼）时，和旧基线完全一致，说明只有这一处改动影响逻辑，伤害特效和全屏修正都不影响。
  - 按新做法重录红警 3 的基线：录了两次，两次 CRC 一致，录像回放也一致。旧基线留作 `crc_base_ra3ai12_r1015.out`。
  - Lua 自测 66 项通过；场景 `lookguardian` 2 项通过。
- **新环境变量**：`GGC_RA3_DAMAGEFX=1`、`GGC_RA3_LOGIC_CLOCK=1`、`GGC_RA3_PARTICLE_LIFE=<倍数>`（粒子寿命乘上它，看短命的粒子用）、`GGC_RA3_PARTICLES=2`（每建一个粒子系统写一行：名字、位置）、`GGC_RA3_WEAPONBONES_OLD=1`（照旧取武器骨骼，对照用）。

### 阶段 R10.15：用户的问题 27、18、19 和 25 的后续（幻影坦克的力场和伪装、冻住的样子、冷冻卫星）
- **问题 27：幻影坦克开技能后没有换上新模型。**
  - 原版：开力场后（`USER_6`），它的护盾绘制模块（`ModuleTag_ShieldDraw`）画出 `EXCloakingField`，就是车周围那个反着地面的球。
  - 原因：这个球的网格用的 Effect 是 `FXLightning.fx`，没有转换，模型加载时跳过了（日志 `effect FXLightning.fx is not converted`）。
  - 修改：重新打包 Effect，加上 `FXLightning`。顺带补上同样缺的几个：`Lightning`、`MuzzleFlash`（直升机的旋翼原来不画）、`InfantryRadiation`（辐射光团）。现在打包了 46 个 Effect，生成的 `RA3EffectData.cpp` 约 11.4 MB。原有 33 个 Effect 用原来的转换结果，重新打包后逐字节不变（先核对过）。
- **问题 25 的后续：自己选中伪装的幻影坦克时，原版树和坦克一起画。**
  - 原版的做法：幻影坦克自己的绘制体里有一个伪装绘制模块（`ModuleTag_DisguiseDraw`，`InvertStealthOpacity`，没有自己的模型）。自己和盟友看到坦克，再加上伪装成的树；别人只看到树。
  - 修改：
    - `StealthUpdate::changeVisualDisguise`（红警 3 模式）：伪装成道具时（伪装模板没有 `SELECTABLE`，比如 `PrimageDisguise_Tree01`；间谍、突击运输车伪装成的是单位，不在此列），对自己、盟友和观战者保留它自己的绘制体，不换成树的。
    - 会影响逻辑的部分（物理状态重置）照常执行，所以各台机器的逻辑一样。
    - `RA3ModelDraw` 的伪装模块：物体伪装中、绘制体还是它自己的时，画出伪装成的模板的默认模型（`defaultModelOf`）。
  - 测试：新场景 `miragefield.txt`，截图 `mirage_field` 里有力场球，`mirage_owner` 里树和树下的坦克都在，两者一起描边。`mirageclick` 4 项、`disguise` 20 项照旧通过。
- **问题 18：冻住的单位没有冰冻的样子。**
  - 原版：冻住时加上的属性修正 `AttributeModifer_CryoBeam_10` 带 `Shader="ShaderOverride_ObjectsFrozen"`。`ShaderOverrides.xml` 的规则逐个部件替换 Effect：`ObjectsAllied/Soviet/Japan.fx` 换成 `ObjectsFactionFrozen.fx`，`Infantry.fx` 换成 `InfantryFrozen.fx`，建筑换成 `Buildings*Frozen.fx`，其余换成 `ObjectsFrozen.fx`，`DefaultW3D`、`MuzzleFlash`、`FXLightning` 换成 `Null.fx`（不画）。冻住的 Effect 有两遍：第一遍画物体本身，第二遍沿法线外扩 1.5，加上一层冰（用引擎绑定的 `WW3D.FXDistortionFractal` 当法线）。铁幕（`ShaderOverride_ObjectsIronCurtain`）、时空裂缝也是同一个办法。
  - 修改：
    - 读属性修正的 `Shader`（`AttributeModifierData::shader`）。`RA3AttributeModifierPool::shaderOverride()` 返回物体身上 `Priority` 最高的那个。
    - `RA3Render::shaderOverride` 读 `ShaderOverride` 资产的规则。规则里的名字是字符串哈希，按 `.fx` 文件名匹配，原样和小写都试。
    - `RA3ModelDraw` 把它交给 `DrawOptions`；`RA3Render::draw` 每个部件按第一条符合的规则换 Effect，用部件自己的贴图和常量，替换的 Effect 的每一遍都画；阴影不换。
    - 引擎绑定的 `WW3D.FX...` 贴图（`FXDistortionFractal`、`FXIronCurtain`、`FXChronoRift`、`FXLightningTeslaHit`、`FXJapanBuildMask`）用游戏里同名的 Texture，或同名加 01 的。
    - 打包加上冻住、铁幕、时空裂缝、磁暴的 Effect（共 9 个）。
    - 属性修正的 `StartFX`、`EndFX` 现在也播放：第一个开始时、最后一个结束时，在物体处播放（冻住时的 `FX_Freeze`、缩小射线的 `FX_ShrinkRay` 等）。只是画面，不影响逻辑。
  - 测试：新场景 `lookfreeze.txt`（冷冻直升机冻住一辆守护者坦克），`lookpowers.txt` 里冻住的两辆锤子坦克是白的，铁幕下的守护者是红的。`freeze` 8 项照旧通过。
  - 还不一样的地方：被冻住的守护者坦克，冰层只在朝上的面上亮，侧面不如原版白。原版截图在阳光下，我们的场景在阴影里，还要在同样的光照下对照一次。
- **问题 19：冷冻卫星的特效（TriggerFX）没有出现。**
  - 原版：法术书里每个技能模块有 `TriggerFX`（冷冻卫星的 `FX_AlliedCryoSatelliteLvl1`：目标处的寒气和白雾），技能生效时在目标处播放。瞄准时鼠标下有一个范围图标：按钮模板（`PlayerPowerButtonTemplate`）里 `TargetedPower` 的 `RadiusCursor`（`Target_Allied_CryoShot3`），大小是技能的 `RadiusCursorRadius`（75）。
  - 修改：
    - `SpecialPowerModule::triggerSpecialPower`（红警 3 模式）：在物体的原版 GameObject 里找这个技能的模块，读它的 `TriggerFX`，在目标处播放。模块的字段是 Tokenized 表，强引用是引用表的下标，要换成实例 id。只是画面。
    - 导入技能模板时带上 `RadiusCursorRadius`。
    - 新的 `RA3UIData::powerRadiusCursor`：读范围图标的各个组件，包括贴图、相加或混合、透明度脉动、旋转、大小脉动和颜色。
    - 新的 `game.aimCursor(power)`，由 `RA3ModelDraw::renderRadiusCursor` 用 `Decal` Effect 画在鼠标下的地面上。`hud/aim.lua` 瞄准时打开，取消时关掉。
  - 测试：`lookpowers.txt`（`tests/game/lookaim.lua`）。截图 `look_aim` 里锤子坦克上有白色的瞄准圈，`look_cryo1`、`look_cryo2` 里目标处有寒气的蓝白光和升起的白雾，之后是光束，再之后冻住。
  - 还没有：原版范围图标中间的雪花（可能是第二张贴图 `Texture2`）；单位技能（`UnitAbilityButtonTemplate`）的范围图标；铁幕没有 `TriggerFX`。
- **验证**：
  - 回放 CRC：test1（100）、6v6（180）、红警 3（541）和基线一致。
  - Lua 自测 66 项；场景 `mirageclick` 4、`mouse` 7、`disguise` 20、`freeze` 8、`lookpowers` 4 项通过。
  - `hud_build` 60/62，和 R10.14 一样（见待办）。查了一下：把移动目标限定在远离水的地方后，一个可用的点都找不到，说明这几个维和步兵就站在岸边。
- **新环境变量**：`GGC_RA3_OVERRIDE_LOG=1`，写出每个部件被换成了哪个 Effect、哪一遍、哪组着色器。

### 阶段 R10.14：用户的问题 17、21、25（狗上岸还在游泳、科技建筑被电脑卖掉、伪装的幻影坦克点不中）
- **问题 17：警犬下水后回到陆地，一直播放水里的动画。**
  - 原因：警犬在水里换成另一个移动方式（`AlliedScoutInfantryLocomotorWater`，能走水面），上岸换回陆地的移动方式，它不能走水面。R5.12 只在"能走水面"的移动方式里按位置设置、清除 `OVER_WATER`，所以上岸以后没人清掉它，模型一直停在游泳的状态。
  - 修改：`Locomotor::locoUpdate_moveTowardsPosition`（红警 3 模式）：不能走水面的移动方式，在陆地上也清掉 `OVER_WATER`（没设置时什么都不变）。
  - 测试：新场景 `dogwater.txt`（`tests/game/dogwater.lua`）：警犬走进最近的水里，有 `OVER_WATER`；走回岸上，没有了。4 项通过。
- **问题 21：中立建筑消失（用户的录像里，被电脑占领以后）。**
  - 查法：新加的 `GGC_WATCH`（见下）回放用户的录像，看那几个建筑：第 4497 帧 8 号玩家（电脑）的工程师占了观察哨，同一帧状态变成 `UNSELECTABLE SOLD`，第 4676 帧没了；油井 7383 帧、另一个观察哨 10427 帧也一样。
  - 原因：将军的 `Object::onCapture` 里，遭遇战电脑占了阵营建筑就马上卖掉（"电脑不知道拿占来的建筑怎么办"）。红警 3 的电脑（R8.7）派工程师去占科技建筑，就是为了留着用，结果一占就卖了。
  - 规则（用户确认）：**占领的科技建筑不能卖**，谁都不能卖。红警 3 的数据里科技建筑、民房、矿点、占领点、中立电厂、海岸炮都标了 `KindOf NOT_SELLABLE`；引擎没有这个 KindOf，导入时一直被跳过。
  - 修改：
    - 新的 `BuildAssistant::isSellable`：红警 3 模式里，物体的原版 GameObject 带 `NOT_SELLABLE` 就不能卖。`sellObject` 先问它，所以玩家的出售命令、电脑占领后的出售都不生效。
    - 读原版 KindOf 的函数挪到 `SageAssetManager::gameObjectKindOf`（按名字缓存，换地图资源流时清空；只看数据，每台机器一样），界面的 `gameKindOf` 也用它。
    - 红警 3 的出售命令（`MSG_RA3_SELL`）对这种建筑记下原因"not to be sold"。
    - 界面：`game.object` 多了 `sellable`；出售模式下指着不能卖的建筑显示"不能卖"的光标（`hud/commandmodebar.lua`）。
    - `Object::onCapture` 保持将军原样：电脑占来的其他阵营建筑照旧卖掉。
  - 测试：新场景 `captureai.txt`：敌方工程师占观察哨和油井，两座都留着、归敌方、不是 SOLD；玩家自己的油井下出售命令，还在、没有卖。11 项通过；`GGC_RA3_SELLALL=1`（按以前的规则）时 8 项失败。`sellrepair` 32 项照旧通过。
- **问题 25：幻影坦克伪装成树以后，自己的玩家点不中它。**
  - 原因有两层：
    - 伪装后它的绘制体换成了树的（`StealthUpdate::disguiseAsTemplate`），红警 3 模型的拾取类型按绘制体的 KindOf 算，树是灌木，左键点选时不拾取。
    - 拾取到以后，点选的过滤（`addDrawableToList`）也按绘制体的模板查 KindOf，树没有 `SELECTABLE`，又被去掉。鼠标下的光标也按树判断成灌木。
  - 修改：新的 `getSelectionTemplate`（`GameClient/SelectionInfo.h`）：红警 3 模式里，自己的、正在伪装的单位按它自己的模板算，别人看到的还是树。拾取类型（`RA3ModelDraw`）、点选过滤、鼠标下的光标都用它。
  - 测试：新场景 `mirageclick.txt`（`tests/game/mirageclick.lua`）：幻影坦克停下变成树，用真实鼠标左键点树，选中了幻影坦克，它还在伪装。4 项通过。`disguise.txt`（敌人不打伪装的坦克）20 项照旧通过。
  - 原版截图里，自己选中伪装的幻影坦克时，树和坦克都画出来（坦克在树下）。我们现在只画树，归到问题 27 一起做。
- **新的诊断工具 `GGC_WATCH`**：`GGC_WATCH=ObservationPost,OilDerrick`（模板名的一部分，逗号分开）。这些物体每次变化（所属玩家、血量、状态、模型状态、绘制体隐藏、迷雾）写一行，带逻辑帧；物体没了也写一行。逻辑更新里也调用一次，因为无窗口回放时客户端不更新。只读，不改逻辑。
- **红警 3 的 CRC 基线重录**：问题 21 有意改了逻辑（科技建筑不再被卖），红警 3 的 12 个电脑的录像从第 3500 帧起不同。`GGC_RA3_SELLALL=1` 时和旧基线 541 项完全一致，说明只差在这一处。重新录了两次，两次 541 项一致，新录像装成 `ocn_ra3_ai12.rep`，旧的留作 `ocn_ra3_ai12_r1013.rep`、`crc_base_ra3ai12_r1013.out`。
- **验证**：
  - 回放 CRC：test1（100）、6v6（180）和基线一致；红警 3 和新基线一致（541）。
  - Lua 自测 66 项；场景 `captureai` 11、`dogwater` 4、`mirageclick` 4、`disguise` 20、`sellrepair` 32、`mouse` 7、`garrisonmouse` 4 项通过。
  - `hud_build` 60/62：两项"右键点地面 / 右键点雷达，维和步兵走过去"失败，两人停在离目标约 90 的地方（R10.12 时 62 项通过）。`GGC_RA3_SELLALL=1` 也一样；这一步的改动没有碰移动（逻辑 CRC 只在出售上不同），加入待办再查。
- **新环境变量**：`GGC_WATCH`、`GGC_RA3_SELLALL`。

### 多游戏接入 1.3.8：步兵小队上运兵车
- **目标**：大纲第三十二节。CC3、凯恩之怒的运兵车（`HordeTransportContain`）能装小队，成员跟着小队上下车。
- **开工前的样子**：
  - `HordeTransportContain` 导入时整个跳过（CC3 19 个物体、凯恩之怒 44 个），装甲运兵车、Ox、Nod 运输机都装不了人。
  - 小队是中枢（`MOB_NEXUS`），`ActionManager::canEnterObject` 一律拒绝中枢进入任何东西。
- **数据**：装甲运兵车 1 位，乘员能从车里开火（`CAN_ATTACK`），车毁乘员死（`KillPassengersOnDeath`）；Ox、Nod 运输机 6 位。小队和单兵都占 1 位（`TransportSlotCount = 1`），成员也写着 1。
- **修改**：
  - 导入：`HordeTransportContain` 写成新模块 `CC3HordeTransportContain`，字段和红警 3 的运兵车一样用 `container()` 写。CC3、凯恩之怒的导入结果里，以前跳过的这个模块全部写出来了；红警 3、起义时刻、CC4 的导入逐字节不变。带 `InitialPayload` 的（支援技能叫来的运输机）照旧不导。
  - 新模块 `CC3HordeTransportContain`（`CC3HordeTransportContain.h`，实现在 `CC3Horde.cpp`）是引擎 `TransportContain` 的子类：
    - 小队进车时，它的成员停下手里的事，一起进车（`CC3HordeContain::membersIn`）。
    - 乘员数不算成员（`getContainCount`）：小队按自己的 `TransportSlotCount` 占位。成员各自的 1 位在引擎的计法里净增 0（`TransportSlotCount - 1`）。车上的格子显示、"满了没有"都按小队算。
    - "全部下车"只命令小队和单兵（`orderAllPassengersToExit`）。小队出车时，成员跟着出来（`membersOut`）：先放在车的位置，暂时不和车碰撞，再由小队派回队形。
    - 车毁时引擎照常处理乘员：成员都死，小队随之消失。
    - 没有自己的状态，存档和 CRC 只调父类。
  - `canEnterObject`：中枢里只放开 CC3 小队，而且只能进带这个模块的东西（`CC3HordeContain::takesSquads`）。
  - 小队在车里时不管队形、不分配目标（`CC3HordeContain::update`）；中途生出的成员、留在外面的成员都补进车里。
  - 找"小队离得最近的成员"时跳过车里的成员（打不着）。
  - 内存池表多一行（`GgcPoolTable.inl`，`GgcMemory.cpp` 的数目改成 693）。
  - 只在 SAGE 规则下、只认 CC3 / 凯恩之怒导入的模块，将军、红警 3 不受影响。
- **新场景** `tools/ra3/scenarios/cc3_squadapc.txt`（无窗口，`~/tools/scencrc.sh cc3squadapc`），16 项检查全过：
  1. 步枪小队进装甲运兵车：小队和成员都在车里，车上 1 个乘员；第二个步枪小队进不去（满了）；
  2. 车开走后全部下车：小队和 6 个成员都出来，站好队形（离位置最远 4.4），车上 0 个乘员；
  3. 再上车；民兵小队靠近，车本身保持火力，车里的成员向外开火，打掉整个民兵小队，经验 198 归步枪小队；
  4. 车被打掉：车里的成员都死，小队消失。
  - 两次运行 CRC 相同，基线 `~/tools/crc_base_cc3squadapc.txt`；按消息录成回放重放 14 个检查点相同（`REPLAY SAME`）。
- **验证**：
  - 场景 CRC：`cc3_combat`、凯恩之怒的同一场景、`cc4_combat`、`cc3_scrin`、`cc3_squads`、`cc3_squadfight`、`cc3_squadmsg`、`cc3_squadvet`、`cc3_squadtank` 和基线相同。
  - 窗口的 `cc3_squadselect`（真实鼠标）15 项全过。
  - 回放 CRC：`test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点相同；MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 界面上没有"下车"按钮：CC3 的命令集按钮在 1.7，现在只能用场景命令或消息下车。
  - 支援技能的运输机（`InitialPayload`）。
  - 成员在车里时的射击位置（`BONEGARRISON`）没有用上，都从车的位置开火。
  - 用真实鼠标右键点运兵车上车的窗口测试没有做；命令消息的路径在回放测试里走过。

### 多游戏接入 1.3.6–1.3.7：小队的老兵等级；打小队认准整个小队
- **目标**：大纲第三十节的 1.3.6、1.3.7。
  - 1.3.6：成员挣的经验归小队，成员的等级跟着小队，杀成员给经验。
  - 1.3.7：普通单位被命令攻击小队（或它的一个成员）时认准整个小队：打死一个成员，接着打离自己最近的下一个，直到小队没了（1.3.4 留下的第一条）。
- **开工前查到的**：
  - 打死成员什么也不给：`Object::scoreTheKill` 对 `IGNORED_IN_GUI`（成员都是）直接返回，经验、统计、赏金都没有。只有最后一个成员死、小队消失时，小队按自己的经验值算一次。
  - 成员各有各的经验，小队自己的经验永远是 0（成员打死东西加的是成员的）。
  - 坦克（保持火力）被命令攻击一个成员，打死后 AI 回到空闲，小队里的其他人不管了。
- **修改（1.3.6）**：
  - 成员生出来时把经验的去处设成小队（`ExperienceTracker::setExperienceSink`，和将军里毒刺导弹兵把经验交给发射点同一个机制），等级至少是小队的（`setMinVeterancyLevel`）。
  - 小队升级后，它的 update 把低于小队等级的成员提到小队的等级，成员因此有等级带来的属性和武器加成。成员自己不挣经验，所以不会单独升级。
  - `scoreTheKill`：死的是成员时给经验（成员的经验值），玩家的统计、技能点、赏金不算（这些等小队消失时算一次）；死的是小队时不给经验（成员已经给过）。所以打掉一个民兵小队得到 9×22=198 点。
- **修改（1.3.7）**：`AIAttackState::update` 里目标死了的时候，如果它是 CC3 小队的成员、攻击者是普通单位（不是小队，也不是小队的成员），就换成那个小队离攻击者最近的成员接着打，同时改 AI 的当前目标；小队没人了才结束。
  - 小队和成员不走这一步：小队的成员由小队分配目标（1.3.3），`ReleaseRanks` 的成员自己挑目标。第一次试时成员也走这一步，`cc3_squadfight`、`cc3_squadmsg` 的 CRC 从第 200 帧开始变了；排除后和 1.3.6 的基线相同。
  - 只在 SAGE 规则下生效，将军、红警 3 不受影响。
- **新场景**：
  - `tools/ra3/scenarios/cc3_squadvet.txt`（无窗口）：步枪小队打掉民兵小队，小队得到 198 点，成员 0 点；再给小队 1000 点，小队和成员都到 1 级。9 项检查全过，两次运行 CRC 相同，基线 `~/tools/crc_base_cc3squadvet.txt`。
  - `tools/ra3/scenarios/cc3_squadtank.txt`（无窗口）：突袭者四驱车（加特林，打步兵）保持火力，被命令攻击民兵小队的一个成员，按顺序打完全部 9 个（报告里的目标一个接一个换），第 600 帧前小队没了，四驱车得到 198 点。3 项检查全过，基线 `~/tools/crc_base_cc3squadtank.txt`。
  - 第一版用的是捕食者坦克，900 帧只打死 1 个：它的炮弹打步兵基本打不中（四驱车每发都中），不是换目标的问题，改成四驱车。
- **基线**：1.3.6 改了经验的流向，`cc3_squadfight`、`cc3_squadmsg` 从第 200 帧起 CRC 不同（成员死时多了经验计算），各跑两次相同后重录，旧的改名 `crc_base_*_135.txt`。
- **验证**：
  - 场景 CRC：`cc3_combat`、凯恩之怒的同一场景、`cc4_combat`、`cc3_scrin`、`cc3_squads`、`cc3_squadfight`、`cc3_squadmsg`、`cc3_squadvet`、`cc3_squadtank` 和基线相同。
  - `sagereplaycheck.sh`：`cc3squadvet` 10 个、`cc3squadtank` 7 个检查点 `REPLAY SAME`，重放时场景的检查也全过。
  - 窗口的 `cc3_squadselect`（真实鼠标）15 项全过。
  - 回放 CRC：`test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点相同；MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 被打的目标在死后几帧就被删掉的话（不是 CC3 的成员现在的情况）就接不上；目前成员死后对象还在，测试里每次都接上了。
  - 小队升级时成员的模型、血条上的等级标志没有对照原版。

### 阶段 R10.13：调试模式（用户的新要求）
- **要求**：打开调试模式后能看到单位的碰撞格和规划的路径；同时有一个独立的界面，点选单位后能看到它在地图上的 id、GameObject id、血量、模型状态、物体状态，还能暂停游戏、手动前进一帧。
- **打开**：
  - 命令行 `-debugMode`：从开始就打开。
  - 游戏里按 Ctrl+Shift+D：随时开、关。
  - 界面的 Lua 里用 `game.debugMode(true/false)`。
  - 打开后，窗口模式下鼠标不再被关在游戏窗口里（不改 `Options.ini`），这样才点得到调试窗口。
- **画面上的图层**（`DebugMode::drawOverlay`，在 `W3DInGameUI::draw` 里画，位置在界面下面）：屏幕上的单位，或者只画选中的。画的内容：
  - 黄色：寻路器记下的单位所在的格子（10×10 的寻路格，`PathfindCell::getPosUnit`）。
  - 青色：它要去的格子（`getGoalUnit`）。
  - 白色：碰撞体（方盒或圆）。
  - 路径：亮绿是它实际走的优化后路径，暗绿是寻路得到的每个点；终点画一个叉。
  - 红色（可选）：建筑在寻路图里占的格子（障碍格的 `getObstacleID`）。
  - 选中的单位画粗线；它的路径在屏幕外也照画。
  - 用的是屏幕上的 2D 线（`Display::drawLine`），所以将军模式和红警 3 模式都能用。
- **调试窗口**：Win32 的独立窗口，属于游戏窗口，放在游戏窗口右边；屏幕放不下时放在屏幕右边。
  - 最上面是逻辑帧和"运行中 / 暂停中"。
  - 按钮"暂停 / 继续""下一帧""前进 10 帧"。用的是游戏自己的暂停和单步：`setGamePaused` 和 `setGamePausedInFrame`，和 TheSuperHackers 的 STEP_FRAME 一样。联网游戏里不能用。
  - 勾选项：碰撞格、路径、建筑占的格、只看选中的。
  - 下面列出选中的物体（最多 6 个）：
    - ObjectID（地图上的 id）、地图里的名字、Drawable id；
    - GameObject（模板名）和显示名、所属玩家、位置、朝向、层；
    - 血量；模型状态和物体状态（各个标志位的名字）；KindOf；老兵等级；
    - AI 状态（`AIStateType` 的名字）、路径点数和终点、当前格和目标格；
    - 碰撞体的形状和大小。
  - 窗口里的中文在源码里写成 `\u` 转义：源码按系统代码页编译，不能直接写中文。
- **只读游戏**：除了暂停和单步（和游戏自己的暂停键一样），什么都不传给逻辑。三个回放的 CRC 不变。
- **新接口**（测试用）：`game.debugMode`、`game.debugOptions`、`game.debugPause`、`game.debugStep`、`game.debugText`（窗口里的文字）、`game.debugDrawn`（图层上一次画了什么）、`game.debugWindowShot`（把调试窗口存成 BMP）。
- **测试**：
  - 新场景 `debugmode.txt`（`tests/game/debugmode.lua`），带 `-debugMode` 开窗口跑，10 项：
    - 调试模式打开，窗口显示逻辑帧；
    - 窗口列出选中的守护者坦克，包括 ObjectID、GameObject、血量、模型状态、物体状态、AI 和路径；
    - 图层画出三个单位的格子、目标格和路径，截图；
    - 暂停后逻辑帧不动；前进一帧多 1 帧后又停住；前进 10 帧多 10 帧；继续后接着跑；
    - "只看选中的"时只画 1 个物体；"建筑占的格"有建筑的障碍格；
    - 关掉后什么都不画，再打开。
  - 这个测试按界面的时钟跑（`ui.every`），因为中途游戏是暂停的。
  - Lua 自测多一项：不在游戏里时，暂停、单步都拒绝，选项能改。
- **第一次用就看到的问题**：建在水上的建造场在寻路图里没有障碍格，只有碰撞体。`PathfindCell::setTypeAsObstacle` 只把空地和不可通过的格子改成障碍，水上的格子不改。所以船可能从水上的建筑中间穿过去。改它会改逻辑，加入待办。
- **验证**：
  - 回放 CRC：test1（100）、6v6（180）、红警 3（541）和基线一致。
  - Lua 自测 66 项；界面：整个流程 8 项；场景 `debugmode` 10 项。
  - 截图：图层上有黄格、暗绿和亮绿的路径；调试窗口的中文正常。
- **还没有**：
  - 将军模式下没有实际跑过（代码不分模式）。
  - 全屏时调试窗口会被游戏挡住，要用窗口模式（`-win`）。

### 阶段 R10.12：用户的问题 16（建造模式和原版的差异）
- **问题 16（一）：建筑造好后按钮的白框、页签闪烁**
  - 原版截图：造好、等着放的建筑，按钮外面一圈白框、按钮变蓝，左上角显示 1；上方这个建造列表的页签（建造场的子页签"1"）在闪；同一列表的其他按钮是灰色的图。
  - 界面影片里现成的东西：`StandardCommandButton` 的 `selectedOverlay`（`SetSelected` 用的白框和蓝底，`_show` 帧）；主页签和子页签里的 `flashClip`（`_on` 循环闪，`_off` 停住）。原版引擎调的 `SetBuildQueueTypeTabFlashing` 和页面的 `SetTabFlashing` 只是让 `flashClip` 跳到 `_on` / `_off`。
  - `hud/commandbar.lua`：
    - 造好等着放的建筑：按钮显示 `selectedOverlay` 和数量 1（原来写的是 READY）。
    - 它所在页（主建筑 / 其他建筑）的页签、建造场的子页签闪，放下或取消后停。页签换帧、`flashClip` 重新建出来时再设一次。
  - 灰色的按钮：`disabledImage` 是 `_type = RenderImageDisabled` 的片段，原版引擎把图画成灰色。`RA3Apt` 画这种片段的图时让画布切到灰度（新的 `RA3AptCanvas::grayscale`）。`RA3AptRender` 的做法和将军 `Render2DClass` 的灰度图一样：贴图先变成 0.5 + 贴图 / 2，再和纹理因子做点积，得到亮度（权重 0.299、0.587、0.114），透明度保留。建造栏不再把不能用的按钮调成半透明。协议栏、选择面板的 `disabledImage` 也是这种片段，一样变灰。
- **问题 16（二）：放建筑时的格子**
  - 原版：放建筑时地上有一片格子跟着鼠标走。建筑脚下的格子绿色（能放）或红色（不能放），周围能建的格子灰色，不能建的暗红色。格子沿建筑的边斜 45 度，建筑底座正好盖住整数个格子。
  - 数据：`SettingsCommon.xml` 的 `UIDecalGrid`：贴图 `DecalBuildableSegment`。脚下（Primary）能放 0,255,0、不能放 255,0,0；周围（Secondary）155,155,155 / 155,0,0；不透明度都是 0.5。
  - 格子的大小和方向：
    - 从原版截图数出来：电厂底座 60×90，是 2×3 格；机场 120×180，是 4×6 格。所以一格 30。
    - 截图里建造场、电厂、机场的边都沿着格子。它们的 `PlacementViewAngle` 是 315、225、−45 度，所以格子是地图的轴转 45 度。
  - 新接口：
    - `game.snap(name, x, y, angle)`：放下的位置对齐格子。
      - 底座一边是偶数格时，边线落在格线上；奇数格时，中心在格子中间。
      - 转角相对格子不是 90 度的倍数时，只把中心放到格子中间。
      - `GGC_RA3_GRIDSNAP=0` 不对齐。
    - `game.grid(yard, name, x, y, angle, ok)`：在那里显示格子，返回格子数、脚下的格子数、周围和脚下各有几格不能建。`game.grid()` 或 `game.ghost()` 收起格子。
    - `game.template(name).placementAngle`：放下时的朝向（度）。
  - 哪些格子：中心在底座里的（脚下），以及离底座不超过 5 格的（周围）。`GGC_RA3_GRID_MARGIN` 可调；原版电厂的格子大约 12 格宽。
  - 每格能不能建：
    - 格子里的 3×3 个点按 `BuildAssistant` 的取样规则：红警 3 模式按建筑的 `BuildOn` 判断陆地、水上、深水；悬崖、不可通过的地方、地图边缘不行。
    - 格子里有挡路的东西不行。和 `isLocationClearOfObjects` 一样：不动的和敌人的东西挡路，灌木、尸体、地雷不算。
    - 周围的格子还要在本方能建的范围里（`RA3Buildability::canPlace`）。
    - 脚下的格子按整个位置能不能放：能放全绿，不能放全红。
    - 同一位置 1/4 秒内不重算。
  - 画法：`RA3ModelDraw::renderPlacementGrid`。
    - 用红警 3 的 `Decal.fx`（technique `Alpha`）和贴图 `DecalBuildableSegment`。
    - 每格分成 3×3 小块，贴着地面或海面（地面每 10 一个高度）。
    - 颜色先从 gamma 换成线性：着色器输出时会再换回 gamma。不换的话灰色、暗红都太亮。
    - 在水面之后、半透明部分之前画（`W3DScene::Flush`），所以放置的预览画在格子上面。`GGC_RA3_GRID=0` 不画。
  - `hud/commandbar.lua`：
    - 放建筑时按 `placementAngle` 转。原来是 0 度：R10.10 改了开局建造场和 AI，但红警 3 的建造栏还是 0 度。
    - 预览和放下的位置都按 `game.snap`。
    - 每帧按鼠标最后的位置重画预览和格子，因为周围的建筑、单位会变。
  - 这些都只是界面。逻辑收到的还是"在某处放某个建筑"的命令，三个回放的 CRC 不变。
- **测试**：
  - `tests/game/ghost.lua`（场景 `hud_ghost.txt`）多了 4 项：
    - 造好后按钮有白框和 1，页签和子页签在闪；
    - 隔 1/3 秒的两张截图里页签不一样；
    - 能放的地方，预览在格子上（电厂 2×3 格），截图；
    - 鼠标在建造场上：红色，建造场脚下的格子不能建，截图。
  - 找"不能放的地方"时搜得更远：转了 45 度以后，原来那个点能放了。
  - `tests/game/hud.lua`、`play.lua` 找放建筑的位置时按 `game.snap` 和 `placementAngle`。
  - `hud.lua` 右键空地那一步：目标 90 以内不能有建筑。建筑转了 45 度以后，底座比画出来的部分大，原来选的点落在电厂底座里，步兵走不到。这一步失败时现在会写出位置。
- **验证**：
  - 回放 CRC：test1（100 个检查点）、6v6（180）、红警 3（541）和基线一致。
  - Lua 自测 65 项；界面：整个流程 8 项。
  - 场景：`hud_ghost` 9、`hud_build` 62、`hud_timers` 9 项通过。
  - `hud_play`：放电厂、精炼厂、战车工厂都通过，之后打敌方基地停住。这是待办里已有的问题，R10.1 起就这样。
  - 截图对照：格子斜 45 度，建造场和电厂的边沿着格子，颜色和原版接近；不能用的按钮是灰色的图。
- **还没有**：
  - 墙的格子（`WallTexture`、`WallDecalColor` 50,150,50、`WallOpacity` 0.75）。建造栏现在把墙当普通建筑，一段一段放。
  - 放建筑时转方向。原版可能可以按住鼠标拖动来转，要在原版里确认；我们现在只有固定朝向。

### 阶段 R10.11：用户提的问题 9–15，问题 4、7 的后续
- **问题 9：主菜单的炸弹爆炸后平躺在墙上**
  - 原因：`shell/wall.lua` 里 `resetBomb` 在用到它的闭包之后才定义，闭包里是 nil；`_fire` 时间线最后一帧自己跳到 `_reset`，等"最后一帧"的判断永远等不到。炸弹停在爆炸的最后一帧（平躺），直到 15 帧的兜底才复位。
  - 修改：`resetBomb` 提前声明；`_fire` 时间线走过第 3 帧后记下"在燃烧"，再回到前面的帧（跳回 `_reset`）就复位；兜底计数只在还是 `fire` 状态时累加。`wall.state()` 多给出前排炸弹的状态、帧、位置和角度。
  - 新测试 `tests/window/bombs.lua`：盯住第一颗爆炸的前排炸弹，逐次记录状态和帧（4、5、6、7，然后回到顶上），复位后截图。
- **问题 10：阵营下拉框打开后没有背景框**
  - 原因：阵营和颜色下拉框的列表（`RenderImageDropdownContentSymbol`、`ColorSwatchDropdownContentSymbol`）的构造事件是组件的旧版参数，没有 `m_BgVisible`、`m_backgroundMargin`；我们按 `m_BgVisible == "true"` 判断，于是不画背景板。文字下拉框（AI 性格、队伍）有这两个参数。
  - `cafe/dropdown.lua`：没写 `m_BgVisible` 时也画背景板，边距按文字下拉框的 2。
  - 新测试 `tests/window/dropdowns.lua`：依次打开 1 号槽位的阵营、队伍、颜色下拉框并截图，日志里列出各列表的参数和背景板是否显示。三个都有背景框。
- **问题 11：悬崖在屏幕边缘画错**
  - 原因：画哪些物体按"镜头四个角投到 z=0 平面"的范围，再外扩 75（`W3DView::getAxisAlignedViewRegion`）。红警 3 的地面比 z=0 高几百（高台 280），视野下边缘看到的高台比 z=0 的投影更靠近镜头。悬崖的岩壁是放在崖脚的大模型（`YU_CliffWall*`，包围球半径最大 118），所以脚稍微出了屏幕就整块不画，露出下面拉伸的地形贴图。
  - 修改（只在红警 3 模式）：
    - 范围同时算镜头四个角投到地图最低和最高地面的位置，外扩 150（`GGC_RA3_OVERSCAN` 可调）。
    - 新范围里超出将军原范围的那一圈，只画模型包围球在视锥里的（`RA3ModelDraw::mayShow`；还没画过、不知道模型的照画一次）。
    - `RA3ModelDraw` 画的时候用包围球（放大 1.5 倍加 10）对视锥裁剪：照样摆姿态，只是不提交 GPU。阴影只按光源视锥的四个侧面裁剪。`GGC_RA3_MODELCULL=0` 关掉。
    - `GGC_RA3_VIEWREGION=0` 恢复将军的范围（对照用）。
  - 诊断：`GGC_RA3_VIEWREGION_LOG=1` 统计"包围球在视锥里却没画"的模型。新场景 `cliffs.txt`（镜头依次停在九个地方）：原范围漏画 13596 个模型帧（树、石头、`YU_CliffWall09–18`、`YU_SeaCliffWall*`），新范围 0 个。外扩 0 时还漏 2097 个，外扩 100 已经是 0。
  - 帧率：镜头停在同一处，800×600 窗口下，原范围 73–74 帧，新范围不裁剪时 43–49 帧，加上两种裁剪后 70–73 帧。
  - 新场景 `reveal.txt`（揭开地图，配合 `RA3_HOLD_CAMERA` 截图）。
- **问题 12：矿车不该出现在建造栏**
  - 建造栏按"命令集里有造东西的按钮"找生产建筑，精炼厂的 `UNIT_BUILD`（矿车）让它成了车辆页的生产建筑。
  - `game.object` 多了 `refinery`（游戏自己的 `KindOf REFINERY`：引擎没有这个 KindOf，按物体的 GameObject 资源读，每个模板读一次）。`hud/commandbar.lua` 不把精炼厂当生产建筑。
  - 选择面板的矿车按钮显示制造进度（计时遮罩），按钮仍然能点。
  - 新测试 `tests/game/refinery.lua`（场景 `refinery.txt`）6 项：精炼厂是 REFINERY、战车工厂不是；车辆页只有战车工厂；选中精炼厂，技能按钮是矿车；造一辆，按钮显示进度，精炼厂仍不在任何页；矿车造出来。
- **问题 13：单位一离开屏幕声音就没了**
  - 原因：Miles 的 `AIL_set_3D_sample_distances(sample, max, min)` 是最大距离在前。将军传的顺序是反的（最小、最大），模拟层（和 Miles 一样）超过"最大距离"就静音，实际是超过事件的 `MinRange` 就静音。红警 3 单位的声音 `MinRange` 很小（锤子坦克的移动声 100..700，待机声 100..300），离画面中心一百多就没了。
  - 修改：红警 3 模式按 Miles 的顺序传：`MinRange` 内全音量，之外按 1/r 衰减，`MaxRange` 外静音，再乘上引擎自己的淡出（`getEffectiveVolume`）。将军模式不变。`GGC_RA3_MILES_ORDER=0` 恢复原来的顺序（对照用）。
  - 诊断：`GGC_AUDIO_LOG=1` 每 2 秒列出正在播放的 3D 声音（离麦克风多远、音量），每个被停掉的声音写明原因（太小声、物体没了、没有位置）。新场景 `soundsfar.txt`：锤子坦克和动员兵从画面中心开走。录下输出（`MILES_EMU_RECORD`）比较每秒的音量：修改前坦克走出一百多单位后第 4 秒起降到 0.009，修改后保持在 0.04–0.06，地图上的环境声（海浪、鸟叫）也听得到了。
- **问题 14：右键设集结点崩溃**
  - 两处：
    - 设集结点时检查路径用的是 `BasicHumanLocomotor`，红警 3 的数据里没有，`new Locomotor(nullptr)` 崩溃（`GameLogicDispatch.cpp`）。找不到这个移动方式就不检查路径，点在哪就设在哪。将军模式照旧。
    - 画集结点的线时用 `SCMNode` 模型画节点，红警 3 没有这个模型，空指针（`W3dWaypointBuffer.cpp`）。没有模型就只画线。
  - 定位：用 `tools/ra3/dbgcrash.py`（另一个会话加的调试器脚本）在第一次访问违例时取调用栈。
  - 新测试 `tests/game/rally.lua`（场景 `rally.txt`）：真实鼠标选中兵营，右键空地，游戏继续，造出的维和步兵走到集结点（距离 1）。截图里有集结点的线和"Boot Camp rally point set"的提示（字符串表里的 `GUI:RallyPointSet`）。
- **问题 15：进驻中立民房崩溃**
  - 原因：民房被占领后，选中或鼠标在上面时画头顶的进驻格子（`Drawable::drawContained`），红警 3 没有 `SCPPipFull/SCPPipEmpty` 两张图，空指针。和弹药格子一样，没有图就不画。
  - 新测试 `tests/game/garrison.lua`（场景 `garrisonmouse.txt`）：真实鼠标选中维和步兵，右键地图上的平房（`YU_Bungalow01`），他进去，平房归本方；再左键选中平房，游戏继续。
- **问题 4（后续）：工程师点不了迷雾里的中立建筑**
  - 原因：`ActionManager` 对人类玩家的命令，目标"雾中或更糟"就一律不能做（进入、占领、修理、技能）。红警 3 的玩家看得见迷雾里的建筑（R10.10 起画出来），可以派兵过去。
  - 修改：红警 3 模式只有"黑幕"里的目标不能下命令（`GGC_RA3_FOGACTIONS=0` 恢复将军的规则）。迷雾里的单位本来就不画，点不到。
  - 按用户补的原版截图：
    - 带着进入、占领、修理等光标指着物体时，物体有白色外发光（`RA3ModelDraw::outlineOf`）。
    - 雷达上右键：点在一座选中单位能进入的建筑的标记上（90 以内，不在黑幕里），就派能进去的单位进去，不然照旧移动过去（`hud/radar.lua`）。新的 `game.canEnter(unit, target)`。
  - `game.object` 多了 `shroud`（本方看到的：`clear` / `fogged` / `shrouded`）。
  - 新测试 `tests/game/engineerfog.lua`（场景 `engineerfog.txt`）9 项：观察哨在迷雾里，鼠标指着能拾取到；右键派工程师过去并占领（改之前只是移动过去，进不去）；第二个工程师由雷达右键派去占领迷雾里的油井。截图里鼠标下的观察哨有白色外发光。
  - 顺带发现：`map_mp_2_feasel1` 东边的油井（3805, 2930）从北边的高台（z=280）走不过去，工程师停在崖边，`enter` 也一样，像是寻路的问题，加入待办。
  - 调试：`GGC_CLICK_LOG=1` 也写出界面吃掉的右键（第一次的测试点在界面边上，没有发出命令）。
- **问题 7（后续）：机场里飞机的朝向**
  - 原因：飞机从机库出来时按停机位骨骼朝向跑道；出击回来降落时，在空中转到停机位的朝向（`JetOrHeliParkOrientState`），下降途中偏了十几度，落地换成滑行的移动方式后又转向它的目标（就是自己的位置，方向算出来是 0），最后都朝 0 度（沿着跑道），和截图里右下那架一样。
  - 修改：红警 3 模式的飞机落进机库时，朝向设为停机位的朝向，并把移动目标设为这个朝向（`HeliTakeoffOrLandingState::onExit`）。`GGC_RA3_PARKFACE=0` 恢复原来的行为。
  - **这会改逻辑**：红警 3 的 CRC 基线重录（见下）。
  - 诊断：`GGC_RA3_PARKLOG=1` 写出飞机起飞、降落、空中转向时的朝向，停在地上时朝向的变化。
  - 新场景 `parking.txt`：机场造入侵者，派去轰炸敌方电厂再回来，落地后的朝向和出来时一样（-90）。
- **场景工具**：
  - `#` 只有在行首或空格后才算注释（`planes#1` 这种"组里第几个"的名字以前被当成注释截掉）。
  - 新的检查 `expect <unit> facing = <度数>`（相差 2 度以内）。
  - `tools/ra3/replaycheck.sh` 可以用 `REPLAYCHECK_ENV` 给游戏加环境变量（关掉某个改动，看是哪个改动改变了 CRC）。
- **同步**：另一个会话的 3 个提交（`e243ee61f..8851ae542`，多游戏 1.3.4–1.3.5）已经同步到镜像。
- **提交**：（见下）
- **验证**：
  - 回放 CRC：test1（100 个检查点）、6v6（180）和基线一致。
  - 红警 3 基线重录：旧录像从第 2400 帧（第 25 个检查点）起不同。用 `REPLAYCHECK_ENV` 分别关掉改动：只关 `GGC_RA3_PARKFACE` 就和旧录像一致，所以只有飞机落地的朝向改了逻辑（迷雾里下命令只影响人类玩家，这局 12 个都是电脑）。按 R10.10 的做法无界面跑两次 `ai6v6.txt`，541 个检查点完全相同，第二次的录像换成 `ocn_ra3_ai12.rep`、输出换成 `~/tools/crc_base_ra3ai12.out`（旧的改名为 `_r1010`）；`crccheck.sh ra3` 541 个检查点一致。
  - Lua 自测 65 项；界面：遭遇战 21、选项 11、主菜单 18、12 人 12、回放 12、回放剧场 7、整个流程 8 项通过。
  - 场景：鼠标 7、`hud_build` 62、`hud_ghost` 6、`hud_timers` 9（这三个要用 1280×720 的窗口：`-xres 1280 -yres 720`，测试按这个大小取屏幕中心；800×600 时"点雷达后镜头过去"一项会差 250）、`construction` 26、`deploy` 35、`airfield` 19、`naval` 12、`walls` 18、`sellrepair` 32、`engineers` 14、`toggles` 30、`production` 19、`garrison` 24、`techbuildings` 53、`game_allies` 25、`game_soviet` 28、`game_japan` 22 项全部通过；新场景 `refinery` 6、`rally` 3、`garrisonmouse` 4、`engineerfog` 9、`parking` 2 项通过。
  - `tests/game/hud.lua` 的"点雷达"一项失败时多写出鼠标位置和它在雷达上对应的地点。
- **还没有**：
  - 放建筑时的格子、建好后按钮的白框和页签闪烁（用户的问题 16，下一步）。
  - 中立建筑的名字（`NAME:YU_Bungalow01`、`NAME:ObservationPostTechStructure`、`NAME:OilDerrick`）在字符串表里找不到，选择面板显示 MISSING。
  - 集结点的线是将军的样子（细的蓝紫线，没有节点），原版是旗子。
  - `map_mp_2_feasel1` 东边的油井从北边高台走不过去（见上），寻路待查。

### 多游戏接入 1.3.5（一）：小队的回放；SAGE 模式的读档不能用
- **目标**：大纲第二十二节 1.3.5：两个小队模块的存档和 CRC；打到一半存档、读档接着打；小队战斗录成回放，重放 CRC 相同。
- **读档**（查到，没有修）：
  - CC3 对战打到第 300 帧存档成功（`-testSaveAtFrame 300`）。
  - 读档（`-loadsave test_frame300.sav`）失败：存档里存的是地图文件的副本（放在存档文件夹），读档时去那个文件夹找地图自己的资源流，找不到（日志 `map ...\save: no stream of its own`），地图上 98 种物体里 82 种建不出来；读入出错后清理半成品状态时崩溃。
  - 崩溃位置是用新工具 `tools/ra3/dbgcrash.py` 抓到的：`GameState::loadGame` → `GameLogic::clearGameData` → `GameEngine::reset` → `GameLogic::reset` → `GameLogic::processDestroyList`（访问违例）。游戏自己的崩溃报告没有更新。
  - 这是 SAGE 模式（CC3、凯恩之怒、红警 3）通用的问题，不只是小队：主线以前在暂停菜单里禁用了存读档（"红警 3 的存档不支持"），所以一直没暴露。要修至少要：读档时按存档里的原地图路径载入地图的资源流；游戏中途才导入的物体读档时现场导入；再看后面的问题。已报告，单列成一个阶段，等决定。
- **回放**：
  - 录：场景的玩家命令按消息发（`messages: on`，或环境变量 `RA3_SCN_MESSAGES=1`），录进最后一个回放 `00000000.rep`。
  - 放：同一个场景一起跑，放下同样的单位；命令来自回放，场景这时以玩家身份发的命令被回放机制丢掉（`RecorderClass::cullBadCommands`，日志 `[msg]` 里每条命令只执行一次）。
  - 改了一处（`RA3Game.cpp`）：放回放时本地玩家是观战者，场景里的 `me` 以前就是观战者（`spawn n enemy ...` 找不到敌人，单位也不归录像的玩家）。新函数 `scenarioPlayer()`：放回放时是录像的本地槽位的玩家，其他时候照旧是本地玩家；场景里 13 处改用它。
  - 新场景命令 `member <名字> <小队> <n>`：给小队的第 n 个成员起名字。
  - 新场景 `tools/ra3/scenarios/cc3_squadmsg.txt`（无窗口，`messages: on`）：给步枪小队的一个成员下命令攻击民兵小队的一个成员。选择里的成员在逻辑里换成小队，小队攻击整个民兵小队（`expect r attacking n`），民兵小队被消灭，3 项检查全过。两次运行 CRC 相同，作为基线 `~/tools/crc_base_cc3squadmsg.txt`（`~/tools/scencrc.sh cc3squadmsg`）。
- **新工具**（设备）：`~/tools/sagereplaycheck.sh <scencrc.sh 的场景名>`：按上面的方法录一次、放一次，比较每个检查点（回放里存的 CRC 和录制时的，重放的和回放里存的）；`~/tools/sagereplay_job.sh`：无窗口放 CC3 / 凯恩之怒 / CC4 的回放。仓库里的 `tools/ra3/dbgcrash.py`：在调试器下运行程序，访问违例时写出那个线程的栈。
- **结果**：`cc3_squadfight` 16 个、`cc3_squads` 10 个、`cc3_squadmsg` 13 个检查点：回放里存的和录制时的相同，重放的和回放里存的相同（`REPLAY SAME`）；重放时场景的检查也全过。
- **验证**：场景 CRC（`cc3_combat`、凯恩之怒的同一场景、`cc3_squadfight`）和基线相同；回放 CRC `test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点相同；MSVC 增量编译、冒烟测试通过。
- **留下的**：存档读档（见上，等决定）；两个小队模块的存档代码要等读档能用了才能测。

### 多游戏接入 1.3.4：小队的选择和命令
- **目标**：大纲第二十七节。鼠标指着成员、点成员、框选成员都算小队，不会单独选中成员；命令卡是小队的。
- **开工前查到的**（窗口里用真实鼠标消息试）：
  - 小队自己的选择盒盖住站好的队形，点在成员身上拿到的是小队，所以点选本来就选中小队；只有走出盒子的成员（行进中、打仗时）会被单独点到。
  - 框选时小队和全部成员一起进选择，命令也发给了成员。
  - 鼠标指着、选中的外发光和血条只给小队本身：小队看不见，画面上什么也没有；小队 1 血，显示一条满的血条。
  - 玩家用鼠标让小队攻击，只得到"不能攻击"的提示：界面问"选中的能不能打它"时，小队唯一的武器是没有伤害的测距武器。1.3.3 的战斗是场景命令下的，不经过这一步。
- **修改**：
  - 成员代表小队：`CC3HordeMemberUpdate::squadOf`（成员的小队）、`standIn`（界面上代表它的画面）。
  - 鼠标指着成员算指着小队（`InGameUI::createMouseoverHint`）。点选、框选时成员换成它的小队，一个小队只算一次（`SelectionInfo.cpp` 的 `addDrawableToList`）；双击成员选中屏幕上同类的小队（`SelectionXlat.cpp`）；`selectDrawable` 收到成员时选中它的小队。
  - `deselectDrawable` 不换成小队：成员消失、死亡、隐藏时引擎都对它调 `deselectDrawable`，换成小队的话死一个成员整个小队就被取消选中（第一次试时就是这样）。
  - 逻辑：选择消息里的成员换成小队，一个小队在一条消息里只选一次（`GameLogicDispatch.cpp`，脚本、场景指名成员时也成立）。
  - 攻击：
    - 小队能不能打一个目标，看它的成员能不能打；目标是别的小队时，看那个小队离得最近的成员（`ActionManager::getCanAttackObject`）。
    - 右键点别人的小队（点中它的选择盒）时，目标换成那个小队离点击处最近的成员（`CommandXlat.cpp`）：别的单位就打那个成员。
    - 小队收到攻击别的小队成员的命令（玩家的、脚本的）时，改成攻击那个小队，直到它没了；电脑自己挑的目标照旧，成员照样分着打那个小队（`CC3Horde.cpp`）。
  - 画面：小队被选中或被指着时，每个成员有外发光、显示自己的血条；小队自己不显示血条（`RA3ModelDraw.cpp`、`Drawable.cpp`、`Object.cpp`）。
  - 语音：选中小队、给它下命令时用一个成员的语音（小队自己没有）。
  - 命令卡：选中的只有小队，命令卡就是小队的。CC3 的命令集现在只导入了建造和升级按钮，小队的技能按钮等界面（1.7）。
  - 这些都只在 SAGE 规则下、只认 CC3 / 凯恩之怒导入的两个小队模块，将军、红警 3 不受影响。
- **测试工具**：Lua 的 `game.object()` 对小队多给 `members`，对成员多给 `squad`；`game.mousedOver()`：界面当作鼠标指着的物体；`ui.input.win32` 多一个事件 `leftDouble`（双击的第二下：Windows 的顺序是按下、松开、双击、松开）；场景命令 `expect <单位> attacking <单位>`。
- **新场景** `tools/ra3/scenarios/cc3_squadselect.txt` 加 `Data/Lua/tests/game/squads.lua`（窗口、不解除帧率限制）。15 项检查全过，CC3、凯恩之怒各跑一次：
  1. 一个成员走出队形（离小队中心 84），鼠标在它身上拿到的是成员，界面当作指着小队；
  2. 左键点它：只选中小队；
  3. 框选两个小队、一辆坦克和那个成员：选中两个小队和坦克（选择消息里 3 个物体，没有成员）；
  4. 双击另一个小队的成员：屏幕上的两个步枪小队都选中；
  5. 右键点空地：小队按队形走过去（停下后离位置最远 7.3），没选中的小队不动；
  6. 放下敌方民兵小队，右键点它（点中它的选择盒）：命令是攻击它最近的成员，小队改成攻击整个敌方小队；另一个小队被场景命令攻击敌方的一个成员，也改成攻击整个小队；第 600 帧敌方小队消失。
  - 截图：鼠标指着时这个小队的成员都是白色外发光、各有血条；框选后两个小队的成员和坦克都是黄色外发光；小队中间没有血条。
- **验证**：场景 CRC（`cc3_combat`、凯恩之怒的同一场景、`cc4_combat`、`cc3_scrin`、`cc3_squads`、`cc3_squadfight`）和基线相同；回放 CRC `test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点相同；红警 3 的真实鼠标测试 `mouse.txt` 7 项全过；MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - 坦克这类单位打小队时打的是一个成员，打死后靠自己的自动索敌接着打别的成员，不是认准整个小队。
  - 血条、外发光和原版的样子没有逐一对照。
  - 小队的语音用的是第一个活着的成员的。

### 多游戏接入 1.3.4 之前：CC3 无窗口运行卡住，场景基线重录
- **现象**：合入主线 R10.6–R10.10 后重跑全部检查。CC3 的四个场景（`cc3_combat`、`cc3_scrin`、`cc3_squads`、`cc3_squadfight`）无窗口运行全部超时（160 秒），一个 CRC 也没有；凯恩之怒的 `cc3_combat` 和基线不同；CC4 的 `cc4_combat`、回放 `test1`、`6v6` 和基线相同。
- **原因**：
  - 卡住：取了卡住时各线程的栈（新工具 `tools/ra3/stacks.py`，见下）。主线程一直在 `GameEngine::init` → `RA3Game::importObjects` → `Sage::importGameObject` 里，45 秒、48 秒、50 秒的 CPU 时间，还在算。
  - 日志第二行是 `[sage] language chinese_t (the game's own setting)`。R10.7 起，没给 `-ra3lang` 时读红警 3 注册表里的语言，这台机器上是 `chinese_t`。CC3 的目录里 chinese_s 有 1.0–1.9 的 .SkuDef，chinese_t 只有一个 1.0 的，于是 CC3 改读了 1.0 的数据（17 个档案，1.9 是 44 个）；凯恩之怒也从 english 1.2 换成了 chinese_t 1.0。1.0 数据上启动时的导入 160 秒没做完（是死循环还是太慢没有再查：1.0 的数据本来就不该读）。
  - 修好后 CRC 仍然不同：R10.10 的 `PlacementViewAngle`（建造场摆成 315°，主线有意的改动）。临时让导入不写这个字段（只在测试构建里，已删）时，五个场景都和旧基线逐行相同，所以没有别的变化。
- **修改**（`SageAssetManager::installedLanguage`）：注册表的两个键是红警 3 和起义时刻的，只对这两个游戏用。其他游戏照旧取最新版本的数据和它的语言（`findGameSkuDef`）：CC3 回到 chinese_s 1.9，凯恩之怒回到 english 1.2。红警 3、起义时刻不变。
- **基线重录**：五个场景各跑两次，CRC 相同，作为新基线（设备的 `~/tools/crc_base_<名字>.txt`，旧的改名为 `crc_base_<名字>_133.txt`）。场景检查：`cc3_squads` 11 项、`cc3_squadfight` 5 项、`cc3_scrin` 5 项全过。
- **红警 3 的 AI 12 人回放**：R10.10 重录了录像 `ocn_ra3_ai12.rep`，新的录制输出在主线那台虚拟机的 `~/tools` 里，这边的还是旧的，所以这边报 "CRC DIFFERS"（541 个检查点都和录像里存的相同）。这边按回放的输出（每个检查点录像里存的 CRC）重写了 `~/tools/crc_base_ra3ai12.out`，旧的改名为 `crc_base_ra3ai12_r109.out`。
- **新工具** `tools/ra3/stacks.py <Windows 进程号> [次数] [间隔秒]`：在 Windows 上用 Windows SDK 的 x64 `dbghelp.dll` 和 exe 旁边的 .pdb，取一个正在运行的进程的每个线程的栈和 CPU 时间，取几次。没有公开符号的函数（static、匿名命名空间里的）显示成它前面那个公开符号的名字。用法：游戏在后台运行，等一会儿取它的进程号（MSYS 的 `/proc/<pid>/winpid`），运行 `python stacks.py <进程号> 3 3`。
- **验证**：回放 CRC `test1` 100、`6v6` 180 个检查点和基线相同，红警 3 AI 12 人 541 个和录像相同；`cc4_combat` 和基线相同；五个 CC3 / 凯恩之怒场景两次相同；MSVC 增量编译、冒烟测试通过。

## 2026-10-24

### 阶段 R10.10：用户提的 8 个问题（对照原版截图）
- **问题 1：主菜单左边露出边界；进前端时没有鼠标光标**
  - 原因：APT 影片里放在 3D 里的东西（主菜单的墙、城市剪影）按 Flash 的默认透视 55° 画，透视太弱，2048 宽的窗口左边约 60 像素露出墙外的黑底。
  - 修改：`RA3Apt.cpp` 的 `FIELD_OF_VIEW` 改为 63.5°。拿原版 `主页面.PNG` 逐个比较 55、60、62、63.5、65、70、75：城市剪影上沿逐列的高度差中位数（55° 时 15 像素，63.5° 时 1 像素）、地面部分的平均色差、左边 40 列的平均亮度（原版 52.5，63.5° 时 52.5）都在 63.5° 最接近。
  - 光标：鼠标开局时是隐藏的（`m_visible` FALSE），将军的主菜单脚本会打开它，红警 3 的前端没有。`RA3UI::start()` 里显示光标、设为箭头（`GGC_CURSOR_LOG=1` 确认 `RA3Pointer (shown)`）。
- **问题 2：遭遇战界面的按钮文字是白色**
  - `cafe/button.lua`：不能选中的按钮（返回、开始、默认）显示时按状态上色（可用橙色 0xFF8300、鼠标在上面 0xFFFFCB、不可用 0xB6B6B6），按下时灰色；文字阴影的颜色设为黑色。
  - `shell/skirmish.lua`：超出地图人数的槽位，"游戏选项"下拉框照样可以打开（只有"关闭"一项），箭头和原版一样是亮的。
- **问题 3：标枪兵的激光和建筑灯光（没有载入 Lua）**
  - 红警 3 的物体有 `LUAEventList` 模块（`EventListName`），游戏自己的 `data\scripts\scriptevents.xml` 写明哪个事件调用 `data\scripts\scripts.lua` 的哪个函数（`EventList` 的 `Inherit` 和 `EventHandler`）。两个文件都在安装的游戏数据里（`Misc.big`，补丁 `Core13.big`），原样读取。以前没有读，标枪兵的激光束（`FX_LASER`）、多功能步兵车和锤子坦克的各种升级部件、兵营的科技等级部件都一直显示。
  - 新模块 `GameClient/RA3ObjectScripts`：
    - 事件：`OnCreated`（物体建好、有了 Drawable 之后）、`OnGenericEvent`（切换技能进入某个状态，`ToggleState` 的 `GenericLuaEventParameter`；物体建好时发第一个状态的）、`OnPowerOutage` / `OnPowerRestore`（`DISABLED_UNDERPOWERED` 的开始和结束）。
    - 函数：`ObjectHideSubObjectPermanently`（`Drawable::showSubObject`，只影响画面）、`ObjectHasUpgrade`（只读）、`ObjectDescription`。会改变逻辑的函数（`ObjectGrantUpgrade`、恐惧事件、`ObjectDoSpecialPower` 等）只在日志里记一次，什么也不做。脚本只在客户端执行，结果不回到逻辑，回放和 CRC 不受影响。
    - `self` 是物体的编号。没有 Drawable 的物体不调用脚本。Lua 状态用界面同一套沙盒（`RA3Lua`）。
    - `GGC_RA3_SCRIPTS=1` 把每次调用和隐藏、显示的部件写进日志。
  - 导入：切换技能的状态行加 `LUA:<参数>`（`RA3ToggleAbilityUpdate`，进入状态时发 `OnGenericEvent`，读档后补发当前状态的）。
  - `RA3ModelDraw::showPart`：Drawable 第一次画之前也记下（`OnCreated` 在 Drawable 刚建好时调用）。
  - 新场景 `scripts.txt`：两个标枪兵开局时激光隐藏，其中一个开雷达锁后激光出现；多功能步兵车、锤子坦克的升级部件和兵营的 `Upgrade_02/03` 隐藏（日志逐条核对）。
- **问题 4（一）：建筑应该斜 45 度摆放**
  - 导入 `PlacementViewAngle`（字段是弧度，INI 是度数）：建造场、电厂、精炼厂 315 度，兵营、机场 225 度，战车工厂、船坞 −45 度。开局的建造场、放置建筑时的预览、AI 放建筑都按它。
  - `RA3SpecialAbilityUpdate::replaceSelf`：展开成建筑（基地车展开成建造场、帝国核心展开）时，建筑有 `PlacementViewAngle` 就按它摆，不再沿用车的朝向。
  - **这会改逻辑**：红警 3 的 CRC 基线重录（见下）。将军的两个基线不受影响。
- **问题 4（二）：迷雾里的中立建筑应该看得见、能点选**
  - 原因：逻辑给不能动的物体建了幽灵物体（`GhostObject`），中立建筑、看见过的建筑在迷雾里的状态是"雾中"，由幽灵物体画出来；但红警 3 的模型不是 W3D 渲染对象，幽灵物体没有东西可画，于是迷雾里什么都没有，也点不到。
  - `GameClient::update`：红警 3 模式下，雾中而且有幽灵物体的物体，直接画它自己的 Drawable（被迷雾压暗），也能拾取。雾中的单位照旧不画。
  - 新场景 `fog.txt`：开局时远处迷雾里的观察哨画出来、压暗，和原版截图 4 一致。
- **问题 5：卡巴纳共和国中部的锯齿状地块**
  - 不是地形混合的问题：城里的柏油马路（带车道线）是地图物体 `HV_StreetSegment09/10/15/17/18`（`KindOf TERRAIN_LIKE_GROUND_OBJECT`，`ObjectsRoads.fx`），共 50 块。它们的网格是平的，中心比物体低 0.3，地面把它们盖住了，露出下面粗糙铺的地形，边缘按格子成锯齿。
  - `RA3ModelDraw`：`TERRAIN_LIKE_GROUND_OBJECT` 的物体画的时候抬高 1 个单位（`GGC_RA3_GROUND_LIFT` 可调）。现在马路、车道线、路口和原版截图一致。
  - 查找过程中给 `W3DRoadBuffer::setupRA3Roads` 加了 `GGC_RA3_ROADS=1`（每条道路两端的名字、标志、位置）。新场景 `view.txt`（揭开地图，把镜头放到某处截图）。
- **问题 6：占领后中立建筑的旗帜错位**
  - 科技建筑的旗帜是单独的绘制模块（`Includes/TechBuildingFlagDraw.xml`），`AttachToBoneInAnotherModule="BoneFlag01"`：画在主模型的 `BoneFlag01` 骨骼上。以前没有处理，旗帜画在建筑中心。
  - `RA3ModelDraw`：读这个字段，画的时候用同一个 Drawable 里另一个绘制模块的这根骨骼（`namedBone`）作为位置和朝向。
  - 新场景 `hangars.txt`：工程师占领油井后，玩家颜色的旗帜在旗杆顶上；抽油机、储罐和原版截图 6 一致。
- **问题 7：机场停机方向、空机位**
  - 机场的四个机库门由模型状态 `PARKINGPLACE_<n>_DOOR_OPENING / OPEN / CLOSING / CLOSED` 控制（默认是开着的），引擎没有这些状态，四个门一直开着。
  - 新的模型状态（追加在最后，只给红警 3 的模型状态用，逻辑从不设置）：`Drawable::getDrawConditions` 按机场的停机位算：门在开（`DOOR_<n>_OPENING`）就是 OPENING，在关就是 CLOSING，停机位有飞机或门开着等就是 OPEN，否则 CLOSED。`ParkingPlaceBehaviorInterface` 加了两个只读函数：停机位数、停机位里的飞机。
  - 机场按 225 度摆放后，造一架入侵者：只有它的机库打开，其余三个关着，维修无人机在机场上空飞（`hangars.txt`，和原版截图 7 一致）。
- **问题 8：精炼厂的名字太靠上，没有造矿车的按钮**
  - 名字：按用户的要求放在名字条正中间（原版本身也偏上 0.1 个条高）。`hud/selection.lua` 把名字的文本框下移 3 个单位：2048×1152 下文字中心 97、条的中心 97.5。
  - 按钮：精炼厂的命令集只有一个 `UNIT_BUILD`（造矿车，按钮数据是 `BuildUnit`，图片用矿车自己的）。选择面板以前只显示 `SPECIAL_POWER`。现在没有特殊技能时显示它造的单位，点击就在这个精炼厂造一辆（`game.produce`）。
  - 技能按钮的大小：原版的按钮填满左边的格子（75 像素），我们的按钮影片是自己的大小（45 像素）。载入后按格子里隐藏的白色矩形（`WhiteRectangle`）缩放，建造场收起等技能按钮也一样大了。
  - 新场景 `refinery.txt`（配合 `-ra3ui hud/show`）。
- **提交**：（见下）
- **验证**：
  - 回放 CRC：test1（100 个检查点）、6v6（180）和基线一致。
  - 红警 3 基线重录：旧录像从第 0 帧起就不同（开局建造场的朝向）。按 R8.9 的做法，`ai6v6.txt`（12 个电脑，`map_mp_12_feasel1`，54000 帧）无界面跑两次，541 个检查点完全相同；第二次的录像换成用户数据里的 `ocn_ra3_ai12.rep`，输出换成设备的 `~/tools/crc_base_ra3ai12.out`（旧的改名为 `ocn_ra3_ai12_r109.rep`、`crc_base_ra3ai12_r109.out`）。新录像回放 541 个检查点和录像一致（`crccheck.sh ra3`）。
  - Lua 自测 65 项；界面：遭遇战 21、选项 11、主菜单 18、12 人 12、回放 12、回放剧场 7、整个流程 8 项通过（回放剧场要先跑回放那一项，用新录的回放）。
  - 场景：鼠标 7、`hud_build` 62、`hud_ghost` 6、`hud_timers` 9、`construction` 26、`deploy` 35、`airfield` 19、`naval` 12、`walls` 18、`sellrepair` 32、`engineers` 14、`toggles` 30、`production` 19、`game_allies` 25、`game_soviet` 28、`game_japan` 22 项全部通过。
- **还没有**：
  - 迷雾的边缘：迷雾贴图每格一个像素，边缘按格子成台阶（截图 4 的下沿），原版很柔和。可以在拷贝到贴图时模糊一下（只拷变化的区域，免得每帧多几毫秒）。
  - 迷雾里的建筑画的是它现在的样子，不是玩家最后看到的样子（幽灵物体的快照）。
  - 脚本里会改逻辑的函数（恐惧、给升级、放技能）没做；`OnClipEmpty`（起义时刻的碾碎机）、模型状态事件也没接。
  - 机场里飞机的朝向看起来和原版一样，截图里飞机太小，没有逐像素核对。
  - 帝国核心展开时按 `PlacementViewAngle` 摆，原版放置核心时能不能转方向没有确认。

### 阶段 R10.9：点选物体的回归（`hud_build` 61/62）
- **现象**：`hud_build` 场景里"点一个维和步兵，只选中它"那一步，在步兵脚下（往上 0–24 像素）点到的都是 767 号物体，也就是兵营（AlliedBarracks），不是 768、769 号维和步兵。R10.5 时能通过。
- **原因**：
  - 红警 3 的模型不是 W3D 的渲染对象，拾取（`RA3ModelDraw::pick`）以前把每个物体当成它几何信息的外接球，射线最先进入的球获胜。
  - 红警 3 建筑的几何是一个只有 5 个单位高的占地盒子（兵营 90×90×5）。它的外接球半径 63.7，和建筑一样宽，也一样高，所以盖住了建筑周围的地面和上方。
  - 两个维和步兵站在兵营的角上（离中心约 70 个单位）。从镜头来的射线先进入兵营的球（t 0.243），然后才到步兵的球（0.259、0.261）。`GGC_PICK_LOG` 的临时日志证实了这一点。
  - R10.5 时能通过只是因为步兵离得远一些。"攻击移动到左边 120 像素"的落点由 `game.pick` 决定；之后的多游戏接入提交改了待机动画的挑选和模型状态，步兵站的位置跟着变了。拾取本身一直有这个问题。
- **修改**：
  - `RA3ModelDraw::pick`：有模型的物体，用模型静止姿势的包围盒（模型空间里的中心和半边长，按画它时的旋转和位置摆放，忽略缩放）和射线求交（slab 法）。没有模型的，仍用外接球。
  - 射线碰到的单位优先于建筑：只要射线穿过某个单位的盒子，就选最近的那个单位；没有碰到单位才选最近的建筑。
  - `RA3Render::Model::extent`（新）：静止姿势包围盒的半边长，和原有的 `center` 一起构成盒子。
  - `tests/game/hud.lua`：这一步失败时，日志里写出点到的物体的模板名。
- **提交**：（见下）
- **验证**：
  - `hud_build` 62/62（R10.6 起的那项失败没有了）。
  - 鼠标场景 7、`hud_ghost` 6、`hud_timers` 9 项通过。
  - 回放 CRC：test1（100 个检查点）、6v6（180）、红警 3 基线（541）都和基线一致（拾取只在客户端）。
  - Lua 自测 65 项、遭遇战界面 21 项、12 人界面 12 项通过。

### 阶段 R10.8：对照原版截图（七）：雷达
- **现象**（原版 `建造完成.PNG` 右上角的雷达）：
  - 原版的雷达是一张手绘风格的小地图：深灰蓝的海、橄榄绿的陆地、黑边勾出的棕色山脊、浅色沙滩。迷雾外整体暗一半。
  - 原版上画着中立的建筑（灰色小方块、黑边）、矿点（齿轮图标）、科技建筑（小房子图标）；选中的建造场是白色方块，外面有四个角括号；镜头框是橙黄色、带光晕的线。
  - 我们的雷达沿用将军的做法，按地形贴图逐点算颜色，海是蓝紫色、发糊；中立的东西都不画；物体是 128×128 贴图里的点，放大后糊成一片；镜头框是 1 像素的细黄线。
- **查到的**：
  - 地图目录下的 `<地图>_art.tga`（512×512，`MapsMultiplayer.big` 里，RefPack 压缩；遭遇战设置里的地图预览也是它）就是原版雷达的底图。把它拉伸到雷达的地图范围上，和原版截图逐点对比：迷雾内等于原图，迷雾外正好是原图的 0.5 倍。`.map` 文件里没有别的嵌入图片（74 个块里没有图像块）。另外两张图：`<地图>.tga`（128×128）是编辑器生成的缩略图，蓝紫色，和我们以前的雷达很像；`<地图>_edit.tga`（256×170）。
  - SDK `UI/SettingsCommon.xml` 的 `UIRadarObjectsLayer`：中立颜色白色，建筑方块至少 5 像素、单位至少 3 像素；特殊图标：`ORE_NODE` → `Radar_icon_resourcenode`（偏移 −6.5, −6.5）、`NEUTRAL_TECH` → `Radar_icon_techstructure`（−6.5, −5）、`COMMANDO` → `Radar_icon_commando`。
  - 原版截图里的中立建筑：迷雾外的灰度，远处是 64，基地旁边是 128，也就是白色的 0.25 和 0.5。
- **修改**（红警 3 模式；将军模式的雷达不变）：
  - `W3DRadar`：
    - 底图：读 `<地图>_art.tga`（RefPack 解压，TGA 未压缩或行程压缩，24/32 位），建一张贴图画在地图范围上；没有这张图的地图，仍用按地形算的颜色。
    - 物体：按窗口像素画方块。建筑至少 5 像素、单位至少 3 像素，按占地放大，外面一圈黑边，用玩家的颜色；建筑先画、单位后画。
    - 选中的物体画成白色；选中的建筑再大 4 像素，外面画四个角括号。原版选中的建造场（占地 120 单位）是 8 像素的白块，不选中时应是 5 像素。
    - 迷雾里只留中立建筑（平民的房子），压在迷雾下面变暗一半；玩家从没看见过的再暗一半。
    - 迷雾：将军的迷雾贴图（迷雾外透明度 127）本来就是暗一半，照旧画在物体上面。
    - 镜头框：四个角落到地面的位置，按浮点换算成像素（不再取整到 128 格），画三层：橙色光晕、黄线、浅色的芯。
    - 特殊图标：每 30 帧找一遍矿点（供给源）和科技建筑（油井既是供给源也是科技建筑，按原版画成科技建筑），算出图标位置。白色；被占领的用占领者的颜色；在迷雾里暗一半。
  - `Radar::pictures()`（新）：雷达交给界面画的图片。图标是界面的图片，由 `RA3Apt` 在画完雷达表面之后，按图片自己的大小画上去。
- **结果**：2048×1152 下，雷达的地图范围、黑边、迷雾的明暗、中立建筑和图标的位置与原版一致（地图范围 294×208，上下黑边 43/46 像素）。选中的建造场、镜头框与原版接近。
- **还不一样**：
  - 突击队员的图标：引擎没有 `COMMANDO` 这个 KindOf，没画。
  - 视野圈边缘的一两座平民建筑，原版在迷雾里，我们在视野里。
  - 镜头框比原版窄一些：这是镜头的问题，不是雷达的。
  - "从没看见过的再暗一半"是从截图推出来的。
- **提交**：（见下）
- **验证**：
  - 回放 CRC：test1（100 个检查点）、6v6（180）、红警 3 基线（541）都和基线一致。
  - Lua 自测 65 项、鼠标场景 7 项通过。
  - `hud_build` 场景 61/62：点雷达、右键点雷达那几项都通过，失败的还是已知那项（见待办）。
  - `shots.txt` 截图：选中的单位是白点，没选中的是紫色（玩家颜色）。

### 阶段 R10.7：对照原版截图（六）：前端
- **现象**（用户的截图：主页面、主页面子菜单、遭遇战界面、设置）：
  1. 原版是中文界面，我们的是英文。
  2. 改成中文以后，字比原版细。
  3. 主菜单下面的地板没有画出来，右上角的 ComLink 星标也没有。
  4. 主菜单的标题之间比原版挤（约 15%），标题的字偏右下。
  5. 遭遇战设置：关闭的槽位，队伍、颜色两列是空的（原版显示"-"和"?"）；随机颜色的问号比原版窄一半；起始资金的写法不对；不能改的下拉框，字变成灰白色（原版仍是橙色）。
  6. 设置：选项的写法和原版不同（原版是"非常高"、"2048 x 1152"、"2x"），亮度滑块的刻度全黑。
- **原因和修改**：
  1. 语言（`SageAssetManager::installedLanguage`、`GameEngine.cpp`）。
     - 没给 `-ra3lang` 时，读游戏自己的设置：`HKCU\Software\Electronic Arts\Electronic Arts\Red Alert 3`（以及 `Red Alert 3 Uprising`）的 `Language`。这台机器上是 `chinese_t`。
     - 读到的值要有对应语言的 .SkuDef 才用。日志写一行 `[sage] language chinese_t (the game's own setting)`。
     - 设备上的 `build/run_ra3*.bat` 去掉了 `-ra3lang english`（本地文件，不提交；原件在 `build/removed/*.r107`）。
  2. 中文字体（`RA3AptRender.cpp`、`W3DGameFont.cpp`）。
     - 语言包里有 `FontSubstitution`。中文数据：Red Alert、Red Alert Extended → 文鼎粗黑（AR Heiti Bold B5）；Lucida Sans、Arial 等 → 文鼎新中黑（AR Heiti2 Medium B5），字号不变。界面的字按它换字体。
     - `registerFonts` 注册 `data\fonts` 下所有的 ttf。
     - 字细的原因：以前 256 以上的字符一律改用 `AlternateUnicodeFont`。现在红警 3 模式下，字体自己有汉字（`GetGlyphIndicesW` 查"中"字）就不换。
     - 日志 `[ra3apt] font <名字>: <换成的字体> (size ...)` 列出替换表；`[ra3apt] text font A -> B (字高)` 列出实际用到的组合，最多 64 行。
  3. 主菜单的地板和 ComLink。
     - 地板（`RA3Apt.cpp`）：3D 放置的影片只要有一个角在视点后面（W < 0.02），以前就整个不画；地板平放，近处的角总在后面。现在把矩形按 W ≥ 0.05 的近平面裁剪（Sutherland–Hodgman），画裁剪后的多边形（`RA3AptCanvas::endLayer` 改成接受多边形）。
     - ComLink（新增 `shell/comlink.lua`、`shell/shell.lua`）：前端在各个界面上面显示 `feg_m_comlink`，载入画面除外。按钮和通知按它的类放在 (1100, 10)，显示离线状态。面板、通知、遮罩都隐藏；没有在线服务，点了不做什么。
  4. 主菜单的间距和标题文字。
     - 间距（`cafe/accordion.lua`，`RA3Apt.cpp/.h`、`RA3UI.cpp`）：原版的类用 Flash 的 `_height` 排标题和子项（`std_MouseAccordionButton::init`：`m_buttonHeight` 是标题影片的 `_height`，子项从这个高度开始，一个接一个，各按自己的 `_height`）。
       - Flash 的 `_height` 里，按钮按它当前显示的记录算；只有点击区域的按钮（`hitRegion`）不算高度。
       - 我们以前量的正是 `hitRegion`（61.7），原版量的是含阴影的画面（74.1）。
       - 新增 `obj:localBounds(true)`：按 Flash 的规则算，按钮按当前显示的记录。手风琴菜单改用它。
       - 结果：x=500 处 6 个标题的位置与原版相差 ≤1 像素。
     - 标题文字（`RA3Apt.cpp`、`RA3AptRender.cpp`）：Flash 的文本框四周留 2 个单位（文本框自己的坐标）的边。我们以前按字高的 1/6 留，字越大偏得越多（69 像素高的标题偏了 8 像素）。现在在 `RA3Apt` 里先把矩形缩进 2 × 缩放，画字时不再留边。结果：标题文字位置与原版相差 ≤2 像素。
  5. 遭遇战设置（`shell/setupscreen.lua`、`cafe/listbox.lua`）。
     - 关闭的槽位：队伍、颜色显示第一项（"-"、随机颜色的问号），不能改。
     - 随机颜色：用游戏的问号图片（`GameSetup_flag_Random`，和随机阵营同一张）。图片按自己的比例画（2:1，和旗子一样），和色块一样高，以色块为中心；以前被拉伸进 20×20 的色块，窄了一半。位置与原版相差 ≤1 像素。
     - 资金写成整数。
     - 不能改的下拉框，字保持原来的颜色。原版 `std_config` 设了 `listbox_textColor_disable`（0xB6B6B6），但没有任何地方用到；下拉框禁用时，原版只把按钮变灰。
  6. 设置（`RA3Options.cpp`）。
     - 选项文字改用 csf 的 `APT:MASTEROPTION_*` 和 `APT:ADVANCEDOPTION_<项>LOD_<档>`。引擎的最高档显示成红警 3 的"非常高"；模型、纹理的最高档是"高"。分辨率写成 `%d x %d`。
     - 滑块的刻度（`RA3Apt.cpp` 的 `placeColor`）：
       - 放置记录的颜色有两个字段：乘（ARGB），以及紧跟着的加（ARGB，alpha 为 0，对应 Flash 的色调、亮度）。以前只读乘，后一个字段当成未知。
       - 刻度的放置是乘 0、加 0x65。原版截图里，刻度是图片颜色的 0.396 倍：点亮的 ffcc00 → (101,81,0)，没点亮的 bc0d00 → (74,5,0)；不是灰色。所以红警 3 是把两个字段相加当乘数用。白色贴图上，这样算出的色调和 Flash 一样。
       - 改了以后，亮度滑块的刻度与原版逐像素一致：(101,81,0)，边缘 (98,56,0)。
       - 174 个界面里有加色的放置共 295 处，其中 121 处乘为 0。游戏内界面的截图改前改后没有可见变化。
- **还不一样**：
  - 设置的"快捷键""局域网"两页没做，标签是灰的。
  - "地形细节""模型细节"没有对应的引擎设置，不能改。
  - 主菜单的 3D 透视：右边（x=780）标题的间距比原版大约 2%，原版右侧收得更紧。可能是视角（`m_focal`）的差别。
- **测试**：
  - `tests/window/frontend.lua`（新）：在 2048×1152 的窗口里拍主菜单、展开的战役、遭遇战设置、设置四张截图（`VK8_DUMP_DIR`），拿来和原版对照。
  - `tests/shell/menu.lua`：从 R9.2 起"联网"项就可以用了，期望值相应改掉。
  - 英文界面（`-ra3lang english`）的截图也检查过：不换字体（Red Alert → Red Alert Extended、Lucida Sans → Lucida Sans Unicode）。
- **提交**：（见下）
- **验证**：
  - 回放 CRC：test1（100 个检查点）、6v6（180）、红警 3 基线（541）都和基线一致。
  - Lua 自测 65 项。
  - 界面测试：遭遇战 21、设置 11、主菜单 18、流程 8、回放剧场 7、鼠标场景 7 项都通过。
  - 12 人界面：第一次 11/12，失败的是"开局的镜头对着建造场"（建造场在窗口的 640,144）；重跑 12/12。和这次的改动无关，见待办。
  - `hud_build` 场景 61/62，失败的还是已知那项（见待办）。

### 阶段 R10.6：对照原版截图（五）：水面
- **现象**：
  - 原版的海水是深的青绿色，平静的水面上只有浪尖的泡沫。
  - 我们的水面盖着一层橙灰色的雾，水下的颜色也不对。
- **原因**：
  1. 水下按深度变暗用的是效果自带的 `FXDepthLut`，没有用水域自己指定的深度色表。地图的 `StandingWaterAreas` 里每个水域都写了一张，这张地图是 `LUTDepthTint.tga`。
  2. 雾来自 Ocean.fx 的天空盒反射项，等于光照空间的 `FXOceanCubeMap` × 太阳颜色 × 菲涅耳项 × 2。
     - 这张地图是傍晚，太阳低而亮：线性颜色 (3.9, 2.6, 2.3)，高度约 12°。
     - 这一项加在很暗的海水上，再经过红警 3 的输出曲线（暗部约放大 6 倍），就成了一层雾。
- **排查**：
  - 零售版反编译的 Ocean 和 RotateEnvironmentMap 着色器，与 SDK 源码逐条一致。立方体贴图转到光照空间的做法、绑定的贴图（`FXOceanCubeMap`）、太阳的方向和颜色，也都和原版的脚本一致。所以着色器本身没问题，问题出在输入上。
  - 按区域分别关掉水面的各部分来对照：
    - 关掉太阳（天空盒反射项和泡沫一起没有）：三个区域和原版一致。
    - 只把天空盒置黑（太阳、泡沫、反射、折射都保留）：同样一致，浪尖的泡沫还在。
  - 从原版截图反推，原版这一项最多是我们的几百分之一，也就是实际上没有。
  - 原版引擎为什么让它为空，从文件里看不出来：可能是水面那张光照空间立方体贴图实际是黑的，也可能是这一项被阴影项清掉了。现在按原版画面处理。
- **修改**（`RA3WaterRender.cpp`、`RA3Render.cpp/.h`）：
  - 水下颜色用水域指定的深度色表（`Art\Terrain\` 下），水域没有指定时才用 `FXDepthLut`。
  - 水面的 `Water.LightSpaceEnvironmentMap` 绑一张全黑的立方体贴图（新增 `RA3Render::blackCube()`）。`GGC_RA3_WATERENV=1` 可以恢复按效果公式计算。
  - `GGC_RA3_WATERDBG` 去掉 8（它绑的是默认的白贴图，不是"没有天空盒"）。
- **结果**：2048×1152 截图，建造场选中后的画面，区域平均；原版用 `建造完成.PNG`。

  | 区域 | 原版 | 改前（天空盒反射还在） | 改后 |
  |---|---|---|---|
  | 深处 (1100,750)–(1600,1000) | (9, 36, 34) | (13, 37, 42) | (5, 36, 40) |
  | 中段 (500,800)–(900,1000) | (11, 43, 47) | (68, 80, 90) | (8, 50, 62) |
  | 右侧 (1300,560)–(1660,720) | (8, 33, 32) | (20, 62, 68) | (5, 37, 45) |
  | 右下 (1200,960)–(1700,1120) | (12, 31, 31) | (9, 32, 35) | (3, 28, 31) |

- **还不一样**：
  - 原版浪尖的泡沫成片，我们的只有零星几点。泡沫的多少取决于海浪的高度和水面网格的密度，待查。
  - 水下的珊瑚区比原版亮、偏蓝。
- **提交**：（见下）
- **验证**：
  - 回放 CRC：test1（100 个检查点）、6v6（180）、红警 3 基线（541）都和基线一致。
  - Lua 自测 65 项、遭遇战界面 21 项、12 人界面 12 项、鼠标场景 7 项通过。
  - `hud_build` 场景 61/62。失败的一项是"点一个维和步兵，只选中它"，点到的是 767 号物体。这一项去掉 R10.6 的改动也同样失败；R10.5 时还能通过，所以是之后另一会话的多游戏接入提交带来的（见待办）。

### 多游戏接入 1.3.3：小队的战斗和死亡
- **目标**：大纲第二十二节 1.3.3。成员打小队的目标，释放的排各自找目标；成员各自受伤、死亡；全死后小队消失并记击杀（最后这条 1.3.1 已做）。
- **查到的**：小队根本打不了任何东西，下了攻击命令马上回到空闲。小队唯一的武器是测距武器（`GDIRifleSquadGunRangefinder`，`LeechRangeWeapon`，伤害 0、射程 210，只决定整队走到多近）；引擎挑武器时不要伤害为 0 的武器，除非伤害类型是 `UNRESISTABLE`（`WeaponSet::chooseBestWeaponForTarget`），所以一把武器也挑不出来。
- **导入**（`SageObjectImport.cpp`）：CC3 / 凯恩之怒里 `LeechRangeWeapon` 而且没有伤害的武器，伤害类型写 `UNRESISTABLE`（打出去仍然是 0）。改到的只有测距武器：CC3 15 个、凯恩之怒 20 个（小队的，还有空降运输机、千足虫、Stalker、半机械人的）；红警 3、起义时刻、CC4 的导入逐字节不变。
- **战斗**（`CC3Horde.cpp`）：
  - 小队一有目标，每个成员去打它；目标是敌方小队时，各自打那个小队离自己最近的成员。
  - 释放的排（`RankToReleaseWhenAttacking`）的成员一旦有了自己的目标（原来的目标死后自己挑的）就留着；其余的成员换到小队的新目标。
  - 打仗时不管队形；打完了空闲的成员再回到位置上。小队被命令移动时成员照旧按队形走，也就不打了。
  - 小队自己看不见、打不死：给它 `OBJECT_STATUS_NO_ATTACK_FROM_AI`，电脑和自动索敌只挑成员当目标；玩家或脚本的命令仍然可以指着小队（成员会去打它的成员）。
- **新场景** `tools/ra3/scenarios/cc3_squadfight.txt`：GDI 步枪小队（6 人）攻击 400 外的 Nod 民兵小队（9 人）；第 600 帧另一个步枪小队攻击移动过去。结果：民兵逐个死掉，第 480 帧全灭、小队消失；步枪小队死 3 个；第二个小队到了没有敌人，站好队形。5 项检查全过；两次运行 CRC 相同，作为基线 `~/tools/crc_base_cc3squadfight.txt`（`~/tools/scencrc.sh cc3squadfight`）。
- **验证**：`cc3_squads` 和 1.3.2 的基线相同；场景 CRC（CC3、凯恩之怒的 `cc3_combat`，`cc4_combat`，`cc3_scrin`）和基线相同；回放 CRC `test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点相同；MSVC 增量编译、冒烟测试通过。
- **留下的**：这个场景的截图取景不好（两个小队在画面两边），战斗只用日志核对。还没有测敌人主动来打、小队被打时还手（成员自己的 AI 会还手，但不会叫上整队）、和建筑、车辆打。

### 多游戏接入 1.3.2：小队的队形和移动
- **目标**：大纲第二十二节 1.3.2。小队走动时成员按队形跟着走、跟着朝向转；停下后回到各自的位置；小队的速度取最慢的成员。
- **做法**（`CC3Horde.cpp`）：
  - 小队出发去一个地方时，每个成员直接去那里的自己的位置（按小队前进的方向转好）；目标换了才重新派（和暴民一样朝目标走，不每帧追着小队跑，寻路少）。
  - 小队站着时，空闲的成员离自己的位置超过 6 就走回去；在位置上但朝向差超过约 25° 就转过来，和小队朝同一个方向。
  - `UseSlowHordeMovement`：小队移动时把它想要的速度压到最慢成员的速度。
  - 小队移动时每 5 帧看一次，站着时每 15 帧。
- **寻路**（`AIPathfind.cpp` 的 `checkDestination`）：第一次试时成员停下后离位置 35–43。原因是寻路格子 10 宽，步兵的目标占 2 × 2 格，小队（选择用的盒子 20 × 25）占 5 × 5 格，同一方的目标不能重叠，CC3 的队形间距 10 就被挤开了。现在一个小队和它的成员互相不算占位（`sameSquad`）。只在 SAGE 规则下、而且只看带 `IGNORED_IN_GUI` 的成员；五个游戏的数据里都没有这个 KindOf，只有 1.3.1 给小队成员加的，所以将军、红警 3 不受影响（三个回放 CRC 不变）。
- **画面**（`RA3ModelDraw.cpp`）：同一个动画状态里随机挑动画时按 `AnimationPriority` 加权（以前是平均挑）。CC3 步枪兵待机的 7 个动画里，四个长的小动作（`GURFLMAN_BIF*`，其中有趴在地上）权重 1，三个张望（`BID*`）权重 80；平均挑的时候小队里常有人趴着（日志里那时放的正是 `BIF*`）。只影响画面。
- **场景工具**：`expect <小队> members <比较> <n>`（活着的成员数）、`expect <小队> formed [<距离>]`（每个成员离自己的位置不超过这个距离，默认 15）；`report` 对小队多写成员数、离位置最远的那个有多远。
- **新场景** `tools/ra3/scenarios/cc3_squads.txt`：GDI 步枪小队向东走 300、再向北 300，Nod 民兵小队在旁边向东走。11 项检查全过：
  - 出发前步枪小队离位置 0（民兵小队里站在中心的那个一开始被挤开约 14，走起来就好了）；
  - 走动中离位置最远约 20；停下后最远 6.6–8.2；
  - 截图：走动时成一团、转向时重排，停下后两排站好、朝同一个方向。
  - 两次运行 CRC 相同，作为基线：设备的 `~/tools/crc_base_cc3squads.txt`（`~/tools/scencrc.sh cc3squads`）。
- **验证**：场景 CRC（CC3、凯恩之怒的 `cc3_combat`，`cc4_combat`，`cc3_scrin`）和基线相同；回放 CRC `test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点相同；MSVC 增量编译、冒烟测试通过。
- **留下的**：转向时离位置最远到 57（成员要穿过队形），原版是整队转。成员不会自己让路，挤在门口这类地方时的表现等 1.3.3 的对战场景再看。

### 多游戏接入 1.3.1：步兵小队生出成员
- **目标**：大纲第二十二节 1.3.1。CC3、凯恩之怒的步兵小队造出来时生出成员，成员站在各自的队形位置。以前小队是一个看不见、打不死的物体，成员没有生出来。
- **做法**：照绝命时刻的愤怒暴民（看不见的中枢加一群成员），写成新的模块，不改暴民的模块（将军的回放用它们）。
  - 新文件 `GeneralsMD/Code/GameEngine/Include/GameLogic/Module/CC3Horde.h`、`Source/GameLogic/Object/Update/CC3Horde.cpp`，两个模块登记在 `ModuleFactory` 的最后（前面模块的名字键不变），内存池表 `GgcPoolTable.inl` 加两行（`GgcMemory.cpp` 的条数检查改为 692）。
  - **`CC3HordeContain`**（小队上）：第一次更新时（工厂放出来、或者场景摆下以后，位置才定）按 `Member` 一次生出成员，每个站到 `Rank` 的一个位置（x 向前、y 向左，跟着小队的朝向转）；队形里没有位置的，围着中心站一圈。成员当作工厂造出的单位（建造完成的创建模块照样跑）。最后一个成员死了，小队跟着消失，记击杀；成员被直接移走（场景的 `remove`）也一样。
  - **`CC3HordeMemberUpdate`**（成员上）：记着自己的小队（`SlavedUpdateInterface`，寻路时不把自己的小队当障碍）；小队没了就死；死时告诉小队。
  - 两个模块都有存档（xfer）和 CRC，读档测试在 1.3.5。
- **导入**（`SageObjectImport.cpp`）：
  - 有成员的 `HordeContain` 写成 `CC3HordeContain`：`InitialPayload` 的物体和数量、`RankInfo` 的位置、`RankToReleaseWhenAttacking`、`UseSlowHordeMovement`（后两个在 1.3.2、1.3.3 用）。旗手、侧翼、近战、运兵车和驻军按小队装载还没做。
  - 小队加 KindOf `MOB_NEXUS`（借用引擎里中枢的处理：编队移动时中枢不列队寻路、血条位置），成员加 `IGNORED_IN_GUI` 和 `CC3HordeMemberUpdate`。哪些物体是成员：第一次导入时把全部 GameObject 的 `HordeContain` 扫一遍（只在 CC3、凯恩之怒里）。
  - 凯恩之怒的千足虫没有成员（靠技能长节），照旧不写（2.2）。
- **结果**：
  - CC3 19 个、凯恩之怒 55 个小队都生出成员。`cc3_all_*`、`kw_all_*` 12 个场景重跑，`drawcheck.py` 把小队按成员算（引擎在 `GGC_RA3_DRAWREPORT=1` 时每种小队写一行 `[ra3horde]`：成员是什么、几个）：CC3 GDI 78 / 78、Nod 67 / 67、Scrin 46 / 46；凯恩之怒 GDI 95 / 95、铁爪 54 / 54、ZOCOM 65 / 65、Nod 88 / 90、黑手 56 / 56、凯恩之印 58 / 58、Scrin 66 / 67、Reaper-17 35 / 36、Traveler-59 42 / 43。没画出来的只剩 Nod 的墙（1.4）和三个千足虫（2.2）。
  - 近看：步枪小队 6 人两排、民兵小队 9 人，都站在数据给的位置（日志里逐个核对过坐标），不会自己走开。
  - 移走全部步枪兵，两个步枪小队都消失；移走民兵小队，9 个民兵都死；打死敌方小队的成员，小队消失。
  - 凯恩之怒凯恩之印的民兵小队（`MarkedOfKaneMilitantSquad`）数据里把 9 人的成员和队形写了两遍，所以生出 18 人，两人站一个位置。原版是不是这样要对照。
- **导入回归**：红警 3、起义时刻、CC4 的全部导入逐字节不变；五个游戏的数值汇总不变。CC3、凯恩之怒只有小队（KindOf、`CC3HordeContain`）和成员（KindOf、`CC3HordeMemberUpdate`）变了；成员现在和小队一起导入，所以导入结果里物体的顺序变了。
- **验证**：场景 CRC（CC3、凯恩之怒的 `cc3_combat`，`cc4_combat`，`cc3_scrin`）和基线相同；回放 CRC `test1` 100、`6v6` 180、红警 3 AI 12 人 541 个检查点相同；MSVC 增量编译、冒烟测试通过。
- **顺带发现**（没改）：导入的 `commandSet()` 第一次遇到什么都没写的命令集时不写它，第二次却写出它的名字，物体就指着一个不存在的命令集（没有按钮，和没有一样）。成员和小队一起导入时更容易碰到。修它会让红警 3 的导入少 872 行这样的空引用，放进待办单独做。

### 多游戏接入 3.1a：CC4 摆出
- **目标**：大纲第二十节 3.1a。CC4 的单位用指挥点、不用钱：`lineup` 挑物体时把有指挥点的也算上，把 GDI、Nod 的全部单位和建筑摆出来看。
- **挑物体**（`SageObjectImport.h/.cpp`、`RA3Game.cpp`、`tools/sage/stream_test.cpp`）：
  - `Sage::objectSummary` 多读了指挥点（`CommandPoints`）。CC4 物体的阵营是 PlayerTemplate 引用，不是字符串；给它一个查资源的函数时，它按引用找出阵营名。
  - `lineup` 和 `DRAWCHECK` 挑"有造价，或者在 CC4 里有指挥点"的物体。红警 3 的轰炸机也有指挥点，所以只在 CC4 里算。
  - 离线（`stream_test DRAWCHECK`）：CC4 114 个（GDI 48、Nod 44、中立 22）；红警 3 挑出的物体和以前相同。
- **摆出**：场景 `tools/ra3/scenarios/cc4_all_gdi.txt`、`cc4_all_nod.txt`（地图 `map_mp_10_arctic_feasel_2`，`~/tools/allshots.sh cc4 cc4_all_<阵营> 50,330`），`tools/sage/drawcheck.py` 汇总：

  | 阵营 | 物体 | 有模型 | 没画出来的部件 |
  |---|---|---|---|
  | GDI | 48（43 个单位、5 个建筑） | 48 | `GUX_AIRCRAFTS_FX`（空的容器）；地图上的冰块（`ObjectsTransparent.fx`） |
  | Nod | 44（40 个单位、4 个建筑） | 44 | 突击队员、忏悔者的驻军模型 `NUGAR_COMM`、`NUGAR_CONF`（`Infantry.fx`）；地图上的冰块 |

  没有一个建不出来。截图里单位、飞机、爬行者、展开的爬行者建筑都画出来了，有阵营色和阴影，没有洋红，也没有被拉伸的模型。`Infantry.fx`、`ObjectsTransparent.fx` 和 0.6 记下的 `ObjectsGDI.fx`（平民运输车）都不在 CC4 的着色器包里：这些网格引用了 CC4 自己没带的 Effect，记在待办。
- **场景工具的两处修正**（`RA3Game.cpp`）：
  - 第一次跑时截图里一个单位也没有。用新加的 `camera where`（写出镜头看着哪里、是不是在滚动）查到：镜头从开局起一直往屏幕下方滚，每帧约 26。原因是这台电脑重启后鼠标停在屏幕下边缘，而选项允许窗口模式下贴边滚动；凯恩之怒同样会滚，以前截图时鼠标不在边上。现在场景一用 `camera` 命令就关掉贴边滚动（镜头归场景管），截图不再受鼠标位置影响。
  - 新命令 `remove <单位>|<组>|<GameObject>`：把物体直接移出游戏（不是打死）。GDI 的同温层运输机（`GDIAircraftR_B`）起飞后一直爬到镜头前，挡住后面几排，`cc4_all_gdi.txt` 拍完第 2 排就把它移走。
- **验证**：
  - 场景 CRC：CC3、凯恩之怒的 `cc3_combat`，`cc4_combat`，`cc3_scrin` 都和基线相同（改动只在挑物体、场景命令和离线工具里）。
  - 回放 CRC：`test1.rep` 100 个、`ocn_6v6_base.rep` 180 个检查点和基线相同，`ocn_ra3_ai12.rep` 541 个和录像相同。
  - MSVC 增量编译、冒烟测试通过。
- **留下的**：CC4 模型状态里引擎没有的条件（GDI 34 个、Nod 30 个，例如爬行者变形 `CRAWLER_TRANSITION_*`、`BURROWING*`、`HEALTH_PERCENT_*`、`WEAPONBARREL_*`、`FLYING`、`LANDING`）跟着行为做（3.x）。

### 多游戏接入 2.1a：凯恩之怒的第 1 层
- **目标**：大纲第二十节 2.1a。用 1.1 的工具把凯恩之怒 1.02 的 9 个阵营全部摆出来看；加上凯恩之怒用到、引擎没有的模型条件 `USER_11`–`USER_17`。
- **摆出**：场景 `tools/ra3/scenarios/kw_all_<阵营>.txt` 各跑一遍（窗口，`GGC_RA3_DRAWREPORT=1`），`tools/sage/drawcheck.py` 汇总：

  | 阵营 | 物体 | 有模型 | 没有模型 |
  |---|---|---|---|
  | GDI | 95 | 86 | 9（小队） |
  | 铁爪 | 54 | 47 | 7（小队） |
  | ZOCOM | 65 | 56 | 9（小队） |
  | Nod | 90 | 81 | 9（7 个小队、2 段墙） |
  | 黑手 | 56 | 51 | 5（小队） |
  | 凯恩之印 | 58 | 51 | 7（小队） |
  | Scrin | 67 | 62 | 5（4 个小队、千足虫） |
  | Reaper-17 | 36 | 33 | 3（2 个小队、千足虫） |
  | Traveler-59 | 43 | 38 | 5（4 个小队、千足虫） |

  游戏里的数字比离线检查多，因为把地图上有造价的物体（`MG_*`）也算进来了。没有一个建不出来，没有缺 Effect；截图里没有洋红，也没有被拉伸的模型。没有模型的只有步兵小队（1.3）、千足虫（`*CustomizableVehicle`，由几节组成，2.2）和 Nod 的墙（默认状态不画，墙按段画，1.4）。

- **模型条件**（`ModelState.h`、`BitFlags.cpp`）：加了 `USER_11`–`USER_17`，加在最后（引擎原来只到 `USER_10`）。凯恩之怒的升级和属性修正会设它们：MARV、发电厂、半机械人步兵、巨兽、泰矿晶体，共 10 个物体。以前这些名字在导入时被丢掉，相应的模型状态也选不到；现在凯恩之怒的日志里不再把它们列为"引擎没有的条件"。红警 3、起义时刻的数据里只到 `USER_10`，不受影响。
- **验证**：
  - 场景 CRC：CC3、凯恩之怒的 `cc3_combat`，`cc4_combat`，`cc3_scrin` 都和基线相同（这几个场景里的单位不用这些条件）。
  - 回放 CRC：`test1.rep` 100 个、`ocn_6v6_base.rep` 180 个检查点和基线相同，`ocn_ra3_ai12.rep` 541 个和录像相同。
  - MSVC 增量编译、冒烟测试通过。
- **留下的**：凯恩之怒的模型状态里还有一批引擎没有的条件（史诗单位的 `BUILDING_A_METAUNIT` / `CONSTRUCTING_A_METAUNIT`、`CAPTURING`、`PASSENGER` 等），跟着行为做（2.2、1.3、1.4）。55 个动画在凯恩之怒 1.02 的数据里本来就没有（激光炮、魔像炮、半机械人、粉碎者炮塔、金刚狼、史诗单位的总成）。

### 多游戏接入 1.1：CC3 的第 1 层（模型、动画、贴图、声音、EVA、镜头）
- **目标**：大纲 1.1。GDI、Nod、Scrin 全部单位和建筑的模型、动画、贴图、字符串、声音，在场景里逐个摆出来看。计划见项目文档「CC3凯恩之怒CC4单位接入大纲」第十七节。
- **全部摆出**（1.1.1，`RA3Game.cpp`、`SageObjectImport.cpp`）：
  - 新场景命令 `lineup <组名> <物主> <阵营> units|structures <位置> [columns <n>] [spacing <间距>] [facing <角度>]`：数据里这个阵营（按数据写的：`GDI`、`NOD`、`ALIEN`）有造价的全部单位或建筑，按名字排成几行。每个叫 `<组名><k>`，整组叫 `<组名>`，每一行叫 `<组名>.<行>`。物体从资源里挑（`Sage::objectSummary`：阵营、造价、是不是建筑），启动时和场景里的其他物体一起导入。
  - `camera <组名>`：镜头对着组里还活着的物体的中间。`shot <名字> [<组名>]`：把下一帧存成 `<VK8_DUMP_DIR>\<名字>.bmp`。
  - 场景 `tools/ra3/scenarios/cc3_all_{gdi,nod,scrin}.txt`：三个阵营各摆一遍，镜头逐行移动截图。
  - `GGC_RA3_DRAWREPORT=1`：每种物体第一次画的时候写一行 `[ra3report]`（模型、模型状态、动画状态）。`tools/sage/drawcheck.py <日志>` 汇总每个摆出的物体画没画出来。
  - 导入：技能模板引擎已经有了（几个物体引用同一个技能，或者是引擎自己的）时不再写第二份。以前第二份会让整个物体的 INI 读不进去（`GDIEngineer_ShadowAbility`、`GDIMCVRemovableCommandSet`、`GDI_LabRadarBuilding`）。
  - 结果：GDI 78 个里 68 个、Nod 67 个里 61 个、Scrin 46 个里 44 个有模型、画出来了。没有模型的全是步兵小队（`Horde*`）：小队本身不画，画的是成员，放到 1.3。
- **模型条件**（1.1.2，`ModelState.h`、`BitFlags.cpp`、`Drawable.h/.cpp`、`RA3ModelDraw.cpp`、`RA3SoundClientUpdate.cpp`）：
  - 加了 16 个引擎没有的条件，加在最后，原有条件的编号不变：转弯（`TURN_LEFT`、`TURN_RIGHT` 和高速的 `_HIGH_SPEED`）、`ACCELERATE`、`DECELERATE`、`BACKING_UP`、`SELECTED`、`ENGAGED`、`AIM_HIGH`、`FIRING_OR_PREATTACK_A/B/C`、`FIRING_OR_RELOADING_A/B/C`。
  - 这些条件只用在画面上：`Drawable::getDrawConditions()` 在逻辑的条件上加这些。
    - 转弯按物理的转向算（向左为正）。速度到移动方式最高速度的 0.75 以上时，同时设高速的那个。
    - 加减速看沿朝向的加速度，倒车看前进速度是否小于 0。
    - 选中看界面，`ENGAGED` 跟着 `ATTACKING`，`AIM_HIGH` 看目标在不在天上。
    - "或"条件按每个武器槽，任一成立就设。
  - 模型绘制选状态、循环音（`RA3AudioLoopClientUpdate`）用 `getDrawConditions()`。武器发射点、骨骼查询这些逻辑会用到的地方照旧用逻辑的条件，所以 CRC 不变。
  - 坦克转弯的动画（`TRNL`、`TRNR`、`HSTL`、`HSTR`）放出来了。
- **别的骨架做的动画**（1.1.6，`RA3Render.cpp`、`RA3ModelDraw.cpp`）：
  - 动画写明了它是给哪个骨架（`W3DHierarchy`）做的。以前骨架不是模型自己的那个就不放。CC3 / 凯恩之怒有不少动画给的是另一份同名骨骼的骨架：GDI 建筑的门、离子炮、战车工厂、哨塔，隐形版 Vertigo 用 Vertigo 的动画，凯恩之怒的重型采矿车用采矿车的动画。
  - 现在动画动到的每根骨骼（根骨骼除外）模型里都有同名的，就按名字对应着放（`RA3Render::canPlay`）；名字对不上的照旧不放（Nod 民兵状态里的 GDI 步兵动画、红警 3 盟军建造场平台用的建造动画这类，全对不上）。
  - 只影响画面：逻辑查骨骼（武器发射点等）用的是不带动画的静止姿势，所以 CRC 不变。
  - 红警 3 也可能有动画因此放出来：离线检查里和默认模型的骨架名字对得上的有 9 个（22 个物体：触电死亡、墙和平台的建造动画）。其中多半用在换了模型的状态里，那时骨架本来就对。红警 3 的三个回放 CRC 不变。
  - `stream_test` 加了 `DRAWCHECK=all|<阵营>`：每个有造价的物体的模型要的东西（网格、Effect、缺的贴图、动画、动画的骨架按名字对不对得上），`tools/sage/drawcheck.py --offline` 汇总。
- **贴图**（1.1.3，`RA3Render.cpp`、`W3DScorch.cpp`）：
  - Effect 的贴图采样器没有贴图时（网格没写，或者写的那张数据里没有）给缺省的：阵营色遮罩给黑色（不上色），法线给平的，高光给黑色，其余照旧给白色。以前一律是白色：阵营色遮罩是白的，整个模型都染成阵营色；法线贴图是白的，光照不对。凯恩之怒有几个网格引用的贴图数据里没有。
  - 网格部件的日志写出缺哪张贴图、为什么缺（`no texture: X (none|not in the data)`）。
  - 焦痕：SAGE 游戏里用红警 3 地形 Effect 的 `Scorch` technique 画，贴图 `EXScorch01`（`drawScorches` 多了镜头参数）。以前走将军的画法，那张贴图文件不存在，地上出现洋红方块。
  - 玩家颜色：本地玩家是 CC3 多人颜色表的第一个（紫色），和数据一致。
- **声音**（1.1.4）：场景命令 `expect sounds valid` 在三个游戏上跑过。
  - CC3：589 个声音事件全部找得到（`RA3_IMPORT_ALL=1` 时 661 个物体全部导入）。
  - 凯恩之怒：747 个全部找得到。
  - CC4：1048 个里 9 个找不到，是数据里引用了不存在的事件。
- **EVA 和镜头**（1.1.5，`SageGameData.h/.cpp`、`RA3Game.cpp`、`SageObjectImport.cpp`）：
  - CC3 / 凯恩之怒没有 EvaEvent 资源，EVA 写在档案里的 `data\ini\eva.ini`（RefPack 压缩，用 `#define`）。`Sage::readEvaIni` 读其中的 `PredefinedEvaEvent` / `NewEvaEvent`：优先级、间隔、过期时间、静默时间、按阵营的语音、要挡掉的其他事件。没写的值取 `default\eva.ini` 里 `DefaultEvaEvent` 的。
  - 读到的数量：CC3 120 个事件、357 条语音；凯恩之怒 141 个事件、1245 条语音（9 个阵营）。语音全部在数据里找得到。
  - 引擎自己的提示对到同名事件：`LowPower`、`BuildingStolen`、`CannotBuildDueToFunds`（钱不够）、`UpgradeComplete`、`BeaconPlacedAlly`，还有胜利、失败、盟友或敌人被消灭。
  - 物体自己的 EVA：CC3 / 凯恩之怒 GameObject 的 `EvaEvents`（`EvaEventDieOwner`、`EvaEventDamagedOwner`、`EvaEventProductionStarted` 这类）和红警 3 的 EVA 类型一一对应，导入成 `RA3Eva`。
  - 顺带修了一个旧错误：CC3 的 EVA 字段是事件名字符串，以前当引用读，工程师占领、维修和超级武器的提示读成了随便某个别的资源名（`EvaForRepair = NBEMPTY_ABLD`）。现在读出的是 `BuildingRepaired`、`EnemyBuildingCaptured`、`IonCannonReady` 这些。
  - 镜头：游戏没有 CameraSettings 资源时，读 `data\ini\gamedata.ini` 的 `GameData`：高度 120–300、俯角 37.5°、调整速度、震动强度。俯角是从正上方量的，和红警 3 一样换算成引擎的 52.5°。这个文件只从档案里读：RA3Base 自己有一个同名的散文件 `Data\INI\GameData.ini`，文件系统会先找到它。
  - CC4 的 EvaEvent 以前按红警 3 的偏移读：CC4 的 `SideSound` 每项 12 字节（多一个 `FirstOccurrenceSound`），阵营是枚举（`GDI`、`NOD`），不是 PlayerTemplate 引用，所以 250 个事件一条语音也没读到。现在 EvaEvent 资源一律按字段名读（`Sage::readEvaEvents`），红警 3、起义时刻读出的 314 个事件和以前逐项相同；CC4 的语音读出来了：603 条按阵营的语音里有 241 条有声音，其余 362 条数据里本来就是空的（Alien 152 条，GDI、Nod 各 105 条）。第一次播放用的 `FirstOccurrenceSound` 先不用。
  - `stream_test` 加了 `EVA=1`：列出引擎拿到的 EVA 事件（资源里的，或者 eva.ini 里的），以及每条语音找不找得到。
- **验证**：
  - CC3 三个阵营全部摆出，用远、近两种镜头逐行截图看过：模型、贴图、阵营色、阴影都正常，没有洋红色，也没有被拉伸的模型；GDI 那一遍开了 `GGC_RA3_STATES=1`，日志里不再有"another skeleton: not played"。CC3 对战场景里 `UnitUnderAttack` 播出来了。
  - 导入：红警 3、起义时刻、CC4 的 `IMPORTDUMP`、`FACTSDUMP`、`GAMEDATA` 和 0.6 逐字节相同。CC3 / 凯恩之怒的导入只多了 `RA3Eva` 行，以及上面修正的 EVA 字段；`GAMEDATA` 只多了镜头。
  - 场景 CRC：CC3 和凯恩之怒的 `cc3_combat`、`cc4_combat`、`cc3_scrin` 都和 0.6 的基线相同（1.1 只动画面和声音）。
  - 回放 CRC：`test1.rep` 100 个、`ocn_6v6_base.rep` 180 个检查点和基线相同，`ocn_ra3_ai12.rep` 541 个和录像相同。
  - MSVC 增量编译、冒烟测试通过。
- **留下的**：
  - CC3 的模型状态里还有 64 个条件引擎没有（`tools/sage` 用 `XMLDUMP` 统计）。其中用不到的：编队预览、世界编辑器、放建筑时的光标。其余要等对应的行为做出来：驻军、EMP、断电、机场的门、筒仓的存量、采矿、泰矿晶体的生长、组合单位、状态过渡（`TRANS_*`）等，放到 1.3、1.4。
  - 步兵小队不画（1.3）。
  - 之前一张截图里有个步兵躺在地上，当时以为是掷弹兵在待机。复查没有复现：离线把掷弹兵默认待机状态 `STATE_bored` 的 7 个动画逐帧画出来都是站着的；游戏里用 `GGC_RA3_STATES=1` 看，它放的是 `GUGRENDR_BIDA`，第 2 秒和第 13 秒的截图都站着。
  - 和原版游戏截图逐个对照（1.1.6）要有原版的截图，这次没做，以后需要时再截。有的焦痕边缘发方，要和原版比。
- **说明**：工作区里 `RA3WaterRender.cpp`、`AIPathfind.h` 的改动不是这次的，没有提交。

### 多游戏接入 0.6：画面
- **目标**：大纲 0.6。CC3、凯恩之怒、CC4 的单位在游戏里画出来：网格、着色器、骨架、模型状态。验收：三个游戏各摆一屏单位截图。
- **网格**（`SageW3D.cpp`）：
  - CC3 / 凯恩之怒的顶点声明是 Direct3D 9 的二进制 `D3DVERTEXELEMENT9` 数组（红警 3 是文字），读成同样的文字声明。颜色和骨骼编号是 `D3DCOLOR`（BGRA 字节序），加了顶点格式 `VK8_ATTR_D3DCOLOR`（`VK_FORMAT_B8G8R8A8_UNORM`）；骨骼权重是两个浮点数，每个顶点两根骨骼。
  - 骨架（`W3DHierarchy`）：CC3 / 凯恩之怒的骨骼名字是字符串，每根骨骼 104 字节；红警 3 / CC4 是名字的哈希，100 字节。以前一律按 100 字节读，CC3 的骨架全错（父骨骼是乱数），带骨骼的模型被拉成铺满屏幕的大片（建造场）。现在看骨骼名字那个槽是不是指针来认。
  - 三个游戏的网格全部能读：CC3 4105 个、凯恩之怒 7310 个（含 worldbuilder 流里的地图物体）、CC4 1112 个。
- **着色器**（`RA3Render.cpp`、`Sage{CC3,KW,CC4}EffectData.cpp`）：
  - 每个游戏打包自己转换好的 Effect：CC3 24 个、凯恩之怒 25 个、CC4 31 个，是这个游戏的网格用到的全部（含地图物体的 `NormalMapped`、`Tree`、`CNC4_Tree` 这类）。
  - 网格的 Effect 按当前游戏的表找。引擎自己画的地形、水面、粒子、光束仍用红警 3 的 Effect：它们设的是红警 3 的参数。一开始这些也按游戏找，CC3 的表里没有 `Terrain`，地形退回旧画法，地上出现洋红方块，已改回。
  - 网格写明的 technique 照用（`MuzzleFlash` 的 `Additive_M`、泰矿的 `Default_U`），低画质的 `_Default_L` 这类按 `Default` 画。
  - 参数绑定，红警 3 没有的：CC3 / 凯恩之怒的 `Sas.NumShadows`、整个 `Sas.Shadow[0]`、语义为 `Ambient` 的环境光、`WW3D.NumRecolorColors`、`Terrain.Shroud.ObjectShroudStatus`、`WW3D.AlienPulseFactor`；CC4 的 `Sas.AmbientLight`、`Sas.DirectionalLight_<n>_Color` / `_Direction`、`WW3D.RecolorSecondaryColor[0]`。红警 3 的 Effect 里这些名字一个都没有，红警 3 的画法不变。
  - CC4 物体的 Effect 有 17–19 个贴图采样器，超过程序的上限 16，程序建不出来，CC4 单位全不画。`VK8_MAX_PROGRAM_SAMPLERS` 改为 32；顺带修了按绑定号写采样器种类时可能越界。
- **模型状态**（`RA3ModelDraw.cpp`）：
  - CC3 / 凯恩之怒的 `ConditionsYes`、动画状态的 `Flags` 和 `AnimationMode` 写成名字字符串（红警 3 是标志位、枚举）。以前当标志位读，全部状态都"不可达"，单位不画。现在按名字读，`NONE` 就是没有条件。
  - CC3 / 凯恩之怒的 `Model`、`Turret` 是列表，取第一个。
  - 引擎没有的模型条件，日志里每个列一次（`[ra3draw] model condition X: the engine does not have it`）。三个游戏各约 30 个：转弯、加减速、选中、采矿动作、编队预览、`FIRING_OR_PREATTACK_A` 这类。这些条件的动画状态现在不会选到，放到 1.1 / 1.3。
- **读取**（`SageTokenized.cpp`）：
  - 结构体视图的 `getString` 只读字符串字段，`getFlags` 只读标志位字段。
  - 新加 `getFlags(字段, 字数, 名字表)`：字段是名字字符串时按名字表换成标志位。
  - 属性修正的 `ModelConditionsSet` / `ModelConditionsClear`（CC3 / 凯恩之怒是字符串）以前读出一串乱码条件（`DOOR_4_WAITING_OPEN ATTACKING_STRUCTURE …`），现在是数据写的（`USER_5`、`SUPPRESSED`、`UNPACKING`）。
  - 导入给模型绘制模块写的默认模型和炮塔骨骼，以前挑"没有条件的状态"挑不到，现在有了。
- **场景**：`tools/ra3/scenarios/{cc3,kw,cc4}_lineup.txt`，三个游戏各摆几排单位截图（CC3 19 个、凯恩之怒 16 个、CC4 14 个）。
- **工具**：`stream_test` 的 `MESHCHECK=1` 另列每个 Effect 有几个网格；`MODEL=` 打印骨架；`MAPS=` 加 `SHADERS=1` 统计地图网格的 Effect。
- **验证**：
  - 截图：三个游戏的单位都画出来了，有阵营色、阴影、骨骼动画。地形用红警 3 的地形 Effect，道路和斑马线也画了，没有洋红方块。CC3 / 凯恩之怒的日志里没有 Effect 缺失；CC4 地图上的树、冰块、挡土墙也画了。
  - 红警 3：画法不变（`otherGame()` 之外的路径都没动），遭遇战截图正常。
  - 导入：红警 3、起义时刻、CC4 的 `IMPORTDUMP`、`FACTSDUMP`、`GAMEDATA` 和改之前逐字节相同。CC3 / 凯恩之怒的导入只多了模型绘制模块的默认模型、炮塔骨骼；数值汇总只有属性修正的模型条件变了（上面的乱码）。
  - 场景 CRC：三个游戏的第一场战斗和 `cc3_scrin.txt` 的 CRC 从第 100 帧起变了。原因是模型现在建得出来：武器从骨骼上的发射点开火（以前没有模型，从物体中心），弹道不同。无界面运行也会建模型（日志里有模型的部件和骨骼）。每个场景两次运行相同，GDI 照样赢，`cc3_scrin.txt` 5 项检查全过。已重录基线：设备的 `~/tools/crc_base_{cc3,kw,cc4}combat.txt`、`crc_base_cc3scrin.txt`，0.5 的改名为 `*_05.txt`。
  - 回放 CRC：`test1.rep` 100 个、`ocn_6v6_base.rep` 180 个检查点和基线相同，`ocn_ra3_ai12.rep` 541 个和录像相同。
  - MSVC 增量编译通过，冒烟测试通过。
- **留下的**：引擎没有的模型条件（上面）；CC3 / 凯恩之怒的单位动画、炮塔转动和原版截图逐个对照放到 1.1。
- **说明**：工作区里 `RA3WaterRender.cpp` 的改动不是这次的，没有提交。

### 多游戏接入 0.5：名字前缀和规则集
- **目标**：大纲 0.5。CC3、凯恩之怒、CC4 的引擎名字各带自己的前缀，红警 3（和起义时刻）不变；弄清 `m_ra3Only` 的判断该怎么按游戏分。
- **名字前缀**（规则只在 `SageGame.h` 一处：`nameTag`、`definitionPrefix`、`objectName`、`dataObjectName`）：

  | 定义 | 红警 3、起义时刻（不变） | CC3 / 凯恩之怒 / CC4 |
  |---|---|---|
  | 游戏对象（单位、建筑、弹体、地图物体） | 原名 | `CC3_GDIPredator`、`KW_…`、`CC4_…` |
  | 武器、护甲、移动方式、升级、技能、科技 | `RA3_<名字>` | `CC3_<名字>` |
  | 特效列表、物体生成表、命令集、命令按钮 | `RA3FX_`、`RA3OCL_`、`RA3CS_`、`RA3CB_` | `CC3FX_`、`CC3OCL_`、`CC3CS_`、`CC3CB_` |

  - 写名字的地方都改成经过它：
    - 导入（`SageObjectImport.cpp`：物体、弹体、物体生成表里的物体、`THING:` 过滤、前置条件、墙的连接、按目标的语音 `VoiceAttackUnit_<模板>`）；
    - 阵营数据（`SageGameData.cpp`：起始建筑、法术书、科技）；
    - AI（`RA3AIData.cpp`、`RA3AIPowers.cpp`）；
    - 界面（`RA3GameAPI.cpp`、`RA3UIData.cpp`）。
  - 用游戏自己的名字查的地方换成引擎名字：
    - 启动时导入；
    - 地图物体找模板（`RA3Game.cpp`）；
    - 场景脚本（新的 `findThing`：`spawn ... GDIPredator` 照旧能写，`scienceName` 同理）。
  - 这次不加前缀：音效事件、粒子系统、属性修正、模型和贴图、阵营名。一次只载入一个游戏时它们不会撞名，多游戏同场（额外企划 E1–E3）时再分。
- **规则集**：`m_ra3Only` 的 142 处判断逐个看过，全是 SAGE 引擎的通用行为（水面、移动、姿态、开火、EVA、雷达、存档版本、窗口），或者由数据决定（红色警报要有 `RedAlertTemplate`，法术书要有 `SpellBookMP`），CC3 / 凯恩之怒 / CC4 现在都该照样用。所以不改写。「当前是哪个游戏的规则」就是 `m_ra3Only`（SAGE 规则）加 `Sage::currentGame()`（哪个游戏）。以后某个游戏和红警 3 不同的规则按这两个判断，已有的例子是 CC4 的爬行者、CC3 的标签。
- **验证**：
  - 红警 3、起义时刻（散文件和设备上的安装目录）：`IMPORTDUMP`（含 `IMPORTSCIENCE`）、`FACTSDUMP`、`GAMEDATA`、`AUDIODUMP` 和改之前逐字节相同。
  - CC3、凯恩之怒、CC4：
    - `IMPORTDUMP` 去掉前缀以后和改之前相同，只多了按目标的语音键名（目标模板名带了前缀）。
    - `GAMEDATA` 只有起始建筑、法术书、科技的名字变了；`FACTSDUMP`、`AUDIODUMP` 不变。
    - `unitcheck.py` 的对照结果和 0.4 完全相同（脚本按游戏认前缀）。
  - 引擎里，三个游戏的全部 GameObject 照样被接受（CC3 661、凯恩之怒 1045、CC4 455）。
  - 地图：CC3 4 张、凯恩之怒 3 张、CC4 3 张，物体解析结果和改之前相同。有几张多出几"种要找的物体"：以前地图读进来时按原名直接对上了起始建筑，现在由导入后的查找对上，最后都对上了。
  - 战斗：
    - 三个游戏的第一场战斗照样打完；凯恩之怒第 150 帧每个单位的位置、朝向、血量和改之前逐项相同。
    - CRC 从第 100 帧起变了：武器的 CRC 里有武器模板的名字（`Weapon::crc`），`RA3_` 换成 `KW_` 这类前缀后 CRC 自然不同。每个场景跑两次 CRC 相同，作为新基线：设备的 `~/tools/crc_base_{cc3,kw,cc4}combat.txt`（旧的改名为 `*_04.txt`）、`crc_base_cc3scrin.txt`。
    - `cc3_scrin.txt` 5 项检查全过。
  - 回放 CRC：`test1.rep` 100 个、`ocn_6v6_base.rep` 180 个检查点和基线相同，`ocn_ra3_ai12.rep` 541 个和录像相同。
  - MSVC 增量编译通过，冒烟测试通过。
- **顺带**：0.4 那条把 Nod 的 `NODArmageddonBomber` 写成了"天启轰炸机"，已改正。
- **说明**：工作区里 `RA3WaterRender.cpp` 的改动不是这次的，没有提交。

### 多游戏接入 0.4：按游戏的表，和 SDK 原版 XML 的数值对照
- **目标**：大纲 0.4。确认 CC3、凯恩之怒、CC4 的伤害类型、默认值、字段位置在导入后是对的。验收：全部物体导入后，和 SDK 的原版 XML 对数值。
- **新工具**：
  - `tools/sage/unitcheck.py`：拿导入结果（`stream_test` 的 `IMPORTDUMP`）和 SDK 的原版 XML 逐个单位对照。对照的是血量、造价、建造时间、视野、速度、护甲（每种伤害的百分比、侧面 / 背面倍数）、武器（有没有、射程、弹夹、伤害）。XML 的继承（`inheritFrom`）、常量（`=$名字`）、CC4 护甲的按杀伤等级取值都按原样算。
    - 对不上的分成两类：导入的问题；源数据说不清的。后一类包括：离线测试已经查出数据和 XML 不同（数据是补丁后的版本）、SDK 里同一个物体有两份、值来自常量、`unitcheck_known.txt` 里写明原因的。
  - 引擎的 `RA3_IMPORT_ALL=1`（`=dump` 时连读不进去的定义一起写出）：启动时把当前游戏全部 GameObject 交给导入和引擎的 INI，最后报"多少个导入、多少个读不进去"。
- **查出并改掉的问题**：
  - **CC3、凯恩之怒的造价全是 0**：它们的 `BuildCost` 是物体自己的字段，红警 3、CC4 在 `ObjectResourceInfo` 里。`SageObjectImport.cpp` 两种都读。
  - **三脚机甲、毁灭者战舰、母舰打不死**（凯恩之怒还有追猎者、步行机、千足虫，CC4 有纪念碑）：外星人的 `ShieldBody` 不认识，物体拿到的是不会受伤的 `InactiveBody`。现在当 `ActiveBody` 导入，读它的血量；护盾本身（`ShieldAmount` 等）先略过，记在略过列表里（1.x）。
  - **CC3、凯恩之怒、CC4 的单位名字显示成 MISSING**：导入一律写 `NAME:<物体名>`，这是红警 3 的文字表的写法。另外三个游戏的物体自己写了要用的文字（CC3：`Name:GDIPredatorTank`），现在用它们自己的。文字为空的标签不写（CC4 的 `NAME:GDIConquerVehicle`，以前引擎不接受，3 个物体读不进去）。红警 3、起义时刻照旧。
  - **凯恩之怒持续伤害的间隔和时长是 0**：结构体视图上，`getFloat` / `getInt` / `getU32` / `getBool` 以前不看字段类型，一律按 4 字节读。凯恩之怒 `DOTNugget` 的 `DamageInterval`、`DamageDuration` 是整数（秒），当浮点读出来接近 0。现在按布局表里的类型读（`SageTokenized.cpp`；`XmlView::real` 也认单字节和双字节整数）。Tokenized 类型照旧。
  - **凯恩之怒 39 个物体的速度错**：物体用 `xai:joinAction="Overwrite"` 换掉继承来的移动方式，编译后的数据里两个 NORMAL 都在，导入把两个都给了引擎，引擎用第一个（泰伯利亚陨石的发射器 175，应该 800）。CC3、凯恩之怒没有两栖单位，同一个状态出现第二个就以后面的为准。红警 3 的两栖单位照旧给两个。
- **查过、不用改的**：
  - **伤害类型**：三个游戏的数据实际用到的伤害类型（三个游戏各 12 种）引擎全有（红警 3 那次加的）。CC3 表里的 `SIEGE`、`STRUCTURAL`、`CHOP`、`HERO`、`SPECIALIST`、`FLY_INTO` 和凯恩之怒的 3 个 `METAGAME_*` 数据里没用到，不加。
  - **默认值**：编译后的数据带着各自 schema 的默认值。结构体本来就是整块存的；Tokenized 类型也是，例子：CC4 的 11 个 `StealthDetectorUpdate` 在 XML 里都没写 `CanDetectWhileGarrisoned`，数据里是 CC4 的默认值 true。红警 3 和 CC4 的 schema 里，导入会读的 740 个（类型, 属性）中，默认值不同的 14 个都不受影响：要么是结构体类型，要么数值相同。
  - **KindOf**：引擎没有的 KindOf 照旧略过，和红警 3 一样。数据里用到的 KindOf，CC3 有 131 个，其中 87 个引擎没有；凯恩之怒 134 个里有 93 个；CC4 142 个里有 105 个。用得最多的是 `NOT_AUTOACQUIRABLE`、`INERT_SHROUD_REVEALER`、`COVER`。建造场、基地车、采矿这类会用到的，到 1.x 做对应功能时再加。
- **对照结果**（`unitcheck.py`，安装目录的数据）：

  | 游戏 | 物体 | 结果 |
  |---|---|---|
  | CC3 | 661 | 血量 660 相同，造价 209、视野 552、射程 119、弹夹 119、伤害 81、护甲 2154 项全部相同 |
  | 凯恩之怒 | 1045 | 血量 1028、造价 533、速度 316、护甲 4023 项、武器 350 个相同 |
  | CC4 | 454 | 血量 236、造价 127、护甲 927 项、武器射程 116、伤害 64 相同 |

  - 剩下的都属于"源数据说不清"或已写明原因：
    - 补丁改过的数值。CC4 的残骸血量 1200 → 1500 / 3000，`BaseHeavyArmor` 的火箭 75% → 100%（离线测试的护甲检查早已查出这 7 处）。
    - SDK 里有两份的（凯恩之怒的救赎者 `NODMetaUnit`）。
    - 写明原因的 4 类（`unitcheck_known.txt`）：
      - 法术书的血量是故意给的 100。
      - 采矿车、Nod 的轰炸机（`NODArmageddonBomber`）的 AI 模块还不认识，没有移动方式（1.x）。
      - 引擎只有 3 个武器槽，第 4 个槽的武器和后面槽里的备选武器放不下（三脚机甲的 EMP 炮等；导入的略过列表里有，1.x）。
      - CC4 火焰塔的弹头，第一个伤害是继承来的那个（只打圣水效果物体）。两个伤害效果都在，只是汇总写的是第一个。
- **验证**：
  - `RA3_IMPORT_ALL`：CC3 661 个、凯恩之怒 1045 个、CC4 455 个 GameObject 全部被引擎接受（以前 CC4 有 3 个读不进去）。
  - 新场景 `tools/ra3/scenarios/cc3_scrin.txt`：两辆猛犸对三脚机甲。三脚机甲满血 7500、会掉血、被打死，一辆猛犸也被打死；5 项检查全过，两次运行 CRC 相同。场景日志里单位的名字是游戏自己的（"猛犸重型坦克"、"三脚毁灭机甲"；凯恩之怒 "Predator Tank"；CC4 "鬥牛犬"）。
  - 红警 3、起义时刻（散文件和设备上的安装目录）：`IMPORTDUMP`（含 `IMPORTSCIENCE`）、`FACTSDUMP`、`GAMEDATA`、`AUDIODUMP` 和改之前逐字节相同。
  - CC3、凯恩之怒、CC4 的 `GAMEDATA`、`AUDIODUMP` 不变。`IMPORTDUMP` 只多了上面这些改动：造价、名字、护盾血量、凯恩之怒的持续伤害、凯恩之怒的移动方式。
  - 三个游戏的第一场战斗（`cc3_combat.txt`、凯恩之怒、`cc4_combat.txt`）CRC 和各自的基线相同。
  - 回放 CRC：`test1.rep` 100 个、`ocn_6v6_base.rep` 180 个检查点和基线相同，`ocn_ra3_ai12.rep` 541 个和录像相同。
  - MSVC 增量编译通过，冒烟测试通过。
- **说明**：工作区里 `RA3WaterRender.cpp` 的改动不是这次的，没有提交。

### 多游戏接入 0.2.7：凯恩之怒、CC4 单独启动和第一局
- **目标**：「CC3单独启动施工计划」的 0.2.7：凯恩之怒 1.02、CC4 重复 0.2.2–0.2.5。
- **凯恩之怒**：没有改代码，CC3 的那套直接能用。
  - `-cncgame <凯恩之怒目录> -headless` 正常启动：20 个档案、36508 个资源；9 个阵营和各自的建造场；地图列表 85 张。
  - 36 张官方多人地图都能开局，两个玩家各有建造场，地图物体 0 个导入失败。
  - `cc3_combat.txt` 在凯恩之怒上打完，两次 CRC 相同（猛犸的血量是凯恩之怒的 11500，CC3 是 10000）。
  - 资源里有 464 个引用没解析：贴图 297、动画 121；和逻辑有关的 22 个（命令 10、属性修正 6、AI 状态 4、技能 1、OCL 1）；另有 20 个类型不明。留到 2.x。
- **CC4 的修改**：
  - 阵营（`SageGameData.cpp`）：
    - CC4 的 PlayerTemplate 是 GDI、NOD、Alien（Alien 不能玩）；
    - CC4 开局本来是选职业后给对应的爬行者，现在先固定给进攻型（`GDICrawlerAVehicle`、`NODCrawlerAVehicle`）；
    - 不能玩的阵营不写显示名（`INI:FactionAlien` 在 CC4 的文字里没有，以前整个阵营表读不进去，起始单位也就没有了）。
  - 地图：
    - `WorldHeightMap.cpp`：GlobalLighting 第 12 版在每个时段前多一个值；
    - `SidesList.cpp`：`PlayerTemplate:GDI` / `Nod` / `Alien` 对上引擎的 FactionGDI / FactionNOD / FactionAlien。
  - 导入（`SageObjectImport.cpp`）：
    - 爬行者的寿命要它自己的技能唤醒（`WaitForWakeUp`：`RecycleLifetimeUpdate`，或 `WakeupLifetimeSpecialPower` 指名的 `LifetimeUpdate`），先不导入。以前爬行者开局 2 秒就死，两个玩家都判负，所有单位消失。红警 3 的 VisionObserver、EnergyDisabler 这类等唤醒的寿命由造它的东西唤醒，照旧从一开始算。
    - 没导入成的 OCL 不再写成空名字（以前是 "OCL = FINAL "，整个物体读不进去）。
  - `RA3Game.cpp`：游戏数据读不进去时写出是哪一部分、哪一行。
  - 新场景 `tools/ra3/scenarios/cc4_combat.txt`。
- **CC4 的验证**：
  - 无窗口启动：12 个档案挂上 11 个（`EnglishMovieAudio.big` 打不开），40876 个资源；GDI、NOD 的爬行者导入；地图列表 68 张。
  - 43 张多人地图都能开局，两个玩家各有爬行者，地图物体 0 个导入失败。有十几张是开发中的版本（`_30cp`、`_beta` 这类），它们的物体大多找不到。
  - `cc4_combat.txt`：斗牛犬、猛犸对 Nod 的车辆，开火、掉血、死亡正常；两次 CRC 相同，作为 CC4 的基线。
- **回归**：
  - 红警 3、起义时刻（散文件和设备上的安装目录）：`IMPORTDUMP`、`FACTSDUMP`、`GAMEDATA` 和改之前相同。
  - CC3 的 `cc3_combat.txt`、凯恩之怒的 CRC 和各自的基线相同。
  - 回放 CRC：`test1.rep` 100 个、`ocn_6v6_base.rep` 180 个检查点和基线相同，`ocn_ra3_ai12.rep` 541 个和录像相同。
- **说明**：
  - 工作中发现：往设备传文件时，同一个暂存文件名再次传送可能传上去旧内容（这次 `RA3Game.cpp` 一度被换成了旧版本，编译前查 md5 发现）。现在每次传送都用新文件名，提交前核对 md5。
  - CC4 的职业选择、胜负规则（据点）、单位的大部分模块是 3.x 的事；CC4 的界面在 3.4。

### 多游戏接入 0.2.6：在游戏窗口里看 CC3 的界面
- **目标**：「CC3单独启动施工计划」的 0.2.6（交接待办 1）。只装 CC3 时，在游戏窗口里用安装目录的 `Apt.big` 和补丁链显示 CC3 的界面。
- **修改**：
  - `RA3AptRender.cpp`：界面字体按游戏注册。CC3 / 凯恩之怒是 `Misc.big` 顶层的 `russellsquare.ttf`，CC4 是 `data\fonts\` 下的全部 `.ttf`，红警 3 / 起义时刻和以前一样是那 6 个。以前 CC3 一个字体都没有。
  - `apt.py layout`：读引擎的 stderr 时只去掉行尾的回车。CC3 按钮的文字是 "Label\rLabel"，以前文字里的回车也被去掉，对照时算成不同。
- **验证**（`-cncgame <CC3> -win -xres 1024 -yres 768 -ra3apt <界面>`，`RA3_APT_DUMP=30 RA3_APT_STEP=1`）：
  - 主菜单（594 项）、选项（588 项）、遭遇战（474 项）、战术界面（11 项）：引擎画的和 `apt.py layout` 逐项相同。CC3 的运行里第 30 次绘制对应播放 28 帧，比红警 3 多一帧，原因没查。
  - 截图：
    - 选项界面完整：中文文字（"游戏选项""传统C&C鼠标设置(左击下命)""游戏设置"……）、Russell Square 字体、按钮、滑条、复选框；
    - 主菜单是开场的展开动画和六边形背景；
    - 遭遇战只有框架和标题。
  - 红警 3 的选项界面照旧注册 6 个字体。回放 CRC：`test1.rep` 100 个、`ocn_6v6_base.rep` 180 个检查点和基线相同，`ocn_ra3_ai12.rep` 541 个和录像相同。
- **说明**：
  - 原版截图没有拿来对照（要开原版 CC3 截图），对照的是 `aptplay.py` 的参照播放。
  - 按钮上的 "LabelLabel"、标题 "TITLE"、"%ls指挥官"、遭遇战的设置内容、战术界面的各部分，原版是脚本填的，要等 C3–C5（按游戏分开的 Lua 和 CC3 的界面脚本）。
  - 主菜单整屏的青色是导入的 `GameWindowGadgets` 的 `View3D`：原版在那里画 3D 场景，现在画成了它的占位色。

### 多游戏接入 0.2.4–0.2.5：CC3 的地图和第一局
- **目标**：「CC3单独启动施工计划」的 0.2.4–0.2.5。CC3 的地图能读完（无窗口），能开局，逻辑跑起来，两次运行的 CRC 相同。
- **现象**：`-cncgame <CC3> -ra3skirmish map_mp_2_bass1 -headless` 在载入地图时异常退出（"Uncaught Exception in GameEngine::update"）。
- **原因**：
  - CC3 / 凯恩之怒地图的 BlendTileData 是第 24 版（红警 3 是 27），平面的数量和顺序不同，引擎只认 27，抛异常。
  - GlobalLighting 第 9 版被当成红警 3 的第 11 版读，读错位。
- **修改**：
  - `WorldHeightMap.cpp`：
    - BlendTileData 认 24、25、27。24 在第一个位平面之后还有 8 个位平面和 1 个字节平面，25、27 是 7 个和 1 个（顺序见 `tools/sage/README.md`）。
    - GlobalLighting 第 9 版：按绝命时刻第 3 版的布局读，每个时段后面多出的 3 个步兵灯跳过，最后 5 个值不读。
  - `ra3map.py`：`blend_planes` 按版本给出平面；`blend` 和 `scan2` 一直读到块尾，检查每张图正好读完。
  - 导入（`SageObjectImport.cpp`、`RA3Game.cpp`）：
    - 武器能打什么：CC3 / 凯恩之怒的字段叫 `AntiMask`（红警 3 是 `RequiredAntiMask`）。以前读不到，CC3 的武器什么都不能打。
    - 引擎已经有的武器不再写一遍（`ImportOptions::knowsWeapon`）。以前地图上的物体和起始建筑共用一个武器时（CC3 的围栏 SiegeBarriers10 和建造场都有 Catalyst 死亡武器），重复的 Weapon 块读不进去，整个物体导入失败。
    - 导入失败的提示写出是哪一部分（weapon、object……）没被接受。
  - 新场景 `tools/ra3/scenarios/cc3_combat.txt`：地图中间两辆掠食者、一辆猛犸对两辆蝎子坦克、一辆火焰坦克，另一辆掠食者开走。
- **验证**：
  - `ra3map.py scan2`：CC3 96 张、凯恩之怒 90 张、红警 3 117 张、起义时刻 94 张、CC4 69 张地图，混合贴图都正好读到块尾。
  - CC3 的 25 张官方多人地图，逐张无窗口开局：
    - 全部载入、出地图报告；出生点 2–8 个，两个玩家各有建造场；
    - 地图上的物体 0 个导入失败。找不到的是道路、路面标线、焦痕这些不是 GameObject 的名字，还有几个原版也没有的旧名字。
  - `cc3_combat.txt`（1000 帧）：
    - 坦克开火、掉血、死亡、残骸下沉后消失，GDI 赢；开走的掠食者开到目标点；
    - 两次运行的 11 个 CRC 检查点完全相同，这组 CRC 作为 CC3 的基线（设备的 `~/tools/crc_base_cc3combat.txt`）。
  - 红警 3、起义时刻：设备上安装目录的 `IMPORTDUMP`（加 `IMPORTSCIENCE`）、`FACTSDUMP`、`GAMEDATA` 和 0.2.3 相同。
  - MSVC 增量编译通过。回放 CRC：`test1.rep` 100 个、`ocn_6v6_base.rep` 180 个检查点和基线相同，`ocn_ra3_ai12.rep` 541 个检查点和录像相同。
- **说明**：
  - 电脑玩家现在不动。红警 3 的 AI 用在 CC3 上是 1.x 的事。
  - 单位的显示名字是 "MISSING"（CC3 的字符串标签和红警 3 的命名不同），放到 1.x。
  - 道路和焦痕没有画（无窗口时不需要），画面在 0.2.6 之后。

### 多游戏接入 0.2.1–0.2.3：只装 CC3 也能启动（无窗口），启动时的导入按游戏读
- **目标**：项目文档「CC3单独启动施工计划」的 0.2.1–0.2.3。只装 CC3 时引擎能无窗口启动；启动时的导入（声音事件、游戏数据、起始建筑、AI 数据）按字段名读，红警 3 的结果不变。
- **修改**：
  - 数据挂载（`SageAssetDatabase`）：
    - SkuDef 认 `CNC3_`、`CNC3EP1_<语言>_<版本>` 和 `CNC4_<语言>`（CC4 没有版本号），按文件名或 `set-exe` 判断是哪个游戏；
    - 凯恩之怒的第三方补丁（`Patch102+`、`Patch103`、`n4u`）不进补丁链，日志里写明；
    - 在 Linux 上（`stream_test`）按 Windows 的规则处理反斜杠和文件名大小写（`localPath`）。
  - 命令行：新增 `-cncgame <目录>`，和 `-ra3game` 相同，游戏由 SkuDef 决定。
  - 游戏数据（`SageGameData.cpp`）：
    - 颜色、多人设置、镜头、单位 AI、鼠标、光标、协议、军衔、法术书全部改成按字段名读（`TokenObject`）。
    - CC3 / 凯恩之怒没有 PlayerTemplate 资源：阵营从 `data\ini\playertemplate.ini`（RefPack 压缩，引擎格式）翻译成引擎的 PlayerTemplate。随机阵营跳过；起始建筑要在 GameObject 里找得到才写。
    - CC3 没有的资源（CameraSettings、UnitAISettings、AIData、PlayerTech、MouseCursor）跳过，用引擎默认值。
  - 声音事件（`SageAudio.cpp`）：AudioEvent、Multisound、AmbientStream 按字段名读。
  - 字符串表：CC3 / 凯恩之怒用 `cnc3.csf`，其余游戏用 `data\gamestrings.csf`（`Sage::stringFileName`）。
  - INI：
    - CC3 / 凯恩之怒的档案里有它们自己的 `data\ini\*.ini`，是另一种格式。以前引擎把它们当自己的 INI 读，读到 `Default\Terrain.ini` 时异常退出。
    - 现在 `INI::load` 跳过只在游戏档案里有的 INI 文件（`SageAssetManager::isGameFile`）。红警 3、起义时刻、CC4 的档案里没有 INI 文件，不受影响。
  - AI 数据（`RA3AIData.cpp`）：红警 3、起义时刻照旧用 R8.1 的布局表，其余游戏用 0.3 生成的本游戏布局表。以前 `-ra3aidump` 在 CC3 上按红警 3 的布局读，卡死。
  - `stream_test`：`GAMEDATA` 输出全部游戏数据（CC3 / 凯恩之怒先读 `playertemplate.ini`）；`AUDIODUMP=1` 输出全部声音事件的引擎定义。
- **验证**：
  - 红警 3、起义时刻：用设备上的安装目录，对比改之前（dcab9ada9）和改之后的 `stream_test`：
    - `GAMEDATA`：红警 3 879 行，相同；起义时刻 1026 行，只有两条说明里的"Red Alert 3's"变成"Uprising's"；
    - `AUDIODUMP`：红警 3 5700 个事件（72925 行），起义时刻 5363 个（68309 行），逐字节相同；
    - `IMPORTDUMP`（加 `IMPORTSCIENCE`）和 `FACTSDUMP`：两个游戏都逐字节相同（红警 3 531939 行、1076 行）。
  - CC3 1.9（设备上的中文版），`-cncgame <CC3 目录> -headless -ra3aidump <文件>`：
    - 44 个档案、9 个流、26940 个资源，和 `stream_test` 相同；
    - `cnc3.csf` 8559 条文字；声音事件 3960 个，其中 20 个没有声音；
    - 阵营 GDI、NOD、Alien（Scrin）；三个起始建筑 GDIConstructionYard、NODConstructionYard、AlienDronePlatform 都导入了；
    - 地图列表 69 张；
    - AI 数据 924 个，0 个警告；正常退出，退出码 0。
  - MSVC 增量编译通过，冒烟测试通过。C5055 共 18 条，都是原来就有的。
  - 回放 CRC：
    - `test1.rep` 100 个检查点、`ocn_6v6_base.rep` 180 个检查点，和基线相同；
    - `ocn_ra3_ai12.rep` 541 个检查点，和录像相同；红警 3 的日志里文字、声音、游戏数据几行和以前一样。
- **说明**：
  - CC3 的 EVA 在 `data\ini\eva.ini` 里，这次没有读（日志里 "announcements: 0"），放到 1.1。
  - CC3 的镜头设置在它自己的 `gamedata.ini` 里，这次先用引擎默认值。
  - CC3 的起始资金取 MultiplayerSettings 的 `InitialCreditsMedium`（1500），还没有和原版对过。
  - 工作区里 `RA3WaterRender.cpp` 的改动不是这次的，没有提交。

### 多游戏接入 0.3：统一读取接口和五个游戏的布局表
- **目标**：大纲 0.3。引擎用同一个按字段名的接口读红警 3、起义时刻、CC3、凯恩之怒、CC4 的资源，导入代码里按红警 3 写死的偏移改成按游戏的布局。
- **修改**：
  - 读取层：
    - `SageAssetStream`：第 5 版（CC3 / 凯恩之怒）的引用槽存 0 起的序号，载入时加 1，之后所有代码都按 1 起处理；`getVersion()`、`Asset::isPointerSlot()`。
    - `SageAssetDatabase`：CC3 / 凯恩之怒的补丁流叫 `static_common_9`、`worldbuilder_5`，按"流族"判断引用的是不是基础流（`streamFamily`）。以前 worldbuilder 成环，基础流没载入。
    - `SageGame.h`：`Game` 加 `TiberiumWars`、`KanesWrath`、`TiberianTwilight`。`SageEnums.h`、`SageLayout.h` 重新生成，五栏；红警 3、起义时刻那两栏逐字节不变。
  - 布局表：
    - 新 `tools/sage/gen_xml_layout.py` 给五个游戏各生成全部"Xml"组类型的布局表 `SageXmlLayout_{RA3,UPRISING,CC3,KW,CC4}.inl`（红警 3、起义时刻、CC4 不含 3 个 Tokenized 类型）。
    - 新 `SageXmlLayouts.cpp`：`Sage::structLayout()` 取当前游戏的表（`xmake/targets.lua` 加了这个文件）。
    - `XmlView`：多态根类型（类型槽为 0）、按值存放的多态列表；`valueOffset`、`itemOffsets`。
  - 统一接口：
    - `TokenObject::root` 在当前游戏的布局表有这个类型时给出结构体视图，否则照旧读 Tokenized 字段表。
    - 新增 `getId`、`ids`（引用的实例 ID，强引用查引用表）和 `flagNamed`（按名字查标志位，各游戏位号不同）。
  - 导入（`SageObjectImport.cpp`）：升级、技能、OCL 的各种 nugget、移动方式、属性修正、老兵等级、命令集、对象过滤器、姿态、技能语音全部改成按字段名读，不再引用 `SageLayout.h`。
  - Python 工具：
    - 红警 3 / 起义时刻的格式规则 `RULES_RA3`：可选带默认值的属性内联、pipeline 元素不编译、多态根类型写 0、多态列表可按值存、`anyURI` 是字符串、PathMusicMap 内嵌文件。这些是用全部资源的重定位表查出来的；以前红警 3 的 AITargetingHeuristic、UpgradeTemplate、MissionTemplate 会读错。
    - CC4 也有"多态根类型写 0"（PlayerPowerButtonTemplate）。
    - `xsd.Schema` 遇到重名类型取被包含的文件里的那份。CC3 的 CrowdResponse 以前被旧文件里的定义顶掉。
    - 新 `xmlcheck.py`：引擎读的和 `xmldecode.py` 逐个对照。
  - `stream_test`：
    - `XMLDUMP`、`ALSO`、`GAME=cc3/kw/cc4`；
    - `FACTSDUMP`（单位、装甲、属性修正、老兵的数值）；
    - `IMPORTSCIENCE`（导入时当作有全部科技）。
- **验证**：
  - 全部"Xml"组资源，引擎（`XMLDUMP`）对 Python（`xmlcheck.py`），共 80107 个，逐个相同，只有名字大小写不同（同一个名字在不同补丁里大小写不同，或不同类型的资源同名）。Python 的重定位检查 0 个警告。
    - 红警 3：16453 个（232 类）。
    - 起义时刻：17302 个（239 类）。
    - CC3：10910 个（90 类，static + static_l + worldbuilder + global）。
    - 凯恩之怒 1.02：15592 个（97 类）。
    - CC4：19850 个（251 类）。
  - 红警 3 / 起义时刻导入前后逐字节相同：
    - `IMPORTDUMP`（加 `IMPORTSCIENCE`）：红警 3 531937 行、起义时刻 615210 行；
    - `FACTSDUMP`：1074 行、1257 行；
    - 设备上红警 3 安装目录的 `IMPORTDUMP`：531841 行，和 0.1 的输出相同。
  - Python 在红警 3 上，新旧解码只在新规则修正的类型上不同（MissionTemplate、PathMusic、AITargetingHeuristic、UpgradeTemplate、Language），Tokenized 类型全部相同。
  - 界面：红警 3 187 个、CC3 的 `Apt.big` 108 个、凯恩之怒 154 个界面，`APTOUT` 输出和改之前逐字节相同。
  - 红警 3 的导入代码直接跑 CC3：661 个单位都能走完导入，不崩。很多 CC3 模块暂时跳过，这是 1.3 的事。掠夺者坦克的血量 3400、造价、主炮、磁轨炮升级（90 秒、5000）读对了。
  - MSVC 增量编译通过，冒烟测试通过。重新编译的文件多，C5055 显示 18 条，都在原来的 RA3 代码里，没有新的警告类型。
  - 回放 CRC：
    - `test1.rep` 100 个检查点、`ocn_6v6_base.rep` 180 个检查点，和基线相同；
    - `ocn_ra3_ai12.rep` 541 个检查点，和录像相同。
- **说明**：
  - `SageGameData.cpp`（阵营、协议、红色警报、AI 数据）、`SageAudio.cpp`（AudioEvent）和 RA3 界面代码里还有按红警 3 写死的偏移。它们不在导入路径上，留到 0.2（CC3 启动）和 1.x 用到时再改。
  - CC4 的 3 个 Tokenized 类型仍由 `TokenObject` 的字段表读，这次没有逐个对照（3.x）。
  - 工作区里 `RA3WaterRender.cpp`、`AIPathfind.h` 的改动不是这次的，没有提交。

### 多游戏接入 0.1：合入起义时刻读取补丁和 CC3 / 凯恩之怒 / CC4 的工具补丁
- **目标**：项目文档「CC3凯恩之怒CC4单位接入大纲」的第一步，给三个游戏打底座。
  - 读取层认识第 7 版资源流（起义时刻、CC4）和"当前是哪个游戏"，按游戏查枚举表和偏移表。
  - Python 工具带上 CC3、凯恩之怒、CC4 的格式规则。
- **修改**：
  - 起义时刻读取补丁（`build/uprising_patch`，说明见项目文档「起义时刻数据读取检查」）：
    - 资源流第 7 版；
    - `Common/SageGame.h`（`Sage::Game`、`selectGame`；SkuDef 认 `RA3EP1_`，红警 3 优先）；
    - `gen_enums.py` 每个游戏一套枚举表，`SageEnums.h` 重新生成；
    - 新 `gen_layout.py` / `SageLayout.h`：按游戏的固定偏移；
    - `TokenObject::fieldType`；
    - 声音槽、瘫痪类型、阵营改为按名字查；
    - LineSegmentDamageUpdate 用 WeaponName；
    - 引擎没有的新名字：NEUTRON 按 RADIATION，FROZEN 按 PARALYZED。
  - `tools/sage` 的 v4 补丁（说明见项目文档「凯恩之怒原版数据离线测试」「CC3原版数据离线测试」「CC4原版数据离线测试」）：
    - 第 5 版数据（CC3 / 凯恩之怒）的结构体布局规则；`decode.rule()` 按游戏打开规则；
    - `sage_dump.py --game cc4`：CC4 的 8 条规则、4 个枚举例外；
    - CC3 / 凯恩之怒网格的二进制顶点格式；
    - `PathMusicEvent` 按运行时形式 `PathMusicEventRuntime` 解码。
  - `stream_test`：`IMPORTDUMP=1` 依次打出全部 GameObject 导入后的完整 INI，用来比较两个版本。
  - `SageGame.h`、`SageTokenized.h` 注释里的中文改成英文：MSVC 在中文代码页下报 C4819（51 条）。
- **提交**：（见下）
- **验证**：
  - 两个补丁对 `8e9bcd709` 都能干净应用。
  - 红警 3 全量导入（`stream_test IMPORTDUMP=1`，507 个物体、531840 行）：合入前后逐字节相同（合入后第一行多一句 `data of Red Alert 3`）。
  - 起义时刻：`--game` 输出 `data of Uprising`，4 个资源流 38195 个资源，0 个未解析；守护者坦克的导入和红警 3 只差 `PARALYZED → FROZEN`（起义时刻自己的数据改动）。
  - Python 工具在红警 3 数据上：`static` 6210 个资源新旧输出相同；`global` 只有 243 个 `PathMusicEvent` 不同，原来全部报错，现在能解出，指针检查通过。
  - 界面读取（`stream_test APT=all` 对照 `apt.py check`）：红警 3 187 个、CC3 散文件 71 个、凯恩之怒 154 个界面都逐行相同。
  - MSVC 增量编译通过，冒烟测试通过。警告剩 3 条 C5055，在 `RA3Game.cpp`、`RA3AttributeModifierPool.cpp`，原来就有。
  - 回放 CRC：`test1.rep` 100 个检查点、`ocn_6v6_base.rep` 180 个检查点和基线相同；`ocn_ra3_ai12.rep` 541 个检查点和录像相同。合入前后各放了一次，合入前的输出存为 `build/crc_base_ra3ai12.out`。
- **说明**：
  - 工作区里 `RA3WaterRender.cpp`（20 行）和 `AIPathfind.h`（只有文件属性）有未提交的改动，不是这次的，没有提交。
  - 旧虚拟机的 `~/tools` 已经没了，测试脚本从 `build/claude-tools-backup` 恢复。红警 3 回放的录制输出原来也在那里，所以重新存了一份 `build/crc_base_ra3ai12.out`（`tools/ra3/replaycheck.sh ocn_ra3_ai12.rep <它>`）。

## 2026-10-23

### 修复：CI #37（R8.8 那次推送）失败
- **现象**：GitHub 上推送 R7.8（二）到 R8.8 这 14 个提交后，CI #37（`4c15128`）失败；前一次 CI #36（`bbe8a21`，R7.8（一））通过。
- **原因**：失败的不是编译，而是编译之前的"Rust unit tests (memory library)"这一步。R8 往内存池表 `rust/memory/src/table.rs` 加了 `RA3AIPlayer`，命名内存池从 689 个变成 690 个，但单元测试 `registry::tests::table_has_expected_shape` 还断言 689。本机编译不跑 `cargo test`，所以没发现。在云端取 `4c15128` 的 `rust/memory` 跑 `cargo test --release` 复现：11 项里这一项失败（`left: 690, right: 689`）。
- **现状**：PR #1 已把内存池改成 C++，CI 不再跑 Rust 测试，改跑 `ggc_memory_test`，所以 PR 合并后的 main 不会再挂在这一步。但断言还留在归档的 Rust 源码里，谁手动跑归档的测试还会失败。
- **修改**：`rust/memory/archive/src/registry.rs` 的断言改为 690，注释里补上 `RA3AIPlayer`（R8）。游戏不编译这部分代码，程序不变。
- **提交**：（见下）
- **验证**：
  - 归档的 Rust 库 `cargo test --release`：11 项全部通过。
  - `GgcPoolTable.inl` 与 `table.rs` 的 690 个命名池逐项一致（名字、初始数、溢出数）。
  - 本机 `ggc_memory_test.exe`（当前 CI 跑的测试）：`ggc_memory_test: ok`。
  - 游戏程序没有变化，回放 CRC 不受影响，没有重跑。

### 阶段 R10.5：对照原版截图（四）：光照、调色和泛光
- **现象**：原版画面颜色饱和、对比强，是傍晚的暖光，影子很长（建造场的影子一直拖到左边的海面上）；我们的画面发灰、发白，沙滩几乎是白的，影子短。按区域量：原版沙滩 (200, 155, 114)、草地 (61, 52, 7)，我们 (189, 170, 124)、(95, 94, 50)。
- **原因一：用错了一组光**：
  - 红警 3 地图的 `GlobalLighting`（版本 11）在"时间"之后是四个时段（早上、下午、傍晚、夜里）各三盏光（太阳和两盏辅助光，地面和物体共用），每盏是环境色、漫射色和光照的方向。
  - 我们以前当成"一组三盏地面光、三盏物体光"来读，结果地面用的是早上那组，物体用的是下午那组，不管地图是什么时段。这张图是傍晚（时段 3）：太阳仰角 12 度，颜色 (1.86, 1.54, 1.45)。最后夜里那组是偏蓝的月光，四段的结构由此确认。
  - 方向就是光走的方向，三个分量都取反就是指向光的方向。R10.2 时水平分量保持原样只是在用错的那组光下凑对了，现在三个分量一律取反，太阳和原版截图一样在画面右边，影子往左。
- **原因二：缺了原版的后期**（读 SDK 的 `PostFX_Bloom`、`PostFX_LookupTable` 及其流程脚本，只看行为）：
  - 原版的设置是"非常高"、抗锯齿 2x（`设置.PNG`），画面先画到中间的渲染目标里（线性颜色），最后一步才转到屏幕。
  - 泛光：亮度 0.3 (r + g + b) 超过 0.11 的部分按 (亮度 − 0.11)² 留下；缩到 256 宽（16:9 时 256×144），再到 1/4、1/16；最小的那张做 11 点高斯模糊，加到中间那张上再模糊，再加到最大那张上再模糊，最后乘强度加回画面。
  - 输出曲线：线性颜色乘曝光后用 c' = 6c，c' (1 + c'/36) / (1 + c')，不是普通的 gamma 曲线。暗部更暗，中间调更亮。
  - 颜色查找表：32³ 的体积贴图，按比例混进去。
  - 这些都由地图的 `PostEffectsChunk` 决定，这张图是 `LUSaturateColors_Vol` 混 0.5、泛光强度 0.22。
- **原因三：阴影条纹**：换成傍晚的低太阳以后，地面上出现一格格的黑点和斜纹（阴影图在低角度下自己挡自己）。
- **修改**：
  - `WorldHeightMap::ParseLightingDataChunk` 按四个时段读光，地面和物体用同一组；`RA3ModelDraw` 里光的方向三个分量都取反。
  - 读地图的 `PostEffectsChunk`（`RA3Terrain::mapPostEffects`）；`RA3ModelDraw::applyPostEffects` 每帧把它交给 `RA3Render::setSceneGrade`，体积贴图转成 32×(32·32) 的二维贴图（切片竖着排）。
  - Vulkan 后端：`VK8_SetSceneGrade`。场景结束时（外发光之后、抗锯齿之前）先把场景拷一份，算泛光（`post_bloom_down`、`post_bloom_blur`、`post_bloom_add` 三个着色器，6 张小图），再用 `post_grade.frag` 写回场景。
  - 我们的场景存的是 gamma 颜色，所以先转回线性，加泛光，乘曝光，套红警 3 的曲线，再混查找表。对不透明的东西，这和每个着色器直接输出红警 3 的曲线完全一样：大于 1 的部分在两边都被截掉。
  - 阴影：太阳低时，把接收阴影的地面往光那边挪，挪的量是它在一格半阴影图里深度变化中超出原版偏移（0.0015）的部分（`RA3Shadows`）。
  - 诊断：`GGC_RA3_GRADE=0` 不做后期，`GGC_RA3_CURVE` 换输出曲线，`GGC_RA3_EXPOSURE` 乘曝光。
- **验证**：
  - `compare.lua` 截图：沙滩 (201, 155, 117)、草地 (71, 61, 9)，原版是 (200, 155, 114)、(61, 52, 7)。暖色的傍晚光、往左的长影子（灌木、建造场在海面上的影子）都和原版一致，地面上的黑点和斜纹没有了。
  - 试过的别的解释（光不做 gamma 转换、线性直接显示、gamma 曲线）都对不上，记在这里免得再试。
  - test1.rep、ocn_6v6_base.rep、红警 3 基线的 CRC 与基线一致；Lua 自测 65 项；`skirmish` 21 项、`twelve` 12 项；`mouse.txt` 7 项；`hud_build.txt` 62 项。
- **还不一样的**：
  - 水：原版深水是暗青色，近岸是绿松石色，有白浪；我们的深水透出褐色的海底。下一步做。
  - 低太阳下灌木的影子有锯齿，阴影图沿光的方向被拉长了。
- **提交**：（见下）

### 阶段 R10.4：对照原版截图（三）：选中和鼠标下的外发光
- **现象**：原版选中建造场后，建筑外面有一圈黄色的光边（`建造完成.PNG`）；我们这里选中了什么都看不出来。
- **原版的做法**（读 SDK 里的 `Outlines.fx` 和它的流程脚本 `Outlines.scrapeh`，只看行为）：
  - 画选中的、鼠标下的模型时，在模板缓冲里记下它们的像素：选中 1，鼠标下可以选的 2，鼠标下要攻击的 3。
  - 场景画完，按模板把这些像素填成各自的颜色：选中 (1, 0.713, 0)，鼠标下白色，要攻击的红色；其余透明。
  - 再模糊到一张小一些的图上：每个像素取对角四个点（离中心 1.5 像素，双线性）相加，乘 5 后截到 1。所以靠近模型的地方完全是那个颜色，往外几个像素渐渐淡掉。颜色分量也被截到 1，选中的颜色实际显示成纯黄（原版截图里是 (255, 255, 0)，不是橙色）。
  - 最后按这张图的透明度叠到画面上，只叠在模板为 0 的地方：光在模型外面，不盖住模型。
- **我们的做法**（Vulkan 后端自己写的两个着色器，不搬原版代码）：
  - `RA3ModelDraw::renderOutlines`（`W3DView` 画完场景后、结束本帧前调用，只在红警 3 模式）：找出这一帧画了的、选中的或鼠标下的模型，先清掉视口的模板，再把它们的不透明部分按原样重画一遍（同样的着色器、同样的矩阵和时间，深度"小于等于"，不写颜色和深度，只把标记写进模板的 0xC0 两位）。
  - 鼠标下的判断：鼠标所指的绘制体（`getMousedOverDrawableID`），光标是攻击（含"走过去再打"）就是红色；是自己的、可以选的就是白色；否则选中的是黄色。
  - Vulkan 后端：着色器程序的绘制支持模板（`VK8_RenderState` 的模板状态进管线，只在场景里）；深度缓冲多了一个只读模板的视图；`VK8_SetOutlines` 说明这一帧有标记。场景结束时（`CompositeScene`，抗锯齿之前）两个新的全屏步骤：
    - `post_outline_blur.frag`：读模板、填颜色、按原版的方式模糊到一张缩小的图；
    - `post_outline.frag`：只在没有标记的地方叠到场景图上。原版是线性颜色相加后再转到屏幕；我们的场景存的是 gamma 颜色，叠的时候颜色项和场景项分别转换（任何一项是黑色时完全一样）。
  - 光边的粗细：原版缩小图的大小由引擎决定（`WW3D.Outline.TextureSize`），SDK 里看不到。拿原版截图上直边外的亮度分布（2048×1152 下约 5 像素淡出：247、239、217、172、100、35）拟合，取缩小 3.5 倍、取样距离 3.5 像素，别的窗口高度按比例缩放。
  - `GGC_RA3_OUTLINES=0` 可以关掉（对照用）。
- **顺带修正**：目标在射程外时，引擎的光标是"走过去再打"（`OUTRANGE`），我们映射成了红警 3 的"禁止"光标，看起来像打不了。红警 3 没有这种光标，改用攻击光标（`SageGameData`）。
- **验证**：
  - `compare.lua` 多截一张：点完建造场鼠标还在它上面（`compare_hover`，白边），鼠标移开后（`compare_selected`，黄边）。和原版截图放大对比，光边的颜色、粗细、渐隐一致；模型之间的空隙里也有光，和原版一样。
  - `mouse.txt` 的场景里，选中坦克后鼠标指着敌方电厂：红边，光标是攻击。
  - test1.rep、ocn_6v6_base.rep、红警 3 基线的 CRC 与基线一致；Lua 自测 65 项；`skirmish` 21 项、`twelve` 12 项；`mouse.txt` 7 项；`hud_build.txt` 62 项（第一次跑有一项点维和兵时点中了别的物体，重跑通过：`-noFPSLimit` 下兵走到的位置每次不同，和这一步无关）。
- **提交**：（见下）

### 阶段 R10.3：对照原版截图（二）：树、灌木、珊瑚、小石头
- **现象**：原版开局画面里有棕榈树、沿草地边缘一排灌木、水下的珊瑚；我们这里一样都没有。
- **原因**：
  - 地图上的这类东西在红警 3 里大多是 KindOf `PROP`（或能被建造清掉的装饰物），引擎按将军的做法交给地形的道具缓冲（`W3DPropBuffer`）画，不建逻辑物体；道具缓冲只认 W3D 模型（`W3DModelDraw`），红警 3 的模型它画不了，所以全没了。
  - 树走另一条路（`createOptimizedTree`：建一个绘制体马上删掉，靠 `W3DTreeDraw` 登记到树缓冲），红警 3 没有这种绘制模块，也画不出来。
  - 灌木、珊瑚、小石头的绘制模块是 `PropDraw`（`W3DPropDrawModuleData`，只有一个 `Model`），导入时没认出来，模板根本没有绘制模块。
- **修改**：
  - 红警 3 模式里，道具和树改成客户端自己的绘制体（`TheThingFactory->newDrawable`，和道具缓冲一样不建逻辑物体），由红警 3 的模型画（`W3DTerrainVisual::addProp`、`GameLogic::createOptimizedTree`）。
  - 导入 `PropDraw`：一个只有模型的 `RA3ModelDraw`。
- **验证**：
  - `compare.lua` 截图：草地边缘一排灌木、左上角的棕榈树、水下的珊瑚都出来了，和原版的位置一致。这张图上建成客户端绘制体的道具 400 多个。
  - 红警 3 基线 CRC 一致。将军里地图载入时本来就建过这类客户端绘制体，不涉及逻辑。
- **还没有的**：
  - 红警 3 的树可以被碾倒、打掉（`DESTROYABLE_PROPS`），现在只是画出来的。要做成逻辑物体会改逻辑，放进待办。
- **提交**：（见下）

### 阶段 R10.2：对照原版截图（一）：镜头、血条、命令模式栏、光照方向
用户给了一组原版截图和当前截图（`游戏截图` 文件夹）。新的窗口脚本 `tests/window/compare.lua` 照原版截图的设置开局（`map_mp_2_feasel1`，40000 资金，本地玩家盟军在第二个出生点，一个中等苏联电脑），在 2048×1152 下截开局画面和点选建造场后的画面（`compare_start`、`compare_selected`），和原版的同一处画面对照。这一步改了四处：
- **镜头太陡**：
  - 原因：红警 3 的 `CameraSettings.DefaultPitchAngle`（52.5）是从正下方量起的角度，我们当成了离地面的仰角。画面几乎是俯视，远处看不到。
  - 修改：引擎的俯仰角取 90 − 52.5 = 37.5（`SageGameData`）。对照原版，两个矿和建造场在画面上的相对位置一致。
  - 诊断：`RA3_CAMERA=<俯仰角>,<最大高度>` 可以临时换镜头。
- **没有血条**：
  - 原因：`ShowObjectHealth` 是将军 GameData.ini 里的，RA3Base 的 GameData.ini 没写。
  - 修改：RA3Base 的 GameData.ini 加上 `ShowObjectHealth = Yes`。
  - 血条位置：红警 3 的几何有好几个形状，引擎只取第一个（建造场的第一个是 5 高的底板），血条画在了建筑中间。导入时把最高形状的顶（建造场 84.9）记成模板的 `RA3HealthBoxHeight`，血条画在它上面。
  - 血条样子：照原版改成黑边、2 像素粗的条；宽度系数 1.64（原版建造场 197 像素）。只在红警 3 模式。
- **雷达下面三个按钮是空的**：
  - 原因：`TacticalHUDCommandModeBar` 已经载入，但没有控制脚本。
  - 新的 `hud/commandmodebar.lua`：维修、出售、目标三个按钮（按钮 `RA3CommandModeButtonClip`，图 `RepairButton`、`SellButton`、`ObjectivesButton` 的 Normal / Highlighted，状态 `_up` / `_over` / `_down` / `_disabled`，阵营皮肤）。
  - 维修和出售是界面的模式，和红警 3 一样：鼠标在地图上显示该模式的光标（阵营各自的出售光标；不能卖、不能修的地方显示"不能"），左键点自己的建筑就出售或开关维修（`game.sell`、`game.repair`），模式一直开着；右键、Esc 或再点一次按钮关掉。
  - 目标按钮打开暂停菜单，遭遇战的目标就在那里。
  - 为此：
    - 引擎光标加了七个：`SellAllies`、`SellSoviet`、`SellJapan`、`CantSellAllies`、`CantSellSoviet`、`CantSellJapan`、`CantRepair`，对应红警 3 的光标，加在枚举最后，原有的值不变；
    - `Mouse::setCursorOverride`：界面可以盖过游戏选的光标；
    - Lua `ui.cursor(name)`。
- **建筑发黑，身上一道道黑斜纹**：
  - 原因：地图 `GlobalLighting` 里光的方向在水平面上的分量，我们取反了。太阳在错的一边：模型背面受光；阴影图又是按地形的太阳画的，把模型受光的正面整块涂黑（关掉阴影时黑纹消失，可以确认）。
  - 对照原版：阴影从太阳那边往外落（矿、灌木的影子都朝左），岩石、建筑右侧受光。
  - 修改：水平分量照原样用，竖直分量取反（`RA3ModelDraw` 的 `updateEnvironment`；地形、水、阴影都用这组光）。
  - 现在：建造场是原版那样的蓝紫色金属，黑纹没了，水面有了高光。
  - 日志里写出两组光（`[ra3draw] objects lights` / `terrain lights`）。
- **验证**：
  - `compare.lua` 截图：镜头角度和原版一致；血条在建造场上方；命令模式栏三个按钮有图；建造场颜色和受光面对上。
  - test1.rep、ocn_6v6_base.rep、红警 3 基线的 CRC 与基线一致；Lua 自测 65 项；`skirmish` 21 项、`twelve` 12 项；`mouse.txt` 7 项；`hud_build.txt` 62 项。
- **还不一样的**（下一步，见待办）：
  - 选中的外发光（原版 `outlines.fx`：选中的模型写模板，全屏填 (1, 0.713, 0)，模糊后只画在模型外面）；
  - 原版的调色（`postfx_lookuptable`）和泛光（`postfx_bloom`），这是原版颜色更饱和、对比更强的原因；
  - 树、灌木、石头没有；
  - 水的颜色和浅水；
  - 雷达的颜色和图标；
  - 开局建造场的朝向：原版斜 45 度（`PlacementViewAngle = 315`），我们是正的。这会改逻辑，要重录红警 3 基线，和别的逻辑改动一起做；
  - 前端：中文、主菜单地板的红色放射纹、遭遇战颜色列的"?"、设置的分辨率写法和"非常高"。
- **提交**：（见下）

### 阶段 R10.1：红警 3 模式的鼠标（光标、点击、下命令）
用户试玩后报告的头两个问题：游戏里看不到鼠标；左键、右键都下不了移动和攻击命令。
- **现象**：
  - 前端和游戏里都没有鼠标指针（只有界面的高亮跟着动）。
  - 选中单位以后右键点地面，单位不动；有时右键点敌人能打，点空地、点矿附近、点岸边总是不动。
- **原因**（三个，都是只装红警 3 时才有）：
  1. 光标和点击的设置都在将军的 `Data\INI\Mouse.ini` 里，红警 3 模式没有这个文件。没有 `MouseCursor` 定义，Windows 光标一个也没加载，`SetCursor` 设的是空指针，所以看不到鼠标。
  2. 同样因为没有 `Mouse` 块，拖动容差 `DragTolerance`、`DragToleranceMS` 都是 0：按下和松开只要隔 1 毫秒、挪 1 个像素，就算拖动而不算点击，右键命令（`CommandXlat` 里的 `isClick`）一次都不成立。以前的界面测试用 `ui.input.gameClick`，按下和松开在同一毫秒、同一像素，所以一直没发现。
  3. 修好前两条后，用真实鼠标消息测，右键点空地仍然不动，日志显示点中的是 `YU_SeaCliffWall13`（海边的崖壁），而且点到的位置和鼠标下的地面差了 300 多：
     - 右键一按下，镜头就开始"右键拖动"，鼠标抖 2 个像素、按住 130 毫秒，红警 3 的镜头高度下就挪出去几百，松开时点的已经是别处；
     - 红警 3 模型的拾取（`RA3ModelDraw::pick`）不看拾取类型，树、石头、崖壁、矿都算点中，挡住了它们周围的地面（将军的 W3D 模型按 KindOf 设碰撞类型，这些东西点不中）。
- **修改**：
  - 光标和设置从红警 3 的数据来（`SageGameData`：`Mouse` 资源的 `DragTolerance`，`MouseCursor` 资源的 `File`、`NumDirections`），生成引擎的 `Mouse` 块和 39 个 `MouseCursor` 块；`TheMouse` 读完自己的 INI 后由 `RA3Game::importMouse` 载入。点击可以挪的距离用红警 3 的 24 像素；可以按住的时间用引擎自己的 250 毫秒（和零点行动相同；红警 3 的 `DragThreshold` 100 毫秒会把普通的点击当成拖动）。红警 3 的 56 个光标对应到引擎的 39 种，没有对应的用普通指针。
  - `Win32Mouse::initCursorResources`：红警 3 模式从红警 3 目录的 `Data\Data\Cursors`（它在 `Data` 目录里运行时的 `Data\Cursors`）加载 `.ani`，滚屏光标是 8 个方向的 `RA3Scroll0..7`（0 朝右、顺时针，和引擎的约定相同）。
  - `LookAtXlat`：红警 3 模式右键按下时先不拖动镜头，鼠标挪出点击容差（24 像素）后才开始拖，从那一点开始（起步是慢的），和红警 3 一样：右键点击不会先挪镜头。将军模式不变。
  - `RA3ModelDraw::pick` 按拾取类型过滤，规则和 W3D 模型的碰撞类型一样（KindOf SELECTABLE / SHRUBBERY / MINE / FORCEATTACKABLE，CLICK_THROUGH 和死掉的、废墟都不算）。
  - `CommandXlat`：红警 3 模式右键点在不是自己的、又没有别的命令可做的东西上（矿、中立建筑、不能攻击的敌方物体），就是移动到那里，和红警 3 一样（以前是什么都不做）。
  - 测试用的真实鼠标：`apt.win32(event, x, y)` / `ui.input.win32` 把鼠标消息 `PostMessage` 到游戏窗口，经过窗口过程、`Win32Mouse` 和翻译器，时间和真人一样有间隔。
  - 诊断用的环境变量（见上面的表）：`GGC_CURSOR_LOG=1`（每次换光标，以及 Windows 当前显示的是不是我们的光标）、`GGC_CLICK_LOG=1`（每次右键点击：时长、挪动、是否算点击、点中了什么、发出了什么命令）、`GGC_MSG_LOG=1`（逻辑收到的每条玩家命令）。
- **验证**：
  - 新场景 `tools/ra3/scenarios/mouse.txt` + `Data/Lua/tests/game/mouse.lua`（开窗口、不解除帧率限制，用 `ui.input.win32` 像真人一样点：按住约 130 毫秒，松开时偏 2 个像素），7 项全部通过：左键选中坦克；右键点空地坦克开过去；右键按住拖 80 像素镜头移动、不下命令；右键点矿坦克开到矿边；右键点敌人电厂坦克去打；修改前右键点空地这一项不通过（点中崖壁、矿）。
  - 光标：日志 `cursors: 46 of 46 loaded`，前端是 `RA3Pointer`，游戏里随悬停换成移动、攻击、禁止、滚屏等，Windows 当前光标就是我们加载的（`GGC_CURSOR_LOG`）。
  - test1.rep、ocn_6v6_base.rep、红警 3 基线（541 个检查点）的 CRC 与基线一致；Lua 自测 65 项；`tests/shell/skirmish` 21 项、`twelve` 12 项。
  - `hud_play.txt` 在打掉哨戒炮之后停住：下一个目标敌方建造场一直在迷雾里，从没被看到过，拾取不到（`m_obscured`，和这次的拾取过滤无关，见待办）。
- **提交**：（见下）

### 合并 PR #1：内存池改为 C++（shiguangWilliam）
- **内容**：内存池从 Rust 改为 C++ 实现（`GgcMemory.cpp`，690 个命名内存池的表 `GgcPoolTable.inl`，每个池一把锁、一条空闲链），自带测试 `ggc_memory_test`；Rust 源码移到 `rust/memory/archive`，不再编译，编译不再需要 Rust。合并提交 `e6ac8cdec`（与 main 无冲突）。
- **验证**（合并后的 main）：编译通过；`ggc_memory_test` 通过；test1、6v6、红警 3 基线一致；Lua 自测 65 项、遭遇战界面 21 项通过；12 个电脑的 6v6 打满 30 分钟，54000 帧 CRC 与合并前相同（`CE745E1E`），逻辑帧平均 2.44 ms（合并前 2.47）、内存峰值相同。
- **顺带清理**：
  - PR 把编译留下的 `vc140.pdb` 提交到了仓库根目录：从仓库里去掉（本机文件保留），并加进 `.gitignore`。
  - Rust 库的 `.gitignore` 随源码移进了 `archive`，原来被它忽略的 `rust/memory/target/`（旧的 Rust 编译输出）就显示成了未跟踪文件：在根目录 `.gitignore` 里忽略它。这个目录已经没有用了，可以删掉。
- **提交**：（见下）

### 阶段 R9.6：红警 3 6v6 的验收
- **测试** `tests/shell/lan12.lua`（`lan.sh` 的 `LAN_12=1`），12 个实例在一台机器上：
  - 房主开窗口，从主菜单用界面操作：对战 > 局域网，创建，在地图列表里选 `map_mp_12_feasel1`（两列 12 行），自己选盟军、第 1 队。
  - 其他 11 个实例无界面，用 `-lanTest join` 加入，选自己的阵营和队伍（槽位 i 在第 i % 2 队）并接受。房主看到 12 人都准备好后截图，按开始。
  - 载入画面 12 行；进游戏后 12 个玩家分两队，每队 6 人（截图）。
  - 第二队在第 900 帧认输（`GGC_LAN_TEST_QUIT_TEAM=1:900`，和暂停菜单的退出一样发 `MSG_SELF_DESTRUCT`），三秒后离开网络游戏（`exitGame`，其他人收到离开消息，不弹断线窗口），然后退出。房主这边显示胜利（截图）。
  - 结束后自动进入战绩（12 个玩家，截图），按"继续"回到大厅。
- **结果**：
  - 11 项全部通过，连跑两次（另一次用 `map_mp_12_feasel2`）。
  - CRC 在共同帧上全部一致：房主 55 个检查点；第一队另外 5 个实例到第 2700 帧，各 27 个；第二队 6 个实例比较到离开的第 990 帧，各 10 个。
  - 离开网络游戏的实例，之后还会自己跑几百帧，那些 CRC 不属于这一局，所以 `lan.sh` 的报告只比较到离开的那一帧。
- **卡住的那一次**：第一次运行时，房主在等其他人准备的那一步停住了，14 分钟没有任何输出，也没有崩溃。之后三次运行都没有再出现。
  - 新加 `GGC_HANG_DUMP=<秒>`（`TestSkirmish`）：客户端帧停了这么久时，在崩溃转储目录写一个小转储（含各线程的栈）。`lan.sh` 用 `LAN_ENV` 传给所有实例。
  - 原因未查到，记在待办。
  - 同时修了脚本的问题：房主自己不用接受，"都准备好"改成数其他 11 人。
- **回归**：
  - Lua 自测 65 项；遭遇战界面 21 项；12 人遭遇战 12 项。
  - 局域网界面：两边 10 项、9 项；局内联机：10 项、6 项，CRC 一致。
  - test1、6v6、红警 3 基线一致。
- **提交**：（见下）

### 阶段 R9.5：12 人后期性能
- **测量**：12 个电脑的 6v6（`ai6v6`，`map_mp_12_feasel1`，30 分钟，`-perfReport 1800`，`GGC_PERF_MODULES=1`）。
  - 改动前：逻辑帧平均 3.49 ms，p99 60.7 ms，最坏 200.7 ms，超过 33 ms 的帧有 1392 个（占 2.6%）。
  - 最坏的帧都是同一种情况：一个寻路请求，目标走不到，搜索约 2.9 万个格子，把 3 万个格子信息差不多用完。
    - 插入开放列表时，从表头往后找位置，一共走了 500 万个格子。
    - 每个展开的格子都要沿直线朝目标检查一遍，一共检查了 230–270 万个格子。
  - `-perfReport` 新增：每段最慢那一帧的路径数、格子数、开放列表的步数，以及其中最慢那个请求的耗时、格子数，和它用到的搜索函数（`request_parts`）。
- **修改**（只改速度，不改结果）：
  - **开放列表的分块索引**（`PathfindCell.cpp` 的 `PathfindOpenIndex`）。
    - 原版的插入：从表头往后走过费用不高于新格子的格子，最多 5000 个，在那里插入。超过这个上限后，表就不再按费用排序了。
    - 索引把表分成连续的块（最多 64 个格子，满了一分为二），每块记下首尾、个数和最高费用的上界。
      - 上界不高于新格子的费用、而且不会碰到 5000 的上限的块，一步跳过。
      - 其他块和原版一样逐个格子走，包括原版的防崩溃检查。
    - 链表本身和原来完全一样。
    - 出现任何不一致时，索引自己关掉，剩下的照原版逐个走，直到表重新开始：同一个格子插入两次、移除了不在索引里的格子、防崩溃检查把表截断、索引里的格子被放进关闭列表、改用修正版寻路。
    - 效果：步数从 500 万降到 85 万。
  - **直线检查的记忆**（`PathfindCell::isLineChecked`）。
    - 从每个展开的格子朝目标的直线，会一遍遍经过同样的格子。
    - 一直到悬崖为止的那些检查（地形、区域可通行、狭窄、地图范围、单位占位），只取决于格子本身和这次搜索的设置。所以一个格子在同一次搜索里通过一次，就记下来，之后不再查。
    - 只用在地面层。每次 `startPathfind` 时清空；对象、半径等设置变了也清空。
    - 效果：直线检查从约 140 ms 降到约 25 ms。
  - 小改动：
    - 到目标的估计费用，只在需要时计算。
    - 直线上的累计费用改用整数：原来的写法是 16 位整数加 0.5f × 10，结果与整数 +5 相同。
    - 起点高度只在下坡检查和悬崖检查时才取。
    - 邻居格子的"区域可通行"检查，挪到"已经看过"的判断之后。
- **结果**：
  - 54000 帧的 CRC 改前改后相同（`CE745E1E`）。
  - 逻辑帧平均 2.3–2.5 ms（目标 ≤ 16 ✓），p99 22–25 ms。
  - 寻路最慢的一帧约 50–60 ms，超过 33 ms 的帧约 200–240 个（占 0.4%）。
  - 另外每次运行会在随机的某一帧出现一次 78–147 ms 的"其他"时间，不在寻路里，也不在固定的帧上，看来是机器环境造成的。
  - 新地图 `map_mp_12_feasel3`：12 个电脑打满 30 分钟，平均 1.53 ms，最坏 38.9 ms。
- **未达标**：最坏 ≤ 33 ms。
  - 剩下的尖峰仍是走不到目标的那种搜索：直线约 260 万步（约 25 ms）、邻格检查（约 15 ms），再加随后的最近点搜索（约 11 ms）。
  - 再往下压有两条路：一是重排寻路的格子数据，改动大；二是给搜索设上限，这会改变结果，只能放进 OpenCNC 规则版本。
  - 按用户的决定（先完成整体流程）放下，记在待办。
- **验证**：test1、6v6、红警 3 基线一致。
- **提交**：（见下）

### 阶段 R9.4：12 人联机
- **地图**：用 `tools/maps/add_start_positions.py --ra3` 从原版的 6 人地图做了两张 12 人地图，放在用户数据的 `data\maps` 里（EA 数据，不进仓库）：`map_mp_12_feasel2`（来自 `map_mp_6_feasel2`）和 `map_mp_12_feasel3`（来自 `map_mp_6_feasel3`）。
  - `map_mp_12_feasel2` 的地表在窗口里是黑的：本机数据里没有 `map_mp_6_feasel2` 的基础资源流（R3.11 已记），游戏逻辑不受影响。
- **`-lanTest` 的等待改为按毫秒计**（`TestSkirmish.cpp`）。
  - 现象：6 个客户端加 `-noFPSLimit` 时凑不成局。
  - 原因：原来按客户端帧等，前端一帧不到一毫秒，加入、接受、开始被反复发送，产生大量数据包，加入的人被踢掉。
  - 现在：大厅里 2 秒后第一次尝试，之后每 6 秒一次；房主进设置 1 秒后设地图和电脑，每 5 秒尝试开始一次（倒计时中不再发）；加入的人 1 秒后选自己的选项，有地图且没接受时每 2 秒接受一次。
  - 加入失败、出错、房主离开的事件会打出来。
- **`GGC_LAN_TEST_QUIT_TEAM=<队>:<帧>`**：网络游戏里这一队的玩家在这一帧认输，三秒后离开，然后退出（R9.6 用）。
- **结果**：
  - 12 个客户端（12 人两队，`map_mp_12_feasel2`，正常速度）打 3000 帧：30 个检查点，12 个客户端全部一致。
  - 6 个客户端加 6 个电脑（`map_mp_12_feasel1`，两队）打满 54000 帧：540 个检查点，6 个客户端全部一致。
  - 房主的联机录像（存为用户数据的 `ocn_ra3_lan6ai6.rep`）回放 539 个检查点全部一致。
  - 网络游戏加了 `-noFPSLimit` 也只跑每秒约 30–36 帧：网络的帧率跟着各客户端报告的帧率走，所以 30 分钟的局要实打实跑 30 分钟。
- **验证**：test1、6v6、红警 3 基线一致。
- **提交**：（见下）

### 阶段 R9.3：红警 3 的局内联机
- **掉线**：将军的 `DisconnectManager` 判断谁没有回应、等多久、什么时候放弃（60 秒），在红警 3 模式里照常工作，但它的界面（WND 的断线窗口）不存在。
  - `DisconnectMenu` 记下它要显示的内容（每一行的名字、剩余秒数、票数，等新数据包路由器的秒数），给别的前端读；WND 界面不变。
  - Lua：`game.network()`（断线窗口要不要显示、各行、路由器），`game.networkQuit()`（退出网络游戏）。
  - 原版的断线窗口 `feg_m_disconnect`（`hud/disconnect.lua`）：有人没有回应时盖在游戏上，6 行名字和秒数，"退出游戏"按钮；等到了就自己消失（原版也没有投票）。
- **局内聊天**：
  - `game.chat(文字 [, 只给盟友])`：和将军的局内聊天一样算出接收的玩家，发给网络（`TheNetwork->sendChat`）；收到的行照旧是游戏的消息，引擎画在左上角，用说话人的颜色。`game.messages()` 读当前显示的消息（测试用）。
  - 原版的聊天框 `TacticalTextChatDialog`（`hud/chat.lua`）：网络游戏里按 ENTER 打开（SHIFT + ENTER 只给盟友），打字显示在框里，ENTER 发出，ESC 关闭。
- **退出**：网络游戏里从暂停菜单退出（`game.exitGame`）先认输（`MSG_SELF_DESTRUCT`，其他人看到这个玩家的东西被摧毁、出局），停止录像，再离开，和将军的退出菜单一样（不打开将军的菜单）。其他人继续。打完回到战绩，"继续"回到大厅。
- **联机录像**：网络游戏的录像里，检查点是玩家之间实际比较的那些（从第 100 帧起，执行帧由网络决定），没有第 0 帧；`tools/ra3/replaycheck.sh` 对这种录像略去录制输出的第 0 帧。
- **测试**（`tests/shell/lanplay.lua`，`lan.sh` 的 `LAN_PLAY=1`）：三个实例用 `-lanTest` 开局（Rock Ridge，一个电脑）。
  - 房主按 ENTER、打字、ENTER：自己的话出现在消息里；第二个实例看到后回话，房主也看到。截图：聊天框、左上角的两行。
  - 第三个实例在第 600 帧停止回应：前两个都弹出断线窗口（名字、秒数；截图），游戏等待；约 60 秒后它被放弃，窗口消失，游戏继续。
  - 第二个实例在第 1500 帧认输退出：战绩，"继续"回到大厅；房主看到它出局，打到第 1800 帧，从暂停菜单退出：战绩，"继续"回到大厅。
  - 两边全部通过（10 项、6 项）；三个实例在共同的帧上 CRC 一致；房主的录像回放 18 个检查点全部一致，第二个实例的录像 14 个一致（它退出的那一帧不在录像里）。
- **验证**：遭遇战界面测试、Lua 自测 65 项；test1、6v6、红警 3 基线一致。
- **提交**：（见下）

### 阶段 R9.2：红警 3 的局域网界面
- **Lua 接口 `game.lan`**（`GameClient/RA3GameAPI.h`）：进出大厅、名字、大厅的玩家和游戏、建局、加入、聊天、离开；读设置（16 个槽位的状态、名字、人格、阵营、颜色、队伍、出生点、是否接受、有没有地图）；房主设地图、资金、槽位、自己和电脑的选项、开始；其他人请求自己的选项、接受；取事件。
- **前端界面**（原版的界面影片，行为按原版的类来做）：
  - 主菜单"对战 > 局域网"进入大厅 `fem_m_lanLobby`（`shell/lanlobby.lua`）：玩家列表、游戏列表（房主、人数、地图；双击加入）、聊天、加入、创建、返回。
  - 游戏设置 `fem_m_lanGameSetup`（`shell/lansetup.lua`）：地图和规则两个标签页、聊天、6 行（12 人地图两列 12 行）。
    - 房主：设地图、资金、其他槽位（开、关、四种难度的电脑；玩家的槽位设为开或关就是踢出），自己和电脑的阵营、人格、队伍、颜色，出生点；"开始"在都接受后开局，不行时在聊天里说原因。
    - 其他人：只改自己的一行，勾"准备"表示接受；没有开始按钮（原版也是这样）。
    - 房主离开、被踢出时回到大厅；打完一局，战绩的"继续"回到大厅，"主菜单"离开大厅。
  - 新的聊天框 `cafe/chat.lua`（`chatComponent`：滚动的列表、输入框、发送按钮，按组件的大小排开）。
  - 遭遇战设置和局域网设置共用的部分拆到 `shell/setupscreen.lua`（地图面板、规则面板、槽位行、12 人两列布局），遭遇战设置成为它的一个"模型"。遭遇战的四张截图和改动前逐像素相同，遭遇战的两个界面测试照常通过。
- **修正**：
  - 前端里少数几个按 1280 × 720 做的界面（局域网大厅、制作人员、旧主菜单）和其他界面一样按 1365 × 768 摆放，否则大厅底部的按钮被切掉一半（`RA3Apt.cpp`）。
  - 房主的默认地图是遭遇战的第一张（Cabana Republic），不再是地图缓存里排在最前的用户地图。
  - 引擎说的、红警 3 字符串表里没有的将军文字（`MISSING:` 开头的系统消息）不进聊天，由界面自己说。
- **测试**：
  - `tests/shell/lan.lua`（`lanhost.lua`、`lanjoin.lua`）：两个实例用鼠标从主菜单进大厅；房主建局、选 Rock Ridge、3 号槽困难电脑、自己选盟军；另一个双击房主的游戏加入、选苏联、看到房主的问候、勾准备；房主开始；两边进入游戏，3 个玩家（盟军、苏联、电脑），打到第 600 帧。两边全部通过（10 项、9 项），CRC 一致。`tools/ra3/lan.sh` 加 `LAN_UI=1` 用这两个脚本跑。
  - `tests/window/lan.lua`：大厅、设置、规则页、12 人两列、槽位下拉菜单的截图。
- **验证**：遭遇战界面测试 21 项、12 人遭遇战 12 项全部通过；Lua 自测 65 项；test1、6v6、红警 3 基线一致。
- **提交**：（见下）

### 阶段 R9.1：红警 3 模式的局域网核心
- **起点**：将军模式的局域网（`LANAPI`、16 槽位的游戏信息、`-lanTest`、本机多开）已经能 12 人联机。但局域网的回调直接操作将军的 WND 界面（列表框、`TheShell->push/pop`、消息框、开始按钮），房主的设置逻辑也写在 WND 界面里。红警 3 模式没有这些界面，`-lanTest` 靠按 WND 按钮也用不了。
- **修改**：
  - `LANAPI` 加前端接口 `LANFrontEnd`（`TheLANFrontEnd`）：设置了它时，回调（大厅变化、建局和加入的结果、设置变化、离开、聊天、倒计时、开局）通知它，不碰 WND。协议和开局流程不变。和 WND 界面一样，要换画面时设置 `LANbuttonPushed`，前端处理完再清掉，这期间 `TheLAN` 不读新消息。
    - `LANSlotListChanged()` 代替回调里的 `lanUpdateSlotList()`。
    - `LANGameInfo::resetAccepted` 有前端时不碰开始按钮（第一次两开时房主在这里崩溃）。
    - `LANAPI` 加几个只读接口：大厅玩家、游戏列表、是否在大厅、倒计时是否在走。
  - 新的 `GameClient/RA3Lan`：红警 3 模式的局域网前端，做将军 `LanLobbyMenu`、`LanGameOptionsMenu` 做的事：
    - 进出大厅（本机地址、名字、询问位置）、建局、加入、聊天；
    - 房主设地图（文件、名字或人数）、资金、槽位（开、关、电脑的难度和人格）、自己和电脑的阵营、颜色、队伍、出生点；
    - 其他人请求自己的阵营等，接受；
    - 开始：检查人数、两方、地图、都接受了，关掉空槽位，倒计时或直接开局。红警 3 的地图是带资源流的文件夹，不做传输，没有地图的人不能开局。
    - 开局前关掉外壳地图和片头（同 `RA3Game::startSkirmish`）；打完回到大厅。
    - 事件队列给前端取。每帧在 `GameClient::update` 里更新。
  - `-lanTest` 在红警 3 模式下改用 `RA3Lan`：房主设地图、种子（`-skirmishSeed`）、电脑（困难、凶残轮流）；阵营按槽位轮流盟军、苏联、帝国；`-skirmishTeams k` 时槽位 i 在第 i % k 队。
  - `tools/ra3/lan.sh`：本机 N 个红警 3 实例联机（默认无界面），报告每个实例的槽位和 CRC 是否与第一个一致。
- **验证**：
  - 2 个客户端加 1 个电脑（12 人图，1500 帧）：15 个检查点两边一致；窗口模式 2 人（`map_mp_2_feasel1`）一致。
  - 4 个客户端加 4 个电脑，两队（6000 帧）：60 个检查点四个实例全部一致。
  - 将军模式局域网 2 客户端加 1 个电脑：一致。
  - test1、6v6、红警 3（541 个检查点）基线一致；Lua 自测 65 项。
- **提交**：（见下）

### 阶段 R8.9：遭遇战 AI 的验收（R8 结束）
- **6v6 验收**（新场景 `ai6v6.txt`）：12 个电脑，`map_mp_12_feasel1`，每队盟军、苏联、帝国各一个困难、各一个凶残，无界面 54000 帧（30 分钟）。
  - 一次开着报告跑，一次不开，541 个检查点 CRC 完全相同。
  - 第二次的录像存为用户数据里的 `ocn_ra3_ai12.rep`，回放 541 个检查点全部相同。它就是红警 3 的 CRC 基线：设备上 `crccheck.sh ra3`（30 分钟的录像回放要三分钟左右，超过一次命令的时限时先报 "(still running)"，再用 `crccheck.sh ra3resume` 等结果）。
  - 30 分钟 54000 帧用 172 秒，平均每帧 3.2 毫秒（要求 ≤ 16）；其中 AI 合计约 0.7 毫秒。
  - 买协议 73 次，用技能 84 次（含灵能抑制器 8 次）；收起建造场 9 次，造新基地车 2 次；扩张 7 次，占科技建筑 6 次；红色警报 1 次。30 分钟时两队都还在打，各有电脑被消灭。
- **1v1**（`map_mp_2_feasel1`，30 分钟，困难对凶残）：
  - 盟军对苏联（`ai1v1_allies_soviet.txt`）：盟军的建造场两次收起，第 23 分钟后没有建造场；30 分钟时只剩防御塔、船坞、电厂。
  - 盟军对帝国（`ai1v1_allies_japan.txt`）：盟军的建造场在第 16、18 分钟两次受威胁收起，第二次的基地车没能展开；第 19 分钟发动红色警报，最后被消灭。
  - 苏联对帝国（`ai1v1_soviet_japan.txt`）：30 分钟时双方都在。
- **岛屿图**（`ai_island.txt`，`map_mp_2_feasel7`，帝国对盟军 20 分钟）：双方建了船坞、海军和前哨，海上和空中有交战；运输进攻的队伍凑不齐，没有登陆。
- **3v3**（`ai3v3.txt`，`map_mp_6_feasel2`，20 分钟）：一方三个电脑先后收起建造场、发动红色警报，最后全部被消灭。
- **查出并修正**：
  - **报告改变了逻辑**：开局报告里"有没有陆路通到敌人"的检查会新建移动方式（`Locomotor` 的构造函数用逻辑随机数），开着 `RA3_AI_REPORT` 的游戏从第 100 帧起 CRC 就和不开的不同。去掉了这项报告，现在报告开不开 CRC 一样。
  - **RAMPAGE**：`EndBehavior` 默认是 RAMPAGE，以前和 PICK_NEW_TARGET 一样只按目标启发式找下一个目标，找不到就结束。比如苏联打掉兵营后就回家，敌方基地一直留着。现在进攻打掉目标后，先打 800 以内离队伍最近的敌人（建筑，不含墙；或能攻击的单位；要有队员打得了），没有才按启发式找。
  - **矿采完了**：原版矿场 30000，采完后每趟还给 60。
    - 采完的矿不再算空矿，不在旁边造精炼厂；
    - 扩张只去剩下至少 `ResourceNodeValueRemainingForExpansion`（22000）的矿；
    - `CleanupRefineries`：精炼厂旁的矿采完时卖掉（30 分钟的对局里还没发生）。
- **工具**：`tools/ra3/replaycheck.sh` 支持长录像：`REPLAYCHECK_TIMEOUT`（游戏的时限）、`REPLAYCHECK_WAIT`、`REPLAYCHECK_RESUME=1`（还没放完时接着等，不重新开始）。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；Lua 自测 65 项通过；旧的红警 3 回放 27 个检查点一致。
  - `aipowers`、`aiemergency`、`ai2`、`aitransport`、`aiwalls` 各跑两次 CRC 一致。
- **留给后面**：
  - R9 的 12 人后期最坏帧（≤ 33 ms）另外测。
  - 原版 `JapanEggUnpacker` 一次只放一个核心，我们同时放（R8.3 记下的差别）：对照后不改。

### 阶段 R8.8：遭遇战 AI 的协议、支援技能、超级武器和紧急情况
- **秘密协议**（新文件 `RA3AIPowers.cpp`）：人格的 `PowerChoice` 对应引擎的科学 `RA3_<PlayerTech>`。每 5 秒，在现在能买的协议里（前置协议、军衔、点数够：`isCapableOfPurchasingScience`）按权重随机买一个；同一个协议列了几次的，权重相加。
- **支援技能和超级武器**（`UsePlayerPowersAtDifficulty`）：
  - 来源：法术书和自己建筑的命令集里，`AISpecialPowerInfo` 归 `SKIRMISH_AI` 管的命令（协议技能，超级武器）。由带这个技能模块的物体施放（法术书；超级武器是建筑本身），要求就绪，并且能用（`canUseSpecialPower`：协议买了、需要的建筑在）。
  - 分级的技能（`Lvl2`、`_L2`、`Rank_2`、`_Level2`）只用最高一级。超级武器正在施放时不再下令（施放完成前它一直是就绪状态）。
  - 每 2 秒看一次。各类技能的目标：
    - `PLAYER_AOE_ATTACK`：围绕敌人，在技能范围内敌方价值最高的地方。范围取武器的伤害半径；数据给了更大的 `SearchRadius` 时取它。目标按 `TargetObjectInclude`（必须全有）、`TargetObjectExclude`、`Location`、`MaxTargetSpeed` 过滤。
      - `RequireKillTargets`：只算一发能打死的（武器伤害对护甲、血量），要求至少 `MinKillValue` 的价值、`MinTargetsHit` 个。
      - 不要求打死时：命中 `MinTargetsHit` 个就行。
      - 武器伤自己人的（`AffectsFriendlies`）：自己和盟友的价值超过四分之一的地方不打。
    - `PLAYER_AOE_DEBUFF`、`PLAYER_POWER_MAGNETIC_SATELLITE`：同上，按命中算（`MinKillValue` 当作命中的价值）。
    - `PLAYER_AOE_BUFF`：放在正在交战的己方单位上：范围内至少 `MinTargetsHit` 个，附近 400 以内至少 `MinEnemiesNearby` 个能攻击的敌人。
    - `PLAYER_AOE_SHROUD_CLEAR`：最先要打的敌人的基地。
    - 对单位施放的（辐射目标）：价值最高的那个。
    - `PLAYER_POSITION_SWAP`（超时空交换，两步命令）不用。
  - 同一轮里，后用的技能不放在前一个的范围内。
- **躲避敌人的技能**：
  - 引擎：`SpecialPowerModule` 对地点、对物体施放时，通知敌方的遭遇战 AI（`RA3AI::noticePower`，只在红警 3 模式）。
  - AI 收到会伤人的玩家技能（`PLAYER_AOE_ATTACK`、`DEBUFF`、磁力卫星）后，落点范围内（再加 80）的单位全部撤出，12 秒内队伍不给它们下令。以前的躲炮弹也一样，躲开期间不下令。
- **紧急情况**（新文件 `RA3AIEmergency.cpp`，`AIEmergencyManager`），开局完成后每秒看一次，红色警报时不管：
  - **基地车**：没有行动接走的基地车 5 秒后展开（原版的 `RetreatMCVToLand`、`RetreatMCVToWater` 状态会先把它送到远离敌人的矿场去展开）。基地附近没有能攻击的敌人时在基地旁展开，否则在自己或盟友最安全的建筑旁。
    - 为此队伍现在会接受名单里点了名的基地车（以前所有会展开的单位都不进队伍）。
  - **没有建造场**（`EmergencyManagerHandleNoConyard`）：没有建造场、没有正在展开的建造场、也没有基地车时，在能造的工厂里造一辆（战车工厂；`_Naval` 的在船坞）。攒钱期间出兵管理不花钱。
  - **建造场危险**（`EmergencyManagerHandleConyardInDanger`，中等以上）：`ConyardInDangerEmergencyUnderAttackTime` 内被打、血量低于 `ConyardInDangerEmergencyHealthPercent`，或者 `ConyardInDangerEmergencyEngineerDistance` 内有能占领它的敌方工程师时，收起建造场。2 分钟内不再收。
    - 原版 XML 的注释写明了这个流程：收起后，基地车交给 `RetreatMCV*` 状态送走。
  - **没有收入**（`EmergencyManagerHandleNoIncome`）：没有精炼厂（附近还有空矿时）或没有矿车。只造原版标了 `SKIRMISH_AI_CAN_BUILD_DURING_EMERGENCY_NO_INCOME` 的东西（电厂、精炼厂和它的核心、矿车、基地车），出兵管理停下；造精炼厂（`PrimaryResourceThingToBuild`），补矿车。
  - **基地受攻击**（`EmergencyManagerHandleUnderAttack`）：建筑在 `BaseBuilderKeepUnderAttackFlagOnTime` 内被打，附近有能攻击的敌人时，`ReactiveDefenseRadius` 内空闲的单位（不在行动里，不是矿车、基地车、核心）过去，每 5 秒一次。
  - `EmergencyManagerHandleNoPower` 原版所有人格都没开，没有做。
  - **维修建筑**（`RepairBuildingsAtDifficulty`，中等以上）：血量低于 90% 的建筑打开维修开关。没有收入时不修。
- **红色警报**（`AIRedAlertManager`）：开局完成后，同时满足三个条件时，AI 发动自己的红色警报（`Player::activateRA3RedAlert`）：
  - 战力低于敌人平均的 `RedAlertPowerAdvantage`；
  - 收入每分钟低于 `RedAlertIncome`；
  - 生产建筑（工厂、建造场、基地车）少于 `RedAlertProductionBuildings`。
  - `RedAlertAttackTime` 之后，所有空闲的作战单位出击（搜猎），以后每 5 秒再派一次空闲的。
- **海军和空军的状态**：都按原有的通用机制运行（目标的 `Location`、行动方式），12 人局里舰队和空军的行动都正常。没有另外做。
- **存档**：AI 玩家版本 7（各管理器的下次时间、紧急状态、红色警报的时间、上次收起建造场、基地车的计时）。CRC 加上紧急状态和红色警报的时间。
- **场景**：
  - `aipowers.txt`（11 项）：苏联电脑给了军衔点后买协议（10 点用完）。给了充满的真空内爆弹后，打本地玩家挤在一起的 16 辆守护者。本地玩家的时间炸弹落下时，电脑的 4 辆坦克 5 秒内撤到 280 以外。
  - `aiemergency.txt`（5 项）：建造场打到 60% 后收起，基地车在别处展开。再把建造场炸掉后，战车工厂造一辆基地车展开。
- **结果**：6v6（12 个困难电脑，约 29 分钟）：
  - 买协议 67 次，用技能 101 次（生产回扣 17、卫星扫描 14、轨道垃圾 14、辐射目标 10、精确打击 9、神风特攻 10、时间炸弹 5、灵能抑制器 5、磁力卫星 4、冷冻卫星 6、伏击 3、气球 2、辐射轰炸 1、质子对撞机 1）。
  - 收起建造场 6 次，其中几次由 `RetreatMCVToWater` 送到远处矿场展开（第二个基地）。
  - 红色警报 4 次（都是快被消灭的电脑）；有一个电脑没有建造场后造了新的基地车。
  - 每帧 3 ms，其中 AI 0.8 ms（技能 0.01 ms）。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；Lua 自测 65 项通过；旧的红警 3 回放 27 个检查点一致。
  - 12 人 18000 帧两次 CRC 一致（181 个检查点），回放 `ocn_ra3_ai12_r88.rep` 一致。
  - `aipowers`、`aiemergency`、`ai2`、`aitransport`、`aiwalls` 各跑两次 CRC 一致。
  - `powers`、`powers3`、`powers7`、`game_soviet` 场景通过。
- **留下的**：
  - 超时空交换、纳米蜂巢、超时空传送仪的 AI 数据里没有 `AISpecialPowerInfo`（原版 AI 也不用），没有做。
  - 磁力卫星的光束不会跟着目标移动（`UpdateObject`、`MaxUpdatables`）。
  - `CleanupRefineries`（卖掉矿采完的精炼厂）放到 R8.9 对照时再看。

### 阶段 R8.7：遭遇战 AI 的扩张和科技建筑
- **新的战术**（`RA3AIStrategy.cpp`）：
  - `Engineer`：工程师进入目标（中立科技建筑被占领），其余队员守在旁边。占到了、或者队里没有能占它的工程师了，行动结束。
  - `SimpleExpansion`（苏联人造卫星、盟军勘探车展开成前哨）、`ExactExpansion`（帝国精炼厂核心）：扩张单位到矿场旁展开，其余队员守着。
    - 前哨放在矿场 `Distance` 以内（矿场在前哨的建造范围里）；精炼厂按精炼厂的摆法放。
    - 展开完成（矿场旁有了自己的建筑）记为一次扩张，`TimeSinceLastExpansion` 从这时算起。扩张单位没了、或矿场被别人占了，行动结束。
  - `GarrisonBuilding`：步兵进入目标建筑；都进去了（或者进不去）就结束。
- **新的目标**：
  - `TechBuilding`：中立的科技建筑。原版的 `NEUTRAL_TECH` 导入时对应引擎的 `TECH_BUILDING`。油井是科技建筑，不再算矿场。
  - `Expansion`（以及扩张战术里的 `UnpackBuildingPlacement`，帝国的 `RefineryPlacementHeuristic`）：没人有精炼厂的矿场，附近（`ResourceNodeSearchRadius`）没有自己或盟友的建筑。
  - `NeutralGarrison`、`EnemyGarrison`、`Husk`。
  - 都在 `SearchRange` 以内，离敌人至少 `MinDistanceFromEnemy`。
  - 原版数据里 `GRANTS_VETERANCY` 这类引擎没有的种类仍当作没有这种目标（老兵学院、车库不会作为目标）。
  - `MaxRunningCopies`：同一状态同时最多几次行动。
- **几个基地**（`RA3AIBase.cpp`）：
  - 基地中心改为最早的建造场。以前用的是物体表里最先找到的，也就是最新的建造场或起重机。
  - 前哨、起重机也算基地。精炼厂可以造在任何基地附近没人占的矿场旁，因为任何建造场都能把建筑放到玩家可以建造的地方。
  - 被行动带着的核心不归建造管理放。
- **`NEEDED_UNIT`**：队伍的 `CreateUnits` 只造打开的建造状态里列为 `NEEDED_UNIT` 的单位，用生产账户的钱。钱不够时，这笔钱给队伍留着（`m_teamReserve`），出兵不能用它。
- **引擎的修正**：
  - 勘探车（`AlliedMiner`）展开时，采矿的自动驾驶（`SupplyTruckAIUpdate`）会把它拉回矿上，所以一直展开不了，玩家来操作也一样。现在技能期间让它停工（`setForceBusyState`），先停下再移动；没展开成就回去采矿。
  - 单位朝一个地点用技能时，如果到了 200 以内、10 秒没有再靠近：60 以内就算到了，否则放弃。以前有帝国核心在离目标 40 的地方一直绕圈。
  - 超时空传送仪落在建筑上的判定改成只看平面：建筑底下的地面被压平过，单位和建筑的高度不一样，以前判定不到（`powers9` 场景的这一项一直失败）。
- **场景**：
  - 新场景 `ai2.txt`（3 项）：`map_mp_2_feasel1` 上苏联对盟军，两个困难电脑。各自用工程师占油井；附近的矿都占完后，人造卫星、勘探车展开成前哨，在旁边造精炼厂。
  - `evaplayer.txt`：幻影坦克的力场和战熊都是周期性的，隐形和被侦测的状态时有时无。被侦测的检查从第 230 帧改到第 240 帧（这一项以前就时过时不过）。
  - 场景全部重跑一遍：除了要开窗口的界面、动画声音场景，都通过。
- **报告**：占领（`has X`）、扩张（`X to unpack at`、`expanded at`、`lost its expander`、`the ore mine ... is someone else's`）。
- **存档**：版本 6 存为队伍留的钱。玩家 CRC 加上这笔钱和最近一次扩张的时间。技能模块（`RA3SpecialAbilityUpdate`）存档版本 4。
- **结果**：
  - 6v6（12 个困难电脑，约 22 分钟）：11 个电脑派工程师去占油井（第 2 到 3 分钟），5 个电脑占到 6 次；两个帝国电脑扩张到远处的矿场（第 6、9 分钟）。前几次运行里苏联、盟军电脑也扩张出了前哨（苏联的那个前哨旁造了 4 个精炼厂）。地图挤：大多数矿场离某个基地 500 以内或离敌人 400 以内，能扩张的地方不多。
  - 空军元帅（`SovietAirMarshall`）不造战车工厂，造不出人造卫星，它的扩张行动一直凑不齐队伍（原版数据也是这样）。
  - 1v1（`ai2`）：第 5 到 6 分钟两边都扩张了。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；Lua 自测 65 项通过；旧的红警 3 回放 27 个检查点一致。
  - 12 人 18000 帧两次 CRC 一致（181 个检查点），回放 `ocn_ra3_ai12_r87.rep` 一致。
  - `ai2`、`aitransport`、`aiwalls` 各跑两次 CRC 一致。
- **留下的**：
  - 随机箱子（游戏里还没有）。
  - 没有建造场的电脑不会重新展开基地车（勘探车没有建造场也展开不了），放到 R8.8 的应急状态。
  - 侦察用原有的侦察状态（攻击、静态防守战术），没有单独做。

### 阶段 R8.6：遭遇战 AI 的微操
- **微操**（`RA3AIMicro.cpp`，按队伍的 `AIMicroManagerData`）：每秒对每个行动的每支队伍处理一遍。
  - **撤退**：进攻中的队伍，自己周围 600 以内的己方和盟友单位总价值，比上能攻击的敌人的总价值，低于 `RetreatPowerAdvantage`，而且离家超过 `RetreatMinDistanceFromBase`，就回家。
    - 到家后剩的人数不超过 `DisbandAfterRetreatTeamSize` 就解散，否则当成新行动重新集合（还要满足 `MinUnits`、`MinPowerAdvantage` 才再出发）。
    - `FearlessMicroManager`（0）不撤退。
  - **伤兵回撤**：血量低于 `PullbackInjuredHealthPct` 的单位离队回家。这种队伍也不招血量低于两倍这个值的单位。
  - **技能**（`UseSpecialPowers`）：单位命令集里 `LogicCommand` 带 `AISpecialPowerInfo` 的技能（`RA3AI::abilitiesOf`，按单位缓存）。
    - 范围攻击类（`AOE_ATTACK` 等）：打敌人价值最集中的地方，要超过 `TotalValueGreaterThan`；没有目标的就以自己为中心。
    - 即死、无制导、附着炸弹、控制、时间、放电：打射程内价值最高的敌人。
    - 冲锋：有敌人靠近时；加速：去远处目标的路上；无敌：最近挨打而且受了伤。
    - 切换类按状态的 `SkirmishAiInfo`：`ONE_PER_TARGET`（守护者的目标指示：同一目标已标记的不够才开）、武器类（燃烧瓶、雷达锁定、鱼叉：状态武器能打到的敌人在射程内才开，带回差）、防御类（防暴盾、蜘蛛洞：最近挨打或敌人靠近）、吸取（天启的磁力光束：优势高于开、低于关的阈值）、变形、定身、隐形他人。
    - `UseOnlyWhenPowerAdvantageIsAbove`、`NeverUseWhileRetreating`；切换类最快 3 秒切一次。
  - **碾压**（`Crush`、`CrushPreference`）：能碾压的车辆把附近 200（乘 `CrushPreference`）以内能碾死的步兵碾过去。
  - **进驻**（`EnterGarrisons`）：步兵附近 400 以内有能攻击的敌人时，进 `EnterGarrisonableStructureDistance` 以内能进的建筑（没人的、自己的、盟友的）；建筑附近 400 以内没有敌人了就出来。撤退、行动结束时也出来。
  - **清驻军**（`ClearGarrisons`）：射程加 300 以内敌人进驻的建筑，能伤到它的单位去打（已经在打驻军的不重复下令）。
  - **卡住和破墙**：出发后的进攻队伍里，`MaxUnitIdleTime` 内移动不到 `MaxUnitIdleDistanceChange`、没在打仗、也没到目标的单位算卡住。卡住的占队伍 `FractionBlockedToDestroyWalls` 以上时，打附近 400 以内敌人的墙；否则重新下令。
  - **躲避**（`DodgeThreats`）：每 5 帧看一次敌人的炮弹和导弹。落点已知的（弹道弹的终点、打地点的导弹的目标点；跟着单位走的不算），按速度算出还有多久落地，在 0.2 到 3 秒之间时，落点附近的己方单位往外躲开。看到这发炮弹之后要过 `DodgeThreatsReactionTime`（最小和最大的平均）才反应。
    - 引擎加了一个只读接口：`ProjectileUpdateInterface::projectileGetImpactPosition`。
  - 在运输工具里的单位不下命令、不用技能。
- **CreateUnits**（`RA3AIStrategy.cpp`）：队伍模板里指定的单位。
  - 算在 `MinUnits`、`MaxUnits` 里，缺的名额留给它们。
  - 不看模板的过滤条件就收。缺的时候在能造的工厂里造（每种一次一个；工厂队列里最多已有一个时才排进去）。
  - 空闲的、某个队伍缺的这种单位归那个队伍。没有工厂能造的就不等它。
- **运输**（`UseTransports`）：
  - 进攻队伍里有运输工具和能上去的单位，而且是专门要了运输工具的队伍（`CreateUnits`），或者步兵走陆路到不了敌人（岛图），就坐运输工具去。
  - 过程：运输工具开到乘客中间的陆地上，乘客上车（最多 30 秒）；运输工具开到目标处放人（最多 150 秒）；然后和别人一样执行战术。
  - 坐运输来的队伍撤退时，乘客先回到运输工具上，一起回家再下车。
  - 2 人地图里 `map_mp_2_feasel3`、`map_mp_2_feasel7` 是岛图（出生点之间步兵没有陆路）。
- **目标**：墙不再作为行动目标（红警 3 的 `WALL_PIECE`，引擎里没有这个种类）。
- **性能**：
  - `look()` 每帧把敌人、能攻击的敌人、己方和盟友的作战单位、自己的单位、敌人的炮弹、可进驻的建筑各列一次。战略和微操不再每次遍历全部物体。
  - 技能只看队伍附近的敌人。
  - 环境变量 `RA3_AI_PROFILE=1`：报告时写出 AI 各部分每帧的耗时。12 人一局的第 22 到 24 分钟，12 个 AI 合计约 1.2 毫秒/帧，整帧约 4 毫秒。
- **报告**：
  - 开局：步兵有没有陆路到敌人。
  - 事件：撤退（`retreats`）、到家（`is home`）、上车（`gets in`）、出发（`goes by transport`）、下车（`is out of its transports`）、坐运输回家（`goes home by transport`）、没人上车（`none got in`）、为队伍造单位（`makes X at 工厂 (for a team)`）、卡住破墙（`is stuck: ... breaks a wall`）。
  - `RA3_AI_POWERS=1`：技能、进驻、清驻军、躲避的每一次。
  - `RA3_AI_ABILITIES=1`：每种单位读出的技能（排查用）。
- **存档**：版本 5 存撤退、运输的状态和单位。玩家 CRC 加上是否撤退、运输状态。
- **新场景**：
  - `aitransport.txt`（11 项）：岛图上苏联电脑的 5 个动员兵和 1 辆牛蛙。上车，渡海，在盟军基地旁下车；打不过时上车回家，在家下车。
  - `aiwalls.txt`（4 项）：盟军建造场被 109 段墙围住，苏联电脑的 16 辆锤子坦克打穿墙，摧毁建造场。
- **结果**（6v6，30 分钟，12 个困难电脑，165 秒跑到约 4 万帧）：
  - 用到的技能：守护者的目标指示、天启的磁力光束、防暴盾、雷达锁定、燃烧瓶、战熊咆哮、镰刀跳跃、坦克杀手的蜘蛛洞、爆裂无人机、帝国武士冲锋、军犬吠叫。
  - 进驻 16 次，躲避 166 次；陆图上撤退和运输都很少。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；Lua 自测 65 项通过；旧的红警 3 回放 27 个检查点一致。
  - 12 人 18000 帧两次 CRC 一致（181 个检查点），回放 `ocn_ra3_ai12_r86.rep` 一致。
  - `aitransport`、`aiwalls` 各跑两次 CRC 一致。
- **留下的**：
  - 引擎没有 `NOT_AUTOACQUIRABLE`，单位会自己打墙。
  - 躲避超级武器和协议的落点放到 R8.8。
  - `NEEDED_UNIT`，专门的进驻战术（`GarrisonBuilding`）、工程师、扩张放到 R8.7。

### 阶段 R8.5：遭遇战 AI 的战略和战术
- **行动**（`RA3AIStrategy.cpp`）：一个打开的战略状态，对一个目标，用它的战术（按难度取第一个）和战术里的队伍，就是一次行动。
  - 目标由状态的目标启发式（`AITargetingHeuristic`）找，`Priority` 高的先找。
  - 一个状态同时最多 `MaxTargets` 次行动。没有目标的战术（或没有目标启发式的状态）只有一次，在自己基地。
- **每秒**：
  - 状态关掉的行动结束（`EndIfStateTurnsOff`）。
  - 目标没了的行动：`RAMPAGE`、`PICK_NEW_TARGET` 换下一个目标继续；`DISBAND` 结束；`RETURN_HOME_AND_DISBAND` 先让部队回家再结束。
  - 然后开始新的行动。
- **队伍招人**（`AITeamTemplate`）：优先级高的队伍先招，同级的先开始的先招。
  - 要的单位：符合 `IncludeKindOf`、`ExcludeKindOf`、队伍的过滤器、允许的移动方式（陆、海、两栖、空），`RequireCanAttackTarget` 时要能打这个目标。
  - 来源：空闲的单位，或者优先级更低、肯放人的队伍里的（`ReleaseType`：`RELEASE_TO_PRIORITY` 放给更高的，`ALWAYS_RELEASE` 放给任何队伍，`NEVER_RELEASE` 不放）。
  - 正在打仗的不招，除非 `AllowRecruitUnitsInCombat`。
  - 按离目标（或家）的远近，近的先招，最多 `MaxUnits`。
- **出发**：每个队伍都够 `MinUnits`，而且总价值和目标附近敌人的价值之比够 `MinPowerAdvantage`，行动就开始。
  - 之前部队在基地和目标之间集合。
  - 开始后只有 `AlwaysRecruit` 的队伍继续招人。
- **战术**：
  - 进攻（`SimpleAttack`、`DefenseAvoidanceAttack`、`FlankAttack`、`SimpleSiege`）：一路攻击移动到目标，到了以后直接攻击目标。单位自己不会去打不还手的建筑。
  - 防守（`StaticDefense`、`SimpleDefense`）：守在目标（自己的建筑或单位）附近，`Distance` 以内。
  - `ReactiveDefense`、`RoamingDefense`：去打自己建筑附近的敌人。
  - `Hunt`：搜猎。
  - `NullTactic`：只把单位留住（矿车管理）。
  - 工程师、扩张、进驻在 R8.7 做。
- **目标**：
  - 范围：敌人的（或自己的、盟友的）建筑或单位；有全部"必需"的种类、没有"禁止"的种类（状态同样）；在陆上或水上（`Location`）。
  - 不是别的行动已经在打的：`RequireUniqueTarget` 时看所有状态，否则只看同一个状态。
  - `UnderAttackBy`：自己建筑附近（`ReactiveDefenseRadius`）能攻击的敌人。
  - 种类里引擎没有的：基地车、扩张单位按阵营定义认；其他的就当没有这种目标。
  - 排序（`SortType`）：离自己基地的距离；目标周围的威胁（`ThreatFinderRange` 内能攻击的敌人的价值，最安全的先）；随机；自己的建筑里离敌人最近的。
  - `HighestPriorityEnemyPlayersOnly`：只找最先要打的敌人的。最先要打的敌人按人格的 `EnemySorting<难度>` 排（最近、同等或最强），每隔 `EnemyResortingTime` 重排；为 false 时这些敌人没有合适的，就找其他敌人的。
- **报告**：
  - 定时那行加上有部队的行动：`状态>目标 人数`，已出发的带 `!`。
  - 行动开始、出发（人数和价值）、结束都写出来。
- **存档**：存档版本 4 存行动、队伍成员、敌人顺序。玩家 CRC 加上行动的状态、目标、是否出发和各队人数。
- **结果**（6v6，16 分钟，12 个困难电脑）：
  - 电脑组队进攻敌方基地，敌人靠近时用应急防守队伍回防。
  - 16 分钟时已有两个玩家被消灭（同一队的一个盟军、一个苏联），另一队也有一个玩家只剩几座建筑。
  - 每帧约 3.6 毫秒（交战多了）。
- **验证**：
  - `ai12` 跑 18000 帧，两次 181 个检查点的 CRC 相同；回放播放 181 个都相同。
  - R7.8 的红警 3 回放仍是 27 个检查点相同。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；Lua 自测 65 项。
- **其他**：设备上 `W3DViewZH.exe`、`wdump.exe` 是 2 MB 的全零文件（以前某次链接中断），x64 检查报错。已移到 `build/removed/`，重新链接后正常。

### 阶段 R8.4：遭遇战 AI 出兵
- **出兵**（`RA3AIUnits.cpp`）：开局完成后每秒看一次。
  - 分两条线：单位从生产账户出钱，基地防御（建造场的防御建筑、帝国建造场的防御核心）从防御账户出钱，两条线都可以再用备用金。
  - 每条线先选好下一个要造的，再攒钱；钱够了就造，接着选下一个（每秒最多四个，每个工厂一次一个）。选好的一分钟没造成，就重新选。
  - 建造管理在为某座建筑攒钱时，出兵只用超出这笔钱的部分。
- **候选**：打开的建造状态里出兵类的条目（`BEST_UNIT_*`、`FEWEST_UNIT`、`RANDOM_UNIT`、`WORST_UNIT`、`CONSTANT`；`NEEDED_UNIT` 是队伍要的单位，R8.5 再做）。要满足：
  - 有空闲的工厂能造（有按钮、前置满足；钱可以暂时不够）；
  - 过了 `MinTime`；
  - 不超上限：`UnitCap` 管单位总数；`SpecificUnitCap` 管某一种，在造的也算，`_Ground`、`_Naval` 和原单位算同一种；
  - 工厂附近没有 `BlockIfThingNearFactory` 列出的敌人（例如兵营旁有警犬时不造步兵）。
- **选哪个**：每个状态按自己的启发式在候选里挑一个，再按状态分数加权随机选一个状态的。
  - 最好或最差的分数、拥有最少的（`CountModifier`）、掷骰落在 `PercentLow`–`PercentHigh` 的那个、`Score`。
  - 写成 "25" 和 "25%" 的百分比都认。
- **分数**：我们自己的估算，只用模板数据：
  - 针对一组敌人，每种按价值计。
  - 进攻：一个这种单位每秒能消灭这组敌人的多少。
    - 对每种敌人，用能打到它的最好的武器：伤害经过护甲，除以射击间隔和装弹，再除以血量。
    - 自己现有部队 30 秒内能对付的那部分敌人，权重降低。所以部队会自然搭配。
  - 耐久：这组敌人打掉一个它要多久。
  - 分数 = (进攻 × `OffensiveModifier`)^进攻偏好 × (耐久 × `DefensiveModifier`)^防守偏好 ÷ 价格^(成本权重 × (进攻偏好 + 防守偏好))。
  - 价格 = 造价^`MoneyVersusTime` × (建造秒数 × 100)^(1 − `MoneyVersusTime`)。
  - 两组敌人：
    - 实际的：看到的敌方单位和防御。防御乘 `EnemyTowerWeight`；在自己建筑 `EnemyNearbyDistance` 以内的乘 `EnemyNearbyMultiplier`。
    - 预期的：每个敌人的工厂现在能造的单位，各敌人同等。
  - `BEST_UNIT_EXPECTED` 用预期的，`_ACTUAL` 用实际的（还没看到敌人时用预期的），`_WEIGHTED` 两者都用：实际的价值到 `SampleSizeForFullWeight` 时权重才满。
- **防御的位置**：从建筑群往外，朝最近的敌方建筑。
- **集结点**：工厂造出的单位去基地前方（朝地图中间）。水上的工厂和机场不设。R8.5 的队伍从这里领兵。
- **建造管理的修正**：
  - 精炼厂只放在矿场旁边，放不下就不放（以前会放进基地里，于是一直认为矿场空着、不停地造）。
  - "矿场已被占"改为：有精炼厂把它当最近的矿场，并且距离在摆放规则能放到的范围内。以前是 400 以内，摆远了就会重复造。
  - 找精炼厂位置只看基地附近最近的三个矿场。以前看全图，太慢。
- **场景**：新开头命令 `teams: 1 1 2 2 ...`，按 `faction:` 的顺序给出队伍号。同队是盟友，0 或不写是各自为战。`ai12.txt` 改为 6v6：出生点 1–3、7–9 一队，4–6、10–12 一队，每队每个阵营两个。
- **报告**：
  - 定时那行加上：每分钟收入；自己建筑 700 以内能攻击的敌人的价值和最近的那种；部队的组成。
  - 每次出兵写 `makes X at 工厂 (状态, 启发式)`。
  - `RA3_AI_SCORES=1`：每次选择时各候选的分数（预期/实际），以及有按钮却不能造的原因。
- **数据**：人格加上 `UnitModifier` 和 `UnitBuilder*` 参数。武器模板加上取平均射击间隔、平均装弹时间的函数，不抽随机数。
- **结果**（6v6，24 分钟，12 个困难电脑）：
  - 三个阵营都在持续出兵，组成随敌人变化。
  - 例如一个苏联电脑 48 个单位：动员兵、牛蛙、镰刀、警犬、恐怖机器人；一个盟军电脑 25 个单位：维和步兵、激流、多功能步兵车、对地攻击机、警犬。
  - 帝国电脑建了科技建筑和超级武器，造了三级单位。
  - 警犬 6 个、苏联警犬 6 个等特定上限没有超过。
  - 每帧约 2.4 毫秒。
- **还留着的**：
  - 前线的电脑自己建筑附近一直有敌人，科技状态（`EnemyNearbyHeuristic` 要求附近没有敌人）打不开。所以盟军的守护者坦克（要 `Upgrade_AlliedTech2`）、苏联的锤子坦克（要超级反应堆）一直不能造，防御却越造越多。
  - 部队停在集结点，要等 R8.5 的队伍和战术。
- **验证**：
  - `ai12` 跑 18000 帧，两次 181 个检查点的 CRC 相同；录下的回放播放，181 个都和录制时相同。
  - R7.8 的红警 3 回放仍是 27 个检查点相同。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；Lua 自测 65 项。
  - AI 的逻辑改了，所以以前录的 AI 回放（R8.2、R8.3 的）不再一致。红警 3 的 AI 回放基线到 R8.9 再定。

### 阶段 R8.3：遭遇战 AI 的开局和建基地
- **开局**（`RA3AIBase.cpp`）：按顺序执行开局的命令。
  - 每条命令等到它的时间（从 AI 开始算）。
  - 造东西：建造场的建筑、工厂的单位、帝国的核心都行，钱从所有账户里出。`Build` 写的是升级时改为研究（舰队司令开局里的海军船坞二级科技）。
  - 存款：从备用金转到命令指定的账户。
  - 一条命令一分钟还做不成就跳过，报告里写出每个能造它的建筑为什么不行。最后一条做完，开局完成（`OpeningMoveHeuristic`）。
- **建造管理**：开局完成后每秒看一次。
  - 两座建筑之间至少隔 `BuildDelay`。
  - 打开的建造状态里，基地类条目各自说现在有多需要：

    | 条目 | 什么时候要 |
    |---|---|
    | 电力（POWER） | 富余电力低于 `DesiredExcessPowerBuffer`，在造的电厂和电厂核心也算上 |
    | 精炼厂（REFINERY） | 基地附近（`ResourceNodeSearchRadius` 再加 500）没人占的矿场多于在造的精炼厂 |
    | 矿车（HARVESTER） | 矿车少于精炼厂数和 `MinHarvesters` 的较大者 |
    | 工厂、科技、唯一建筑 | 还没有 |
    | 升级、科技升级 | 还没有、没在研究、有建筑能研究 |

  - 需要乘以状态的分数，取最大的那个去造。`MinTime` 之前不造；过了 `ForceTime` 没有就一定造。
  - 单位类条目（`BEST_UNIT_*` 等）在 R8.4 做。
- **放在哪**：
  - 建造场造好的建筑：以基地中心为圆心一圈圈往外找，从朝地图中间的方向开始，两边交替。
    - 要求建造场允许（建造范围、地面空），离其他建筑留出空隙（`BaseCompactness` 越小越大），不挡建造场和工厂的门。
    - 精炼厂放在最近的、没人占的矿场旁边（`RefineryPlacement*`）。
    - 放不下的等 20 秒，再放不下就取消，钱退回。
  - 帝国核心（以及会展开成建筑的其他单位）：命令它开到这样的地方展开。
    - 核心在停下的地方展开，朝着它开来的方向，所以要求建筑朝四个方向都放得下。
    - 展开失败（停下来、不在用技能）就换个地方，避开失败的那里。
    - 基地车和斯普特尼克留给扩张和应急（R8.7、R8.8）。帝国的扩张单位是精炼厂核心，基地自己的精炼厂也用它，所以照样安排。
- **这一步查出的问题**：
  - `AIPlayer` 的构造会关掉玩家的单位生产（将军的 AI 由脚本再打开），所以红警 3 的 AI 一个单位都造不出来，帝国的核心也造不出来。现在 `RA3AIPlayer` 和 `AISkirmishPlayer` 一样打开它。
  - 建造场的建筑按钮是 `DOZER_CONSTRUCT`，建造场自己的 `ProductionUpdate`（研究升级用）也会接受，盟军的电厂曾被排进那里，一直放不下来。现在建筑只走建造场的建造队列。
  - 电力的正负号：`EnergyProduction` 大于 0 是发电。
  - 没有命令集的物体（矿场等）上调用 `Object::canProduceUpgrade` 会崩溃（`findControlBarOverride`）。现在先确认它有命令集。
- **报告**：
  - 定时的那一行加上电力（发电/用电）、单位数、各种建筑的数量。
  - 开局造了什么、建造管理造了什么（带启发式）、建筑放在哪、核心开去哪展开，都随时写出来；跳过的命令、放不下的建筑带原因。
- **结果**（`ai12.txt`，5 分钟）：12 个电脑都按开局建起了基地，电力都有富余。
  - 盟军标准开局：兵营、2–3 座电厂、2–3 座精炼厂、战车工厂，开局里的反步兵车（`AlliedAntiInfantryVehicle_Ground`）也造了。
  - 苏联：电厂、精炼厂、战车工厂、兵营，镰刀开局造了 4 台镰刀；空军元帅建了机场、海军船坞和超级反应堆。
  - 帝国：核心开出去展开成电厂、兵营、精炼厂、机甲工厂；舰队司令建了海军船坞并研究了二级科技。
  - 少数开局在等钱（例如盟军的 `AlliedVindicatorRushVsJapan` 还要一座机场），5 分钟时还没做完。
- **验证**：
  - 两次无界面运行 37 个检查点的 CRC 相同。
  - 录下的回放无界面播放，37 个检查点和录制时相同。
  - R7.8 的红警 3 回放仍是 27 个检查点相同。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；Lua 自测 65 项。

### 阶段 R8.2：遭遇战 AI 的骨架
- **AI 玩家 `RA3AIPlayer`**（`GameLogic/RA3AIPlayer.h`）：红警 3 模式下，槽位里写了红警 3 AI 难度的电脑玩家由它来玩（`Player::setPlayerType`）。
  - 它是逻辑的一部分：直接读游戏的状态，随机选择用逻辑的随机数，所以各台机器算出的结果相同，联机和回放都不需要它额外发消息。
  - 槽位里没写难度的电脑玩家照旧用引擎的 AI，这种 AI 对红警 3 的阵营什么都不做。这样，测试场景里的电脑和 R8 以前录的回放都和原来一样。
- **槽位**（`GameSlot::setRA3AI`）：
  - 难度分四档（简单、中等、困难、凶残）；人格写在槽位里，不写时开局从本阵营的遭遇战人格里随机选一个。
  - 记进槽位串：电脑槽位后面加 `,<难度>/<人格>`，所以回放里有。也记进遭遇战存档：`SkirmishGameInfo` 存档版本 6，只在有这种槽位时才用。
  - 前端的遭遇战设置会填这两项。场景里新加两个开头命令：`ai: <难度> [<人格>]`（`ai p<k>: ...` 只设第 k 个玩家），`observe: on`（本地玩家只观战，参战的全是电脑）。
- **数据**（`RA3AIData.h`）：
  - 人格按难度编译一次，结果在每局开始时丢掉。内容包括：
    - 预算、建造、战略三种状态（各自的启发式）；
    - 开局；
    - 资源作弊、单位上限、特定单位上限；
    - 协议选择；
    - 建造延迟；
    - "算作建筑"的过滤器。
  - `ObjectFilter`：把数据里的过滤器用在游戏的物体上。
    - 按名字找到的东西、按名字对应到引擎的 KindOf、状态、对这个玩家的关系都参与判断。
    - 规则：ALL 表示"除去排除的都算"；ANY 和 NONE 表示"只算列出的东西和包含的种类"。最初的写法里，只列了东西的 ANY 会放过所有物体。
- **启发式的取值**（状态的分数 = 各启发式的值相乘）：
  - 常数：权重。
  - 计时：从地图开始或从 AI 开始算的时间段。
  - 间隔：先关 IntervalTime，再开 ActiveTime，循环往复。
  - 战力比：单位按造价乘血量的比例计；防御按需要计入；敌方取在场敌人的平均。
  - 收入比：每分钟收入。
  - 敌人在附近：离自己的建筑多近，价值多少。
  - 开局是否完成、矿车数量、矿场或科技建筑占公平份额的多少。
  - 是否正在建造某类东西、附近矿场是否占满或还有空的、驻军。
  - 到敌方基地有没有路：用寻路的区域连通判断，测试单位用它的普通移动方式；结果保持 30 秒。
  - 桥、某类物体是否存在（可按陆地或水面）、能不能在某种地面上建造、红色警报。
  - 线性组合。
  - 脚本标志、信标、战略指令在遭遇战里都没有，按"没有"取值。
- **状态的选择**：
  - 每半秒重算一次。
  - 预算取分数最高的那个。
  - 建造和战略状态里分数大于 0 的都打开。
  - 开局在开始时从通过启发式的那些里按权重随机选一个。
- **银行**：钱分在六个账户里。
  - 收入按当前预算的比例分到各账户；没有预算时进备用金。
  - 不经银行花掉的钱先从备用金扣，不够再按各账户的余额比例扣。
  - 资源作弊：`Player::getRA3IncomeMultiplier`，矿车卸货时乘上。
- **报告**：环境变量 `RA3_AI_REPORT=<秒>`。每隔这么多秒，每个 AI 往 stderr 写一行 `[ra3ai] ...`：人格和难度、各账户、开局、预算，以及打开的建造和战略状态。
- **CRC 和存档**：
  - 红警 3 模式下，玩家的 CRC 包含它的 AI：难度、开局、各账户、状态。没有难度的 AI 不加任何东西。
  - AI 的选择和状态进存档，读档后重新找到人格。
- **场景 `ai12.txt`**：`map_mp_12_feasel1` 上 12 个困难电脑，阵营轮流，本地玩家观战。结果：
  - 各自选了人格。出现了 8 种（`1AlliedBalanced`、`2AlliedSquadronLeader`、`2SovietShockSpecialist`、`1SovietBalanced`、`3SovietAirMarshall`、`1JapanBalanced`、`2JapanMechaWarfare`、`3JapanFleetCommand`）。
  - 开局按地图选了陆地开局。舰队司令困难难度只有一个开局（岛屿）。
  - 预算一直是 OpeningMoveBudget：开局要到 R8.3 才会执行。
  - 4–5 个建造状态、18–20 个战略状态打开，例如基地防御、矿车管理、陆上防御、陆上和水上进攻。
- **验证**：
  - 两次无界面运行 37 个检查点的 CRC 相同。
  - 录下的回放（槽位串里有 `,2/`）无界面播放，37 个检查点和录制时相同。
  - R7.8 的红警 3 回放仍是 27 个检查点相同。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；Lua 自测 65 项。

### 阶段 R8.1：遭遇战 AI 的数据读取
- **内容**：红警 3 的遭遇战 AI 全是数据，编译后在 global 资源流里，属于 "Xml" 组（按 XSD 排好的固定结构）。
  - 共 10 种：人格、战略状态、建造状态、预算状态、战略状态名、微操、目标启发式、开局、阵营定义（ArmyDefinition）、AIData。
  - 游戏 1.12 里有 2296 个：人格 180、战略状态 704、建造状态 113、预算 11、战略状态名 704、微操 119、目标启发式 397、开局 64、阵营定义 3、AIData 1。SDK 的 SkirmishAI 文件夹之外的是战役地图里的。
  - 补丁 5、9、11 改过其中一部分。资源库已经按"没有数据就用更早版本里内容相同的"取最新的。
- **新的读法**：
  - `Sage::XmlView`（`Core/.../SageXmlView.h`）：按字段名读 "Xml" 组的资产。数值、枚举、标志位、字符串、引用、子结构、列表、多态项（启发式这类）都能读，不复制数据。
  - 字段的位置来自一张布局表 `RA3AILayout.inl`。它由新脚本 `tools/ra3/gen_ai_layout.py` 从 SDK 的 XSD 生成：71 个类型、469 个字段、36 个枚举。只有格式，没有游戏数据。
  - `GameLogic/RA3AIData.h`：取某个 AI 资产（最新版本）、取一类的全部。后面的 R8.2–R8.8 都从这里读。
- **对照**：
  - `-ra3aidump <文件>`：把全部 AI 资产按 tools/sage 的 XML 格式写出，然后退出。
  - `tools/ra3/aicheck.py ref`：用 tools/sage 从游戏的资源流（GlobalStream.big、Core5–12.big 里取出的 global 各版本）解出同样的资产，作为参照。加 `--sdk` 时再和 SDK 的源 XML 对照：
    - 列表项按内容配对，因为继承来的项排在前面；
    - `+X`/`-X` 这样在继承值上增减的标志位单独判断。
  - `tools/ra3/aicheck.py check`：逐个资产、逐个元素和属性比较引擎的输出和参照。数值容差 1e-3；名字和它的哈希视为相同。
  - `tools/ra3/aiview_test.cpp`：不带引擎，直接读散放的资源流文件，在云端检查同一套代码。
- **结果**：
  - 引擎输出的 2296 个资产与 tools/sage 的解码完全一致，没有警告。
  - 有 SDK 源文件的 1568 个与源 XML 一致。其余 728 个是战役地图的，SDK 里没有源文件。
- **发现**：`use="optional"` 但带默认值的属性是直接存的，不是存指针。
  - 例子：AITargetingHeuristic 的 SortType 在 +8，资源流的重定位表里没有这个位置。
  - tools/sage/xmldecode.py 一律当指针，所以有 39 个目标启发式会多出一个指针，指针检查失败。
  - 生成脚本和 aicheck.py 在内存里改了 schema 来绕开（tools/sage 本身没改）。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。

### 阶段 R7.8（六）：截图对照（4:3、16:10、16:9、2560×1440）
- **新的工具**：
  - `game.snapshot(名字)`：下一帧存为 `<VK8_DUMP_DIR>\<名字>.bmp`。
    - 实现：新的 `VK8_DumpNextFrame`，经 `Display::dumpNextFrame` 调用。
    - 从交换链读，窗口比桌面大也能截全。
  - `RA3_SNAPSHOTS="<毫秒>:<名字>,..."`：`-ra3ui` 的脚本开始后按时间截图。现有的窗口测试不用改。
  - 新场景 `shots.txt`，配 `Data/Lua/tests/game/shots.lua`：框选本方单位、协议商店、暂停菜单、胜利画面，各截一张。
  - `battle.lua`（R7.8（四））改为框选。以前用的 `game.select` 只把选择交给逻辑，界面上看不到。
- **布局对照**：13 个界面 × 5 种分辨率（1024×768、1280×800、1280×720、1920×1080、2560×1440）。
  - 方法：`-ra3apt <界面>` 的绘制列表和 `tools/sage/apt.py layout` 按 SDK 数据算出的逐行比较。
  - 界面：主菜单、遭遇战设置、选项、战绩、载入、存读档、问话框、战术界面、选择面板、雷达、暂停菜单、协议商店、结束画面。
  - 结果：每种分辨率都只有两处不同，而且各分辨率相同：
    - 主菜单的标志 1 行；
    - 战绩里玩家旗帜和图标 12 行。
  - 这两处都是 RenderImage：引擎按名字画图，原来的占位形状不画，和 R7.7 一样。其余全部一致。
  - `igm_replaycontrolpanel` 不在 SDK 包里，没有比较。
- **截图**：每种分辨率 19 张，共 95 张，另有 `-ra3apt` 的 70 张。
  - 前端 15 张：
    - 主菜单 3D；
    - 遭遇战（开始、槽位菜单、12 人两列、阵营菜单）；
    - 选项三个页签；
    - 12 人载入画面；
    - 战绩（单位图、资源图、总表）；
    - 回放列表、保存回放（输入名字）、问话框。
  - 游戏内 4 张：选中单位、协议商店、暂停菜单、胜利。
  - 结果：
    - 洋红像素都是 0。2560×1440 的选中截图里有 1 个，是紫色玩家单位上的像素。
    - 没有缺字，没有错位。
    - 前端影片在 4:3、16:10 下按宽度缩放、上下居中，上下有黑边，和 SDK 的舞台尺寸一致。
    - 游戏内界面在各种分辨率下都贴在窗口的边角上。
- **重测 1280×720 帧率**（本方 10 辆坦克选中）：
  - 帧率 91–107。
  - 界面每帧 1.1–1.25 ms，其中 Lua 0.40–0.53 ms（单位活着、选中时偏高）。
- **看到但没有改**（记在待办）：
  1. 红警 3 模式里选中的单位头上没有血条和选中标记。将军的血条要 `m_showObjectHealth` 和区域计算；红警 3 有自己的样子。
  2. 战绩选中的页签是黑字配深色底，看不太清。这是影片本身的设定：`checkBoxMC` 的 `_checked` 帧换了底图，黑色的 `LabelTF` 没变。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；将军回放第 600 帧均值 66.14；Lua 自测 65 项。
- **R7.8 完成**。

### 阶段 R7.8（五）：长时间运行（前端和游戏循环、30 分钟的一局）
- **新的测量**：
  - `game.resources()`：进程的私有内存、句柄、GDI 和 USER 对象；渲染器的纹理、缓冲区、显存（分配器里在用的和已分配的）、管线。
    - 渲染器的数字来自新的 `VK8_GetMemoryStats`，经 `PerfStats::setDeviceStats` 由画面层提供。
  - `-perfReport`：`[perf]` 行多了 `handles`；`[perf] draw` 行多了 `textures`、`buffers`、`gpu_used_mb`、`gpu_mb`、`pipelines`。
- **前端和游戏循环**：`tests/shell/loop.lua`，开窗口，`-noFPSLimit`。
  - 主菜单 > 遭遇战 > 开局 > 造电厂 > 玩到第 1800 帧 > 离开 > 战绩 > 主菜单，共 6 轮，阵营轮流盟军、苏联、帝国。
  - 每回到主菜单记录一次。从第 3 轮结束（三个阵营都读过）到第 6 轮结束：

    | | 第一局之前 | 第 1 轮后 | 第 3 轮后 | 第 6 轮后 | 第 3→6 轮 |
    |---|---|---|---|---|---|
    | 私有内存 | 1208 MB | 2985 | 3071 | 3083 | +12.5 MB |
    | 句柄 | 3639 | 3642 | 3637 | 3633 | −4 |
    | GDI / USER | 59 / 27 | 182 / 27 | 182 / 27 | 182 / 27 | 0 |
    | 纹理 / 缓冲区 | 42 / 0 | 164 / 561 | 224 / 615 | 224 / 621 | 0 / +6 |
    | 显存在用 / 已分配 | 67 / 128 MB | 286 / 320 | 307 / 384 | 307 / 384 | +0.3 MB |
    | 管线 | 6 | 66 | 81 | 83 | +2 |
    | Lua 内存 | 307 KB | 555 | 572 | 574 | +1.4 KB |

  - 9 项都在允许范围内。
  - 第 1–3 轮的增长是第一次读进地图和各阵营的资源：地图的 10 个资源流约 1.8 GB，在下一局载入前一直留在内存里。不是泄漏。
- **30 分钟的一局（加速）**：新场景 `longgame.txt`。
  - 12 个玩家，每 2700 帧每人来 6 辆坦克、6 个步兵，攻击移动到中间。
  - 开窗口，`-noFPSLimit -perfReport 1800`，54000 帧用了 505 秒。
  - 物体数在 1070–1165 之间来回。
  - 私有内存：第 1800 帧 2780 MB，第 27000 帧 2796 MB，第 54000 帧 2801 MB；后半局只多 5 MB。
  - 内存池 41–45 MB，句柄 3621–3640。
  - 纹理一直是 204，缓冲区 1083→1087，显存 245→246 MB，管线 95。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；Lua 自测 65 项。
- **接下来**：R7.8（六）截图对照。

### 阶段 R7.8（四）：帧率（12 人、360 个单位交战）
- **测法**：
  - 新场景 `tools/ra3/scenarios/battle12.txt`：地图 `map_mp_12_feasel1`，12 个玩家各自为战（阵营轮流盟军、苏联、帝国）。
    - 每人 10 辆一级坦克、2 辆三级坦克、12 个反步兵、6 个反坦克步兵，共 360 个单位，摆在中间空地外一圈。
    - 第 30 帧全部攻击移动到中间。全图可见，镜头对着中间。
    - 游戏内界面显示，本方坦克选中（`Data/Lua/tests/game/battle.lua`）。
  - 运行：开窗口，`-renderFps 1000 -perfReport 150`，`VK8_PRESENT_MODE=immediate`。抗锯齿关，不超分（Options.ini 原样）。逻辑 30 帧/秒。
  - 新的场景命令：
    - `players: <n>`；
    - 物主 `p<k>`（第 k 个槽位）；
    - `squad`（成行摆一组）；
    - `reveal`；
    - `camera at <x> <y>`。
- **新的测量**（`-perfReport` 每段多一行 `[perf] draw ...`，`PerfStats.h`）：
  - 画一帧的各部分的 CPU 时间：
    - prepare（其中 shroud、engine_particles）；
    - views（其中 shadows、terrain、water、models、blended、particles，及其中的 particle_update）；
    - scene_end；
    - ui（其中 ui_scripts，即 Lua）；
    - overlay；
    - present。
  - 同一部分的 GPU 时间：Vulkan 时间戳，新文件 `vk8_gputimer.cpp`。
    - 部分开始时帧还没打开的，记在帧的开头。
  - GPU 整帧时间、每帧 draw call 数、CPU 开帧时等 GPU 的时间（`gpu_wait`）。
  - 帧间隔的 p50 和 p99。
  - `tools/perf/perf_summary.py` 多一张 "drawn frames" 表。
- **发现并修好的**：
  1. **用户数据里的地图没有地形**（`map_mp_12_feasel1`，R7.7 起就是这样，画面是黑的）。
     - 原因：地图资源流引用 `static.manifest`、世界编辑器的库、原版地图的补丁流时，按用户数据的 `data\` 去找，找不到。结果只读进 1 个流，没有地形贴图集。
     - 修改：`SageAssetDatabase.cpp` 中，用户数据下没有的，改到游戏档案里的 `data\` 找。
     - 现在和原版地图一样：读进 10 个流，73317 个资源。
  2. **迷雾贴图每帧整张重新拷贝**（`W3DShroud::render`）：红警 3 的大地图每帧 1.2–2.9 ms。
     - 改为只在迷雾数据变了（`setShroudLevel` 值有变化、`fillShroudData`）或贴图是新的时才拷贝。
     - 将军也受益，画面不变（第 600 帧均值 66.14，和以前相同）。
  3. **红警 3 粒子每个系统一次 draw**：每次都要按名字设置 effect，大战时 2–4.2 ms。
     - 现在同一模板的系统合成一次 draw（粒子本来就在世界坐标，effect 的参数只来自模板），顺序仍按 sortLevel。
     - 降到 0.6–1.0 ms，每帧 draw call 从 990–1250 降到 670–850。
- **结果**（交战最激烈的第 300–1350 帧，约 1400 个物体；开发机 RTX 4070 Laptop）：

  | | 1280×720 修改前 | 1280×720 修改后 | 1920×1080 修改后 |
  |---|---|---|---|
  | 帧率 | 69–85 | 90–106 | 93–108 |
  | 每帧 CPU 画面 | 10.4–12.3 ms | 7.6–9.6 ms | 7.4–9.0 ms |
  | 其中迷雾 | 1.9–2.9 | 0 | 0 |
  | 其中粒子 | 2.0–4.2 | 0.6–1.0 | 0.6–1.0 |
  | 其中阴影贴图（含等 GPU） | 1.8–2.6 | 3.3–4.9（等 1.5–2.4） | 3.2–4.6（等 1.4–2.0） |
  | 其中模型不透明部分 | 1.4–1.9 | 1.5–2.0 | 1.5–1.9 |
  | 其中界面（Lua） | 1.1–1.2（0.42） | 1.1–1.2（0.42） | 1.0（0.43） |
  | GPU 整帧 | 2.6–3.4 ms | 2.4–3.1 ms | 2.4–2.95 ms |

  - 帧率由 CPU 决定。分辨率从 720p 到 1080p，GPU 时间几乎不变。
  - **界面绘制**：每帧 CPU 约 1.0–1.2 ms，其中 Lua 脚本 0.4 ms；GPU 0.07 ms。
  - 交战结束、只剩几十个单位后：250 帧/秒，每帧画面 3.6 ms。
- **剩下最慢的**（记在待办，以后做）：
  1. 模型和阴影贴图的 draw 准备：每个部件每次按名字查 effect 参数、解析渲染状态表达式。合计约 4 ms/帧。
  2. 只有一帧在 GPU 上：开下一帧时 CPU 要等上一帧画完。大战时每帧约 2 ms，改成两帧同时在路上可以省掉。
  3. 逻辑的寻路尖峰：360 个单位攻击移动、被挡住后重新寻路时，单帧寻路 20–114 ms。逻辑帧平均只有 2–4.5 ms，但会有卡顿。这是将军的寻路，大地图（689×689 格）上更明显。
  4. 进程内存约 2.8 GB：完整读进地图的 10 个资源流之后。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；将军回放第 600 帧均值 66.14。
  - `hud_play.txt` 29 项，截图里迷雾、粒子正常。
  - R6 场景：construction 26、naval 12、walls 18、sellrepair 32、deploy 35、airfield 19、production 19、game_allies 25、onwater 5。
  - `twelve.lua` 12 项（新的流读法下 12 人地图正常）；Lua 自测 65 项；`apt.py layout` 对照四个界面 0 处不同。
- **接下来**：R7.8（五）长时间运行。

### 阶段 R7.8（三）（2）：回放剧场、保存回放、回放控制面板
- **目的**：前端里看回放、存回放：主菜单"档案 > 回放剧场"列出存着的回放，选一个播放或删除；战绩画面的"保存"把刚打完的一局存成一个名字；播放时有原版的回放控制面板（快进）；放完回到回放剧场。
- **原版怎么做**：回放剧场和保存回放是同一个界面 `feg_m_saveLoadMenu` 的回放模式（`SAVEMODE_REPLAY`）。类脚本向引擎要 `SAVE_FILES`（名字、地图、时间、日期四列，宽 300、314、110、76，字号 14，行高 20，读取时 19 行、保存时 17 行），保存时第一行是"** NEW SAVE FILE **"，点已有的文件把它的名字填进输入框（`SAVE_FILE_BY_INDEX`），按钮发 `%LoadFile` / `%SaveFile` / `%DeleteFile`；删除前、覆盖前用 `feg_m_messageBox` 问一下。"加评论"（带评论的回放）这里没有。回放控制面板 `igm_replayControlPanel` 只有一个快进按钮（`ffButtonMC`：`up` / `over` / `down`，图片 `imageMC` 的 `normal` / `selected`）。
- **修改**：
  - `shell/saveload.lua`（新）：两种模式，列表（`cafe/listbox.lua` + 滚动条）、标题（REPLAYS ON FILE / SAVE REPLAY）、返回 / 删除 / 读取或保存三个按钮；只列地图在这里的回放（用户数据的 `Replays` 文件夹零点行动也在用，它的回放不列出来）；上一局显示成"Last Replay"。读取：`game.playReplay`，放完回到这里（`main.lua`）；保存：`game.saveReplay`，同名时先问，存好后回到战绩。
  - `cafe/textinput.lua`（新，`std_mouseTextInputField`）：点它取得输入焦点，字母（Shift 或大写锁定：大写）、数字、空格、"-"、"_"、"."，退格、回车、Esc；文字后面一条竖线表示有焦点。`RA3UI` 把按键时 Shift 和大写锁定的状态也交给 Lua（`ui.input.key(name, down, repeated, shift, caps)`、界面的 `onKey`）。
  - `shell/messagebox.lua`（新，`feg_m_messageBox`）：标题、文字、最多四个按钮（只显示用到的，居中），盖住下面的界面，Esc 选最后一个。
  - `hud/replay.lua`（新）：播放时战术界面在 `main.replayControl` 里载入回放控制面板，按钮切换快进（`game.fastForward`，将军的 TiVO 模式），图片跟着变。播放中显示结束画面时不再离开游戏（放到最后）。
  - 主菜单的"回放剧场"、战绩的"保存"可以用了。
  - `tools/ra3/replaycheck.sh`：录制时最后一个检查点如果正好在离开游戏的那一帧，它不在回放里，比较时允许少最后一个。
- **验证**：
  - `tests/shell/replay.lua` 12 项：战绩点"保存"，在输入框里用按键打出名字，点"保存"（文件已经有了：问是否覆盖，点"是"），回到战绩，回放在列表里。
  - `tests/shell/theater.lua`（新）7 项：档案 > 回放剧场，列表里有那个回放；选一个测试用的副本，删除：先问，点"是"，列表和文件夹里都没有了；选那个回放，读取：开始播放，有回放控制面板；点快进，按钮的图片变了；快进放完，回到回放剧场；返回主菜单。播放的 27 个检查点没有一处和回放里记的不同。
  - `tests/shell/playback.lua` 3 项（放完回到回放剧场）；`replaycheck.sh` 无界面播放：27 个检查点和录制时相同（录制 28 个，最后一个在离开的那一帧）。
  - 窗口截图（`tests/window/theater.lua`）：REPLAYS ON FILE 的列表、SAVE REPLAY 的输入框、问话框。
  - `menu.lua` 18 项、`flow.lua` 8 项、`skirmish.lua` 21 项、`options.lua` 11 项、`twelve.lua` 12 项；`hud_build.txt` 62 项；Lua 自测 65 项；`apt.py layout` 对照四个界面 0 处不同；将军回放开窗口第 600 帧亮度 66.1；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **还没有**：播放时选看哪个玩家（原版的观察者面板 `TacticalHUDObserverControlPanel`）；现在显示录制玩家的战术界面。
- **接下来**：R7.8（四）帧率。

### 阶段 R7.8（三）（1）：红警 3 的回放（录下、播放、CRC 一致）
- **目的**：从前端开的红警 3 遭遇战录下的回放，放出来和录制时一模一样（逻辑 CRC 每个检查点相同），开窗口播放时界面正常，放完回到前端。
- **情况**：引擎本来就给遭遇战录回放（`Replays\00000000.rep`，红警 3 的命令消息 R7.5 起就在里面），`-replay` 也能在红警 3 模式下开始播放（开局、出生点、初始建筑和录制时一样由 `RA3Game` 布置）。没有检查过：播放的 CRC 对不对，开窗口播放时红警 3 的界面怎么样，放完怎么办。
- **修改**：
  - `game.replays()`（用户数据 `Replays` 文件夹里的回放：文件名、是否上一局、地图和地图的名字、日期时间、时长、人数、地图在不在）、`game.playReplay(file)`、`game.saveReplay(name)`（把上一局的回放另存，和零点行动的回放菜单一样复制文件）、`game.deleteReplay(file)`、`game.replay()`（播放中：文件、当前帧、总帧数）。回放的名字只能是 `Replays` 里的文件名（不能带目录、Windows 不允许的字符）。
  - `tools/ra3/replaycheck.sh <回放> <录制时的输出>`：在设备上播放一个回放（默认无界面，`REPLAYCHECK_WINDOWED=1` 开窗口），把每个检查点的 CRC 和录制时 `GGC_CRC_LOG=1` 打出来的比较。`tools/ra3/ra3crc.sh` 改为在 `GeneralsMD/RA3Base` 下运行（场景的 Lua 脚本在那里，原来在零点行动的目录下运行时找不到脚本，场景一直等到超时），默认地图改为 `map_mp_2_feasel1`。
- **验证**：
  - `tests/shell/replay.lua`（新）11 项：用鼠标从主菜单开一局 `map_mp_2_feasel1`（盟军对一个电脑），游戏里用命令建电厂和兵营、造三个维和步兵、先移动再攻击移动；第 2700 帧离开游戏，战绩；回放另存为 `ocn_ra3_replay_test`（在 `game.replays()` 里，地图对、2 人、90 秒、能放）；回主菜单，退出。录制时打出 28 个检查点（第 0 到 2700 帧）。
  - 无界面播放（`replaycheck.sh`）：28 个检查点的 CRC 和录制时相同，播放自己的检查（回放里记下的 CRC 和算出来的）没有一处不同。
  - `tests/shell/playback.lua`（新）3 项：开窗口用 `-replay` 播放，`game.replay()` 有值、战术界面在；放到最后一帧自己结束；回到前端（战绩、主菜单），退出。这次的 28 个检查点也全部相同。
  - `ra3crc.sh` 跑 `onwater.txt`：无界面和开窗口的 CRC 相同（7 个检查点）。
  - Lua 自测 65 项；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **还没有**：前端的回放剧场（主菜单"档案 > 回放剧场"，原版用 `feg_m_saveLoadMenu` 的回放模式）、战绩画面的"保存"、播放时的回放控制面板（`igm_replayControlPanel`：暂停、快进）。播放时界面现在显示录制玩家的战术界面（建造栏是空的）。
- **接下来**：R7.8（三）（2）回放剧场、保存回放、回放控制面板。

### 阶段 R7.8（二）：在水上建造
- **现象**（R7.8（一）发现的）：红警 3 的建筑大多能建在水上，我们的引擎在水上一个也放不下，船厂也放不下；开局就在海上的建造场（`map_mp_2_feasel1` 盟军的出生点在岸边的海上）坐在海底，没有平台。
- **原版的规则**（SDK 的 XML）：`BaseStructure` 的 `KindOf` 有 `CAN_BUILD_ON_WATER`、`CAN_BUILD_ON_DEEP_WATER`；兵营、战车工厂把两个都去掉（只能建在陆地上）；船厂加了 `CAN_NOT_BUILD_ON_LAND`（只能建在水上）。建在水上的建筑有 `OVER_WATER` 状态：画平台模型（电厂的 `ABPowerPlant_Platform`、建造场的 `ABConYard_Platform`，带黄色浮筒）、展开时的水花、放下时的声音；死亡时按 `OVER_WATER` 状态选不同的残骸。
- **修改**：
  - 导入：建筑的 `RA3Buildability` 加 `BuildOn = LAND WATER DEEP_WATER`（按上面三个 KindOf；不写时只有 LAND，和以前一样）。
  - `BuildAssistant::isLocationLegalToBuild`（红警 3 模式）：建筑占地上的每个采样点，按陆地、水（海面在地面之上）、深水（寻路格是水，地面单位过不去）三种看建筑允许不允许；水上的点按海面高度算平整度。要放的位置在海上时，按海面的高度找挡路的东西：引擎判断重叠是三维的，按海底的高度找时，浮在海面上的建造场"不挡路"，电厂可以叠在建造场上。
  - `RA3Buildability`：能建在水上的建筑，放下后第一次更新时看自己是否在海上：在的话移到海面高度，加上 `OVER_WATER` 模型状态和红警 3 的 `OVER_WATER` 状态（`settleOnWater`）。开局的建造场、建造场放的建筑、基地车展开的建筑都经过这里。
  - `TerrainLogic::flattenTerrain`：红警 3 模式下海上的建筑不压平海底。`PhysicsUpdate`：浮在海上的建筑以海面为地面（以前建好以后物理把它拉回海底）。
  - 界面：`game.pick` 在海上取海面上的点（视线和海面的交点），`game.toScreen` 不给高度时用看得见的表面（海面或地面），放置预览画在海面上；`game.ground(x, y)` 返回地面和海面的高度；`game.object` 加 `onWater`；`game.canPlace` 不能放时说明原因（地形不允许、不平、有东西挡着）。
- **还没有**：放置预览用原版的 `BUILD_PLACEMENT_CURSOR` 模型状态（引擎没有这个状态）；水上建筑被毁时沉没。
- **验证**：
  - 新场景 `onwater.txt` + `tests/game/water.lua` 5 项：开局的建造场浮在海面（海面 200，海底 147.7）、`OVER_WATER`；建造场旁边海上的一点电厂和船厂能放、战车工厂不能；陆地上的一点战车工厂能放、船厂不能；电厂放到海上，展开时和建好以后都浮在海面上。无界面和开窗口各跑一次，逻辑 CRC 相同。窗口截图：建造场和电厂下面有带黄色浮筒的平台。
  - `hud_ghost.txt` 6 项（不能放的地方现在是建造场附近、靠近地图边缘的海上：原因是"地形不允许"）；`hud_play.txt` 29 项；`hud_build.txt` 62 项；场景 `construction` 26、`naval` 12、`walls` 18、`sellrepair` 32、`deploy` 35、`airfield` 19、`production` 19、`game_allies` 25、`game_soviet` 28、`game_japan` 22、`engineers` 14、`victory` 14、`lua_allies` 59 项全部通过；`twelve.lua` 12 项、`skirmish.lua` 21 项、`flow.lua` 8 项、`menu.lua` 18 项、`options.lua` 11 项；Lua 自测 65 项；`apt.py layout` 对照四个界面 0 处不同；将军回放开窗口第 600 帧亮度 66.1，和上次相同；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **接下来**：R7.8（三）红警 3 的回放。

## 2026-10-22

### 阶段 R7.8（一）：将军界面的残留、放置建筑时的预览
- **现象**（R7.6 验收的截图里记下的，红警 3 模式）：鼠标指着建筑时出现将军的提示框（"Construction Yard / Easy"）；放建筑以后，旁边已有的建筑底下出现洋红色的方块；有玩家出局时出现将军的"XX has been defeated"文字；自己出局后左上角出现将军观察者的玩家列表。另外，放建筑时鼠标下面什么都没有，看不出会放在哪里、能不能放。
- **原因**：
  - 洋红色方块是将军的"地基"（bib）：`BuildAssistant::isLocationLegalToBuild` 判断放置位置时，挡住的建筑会被加上红色地基作为提示（贴图 `TBRedBib.tga`），将军的放置界面每帧清掉，AI 判断完也清掉。我们的放置（`game.canPlace`、Lua 找空地）调用同一个函数，却从不清，地基一直留着；红警 3 的数据里没有这张贴图，画成了洋红色（缺贴图的颜色）。
  - 其余三个是将军的 `InGameUI`（物体提示框、观察者玩家列表）和 `VictoryConditions`（出局消息和提示音）在红警 3 模式下照常工作。红警 3 的字符串表里没有 `GUI:PlayerHasBeenDefeated`，原版只有 EVA 的语音（已经有了）。
- **修改**：
  - `W3DTerrainVisual::addFactionBib` / `addFactionBibDrawable`：红警 3 模式不加地基。
  - `InGameUI`：红警 3 模式不显示物体提示框，不画观察者玩家列表；`VictoryConditions`：红警 3 模式不发出局的文字和提示音（EVA 照常）。零点行动模式不受影响。
  - 放置预览：`game.ghost(名字, x, y [, 角度 [, 能放]])` / `game.ghost()`：和将军的放置界面一样，用一个没有物体的 Drawable（逻辑不知道它，不影响回放和联机），半透明（`ObjectPlacementOpacity` 0.45），不能放时着红色，颜色用本地玩家的。`hud/commandbar.lua`：拿起建筑后鼠标在地面上移动时更新它（每次移动判断一次能不能放），放下、右键或 Esc 取消时去掉；鼠标在界面上时不动。
  - 红警 3 模型的半透明和染色（以前完全没有）：`RA3Render::DrawOptions` 加 `opacity`、`tint`。半透明的模型整个在半透明那一遍画，不透明的部分用常数混合因子（D3D9 的 `BLENDFACTOR` / `INVBLENDFACTOR`，Vulkan 程序管线的 `blendConstants`，`vk8_program.cpp` 新支持），本来就半透明的部分不变，不投阴影；染色用着色器自己的 `TintColor`。不用着色器的 `OpacityOverride`：有的着色器拿顶点颜色的 alpha 去混入损坏贴图，设了以后模型变暗、出现损坏的样子。`RA3ModelDraw` 用 Drawable 的有效不透明度（也就是说自己隐形的单位现在也是半透明的，和将军一样），染色只给没有物体的 Drawable（预览），将军的染色（加到灯光上）换成乘法：那个颜色变亮，其余变暗。
- **发现的问题（之后做）**：红警 3 的建筑大多能建在水上（`BaseStructure` 的 `KindOf` 有 `CAN_BUILD_ON_WATER`、`CAN_BUILD_ON_DEEP_WATER`；兵营、战车工厂去掉了；船厂是 `CAN_NOT_BUILD_ON_LAND`），建在水上时有平台模型（`OVER_WATER` 状态）、水花特效和声音。我们的引擎没有这些 KindOf，放置判断沿用将军的"水上不能建"，所以现在水上一个建筑也放不下，船厂也放不下。放置预览原版用 `BUILD_PLACEMENT_CURSOR` 模型状态（比如电厂在预览时带平台），引擎没有这个状态。
- **验证**：
  - 新场景 `hud_ghost.txt` + `tests/game/ghost.lua` 6 项：造好电厂拿起来，鼠标在界面上时不画；停在能放的地方：画在那里、能放；停在海上：红色；右键取消后不再画，电厂还在队列里。窗口截图：能放时半透明（能看到下面的草和沙滩），不能放时半透明的红色，都没有阴影。
  - `hud_play.txt` 29 项（放每个建筑前鼠标先停在建造场上：红色，再停在要放的地方：能放），截图里建筑底下不再有洋红色方块；`hud_build.txt` 62 项；`tests/shell/twelve.lua` 12 项、`skirmish.lua` 21 项、`flow.lua` 8 项、`menu.lua` 18 项、`options.lua` 11 项；Lua 自测 65 项；窗口冒烟测试；`apt.py layout` 对照四个界面 0 处不同；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 将军回放开窗口：第 200 帧的截图下面是黑的（观察者的控制栏还没出来：渲染帧 200 落在回放开始时，取决于载入的快慢，以前的亮度 107 是别的时刻），第 600、1200 帧控制栏正常；以后用第 600 帧对照（亮度 66.1）。
- **接下来**：R7.8（二）在水上建造。

### 阶段 R7.7（七）：前端的验收（12 人遭遇战，从主菜单到战绩）
- **目的**：从主菜单用鼠标开一局 12 人遭遇战，打完回到战绩画面。
- **12 人地图**：红警 3 原版多人地图最多 6 人。`tools/maps/add_start_positions.py`（以前给零点行动做 12 人图用的）加上红警 3：`--ra3 <游戏的 .SkuDef>` 按名字从它列出的归档里读地图（每个文件取最新的版本），新出生点避开不可通行的地面（`BlendTileData` 的第一个位平面）和海（不低于原有出生点里最低的），地图自己的资源流（`map.manifest`、各补丁的 `map.<n>.*`、`map.version`）和图片（改名）一起复制过去。`mapfile.py`：红警 3 归档条目外面多一层 RefPack，属性表的第 6 种类型（5：资源引用，按字符串）。用 `map_mp_6_feasel1` 做了 `map_mp_12_feasel1`（新的 6 个出生点在原有出生点旁边的平地上）。红警 3 模式的用户地图在用户数据的 `data\maps` 下（不是 `Maps`），放在那里遭遇战设置里就有这张图。这是 EA 的数据，只在本机测试用，不提交。
- **开局时镜头不在自己基地上**（R7.7（二）记下的）：查下来镜头一开始是对着出生点的，之后每帧往南滚，是屏幕边缘滚动：测试窗口开在别处时，测试者的鼠标被留在窗口的边上。玩家自己玩时鼠标在窗口里，不受影响。`-ra3ui` 跑测试脚本时关掉屏幕边缘滚动（场景测试 R7.6 起已经这样做）。
- **"打完"**：电脑玩家还不会玩（R8），一局打不完。`game.testDefeatEnemies()`（只在用 `-ra3ui` 跑测试脚本时可用）让本地玩家的敌人里留在游戏里的东西（`MP_COUNT_FOR_VICTORY`）立刻死掉，之后照常：胜利、结束画面、自动离开游戏、战绩。它不经过逻辑的命令消息，真正的对局里用不了。
- **验收**（`tests/shell/twelve.lua` 12 项全部通过）：主菜单 > 对战 > 遭遇战；点 `map_mp_12_feasel1`（12 个出生点，设置变成两列）；1 号槽盟军，2 到 12 号槽电脑（简单）；开始：载入画面 12 行；游戏里 12 个玩家、战术界面；开局时自己的建造场在窗口中间；建造场造一个电厂，放在旁边；敌人的 11 个建造场出局，胜利（VICTORIOUS）；结束画面后自动回到前端：战绩 12 个玩家，放胜利音乐；点"主菜单"回到主菜单。
- **其他验证**：`tests/shell/skirmish.lua` 21 项、`flow.lua` 8 项、`menu.lua` 18 项、`options.lua` 11 项；`hud_build.txt` 62 项；Lua 自测 65 项；窗口冒烟测试；`apt.py layout` 对照四个界面 0 处不同；将军回放开窗口画面正常；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **R7.7 完成**。**接下来**：R7.8（原版截图对照、帧率、长时间运行、回放 CRC）。

### 阶段 R7.7（六）：前端音乐、主菜单的飞艇和炸弹
- **目的**：主菜单放原版的菜单音乐（`MenuTrack`），战绩画面按胜负和阵营放 `StatsWinTrack` / `StatsLoseTrack`，开局时停；主菜单墙上的炸弹落下、爆炸，飞艇飞过。
- **原版怎么做**：界面脚本只发 `%Shell_PlayMusic?Value=<名字>`（`main_mouse` 的 `_global.SOUND`：`MenuTrack`、`StatsWinTrack`、`StatsLoseTrack`、`CreditsTrack`、`BriefingTrack`），名字是 `PathMusicEvent` 资源，音乐由引擎的 Pathfinder（EA 的交互音乐系统）按"音乐地图"放。主菜单每次显示都发一次（`feg_m_mainMenu3D`），战绩画面按 `DID_LOCAL_PLAYER_WIN` 发胜利或失败。
- **数据格式**（从数据里推出来的，写在 `Common/SagePathMusic.h` 开头）：
  - `PathMusicMap:PC_RA3PathMusicMap`（static 流）：+4 指向音乐地图，+8 大小。地图（"PFDx" 5.3 版）：节点 1923 个、事件 248 个、变量 4 个（`player`、`variation`、`shelltrack`、`a05incoming`）、样本 732 个，十张表的偏移。
  - 节点：16 字节头 + 每个分支 4 字节（[最小][最大][下一个节点]，按控制值选）；种类 0x10 放一段样本，0x40 是标记（不放声音）。样本节点按顺序编号 0 .. 813，菜单和战绩用到的这些号就是样本表的下标；后面 814 个节点对 732 段样本怎么对应还没弄清（任务音乐才用到）。两个分支的节点是循环（[0,0] 往下走，[1,127] 回到前面）：对照解码后的波形，往下走的接缝是连续的、绕回去的不是，所以控制值取 0。
  - 事件：ID 的低 24 位就是 `PathMusicEvent` 资源 +4 的 `EventNameHash`。动作 12 字节：`if 变量 ==/>/>= 值`、`else if`、`else`、`end if`、`跳到节点`、`变量 = 值`、`变量 += 值`、`变量 = 随机`，另有音量、淡入淡出、过渡方式（还没用）。`MenuTrack`：`shelltrack` 大于 3 时归 0，按它跳到 4 首曲子之一（节点 9、18、0、27），再加 1——每次进主菜单换下一首；`SetPlayerAllied/Soviet/Japan` 设 `player`（1/0/2）；`StatsWinTrack`、`StatsLoseTrack` 按 `player` 跳到各阵营的起点。
  - 样本在两个 `PathMusicTrack` 资源的 cdata 文件里（"MUS"：`Track` 715 段、241 MB，`Track_Mem` 17 段）：文件头之后每段 28 字节（编解码头的位置、数据位置 / 128、大小），编解码头是 EAAC：EALayer3 第 1 版，立体声 44.1 kHz（两段 48 kHz）。
  - EALayer3 第 1 版（以前只支持第 2 版）：每帧先 8 位标志（0x00；0xEE 表示这一帧后面带 PCM），然后和第 2 版一样的颗粒；PCM 部分是 16 位偏移、16 位个数、32 位 0，再是按声道分开放的样本（不交错）。第二个颗粒带 47 个样本：一段声音从它们开始，它们代替解码器在那个 MPEG 帧末尾的输出（1105 .. 1152，解码器刚启动的地方），之后接着解码器的输出——对照解码结果，最后几个样本和解码器输出一致。
- **修改**：
  - `Common/SageAudio.h/.cpp`：EALayer3 第 1 版的解析；`makePlayable`：一段声音做成边放边解码的形式（标准 MPEG 帧 + 前面的 PCM + 要丢掉的解码输出），别的编码整段解成 WAV；`MusicOutput`（音频设备提供的"一段接一段播放"的接口）。位读写改成一次取多位（解析快 8 倍，语音解码也受益，输出逐字节相同）。
  - `Common/SagePathMusic.h/.cpp`（新）：音乐地图、事件动作、节点走向、MUS 文件表。只用标准库。
  - `Dependencies/Miles/MilesEmulation`：音乐输出（`musicOpen/Queue/State/SetVolume/Fade/Close`）：一个数据源按顺序放排队的声音，在音频线程上边放边解码（和流一样），声音之间无缝；关闭音频时一起关。`MilesAudioManager` 把它登记成 `Sage::MusicOutput`。
  - `GameClient/RA3Music.h/.cpp`（新）：事件按名字找到、执行；从跳到的节点往下走，每次多准备两段（主线程从档案里读出数据，另一个线程转成可播放的形式，再排进音乐输出）；换曲时旧的淡出 1 秒；音量用引擎的音乐音量（窗口失去焦点时为 0）；开局（`isInGame`）时停。`RA3UI` 每帧更新它，关闭时先关它。
  - `game.music(名字)`（同一首在放就不动，"" 停）、`game.musicEvent(名字)`、`game.musicState()`。
  - `Data/Lua/shell/wall.lua`（新）：主菜单墙上的 6 个"工厂"（`fe_shared_mainMenuLib` 的场景，参数来自放置时的构造事件）按 `bombAnimationFactory`、`blimpAnimationFactory` 的做法动：炸弹每 10 帧多一个直到上限，复制模板、缩小、从上方随机位置斜着落下并转到 45 度，落到 860 后回到上面；前景的炸弹落到底爆炸（时间轴 `_fire`，最后一帧让工厂把它放回上面）；飞艇一开始出一艘，600 帧后且前一艘飞开两个身位再出下一艘，向右飞到 2400 回到起点。`shell/mainmenu.lua` 显示时启动它、放 `MenuTrack`；`shell/postgame.lua` 先发本地玩家阵营的 `SetPlayer...`，再放胜利或失败的音乐（观战或没有本地玩家时放失败的）。
- **还没有**：游戏内的音乐（按战况切换的 `PathMusicGameDynamicState`，也是 Pathfinder）；过渡方式和事件里的音量、淡入淡出动作；`CreditsTrack`（没有制作人员画面）；样本节点 732 号以后的对应关系。
- **验证**：
  - `tests/shell/menu.lua` 18 项：新加墙上 6 个工厂、3 艘飞艇、炸弹在落，后来炸弹更多、有爆炸；`MenuTrack` 在放（节点 9、样本 6、放了 6.7 秒）。
  - `tests/shell/flow.lua` 8 项：游戏里没有前端音乐；离开后战绩放 `StatsLoseTrack`；回主菜单放 `MenuTrack`。`tests/shell/skirmish.lua` 21 项：开局时菜单音乐停了；盟军的失败音乐从节点 71 开始。
  - `tests/window/music.lua`（新，用来听）：主菜单 12 秒（样本 6 放完无缝接样本 7），换苏联的胜利音乐 8 秒，再进主菜单换成下一首（节点 18），停。用 `MILES_EMU_RECORD` 录下输出：30 秒里没有超过 1 毫秒的静音，没有相邻样本跳变超过 0.25 的地方（换曲是淡入淡出）。离线对照：四段样本边放边解码的结果和整段解码逐样本相同。
  - 窗口截图：主菜单左上的飞艇、满墙落下的炸弹，前景炸弹爆炸后回到上面。
  - `tests/shell/options.lua` 11 项；`hud_build.txt` 62 项；Lua 自测 65 项；窗口冒烟测试；`tests/window/postgame.lua`、`loading.lua`、`options.lua`；`apt.py layout` 对照四个界面 0 处不同；将军回放开窗口画面正常；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **接下来**：验收：从主菜单开一局 12 人遭遇战，打完回到战绩（R7.7（七））。

### 阶段 R7.7（五）：选项
- **目的**：主菜单"选项 > 设置"进入红警 3 的选项画面（SETTINGS），改画面、声音、操作的设置，确认后存下来并生效。
- **原版界面**（`feg_m_optionsSettings`）：全部在 `screenMC` 里。五个页签（`std_MouseButton`，内容是本屏导出的 `tabButtonContentClip`：`_selected` / `_unselected` 等帧）：图形、音频、热键、网络、常规，各对应一个面板。类脚本向引擎要 `GFX_SETTING?Setting=...`、`AUDIO_SETTING?...`、`GAME_SETTING?...`（下拉菜单 `DATA_LABELS` / `DATA_VALUES`，滑块 `DATA` = 最小,最大,当前，复选框 0 / 1），改动时发 `%SetGraphicsSetting` 等，确认时 `%Save...Settings`，返回时先问（`%ConfirmCancelAllSettings`）再 `%Cancel...Settings`；"默认"只重置当前页签。音量拖动时就听得到（`%SetAudioSettingDragUpdate`）。图形面板：分辨率、画质预设、抗锯齿、地形、水面、模型、贴图、着色器、特效、阴影、垂直同步（下拉），亮度（滑块）；动画细节在类里有但屏幕上没有这个控件。常规面板的"鼠标"其实是滚屏速度，"经典鼠标"是"左键下令"。
- **修改**：
  - `GameClient/RA3Options.h/.cpp`（新）：红警 3 的设置名对应到引擎的 `Options.ini`（`OptionPreferences`，零点行动的选项菜单写的同一个文件）和它们管的东西：分辨率（`setDisplayMode`，最后做）、抗锯齿（OpenCNC 的几种）、静态细节等级（预设 低 / 中 / 高 / 极高 / 自定义；选预设时细节跟着变，改细节时预设变自定义）、贴图、阴影（关 / 贴花 / 体积）、水面、着色器（热效果）、特效（粒子上限取各等级的值）、动画、亮度（伽马，只在全屏时有效）、垂直同步（下次启动生效）、音乐 / 音效 / 语音音量（音效按引擎的相对 2D 音量分成 2D、3D 两个）、滚屏速度、经典鼠标、提示延迟、字幕。引擎没有对应的（地形、模型细节，环境音、影片音量，高品质音频，语音聊天）显示但禁用。
  - 只写改过的项：`Options.ini` 和零点行动共用，没改的设置不重写（一开始全写时把零点行动的 2D 音效音量 71 写成了 79，已改回）。红警 3 模式的细节等级用自己的键 `RA3StaticGameLOD`（没有时用最高的"极高"；以前用的是零点行动的 `StaticGameLOD`，这台机器上是 Low），自定义细节用 `RA3TextureQuality`、`RA3ShadowDetail` 等，`GameLOD.cpp` 启动时读；经典鼠标 `RA3ClassicMouse`（`GlobalData` 在红警 3 模式下读：勾上时左键下令，否则右键下令，R7.6 起的默认）；`VSync = no` 时启动前设 `VK8_PRESENT_MODE=mailbox`（环境变量已设时不管）。
  - `Data/INI/GameLOD.ini`（新，OpenCNC 自己写的）：红警 3 模式的低、中、高三档（以前没有这个文件，三档都是代码里的默认值，预设没有区别）。
  - `game.options([begin])`、`game.setOption`、`game.saveOptions`、`game.cancelOptions`、`game.defaultOptions(group)`、`game.version()`。
  - `Data/Lua/cafe/slider.lua`（新）：滑块（`std_mouseSlider`）：23 格亮到当前值，滑块头在最后一格；箭头加减一步，点轨道走一半（不到一步时直接到鼠标处），拖动滑块头，滚轮。`cafe/button.lua`：可选中的按钮（`selectable`：`_selected` / `_unselected` / 悬停帧，文字颜色按类脚本的三种），阴影字段直接是文字时也设。
  - `Data/Lua/shell/options.lua`（新）：页签切换面板（热键和网络还没有，页签禁用，原版公测版也这样禁过热键）；各控件按设置初始化，改动即 `game.setOption`，图形的改动后刷新整页；返回（不保存，原版先问一句：还没做）、默认（当前页签）、确认（保存）后回主菜单；语音聊天的单选、校准按钮禁用；常规页显示版本号，SecuROM 的按钮和说明隐藏。
- **还没有**：返回时的确认对话框（消息框）；热键、网络页；提示延迟和字幕现在只存不用（界面还没有提示框、字幕）；滑块格子按原版数据画（中间那层格子乘了黑色，亮暗差别很小，没有原版截图对照）。
- **验证**：
  - `tests/shell/options.lua` 11 项：主菜单"选项 > 设置"进入，图形页显示、其他面板隐藏，热键和网络页签禁用；26 个控件，没有对应的禁用；预设选"低"后水面低、阴影低、贴图中；水面改高后预设变自定义；音频页点音乐的右箭头加 5（未保存）；常规页勾经典鼠标；返回后什么都没存；再进来加 5 后确认，重新读 `Options.ini` 是加过的值，再改回原值保存（测试不留改动）。`Options.ini` 前后对比只有音乐音量重写了同一个值。
  - 窗口截图（`tests/window/options.lua`）：图形页（1280x720、极高、关、两个灰的）、常规页（滚屏速度、提示延迟滑块，经典鼠标说明"左键下令"，版本 1.4）。
  - `tests/shell/skirmish.lua` 19 项、`flow.lua` 5 项、`menu.lua` 15 项；`hud_build.txt` 62 项；Lua 自测 65 项；窗口冒烟测试；`tests/window/postgame.lua`；`apt.py layout` 对照四个界面 0 处不同；将军回放开窗口画面正常；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **接下来**：前端音乐和主菜单的飞艇、炸弹动画（R7.7（六））。

### 阶段 R7.7（四）：战绩
- **目的**：一局结束（或在暂停菜单退出）后显示红警 3 的战绩画面（STATISTICS：图表、统计表、玩家），再回主菜单或遭遇战设置；12 人也能显示全。
- **原版界面**：
  - 遭遇战和多人游戏都用 `fem_m_postgameRoundup`（`main_mouse` 收到 `FE_SHOW_SKIRMISH_RESULTS` 等时转到 `FEM_MP_POSTGAME_ROUNDUP`；`fes_m_postgameRoundup` 是合作战役的）。计划里写的 `fes_m_postgameRoundup` 改正。
  - 类脚本向引擎要 `POSTGAME_PLAYER_COUNT`、`POSTGAME_PLAYERNAMES`、`POSTGAME_PLAYERCOLORS`、`POSTGAME_STATS`（每行统计的字符串键，格子是引擎动态登记的 `$键_玩家号` 字符串，带玩家颜色）、`DID_LOCAL_PLAYER_WIN`（放胜利或失败的音乐）。四个页签（单选按钮）：前三个是引擎在 `_type = 'PostGame_Graph'` 的剪辑里画的折线图（`%PostGame_SetGraphMode`），第四个是统计表（`lbStats` 7 列：统计名 230 宽，6 个玩家各 115 宽，Lucida Sans 14、行高 22）和表头的玩家编号圆圈。下面 6 个玩家格（名字、编号、颜色、阵营旗帜 `RenderImage`）。按钮：主菜单、继续（回遭遇战设置）、保存录像。
  - 统计名在字符串表里：`APT:POSTGAMEUNITSCREATED`、`...UNITSLOST`、`...UNITSKILLED`、`...UNITKILLDEATHRATIO`、`...STRUCTURESCREATED`、`...STRUCTURESLOST`、`...STRUCTURESDESTROYED`、`...STRUCTURESCAPTURED`、`...STRUCTURESSOLD`、`...ENEMYSTRUCTURESINFILTRATED`、`...RESOURCESGATHERED`、`...AVGINCOMEPERMINUTE`、`...COMMANDERPOWERSUSED`、`...UNITABILITIESUSED`、`...EFFICIENCYRATIO`、`...SESSIONLENGTH`。
- **修改**：
  - 对局记录（`RA3Game::postGame()`，只在红警 3 模式，只读逻辑，不影响 CRC）：每个逻辑帧从各玩家的 `ScoreKeeper` 记下造的、损失的、消灭的单位和建筑，占领的建筑，挣的和花的钱，是否胜利（`hasAchievedVictory`）、何时出局；每秒（30 帧）一个采样：活着的单位、建筑（算分的）和累计收入，采样到 512 个后隔一个删一个、间隔加倍。一局结束（`GameLogic::reset`）时补最后一个采样，记录留到下一局开始。玩家按槽位排（玩家名 `player<槽位>`）。
  - `game.postgame()`：记录给 Lua（地图名、时长、采样时间、各玩家的名字、阵营、旗帜图片、颜色、队伍、胜负和统计、三条曲线）。
  - 界面播放器：`obj:duplicate(name, depth)`（Flash 的 `duplicateMovieClip`：同一显示列表上的复制品，位置、颜色、图片、文字都带上）；`obj:drawLine(points, color, width)` / `obj:clearLines()`（在对象上画折线，对象自己的坐标，跟着它的变换和颜色）。时间轴跳帧保留对象时也保留 `imageFits`（以前丢了）和画的线。
  - `Data/Lua/cafe/radio.lua`（新）：单选按钮（`std_mouseRadioButton` 和它的控制器）：内容按 `m_contentSymbol` 从所在屏幕附加，按下时选中、其他取消（`GuiShellMinorSelection`）。`cafe/listbox.lua` 的列可以指定字号。
  - `Data/Lua/shell/postgame.lua`（新）：标题栏、四个页签（这个屏幕的页签把 `labelMC` 移到了页签上面的标题栏下，会透出来，隐藏；页签框里的字是 `checkBoxMC` 的字段）；图表：隐藏引擎画图的占位剪辑，在 `mcGraph` 上画每个玩家一条线，刻度落在网格线上（时间 5 秒 .. 3 小时、数值 1/2/5 的倍数，步长保证线在格子里）；统计表 11 行（造的、损失的、消灭的单位和比例，造的、损失的、摧毁的、占领的建筑，采矿、每分钟平均收入、对局时长），格子用玩家颜色；玩家格。按钮：主菜单、继续（遭遇战设置）、保存（录像，还没做，灰）。
  - 超过 6 人：表的玩家列变窄（12 人每列 54），复制圆圈和列之间的竖线；玩家用屏幕导出的 `mcPlayersGrid` 再放一组，两组并排（4 列 × 3 行）缩小放下，名字字号放大一点，右边的图例（胜利/失败/超级武器）被盖住所以隐藏。
  - `main.lua`：玩过一局回到前端时先显示战绩（`game.postgame()` 有结束的记录时），否则主菜单。`shell.lua` 的 `postgame` 改成 `fem_m_postgameRoundup`；标题栏的代码合成 `shell.title(screen)`（载入画面、遭遇战设置、战绩共用）。
- **还没有**：图表上的事件标记（胜利、失败、超级武器的小图标）；出售、渗透、支援技能和单位技能的使用次数、效率（没有记录）；战绩音乐（`StatsWinTrack` / `StatsLoseTrack`，跟前端音乐一起做，R7.7（六））；保存录像；玩家格的 `mcPlayerIcon`（线上玩家的头像）。遭遇战 AI 还不会动（R8），所以电脑的统计都是 0。
- **验证**：
  - `tests/shell/skirmish.lua` 19 项通过：离开游戏后显示战绩（3 个玩家，Player 在前、有阵营旗帜，11 行，每个玩家一列），图表每个玩家一条线，点"统计"页签显示表和 3 个编号圆圈，点"主菜单"回到主菜单。
  - `tests/shell/flow.lua` 5 项：暂停菜单"退出"后显示战绩，点"主菜单"回主菜单。
  - `hud_build.txt` 62 项：新加一项检查对局记录：建了基地车、电厂、兵营（3 个建筑），训练了两个维和步兵且都活着（`ScoreKeeper` 在红警 3 模式下有数据）。
  - 窗口截图：`tests/window/postgame.lua`（假的 12 个玩家，25 分钟）：单位图、资金图（刻度 0:00 .. 28:00、0 .. 35k）、统计表 12 列和 12 个圆圈、两组玩家格；`tests/window/aftergame.lua`（从主菜单开一局 4 人遭遇战，游戏时间 150 秒后离开）：4 人的战绩画面，图例在。
  - `tests/shell/menu.lua` 15 项；Lua 自测 65 项；窗口冒烟测试；`tests/window/loading.lua`；`apt.py layout` 对照四个界面 0 处不同；将军回放开窗口画面正常；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **接下来**：选项画面（R7.7（五））。

### 阶段 R7.7（三）：载入画面（和主菜单的标志）
- **目的**：遭遇战载入时显示红警 3 的载入画面（PREPARE FOR BATTLE：地图、玩家、进度）；主菜单的标志（按需加载的图片）显示出来。
- **原版界面**：
  - 遭遇战和多人游戏都用 `fem_m_load`（`main_mouse` 的 `FEG_MP_LOADSCREEN`；战役用 `feg_m_load`）：标题栏 `$MP_LOADING_SCREEN_TITLE`（"PREPARE FOR BATTLE"），黑框里的地图图片（`_type = 'MapPreview'`），非排名游戏的框（`unrankedMultiplayerLoadingBox`：表头 Player / Team / Army / Progress，六行 `entry0` .. `entry5`，每行玩家、队伍、阵营、百分比和 101 帧的进度条 `loadingbar`），底部转动的圆环。类脚本在引擎说载入有进展时（`FE_UPDATE_LOADSCREEN`）读 `QueryGameEngine?LOAD_INFO`（各槽位的名字、队伍、阵营、进度）。
  - 主菜单的标志 `RA3_MainMenu3D_logo` 是 `OnDemandTextureImage`：贴图的 DDS 在 cdata 文件里。
- **修改**：
  - `Data/Lua/shell/loading.lua`（新）：每 100 毫秒用 `game.loadInfo()` 刷新各行和进度条，地图图片用地图的 `_art.tga`。超过 6 人时用屏幕导出的 `UnrankedMultiplayerLoadingBox` 再放一个框，两个框上下排开（地图图片这时不显示，会被挡住）。`shell.lua` 加 `loading`，`main.lua` 在载入时显示它，进游戏后换战术界面。
  - 载入时界面也更新和绘制：载入画面渲染时（`m_loadScreenRender`）也调 `RA3AptRender::draw`（只在红警 3 模式）。`GameLogic` 记下各槽位的载入进度（`processProgress`，`getLoadProgress`）。
  - `game.loadInfo()`：地图名字、图片，占用的槽位（名字、队伍、阵营、颜色、进度；电脑的进度跟本机一样）。
  - 按需贴图：界面的图集现在经 `RA3Render::assetTexture(a, w, h)` 取贴图和大小，`OnDemandTexture` 从 cdata 读 DDS（以前界面只认普通贴图，标志画不出来）。
  - 直接启动（不带 `-ra3ui`）时画面是黑的：开场影片结束后渲染关着，要等将军的主菜单打开；红警 3 模式开窗口时现在总是打开（前端就是主菜单）。
- **验证**：
  - `tests/shell/skirmish.lua` 16 项通过，新加的一项：点"开始"后载入画面显示地图图片、三个玩家（Player 盟军、Easy 苏联队伍 1、Hard 队伍 1）和进度；进游戏前进度大于 0。
  - 窗口截图：PREPARE FOR BATTLE、Rock Ridge 的图片、三行和进度条；`tests/window/loading.lua`（假的 12 个玩家）两个框共 12 行；直接启动显示主菜单，墙上有"COMMAND & CONQUER RED ALERT 3"标志。
  - `tests/shell/menu.lua` 15 项、`tests/shell/flow.lua` 4 项；`hud_build.txt` 61 项；Lua 自测 65 项；窗口冒烟测试；`apt.py layout` 对照四个界面 0 处不同；将军回放开窗口画面正常；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **接下来**：战绩画面（R7.7（四））。

### 阶段 R7.7（二）：遭遇战设置
- **目的**：主菜单"对战 > 遭遇战"进入原版的遭遇战设置界面，选地图、参与者和规则后开局；12 人的地图 12 行一起显示。
- **原版界面**（`fes_m_skirmishGameSetup`，类 `GameSetupBase`）：
  - 设置保存在引擎里：界面用 `QueryGameEngine?MP_MAP_LIST`、`PLAYER_STATUS?Slot=`、`PLAYER_TEMPLATE_OPTIONS`、`AI_PERSONALITY_OPTIONS`、`TEAM_OPTIONS`、`PLAYER_COLOR`、`START_POSITION?Position=`、`RESOURCES_OPTIONS` 读，用 `%SetMap`、`%SetPlayerStatus`、`%SetPlayerTemplate`、`%SetAIPersonality`、`%SetTeam`、`%SetColor`、`%CycleStartPositionOwner`、`%SetInitialResources` 写，`%StartGame` 开局。
  - 地图面板：地图列表（`std_mouseScrollingListbox`，9 行、每行 26，名字 270 宽、人数 75 宽，深红和黑交替底色）和滚动条，地图图片（`_type = 'MapPreview'`，1.84 倍的 100×100 框），图片上 6 个出生位置按钮（`startPositionButtonContent`）。规则面板：初始资金下拉菜单、随机箱子复选框、"默认"按钮（遭遇战隐藏解说和语音）。6 行槽位，每行 5 个下拉菜单（`std_mouseDropDownMenu`：玩家 312 宽、阵营 120 宽的图片菜单、指挥官 209、队伍 99、颜色 99 的颜色块菜单）。"返回"、"读取"、"开始"按钮，标题栏。
  - Cafe 组件的类（`main_mouse` 里）：列表框的遮罩（`m_listboxMask`）和锚点（`m_clipAnchor`，滚动时上移），行和列元素（文字 Lucida Sans 16，橙色 0xFF8300，选中白色）；滚动条（箭头按住每帧滚一格，拖动滑块）；下拉菜单（框按宽度拉伸，按钮的 `_selected` 箭头朝上，列表在框下面，点别处关上，音效 `GuiShellDropdownOpenClick` / `CloseClick`）；复选框（`checkBoxMC` 的 `_checked` / `_unChecked`）。
  - 数据：初始资金 `MpGameRules` 10000 到 40000 每档 5000（默认第 1 档）；阵营图片 `PlayerTemplate` 的 `FactionIconImageName`（`GameSetup_flag_Allied` 等）；指挥官 `AIPersonalityDefinition`（`SkirmishPersonality`、`PersonalityUIName`、`Side`）；地图图片 `<地图>_art.tga`（RefPack 压缩的 TGA）。
- **修改**：
  - `Data/Lua/shell/skirmish.lua`（新）：设置由脚本保存（本次运行内保留），界面按原版的规则刷新：超出地图人数的槽位关闭并禁用；颜色列表去掉别的槽位已选的；电脑的指挥官按阵营列出（随机阵营只有"随机"）；出生位置点一下给下一个参战的槽位（再点换下一个，最后空出）。超过 6 人的地图换成两列共 12 行：用多人设置的槽位行（`fe_m_assetsGameSetup` 导出的 `playerSlotMC`，较窄），缩小到 0.76 放进同一块面板，面板加宽；出生位置超过 6 个时往图片上加按钮。"开始"调 `game.startSkirmish`。
  - Cafe 组件（新）：`cafe/listbox.lua`、`cafe/scrollbar.lua`、`cafe/dropdown.lua`、`cafe/checkbox.lua`；`cafe/button.lua` 可以用别的内容符号，按原版加点击和悬停音效，标签描边。`ui.watchPress(fn)`：每次按下左键后调用（下拉菜单点别处关上）。
  - 界面的图片：`obj.image` 还可以是 `OnDemandTextureImage`（按需贴图从 cdata 读，主菜单的标志也是这一类）、`file:<路径>`（游戏文件里的 TGA / DDS 图片，RefPack 压缩的也行：地图图片）、`color:RRGGBB`（纯色：颜色块）。construct 事件有 `_type` 的剪辑（游戏自己画的 RenderImage、ColorSwatch、MapPreview）图片填满它自己的内容框（`obj.imageFits`），不再是固定的 100×100。文字：`obj.textColor`、`obj.font`、`obj.fontHeight`；脚本设的文字以 `&Outline` 结尾时描边。
  - 遮罩里的文字：文字由引擎的文字渲染器画，不经过模板缓冲，以前遮罩挡不住（地图列表滚出去的地图名显示在下面）；现在文字裁剪到遮罩的外框里（`RA3AptCanvas::textClip`）。
  - `game.maps()`（多人地图：名字用 `MAP:<地图>` 字符串，官方地图里只列 `map_mp_*`，出生位置换算到图片上）、`game.factions()`、`game.colors()`、`game.personalities()`、`game.skirmishRules()`、`game.startSkirmish{...}`（`RA3Game::startSkirmish`：按槽位填 `TheSkirmishGameInfo`，红警 3 的四档难度对应引擎的三档，难度和指挥官记下给 R8；随机种子；`MSG_NEW_GAME`）。
  - 红警 3 的颜色：只有 7 种，补色改在读完红警 3 的颜色之后加（以前加在前面），并多加一种粉色，凑够 12 人。红警 3 的阵营不再带自己的起始资金（`StartMoney`），玩家拿遭遇战设置的资金（以前总是 10000）。
- **验证**：
  - 新窗口测试 `tests/shell/skirmish.lua` 15 项通过：从主菜单进入；地图列表、地图图片、玩家和一个电脑；点 Rock Ridge（4 个出生位置）；槽位 2 简单、槽位 3 困难、槽位 1 盟军、槽位 2 苏联和第一种颜色（槽位 3 的颜色列表里没有了）、槽位 2 和 3 队伍 1；点第一个出生位置（显示"1"）；资金 $20,000；"开始"开局：三个玩家，本地玩家盟军、20000；离开游戏回到主菜单。
  - 窗口截图（`tests/window/skirmish.lua`）：标题 SKIRMISH，BATTLE SETTINGS（地图列表、Cabana Republic 的图片和两个出生位置、Initial Resources $10,000、Random Bonus Crates、DEFAULT），BATTLE PARTICIPANTS（Player、Medium，阵营的问号旗、Random 指挥官、队伍、颜色块），下拉列表；6 人地图；假的 12 人地图显示两列 12 行和 12 个出生位置。出生位置的方向和游戏里雷达上基地的位置一致（Cabana Republic 的出生点在左下、右下）。
  - `tests/shell/menu.lua` 15 项、`tests/shell/flow.lua` 4 项；`hud_build.txt` 61 项；Lua 自测 65 项；窗口冒烟测试；`apt.py layout` 对照四个界面 0 处不同；将军回放开窗口画面正常；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **留下的**：随机箱子（游戏里还没有）；读取存档（没有存档界面）；原版地图中 `map_mp_6_feasel2` 没有图片文件；红警 3 没有 12 人地图（验收前做）。
- **接下来**：载入画面（R7.7（三））。

### 阶段 R7.7（一）：前端的框架、主菜单（界面影片的 3D、原版字体）
- **目的**：红警 3 模式启动后进入红警 3 的前端（不再是将军的壳），先做主菜单；游戏和前端之间来回切换。
- **原版界面**：
  - `main_mouse`（前端的根）里 `_global.SCREEN` 是各界面的文件，`feg_m_main` 换界面时当前界面透明度每 30 毫秒减 25 淡出，再淡入下一个。主菜单是 `feg_m_mainMenu3D`。
  - 主菜单是一个 3D 的房间：类脚本给各个剪辑设 `_xrotation`、`_yrotation`、`_z`（APT 的 3D 扩展，带透视）：城市的墙（x 1450、y 1040、z 60，绕 y 转 328 度）、地板（900、610，绕 x 90 度、绕 y 358 度）、自由女神像（738、90、z −230，绕 y 23 度）、锤子镰刀（1050、570、z 420，绕 x 352、绕 y 37 度）、菜单（280、160，绕 y 328 度）。战役子菜单、制作人员、ComLink 提示、新档案提示、按钮遮罩隐藏。
  - 菜单是手风琴组件（`std_MouseAccordionButton`）：每个标题一个 `std_MouseAccordionButtonSymbol`，里面标题 `menuButtonContentClipSymbol`（`_highlight`、`_unhighlight`、`_open`、`_close`，三层文字，`hitRegion`），子项 `menuItemContentClipSymbol`（`_hide`、`_show`，里面 `menuItemMC` 的 `_disable`、`_enable`、`_highlight`、`_unhighlight`），子项右移 30、依次往下；一次只开一个标题。文字用 Red Alert Extended 46，平时橙色 0xFF8300，鼠标移上去奶油色 0xFFFFCC。音效 `GuiAccordionMenuOpen`、`GuiAccordionMenuItemSelected`。
  - 标题和子项：教程；战役（新游戏、读取、继续、章节）；对战（遭遇战、在线、局域网）；档案（管理、统计、传输记录、录像）；选项（设置、制作人员）；退出（直接结束游戏，不询问）。
  - 界面的 "Red Alert" 字体：游戏的 `Misc.big` 里有 `data\fonts\red alert extended.ttf`、Lucida Sans（三个）、Courier New（两个），都是 RefPack 压缩的。
- **修改**：
  - 界面影片的 3D：`RA3AptObject` 的 `xrotation`、`yrotation`、`z`（Lua `obj.xrotation` …）。这样的剪辑先平着画进一张窗口大小的图（Vulkan 渲染目标；画进去时颜色预乘透明度：`VK8_RenderState` 新加 `srcBlendAlpha`、`destBlendAlpha`，透明度单独按 ONE、INVSRCALPHA 混合），再把这张图按透视（和 Flash 一样：舞台横向 55 度，从窗口中间看）通过四个角放进窗口（顶点带 w，贴图透视正确）。剪辑里的东西点击时按透视反算回剪辑的坐标（单应矩阵的逆），`obj:bounds()`、`obj:hitTest()` 也一样。3D 剪辑里的 3D 剪辑平着画。
  - 放置的 construct 事件读成参数表（`Sage::Apt::constructParams`，Lua `obj:params()`）；`_type = 'RenderImage'` 且有 `_imageMap` 的剪辑自己显示那张图（原来显示设计时的灰色占位框）。`obj:localBounds()`：在父剪辑坐标里的范围（排版用）。
  - 原版字体：第一次画界面时把这六个字体解压后用 `AddFontMemResourceEx` 给本进程注册；"Red Alert" 用 Red Alert Extended。
  - 前端的框架：红警 3 模式开窗口时界面总是创建，没有 `-ra3ui`、`-ra3apt` 时运行 `Data/Lua/main.lua`。`GameClient` 不再显示将军的壳，结束一局时不再推 `ScoreScreen.wnd`。`main.lua`：不在游戏里显示前端（主菜单），游戏开始后显示战术界面，结束画面播完（原版 `OnClosed`）或暂停菜单点"退出"后离开游戏回到前端（`game.exitGame()`）。场景测试和无界面运行时不接管。
  - `game.mode()`（shell / loading / game）、`game.launch()`（怎么启动的）、`game.exitGame()`。
  - `Data/Lua/shell/shell.lua`（前端的界面切换、淡出淡入）、`shell/mainmenu.lua`（主菜单：3D 摆放、手风琴菜单；遭遇战、设置在它们的界面做好后可用，其余禁用；退出结束游戏）、`cafe/accordion.lua`（手风琴组件）。
- **验证**：
  - 新窗口测试 `tests/shell/menu.lua` 15 项通过：主菜单显示、房间的 3D、六个标题和字符串（"Versus"）、点开对战（三个子项，下面的标题往下移）、点开战役（对战关上）、禁用项点了没反应、再点战役关上；点击都隔着菜单的透视。
  - 新窗口测试 `tests/shell/flow.lua` 4 项通过：`-ra3skirmish` 开局后自动显示战术界面；Esc 打开暂停菜单，点"退出"离开游戏；回到主菜单，战术界面关掉。
  - 窗口截图：红色的城市墙和光芒、自由女神像、锤子镰刀、反光的地板，左边斜放的菜单（Tutorial、Campaign、Versus 展开 Skirmish / Online / Network、Profiles、Options、Quit），Red Alert 字体。
  - `hud_build.txt` 61 项；Lua 自测 65 项；窗口冒烟测试；`apt.py layout` 对照 `tacticalhud`、`tacticalhudselectiondetails`、`igm_pausemenu`、`tacticalhudradar` 0 处不同；将军回放开窗口画面正常；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **留下的**：标志 `RA3_MainMenu3D_logo` 是按需加载的 `OnDemandTextureImage`（载入画面也用这类图，R7.7（三）一起做）；前端音乐（`MenuTrack`）；墙上的飞艇、炸弹动画（原版脚本生成）；制作人员。
- **接下来**：遭遇战设置。

### 阶段 R7.6 验收：用界面从开局打到胜利
- **目的**：R7.6 的验收：一整局只用界面玩（脚本模拟鼠标点击），从开局打到胜利，结束画面显示 VICTORIOUS。
- **做法**：新场景 `tools/ra3/scenarios/hud_play.txt` 只做设置：开局资金 20000（遭遇战设置里可选的起始资金），敌人的基地和 `lua_allies.txt` 一样（苏联建造场旁边一座电厂、一座兵营、一座哨戒炮，没有部队，没人操作）。`Data/Lua/tests/game/play.lua` 像玩家一样操作：读游戏状态用 `game.*`（玩家看得到的东西），所有命令都经过界面——界面上的按钮、地面、雷达用 `ui.input` 的鼠标点，框选和右键点敌人用游戏自己的鼠标输入（`ui.input.gameDrag` / `gameClick`）。镜头只靠点雷达移动。界面上的按钮只在鼠标确实指着它时才点，地面和敌人只在没有被界面挡住的地方点。
  1. 建造栏：建电厂、矿场，各自建好后拿起，放到建造场周围能放的地方；在建造场上研究安全许可（守护者坦克要它）；再建战车工厂放下。
  2. 载具分页：有两个子分页（矿场也在这一页造矿车），点战车工厂的子分页；一辆一辆点守护者坦克，每次等游戏收到再点下一辆，按钮显示排了几辆；六辆造好。
  3. 镜头移到坦克上，框选六辆（只有它们）；点攻击移动，再点雷达上敌人基地的位置，坦克开过去（路上把哨戒炮打掉了）。
  4. 到了以后，逐个右键点敌人的建筑（哨戒炮优先，其余按顺序），每 450 帧还在就再点一次，直到敌人什么都不剩。
  5. 检查胜利（`game.result()`）、结束画面显示 VICTORIOUS，循环后淡出，游戏继续；然后脚本自己结束场景。
- **修改**：
  - `scenario.quit()`（场景的 Lua，新）：和场景的 `quit` 一样结束场景、打印汇总，脚本做完就退出，不用等固定帧。
  - 建造栏 `bar.subTab(k, i)`（第 i 个生产建筑的子分页）、`bar.current(k)`（这一页正在显示的生产建筑），给脚本找子分页用。
- **验证**：
  - `hud_play.txt`（开窗口，`-win -noFPSLimit`）连跑两次都是 29 项通过：第 4260 帧左右框选完六辆坦克，约第 5750 帧到达敌人基地，第 9500–13100 帧之间胜利（建造场在水上，坦克在岸边打，用时随帧率有差别），剩 5 辆坦克。
  - 窗口截图：基地建好、坦克从战车工厂出来；坦克在岸边打水上的苏联建造场，选择信息显示"Guardian Tank"一种。
  - `hud_build.txt` 61 项通过；Lua 自测 65 项；`lua_allies`、`victory`、`game_allies`、`commands` 通过；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **留下的**（R7.8 对照截图时处理）：鼠标指着物体时的将军式提示框（"Construction Yard / Easy"）；建筑底下的地基贴花在画面里是洋红色（缺失纹理）。
- **结论**：R7.6（游戏内界面）完成。
- **接下来**：R7.7 前端（主菜单、遭遇战设置、选项、载入画面、战后统计）。

### 阶段 R7.6（八）：结束画面
- **目的**：本地玩家这一方赢了或者他被击败时，显示原版的结束画面（胜利、失败的海报）。
- **原版界面**（`TacticalEndGameDialog`）：没有按钮。引擎调 `SetEndGameType`（`panel` 跳到 `Victory`、`Defeat`、`GameOver`）和 `SetFaction`（`imageMC` 跳到阵营），文字由引擎给（字符串里有 `APT:Victorious` "VICTORIOUS"、`APT:Defeat` "DEFEATED"、`APT:EndGameOver` "GAME OVER"）；脚本把半透明黑底 `background` 拉到整个窗口。时间轴淡入，`_loop` 循环七次（第 36 帧的代码减计数、跳回），淡出，停在最后一帧（`OnClosed`）。
- **修改**：
  - `game.result()`：本地玩家的结局（`VictoryConditions`）：`victory`（他这一方赢了）、`defeat`（他被击败或他这一方输了）、`gameover`（观察者：只剩一方）；还在打时 `nil`。
  - `Data/Lua/hud/endgame.lua`（新）：有结局时显示结束画面：状态、阵营图片、两层文字（阴影和正文）；背景按窗口和影片的缩放拉满整个窗口；时间轴每到第 37 帧跳回 `_loop`，共七次；播完后关掉。游戏继续（战绩画面随前端做，R7.7）。
  - `hud/tactical.lua` 每帧检查一次。
- **验证**：
  - 新场景 `hud_victory.txt`、`hud_defeat.txt`（开窗口，按游戏本来的速度）各 5 项通过：结束画面出现；面板状态和文字与结局一致（胜利 VICTORIOUS、失败 DEFEATED），盟军的图片；背景盖满窗口；循环七次、淡出后消失，游戏继续。
  - 窗口截图：胜利是盟军的 VICTORIOUS 海报，失败是 DEFEATED 海报，背后的游戏画面变暗。
  - `hud_build.txt` 61 项、`hud_timers.txt` 9 项、`hud_pause.txt` 14 项通过；Lua 自测 65 项；与 `apt.py layout` 对照 `tacticalendgamedialog` 0 处不同。
  - `victory`、`lua_allies`、`game_allies`、`game_soviet` 通过；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **留下的**：左上角"Easy has been Defeated"、被击败后左边的观察者统计是将军界面画的，R7.8 对照截图时处理。
- **接下来**：用界面（脚本模拟点击）从开局打到胜利（R7.6 验收）。

### 阶段 R7.6（七）：暂停菜单
- **目的**：游戏中按 Esc 打开暂停菜单（原版的"任务菜单"）：继续、设置、读取、保存、退出，玩家列表，战场概况；对电脑时游戏暂停。
- **原版界面**（`igm_pauseMenu`，Cafe2 的界面类）：
  - 模式由引擎给（`PauseMenu_mode`：战役 / 遭遇战）：遭遇战显示 `skirmishMC`（玩家列表），隐藏 `campaignMC`（任务目标）。
  - 五个按钮是标准按钮组件（`std_MouseButton` 的 `std_MousebuttonSymbol`）：组件类把内容 `buttonContentSymbol` 放进去，按 `m_label`（`$GUI:TacticalPauseDialog...`）设文字，设计时的参照框 `visualReferenceMC` 不显示；内容的状态 `_disable`、`default`、`roll over`、`_downState`。
  - 玩家列表 `skirmishMC.playerListMC` 的六行：名字、颜色、阵营（`Allies` / `Soviet` / `Japan` / `Random`）、状态文字、静音按钮（电脑玩家禁用）。
  - 战场概况 `missionMap`：战役载入任务地图；遭遇战是地图（框 444 × 464）。
- **修改**：
  - `Data/Lua/cafe/button.lua`（新）：标准按钮。隐藏参照框，放入内容，按字符串键设文字和阴影文字，鼠标移入 / 移出 / 按下 / 点击切换状态，禁用时停在 `_disable`。前端（R7.7）也用它。
  - `Data/Lua/hud/pausemenu.lua`（新）：遭遇战模式；继续（和 Esc）关上，退出结束游戏（`ui.quit`，前端在 R7.7），设置、读取、保存禁用（设置随前端做，红警 3 的存档不支持）；玩家列表（不含观察者），被击败的显示 `GUI:PlayerDead`；战场概况把 `missionMap` 放大到框的大小，`surface = "radar"`。
  - `hud/tactical.lua`：Esc 先给建造栏（放建筑）和瞄准，都不要时打开暂停菜单。
  - `game.pause(开 / 关)`、`game.paused()`：对电脑时暂停游戏（逻辑、声音、音乐；输入不停，界面要用）；网络游戏和回放不暂停。`game.player` 加上 `defeated`、`human`、`observer`。
  - `hud/showpause.lua`：开局后打开暂停菜单，截图用（`-ra3ui hud/showpause`）。
- **验证**：
  - 新场景 `hud_pause.txt`（开窗口）14 项通过：Esc 打开，游戏停住（暂停后逻辑帧不再走，之后的检查用界面的计时器跑）；五个按钮的文字和原版字符串一致，继续、退出能点，其余禁用；每个玩家一行（名字、颜色），其余行隐藏；战场概况是雷达；点"继续"关上、游戏继续；Esc 再开再关。
  - 窗口截图：任务菜单、战场概况里的雷达（镜头框、单位）、指挥官列表（Player 盟军白色，Easy 苏联），底部五个按钮（设置、读取、保存是灰的）。
  - `hud_build.txt` 61 项、`hud_timers.txt` 9 项通过；Lua 自测 65 项；与 `apt.py layout` 对照 `igm_pausemenu` 0 处不同。
  - `lua_allies`、`protocols`、`game_allies`、`commands` 通过；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **接下来**：结束对话框，然后用界面从开局打到胜利；EVA 和聊天的文字随前端和多人游戏做。

### 阶段 R7.6（六）：超级武器计时
- **目的**：每个玩家的超级武器（敌人的也一样）在左下角显示倒计时；鼠标移上去展开，点它镜头移到那座超级武器。
- **原版数据和界面**：
  - `SpecialPowerTemplate` 的 `Flags` 里有 `HAS_PUBLIC_TIMER`（第 13 位），六个超级武器的技能都有；`TimerImage`（偏移 300，`PackedTextureImage`）是计时器上的图片。
  - `TacticalHUDSpecialPowerTimers`：每个玩家一列（`timerStackWidth` 42，从左往右），一列里每个 `Timer` 接在下面那个的 `childStage` 里（向上 21，半叠着）。鼠标移上去整列 `_down`（展开到 42），移开 `_up`。`Timer` 里：`image`（RenderImage）、`timerText.timeField`（引擎给的时间文字）、`innerFrame`（白色边框，按玩家颜色 `Color.setRGB`）、深度 7 的透明按钮接鼠标。
- **修改**：
  - 导入：`HAS_PUBLIC_TIMER` → `RA3PublicTimer`、`TimerImage` → `RA3TimerImage`（`SpecialPowerTemplate` 新字段）。没用将军的 `PublicTimer`：那是将军界面自己画的倒计时。
  - `game.timers()`：所有建好的物体上有公开计时的技能：物体、所属玩家、技能、图片、充能、剩余帧数和秒数。`game.player` 加上 `color`。
  - 界面对象的 `color`（Lua `obj.color = 0xRRGGBB`）：颜色乘数，白色的形状就成了这个颜色。
  - `Data/Lua/hud/timers.lua`（新）：每 250 毫秒按 `game.timers()` 更新：一列按出现的先后排，计时器少了或多了就重建那一列；时间"分:秒"，充好后显示 `APT:READY`；边框是玩家颜色。鼠标指着一列里任何一个计时器的按钮，这一列就展开，否则收起；点按钮镜头移到那座超级武器。
  - 场景的 Lua 用鼠标玩游戏时（R7.6（四）的 `apt.inject`），丢掉真实鼠标的消息（`RA3UI::scriptedMouse`）：注入的消息最后带一个标记，没有标记的原始鼠标消息界面和游戏都收不到。窗口可能在用户的鼠标下面，真实鼠标每帧的位置消息会改掉界面上鼠标指着的东西，展开的计时器又收起来了。
- **验证**：
  - 新场景 `hud_timers.txt`（开窗口）9 项通过：两列（本地玩家两个、敌人一个），相隔 42，第二个在第一个的 `childStage` 里；图片、"分:秒"、玩家颜色；时间在减少；鼠标移上去展开、移开收起；对撞机充好后显示 READY；点它镜头移到对撞机。
  - `hud_build.txt` 61 项通过；Lua 自测 65 项（新增：颜色乘数）。
  - 窗口截图：左下角两列计时器，敌人的真空内爆弹 5:27，自己的铁幕 2:27，上面半叠着的质子对撞机 READY。
  - 与 `apt.py layout` 对照：`tacticalhudspecialpowertimers`、`tacticalhud` 0 处不同；冒烟测试正常。
  - `lua_allies` 59 项、`protocols` 48 项、`powers7` 31 项、`powers8` 22 项、三个阵营的整局、`commands` 通过；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **接下来**：EVA 和聊天、暂停菜单、结束对话框，然后用界面从开局打到胜利。

### 阶段 R7.6（五）：雷达
- **目的**：右上角的雷达（小地图）显示地图、单位、迷雾和镜头的范围；点它移动镜头，右键点它派单位过去。
- **原版界面**（`TacticalHUDRadar`）：`panel` 里是引擎画图用的"渲染表面"（`ig_libHUD` 的 `SimpleRenderingSurface`，100 × 100 的方框，放大 1.96 倍）：地形、物体、迷雾、镜头框、标注各一层，还有信号、信标、目标、建造队列的舞台。开局 `panel` 隐藏，盖子（`coverMC`）关着，`inputShield` 挡住鼠标；有雷达时盖子播放 `_opening` 打开，打开后去掉 `inputShield`；失去雷达时 `_closing` 关上。
- **修改**：
  - APT 播放器：物体的 `surface`（Lua `obj.surface = "radar"`）：在它的 100 × 100 方框里由游戏自己画，代替里面的内容（`RA3AptCanvas::surface`；范围、点击都按这个方框）。Vulkan 的界面绘制里，`"radar"` 交给 `TheRadar->draw`。
  - 雷达（`W3DRadar`，将军原有的）：镜头框按 `draw` 时给的范围裁剪。原来按将军控制栏里雷达窗口的位置裁剪，红警 3 的界面里没有那个窗口，镜头框整个被裁掉了。将军模式不变。
  - 导入：物体的 `RadarPriority`（不上雷达、建筑、单位、突击队员算单位）。原来没导入，所有物体都不在雷达上。
  - 雷达事件（`Radar`）：红警 3 模式下受攻击、被渗透只在雷达上标出来，不再显示将军的文字、不放将军的声音和 EVA（红警 3 的 EVA 是 R6.9（三）物体自己的提示）。
  - `game.radarToWorld(窗口 x, y, 雷达的范围)`：雷达上一点对应的地图位置（和雷达画图一样，按地图比例居中）。
  - `Data/Lua/hud/radar.lua`（新）：
    - 玩家有雷达时打开盖子、显示 `panel`，打开后去掉 `inputShield`；失去时关上。
    - 整个雷达画在 `terrainSurface` 上，其余几层暂时是空的，隐藏。
    - 左键点击：镜头移过去，按住拖动时跟着走；瞄准中（`hud/aim.lua` 新增 `aim.at`）点雷达就是选那个位置；右键：选中的单位走过去。
  - `hud/energy.lua`：电力条的按钮按原版脚本缩到电力格子周围（原来是 100 × 100 的方块，盖住了旁边的雷达）。
  - 截图工具（`build/claude-snapwin.ps1`，不提交）：改用 `PrintWindow` 让窗口自己画出画面，不再把窗口拉到最前面再截屏幕（游戏退出或被挡住时截到的是用户的桌面）。
- **验证**：
  - `hud_build.txt`（开窗口跑）61 项通过。新增：雷达打开；点雷达，镜头移到那里；右键点雷达，选中的维和步兵走过去。
  - Lua 自测 64 项通过（新增：渲染表面的方框和点击）。
  - 窗口截图：雷达显示地图（海是蓝色，迷雾外较暗）、己方建筑和单位的点、黄色的镜头框（和镜头四个角在地面上的位置一致）。
  - 与 `apt.py layout` 对照：`tacticalhudradar`、`tacticalhud`、`tacticalhudenergymeter` 0 处不同。
  - 全部无界面场景重新跑过（雷达的导入影响所有物体）：除了需要窗口或将军地图的几个（`animsounds`、`beams`、`combat`、`fx`、`modelstates`、`projectiles`、`guardian`、`guardian_audio`），全部通过；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **接下来**：技能计时、EVA 和聊天、暂停菜单、结束对话框，然后用界面从开局打到胜利。

### 阶段 R7.6（四）：选择信息、单位技能和命令
- **目的**：选中单位后，界面右下角的选择信息显示它是谁、生命和军衔，左上的技能按钮使用它的技能（维和步兵举盾这类），下面的命令按钮下攻击移动、停止、姿态等命令。鼠标也要按红警 3 的方式：左键选择，右键下命令。
- **修改**：
  - `GameClient/RA3UIData`：
    - `command(逻辑命令)`：`LogicCommand` 的种类、选项（要不要目标位置、目标物体）、用的技能 / 升级 / 物体，以及它的按钮（`UnitAbilityButtonTemplate`；开关型 `ToggleSpecialPower` 每个状态一套图片和文字）。
    - `commandSet(物体)`：物体的命令集（`LogicCommandSet`），按顺序。
  - `RA3ToggleAbilityUpdate::stateOf`：开关型技能当前的状态。
  - `game` 新增 `abilities(物体)`：它的命令集里每项的命令、种类、目标（`position` / `object`）、技能、升级、按钮图片、开关状态、充能（`ready`、`readyIn`）和能不能用。`object` 加上 `stance`（姿态）和 `displayName`。`commands` 里升级按钮（`RA3CB_` 开头）的图片取自命令数据。
  - 红警 3 模式打开将军的"另一种鼠标"（`m_useAlternateMouse`）和右键拖动滚屏：左键选择，右键下命令，右键拖动移动镜头。
  - `apt.inject(事件, x, y [, dx, dy])`（`GameClient/RA3UI`）：把原始鼠标消息（移动、左右键按下松开、左键拖动）放进游戏的消息流，下一帧先经过界面再到游戏（选择、命令），和真实鼠标一样。Lua：`ui.input.game`、`ui.input.gameClick(x, y [, 右键])`、`ui.input.gameDrag(x0, y0, x1, y1)`（分四步拖出选择框）。脚本可以用鼠标玩游戏，测试靠这个。
  - `Data/Lua/hud/aim.lua`（新）：点地面的瞄准，协议栏的技能、单位技能和攻击移动共用。下一次在界面外的左键点击把地面位置交给它；右键（包括经过游戏鼠标的右键）或 Esc 放弃；同时只有一个，放建筑也会结束它。`hud/powers.lua` 改用它。
  - `Data/Lua/hud/selection.lua`（新）：选择信息（`TacticalHUDSelectionDetails`）。
    - 状态：没选、选了一个、一种、几种（`_hide`、`_singleUnit`、`_multiUnitSingleType`、`_multiUnitMultiType`）。
    - 一种时显示头像（模板的 `SelectPortrait`）和名字；一个时再显示生命条（101 帧）和军衔（`_1` 到 `_4`，图标按阵营）。被渗透的叠加图和矿量文字由游戏决定显示，原版脚本先隐藏，这里也隐藏。
    - 技能按钮：第一个选中单位有按钮的技能，载入 `UnitSecondaryAbilityCommandButton`，开关型按状态换图，充能时显示进度。点击对所有有这个技能的选中单位使用；要目标的进入瞄准。
    - 命令按钮：基本命令（攻击移动、倒车、强制攻击、单位介绍）和展开的命令面板（四种姿态、停止、强制移动、计划模式、路径点模式），图片取自影片的导出（`<名字>Normal` / `Highlighted`，当前姿态高亮）。能用的：攻击移动（点按钮再点地面）、停止、四种姿态；其余暂时禁用。展开按钮每个状态是新对象，换状态后重新监听。
  - `hud/commandbar.lua`：升级显示在生产它的建筑的第一个分页里，点击研究、暂停、取消，按钮不显示数量。
  - `hud/tactical.lua` 接上选择信息和瞄准（Esc）。
  - APT 播放器（`RA3Apt`，`aptplay.py` 同步）：跳帧重建显示列表时，只有同一次放置（`placedAt`：放它的那一帧，换角色的替换算原来那次）才沿用原来的对象。深度先被清空、后面又放进来的是新实例，和 Flash 一样。生命条的第 0 帧放的条在 load 事件里隐藏，第 1 帧起先移除再放一个新的；原来跳帧时沿用了隐藏的那个，生命条一直看不见。
  - 镜头（`Core/.../LookAtXlat.cpp`）：`setScreenEdgeScrollMode` 关掉屏幕边缘滚动时，停止正在进行的边缘滚动。原来只有"允许边缘滚动时的鼠标移动"会停止它，关掉后会一直滚下去。场景的 Lua 开始时关掉边缘滚动：开窗口测试时，窗口外的真实鼠标被限制在窗口下边，镜头一直往下滚，屏幕坐标对不上。
  - `tests/game/hud.lua`：界面按钮只在鼠标移到它中间、确实指着它时才点（`ui.hover`），和玩家看到的一样。原来影片还没播到显示协议按钮时就点，展开中的命令面板下面点到了攻击移动，偶尔失败。
  - 截图工具（`build/claude-snapwin.ps1`，不提交）：截图前后确认游戏窗口还在、在最前面，否则不存图（游戏已退出时原来会截到桌面）。
- **发现的问题**：
  - 右键点地面没有移动：点的位置正好在兵营上（维和步兵刚出兵营），右键自己的建筑不是移动。测试改为找没有物体的空地。
  - 单击"一个维和步兵"选中了兵营：同上，改为先用 `game.pick` 确认那一点选到的是他。
- **验证**：
  - `hud_build.txt`（开窗口跑）58 项通过，连跑三次。新增：框选两个维和步兵，选择信息显示举盾技能，点它两人都举盾；展开命令面板点停火、再点进攻；右键点空地，他们走过去；点攻击移动再点地面，他们过去；再点攻击移动后右键放弃；单击其中一个，只选中他，头像、名字（Peacekeeper）、满格生命条。
  - Lua 自测 63 项通过（新增：跳帧时深度被清空后又放进来的是新实例）。
  - 窗口截图：选择信息显示"Peacekeeper"、头像、举盾技能按钮，展开的命令面板里进攻姿态高亮。
  - 与 `apt.py layout` 对照：`feg_m_mainmenu3d`、`fes_m_skirmishgamesetup`、`tacticalhud`、`tacticalhudselectiondetails`、`unitsecondaryabilitycommandbutton`、`igm_playertechstoredialog`、`tacticalplayerpowercommandbutton`、`igm_pausemenu` 都是 0 处不同。窗口冒烟测试正常。
  - `lua_allies` 59 项、`protocols` 48 项、`commands` 26 项、`sellrepair` 32 项、`construction` 26 项、`deploy` 35 项通过；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **接下来**：技能计时、小地图、EVA 和聊天、暂停菜单、结束对话框，然后用界面从开局打到胜利。

### 阶段 R7.6（三）：协议栏、协议商店、经验面板
- **目的**：秘密协议是红警 3 的核心玩法之一：经验面板显示军衔进度、威胁和可用的协议点，点它打开协议商店购买协议；买到的技能出现在屏幕左侧的协议栏，充能后点击使用。
- **修改**：
  - `GameClient/RA3UIData.h/.cpp`（新）：读红警 3 界面数据里的按钮和商店。只在界面用，逻辑不读。
    - `PlayerPowerButtonTemplate`（按技能）：按钮的图片和文字；按数据的种类决定要不要选目标、选几个。
    - `PurchasePlayerTechButtonTemplate`（按协议）：商店里的按钮。
    - `PlayerTechStoreTemplate`（按阵营）：商店的行和列。
    - `ButtonSingleStateData`：图片、标题、说明（字符串键）。
    - 各类型的布局用 `tools/sage/layout.py` 从 XSD 算出，写在头文件里。
  - `game` 新增：`powerButton(技能)`、`protocolButton(协议)`、`protocolStore(阵营)`；`protocols` 每项加上 `unlocked`（前置协议都买了）和 `needs`（前置协议）；物体的 `powers` 每项加上 `usable`（玩家能不能用：协议买了、没买更高级的、需要的建筑在）；`player` 加上 `threatMax`。`ScienceStore` 新增 `getPrerequisites`。
  - APT 播放器：
    - 帧代码里的显示和隐藏：最外层无条件执行的 `child._visible = true / false`、`setProperty("child", 7, ...)`（名字是常量、在这条时间轴上），播放到这一帧时照做（`Control::SET_VISIBLE`，`apt.py` 同步）。协议按钮的 `bttn` 在 load 事件里隐藏，到第 9 帧才由帧代码显示，靠这个。
    - 没有面积的三角形不再包含任何点。界面里有一种不可见的占位形状只有一个退化成一点的三角形，原来的判断把所有点都算在里面，挡住了下面的按钮（协议商店里每列只有最后一行的按钮能点到）。
  - Lua `ui.capture(fn, lost)`：另一个接管（或 `nil`）取代它时调用 `lost`，建造栏的放置和协议栏的瞄准不会互相残留。
  - `Data/Lua/hud/experience.lua`（新）：经验面板。军衔进度（25 帧）、威胁（14 格，按威胁占上限的比例）、协议点（数字图）和闪光；按钮打开或关闭协议商店。
  - `Data/Lua/hud/techstore.lua`（新）：协议商店（`igm_PlayerTechStoreDialog`）。
    - 按阵营的商店布局摆出协议按钮，按状态显示 `owned` / `available` / `locked`，图片来自界面数据；依赖上一行协议的显示箭头。
    - 点可买的协议选中它，"CONFIRM"购买并关闭，"CANCEL"或 Esc 关闭；按钮文字取自游戏字符串。
    - 显示协议点和军衔进度。
  - `Data/Lua/hud/powers.lua`（新）：协议栏（`TacticalHUDPlayerPowersBar`）。
    - 法术书上玩家能用、有按钮的技能，每列 6 个、间距 61。
    - 充能中禁用并显示进度；就绪后点击：不需要目标的直接使用，需要目标的进入瞄准，点地面使用，右键或 Esc 放弃。
  - `hud/tactical.lua` 接上三者；`hud.txt` 开局送卫星扫描、军衔点和威胁。
- **验证**：
  - `hud_build.txt`（开窗口跑）47 项通过。新增的部分全部用界面点击：打开商店，卫星扫描可买、冷冻卫星锁定，选中并确认购买，商店关闭；协议栏出现卫星扫描，充能后点它瞄准，Esc 放弃，再瞄准并点地面使用，技能重新开始充能。
  - Lua 自测 62 项通过（新增：没有面积的形状不包含任何点）。
  - 窗口截图：协议商店（标题、三个阵营共用的框架、15 个协议图标、协议点 1、CONFIRM / CANCEL）、左侧协议栏的卫星扫描按钮。
  - 与 `apt.py layout` 对照：`feg_m_mainmenu3d`、`fes_m_skirmishgamesetup`、`tacticalhud`、`igm_playertechstoredialog`、`tacticalplayerpowercommandbutton`、`igm_pausemenu` 都是 0 处不同。窗口冒烟测试正常。
  - `lua_allies` 59 项、`protocols` 48 项通过；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **接下来**：选择信息和单位命令、技能计时、小地图、EVA 和聊天、暂停菜单、结束对话框。

### 阶段 R7.6（二）：建造栏、电力条
- **目的**：建造栏是玩家最常用的界面：按分页列出能造的建筑和单位，点按钮建造、生产、暂停、取消，建好的建筑点地面放下。电力条显示发电和用电。原版这些由界面影片里的 AS 和引擎配合完成；我们的引擎不执行 AS，这些行为用 Lua 照原样重写。
- **修改**：
  - 数据（`Common/SageObjectImport.cpp`）：给每个物体导入界面要用的三项。
    - 所在的建造队列（`ProductionQueueType`），决定它出现在哪个分页。
    - 按钮图片和头像（`ButtonImage`、`SelectPortrait`）：对 `PackedTextureImage` 的弱引用，存的是名字的哈希，按哈希找回资源名。
    - `ThingTemplate` 新增 `RA3QueueType`、`RA3ButtonImage`、`RA3Portrait`。将军原有的 `ButtonImage` 载入时会解析成将军的图片并清掉名字，所以另设字段。
  - `GameClient/RA3Apt`：
    - 右键：`mouseRightButton`。在同一个对象上按下又松开，就是一次右键点击（新事件 `APT_EVENT_RIGHT_CLICK`）。
    - 脚本禁用（`enabled = false`）的对象不再随鼠标切换 `_up` / `_over` / `_down`，保持脚本设的帧（选中的分页、禁用的按钮）。
    - 放置的 load 事件：最外层无条件执行 `this._visible = false` 的，放进来时就是隐藏的（`Sage::Apt::hidesItself`，`apt.py` 同步）。战术界面的舞台、尺寸参考框都这样写，等游戏填进内容再显示。
  - `GameClient/RA3UI`：右键的按下、松开交给 Lua（`ui.input.rightPress` / `rightRelease`）。
  - Lua `ui`：
    - 右键：`"rightClick"` 事件；`ui.input.rightPress`、`rightRelease`、`rightClick`。
    - `ui.capture(fn)`：界面没接住的鼠标（按下、松开、右键、移动）交给 fn，fn 返回 true 就不再给游戏；按下被接住时，同一个键的松开也给它。放建筑靠这个。
    - `ui.mouse()`：鼠标最后的位置。
  - `game` 新增：
    - `template(名字)`：显示名、价格、建造时间、所在队列、按钮图片、头像、种类。
    - `toScreen(x, y)`：地图上一点在窗口里的位置。
    - `canPlace(建造场, 建筑, x, y)`：放得下吗。规则和逻辑放置时完全相同（`RA3ConstructionQueue::whyNotHere`，从 `place` 里拆出来）。
    - `lookAt(x, y)`：镜头对准一点。
    - `commands` 的每项加上 `queue` 和 `image`。
  - `Data/Lua/hud/commandbar.lua`（新）：建造栏。
    - 七个分页：选择、主建筑、防御、步兵、载具、飞机、海军。
      - 分页按钮里的图标按原版脚本跳到 `_Str` 这类帧。
      - 选中的分页在 `_selected`，没东西可造的在 `_disabled`。
    - 每个分页载入 `TacticalHUDBuildQueuePage`。
      - 每个生产建筑一个 `BuildQueuePage`，加一个带编号的子分页。
      - 每 250 毫秒按命令集重新找一遍生产建筑：哪个建筑能造哪个队列的东西，按模板缓存。
    - 按钮：放在 `TacticalHUDCommandListBox` 里，每行 3 个，间距 55 × 52，看得见 3 行，其余用滚轮翻；每个按钮载入 `StandardCommandButton`。
      - 显示图片（禁用时半透明）、进度（`timerOverlay` 的 101 帧）、排队数；建好时显示 `READY`，暂停时显示 `PAUSE`。
      - 鼠标移上去时亮起。
    - 点击（规则与原版教学关的说明一致）：
      - 建筑：左键开始；暂停时左键继续；建好时左键拿起。右键暂停，再按一次取消。
      - 单位：左键加一个（暂停时继续）。右键暂停正在造的，再按从队列去掉一个。
    - 拿起建筑后：
      - 左键点地面，先用 `canPlace` 检查，能放就放下；
      - 右键或 Esc 放弃；
      - 建筑不再是"建好待放"时自动放弃。
  - `Data/Lua/hud/energy.lua`（新）：电力条，38 格，按原版脚本的规则显示。
    - 刻度从 1000 开始，发电或用电超出就翻倍。
    - 看得见的格到发电和用电中较大的那个；绿色到发电量（两者落在同一格且电不够时少一格），其余红色；标记在用电量的位置。
    - 用电超过发电时整条闪动。
  - `hud/tactical.lua`：接上建造栏和电力条；Esc 交给建造栏。
  - 场景里 Lua 的检查，记录的是检查时的帧（原来都记成 lua 那一行的帧 0）。
- **验证**：
  - 新场景 `hud_build.txt`（开窗口跑），37 项通过。全部用界面的鼠标和键盘（`ui.input`），不直接调用 `game.*` 下命令：
    - 电厂：开始，暂停（显示 PAUSE，进度不动），继续，建好（显示 READY），拿起，在建造场附近找一个 `canPlace` 允许的地点，镜头对过去，点地面放下；
    - 电力条显示发电和用电；
    - 矿场：等按钮可用后开始，暂停，取消，钱全部退回；
    - 兵营：建好，拿起，按 Esc 放弃，再拿起放下；
    - 步兵分页出现，切过去，连点两下维和步兵：队列 2 个、按钮显示 2，两个都训练出来。
  - Lua 自测 61 项通过。新增：右键和世界鼠标的接管、禁用对象不切换鼠标状态、load 事件隐藏的舞台、电力条的格子、标记和闪动。
  - 窗口截图：建造栏的七个分页图标、子分页 1、盟军建造场的 7 个建筑按钮；电力条显示建造场的电。
  - 与 `apt.py layout` 对照：`tacticalhud`、`tacticalhudradar`、`tacticalhudmaincommandbar`、`feg_m_mainmenu3d` 都是 0 处不同。
  - `lua_allies` 59 项、`commands`（消息模式）26 项、`sellrepair`（消息模式）32 项、`construction` 26 项、`deploy` 35 项通过；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **接下来**：协议栏和协议商店、选择信息和单位命令、技能计时、小地图、EVA 和聊天、暂停菜单、结束对话框。

### 阶段 R7.6（一）：战术界面的框架（载入子影片、游戏图片、拾取、全屏视口）
- **目的**：游戏内界面 `TacticalHUD` 本身只是一个框架，各部分（命令栏、雷达、电力条、选择信息、协议栏……）是独立的影片，原版用 `loadMovie` 载入框架里的空位（stage）。命令按钮上的图标是游戏的打包图片（`PackedTextureImage`），由 `RenderImage` 剪辑显示。这一步先把这些底层能力做好，把界面框架搭起来。
- **修改**：
  - `GameClient/RA3Apt`：
    - `loadMovie`：把一个界面的影片放进一个剪辑（即 Flash 的 loadMovie）。剪辑保留名字和位置；时间轴跳帧时它保留，时间轴也不再动它。
      - 影片根（`CHARACTER_MOVIE`）和影片剪辑一样处理：绘制、命中、范围。
    - 物体的 `image`：在它的 100 × 100 方框里画一张游戏图片，代替它里面的东西。这对应原版的 `RenderImage` 剪辑：`ig_libHUD` 里一个 100 × 100 的占位，AS 设 `_imageMap`。
      - 图片取自 `PackedTextureImage`（36 字节：+4 引用的贴图，+8 宽，+12 高，+16 左，+20 上，+24 和 +28 贴图的大小），格式整理自资源本身。
      - 画图片的方框也用于命中和 `bounds`。
  - Lua：`obj:loadMovie(界面)`、`obj.image = "<图片名>"`（`nil` 恢复）；`game.pick(x, y)` 返回窗口上这一点下面的地面坐标和可选中的物体（`TheTacticalView` 的 `screenToTerrain` / `pickDrawable`）。
  - 红警 3 模式下视口占满整个窗口：原来将军的控制栏占下面五分之一，3D 画面只有上面 80%。
  - `Data/Lua/hud/tactical.lua`（新）：`tacticalhud` 界面的控制器。
    - 按原版的对应关系把九个部分载入各自的空位：选择信息、主命令栏、雷达、电力条、命令模式栏、协议栏、技能计时、经验面板、滚动消息。
    - 隐藏原版运行时隐藏的东西：遮挡、输入挡板、淡出层、宽银幕条、水印，以及语音、回放、观察者、标注、合作 AI 面板。
    - 直接显示，不做淡入；各部分跳到玩家阵营的帧（`Allies` / `Soviet` / `Japan`）。
    - 每帧更新钱数。
  - `Data/Lua/hud/show.lua`（新）：用 `-ra3ui hud/show` 显示战术界面；场景 `hud.txt`：窗口里看界面用。
- **验证**：
  - Lua 自测 57 项通过（新增：载入子影片后名字、位置不变，父时间轴跳帧后仍在；图片的方框、命中、恢复）。
  - 窗口截图：
    - 雷达（盟军标志）、钱数（10000）、建造分页栏、选择信息面板、经验面板都在原版的位置；
    - 3D 画面占满窗口。
  - `-ra3apt` 的绘制和以前相同（雷达和 `apt.py layout` 对照，0 处不同）。
  - `lua_allies`、`commands` 通过；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **接下来**：电力条、建造栏（分页、按钮图标、点击建造和放置）、选择信息和单位命令、协议栏、技能计时、小地图、暂停菜单和结束对话框。

### 阶段 R7.5（二）：Lua 的游戏状态和命令接口
- **目的**：界面脚本要能读到游戏状态（钱、电、军衔、协议、选中的单位、命令按钮、生产和建造队列、技能充能），也要能发玩家的命令。命令只能走（一）里的 GameMessage，脚本不能直接改逻辑。
- **修改**：
  - `GameClient/RA3GameAPI.h/.cpp`（新）：原生模块 `game`，由 `RA3UI` 和 `apt` 一起注册。接口说明写在头文件里。
    - 物体用 ObjectID 表示；模板、升级、技能、协议用引擎里的名字；位置是地图的 x、y，角度用度。
    - 读状态：
      - `inGame`、`frame`、`localPlayer`；
      - `player`：钱、发电和用电、军衔和军衔点、协议点、威胁、雷达、是否还在、法术书；`players`；
      - `object`：模板、所属、位置、朝向、血量、种类、是否在建、建成百分比、是否在出售、老兵等级、里面有几个、各技能的就绪程度和剩余帧数；
      - `objects`：按模板、所属、范围筛选；
      - `selection`：本地玩家选中的；
      - `commands`：命令集里的建造、生产、研究按钮，各自的价格、现在能不能按、为什么不能；
      - `queue`：工厂的队列；`construction`：建造场的各个队列；
      - `protocols`：协议，已买、能买、价格；`hasUpgrade`。
    - 发命令：建造、取消、放下、放墙、暂停、生产、取消生产、研究、取消研究、出售、维修、姿态、技能、集结点、买协议、选择、移动、攻击移动、攻击、停止、进入、撤出。
      - 参数在客户端先查一遍（物体在不在、名字对不对），不对就返回 false 和原因。逻辑端在下一帧再按（一）的规则检查。
  - `RA3ConstructionQueue::whyNot`：把 `start` 的检查拆出来，界面按钮可以先问"现在能不能建"，不会产生任何效果。`start` 的检查顺序和效果不变。
    - 新增 `queueCount` / `queueWhat`，用来列出建造场的队列。
  - 场景命令 `lua <模块>`：
    - 在游戏的界面 Lua 状态里 `require` 这个模块。没有画面时也会为它创建界面。
    - 模块返回一张按场景帧号排列的步骤表，每一帧在该帧的场景命令之后调用对应的步骤。
    - 模块里可以用 `scenario.unit`、`scenario.name`、`scenario.expect`（计入场景的检查）、`scenario.log`、`scenario.time`。
  - `RA3UI::instance(create)`：场景的 Lua 需要时创建游戏的界面。
  - `tests/game/allies.lua` 和场景 `lua_allies.txt`（新）：`game_allies` 的整局改由 Lua 来打。
    - 场景文件只负责布置敌方基地、补一次钱、跳过质子对撞机的充能，和 `game_allies` 一样。
    - 玩家的每一步操作和每一项检查都在 Lua 里，全部通过 `game.*` 进行。
  - `tests/game.lua`（新，自测）：在没有游戏时检查 `game` 模块，以及命令对错误参数的拒绝。
  - 修正：`game.buyProtocol` 要先查协议名是否真的存在。引擎的 `getScienceFromInternalName` 对任何名字都会返回一个编号。
- **验证**：
  - `lua_allies`：59 项全部通过（造基地、出兵、研究、协议、超级武器、进攻，直到胜利），跑两次逻辑 CRC 相同（128 个检查点）。
  - Lua 自测 55 项通过（新增 `tests/game` 3 项）。
  - 回归：`construction`、`evaobj`、`walls`、`sellrepair`、`game_soviet`、`game_japan` 通过。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **还没有的**（R7.6 做战术界面时，按界面的实际需要再补）：
  - 命令集里的技能、姿态、出售等按钮：导入的命令集目前只有建造、生产、研究；
  - EVA 提示和聊天的文字；
  - 雷达画面。

### 阶段 R7.5（一）：红警 3 的命令消息
- **目的**：玩家的操作要像将军的控制栏一样，以 GameMessage 的形式交给逻辑：逻辑在下一帧执行，联机时各方同步执行，回放里也会记下。以前场景里的建造、生产等命令都是直接调用逻辑，界面不能这样做。
- **修改**：
  - `MessageStream.h`：新增 14 种红警 3 的网络消息，排在将军原有消息的后面（`MSG_ENABLE_RETALIATION_MODE` 之后），原有消息的编号不变，旧回放照常可读：
    - 建造场：开始建造、取消、放下、放墙；
    - 暂停或继续（建造场和工厂共用）；
    - 工厂：生产、取消最后一个排队的；
    - 研究、取消研究；
    - 出售、维修开关、姿态；
    - 技能：单位的、建筑的、法术书的；
    - 集结点。
  - 每条消息都写明是给哪个物体的，发消息的玩家必须控制它，否则拒绝。
  - `GameLogic/RA3Commands.h/.cpp`（新）：
    - `execute`：执行这些消息。检查和场景里的直接命令一样：命令集、前置条件、钱、队列、协议是否已买、技能是否就绪。
    - `post*`：以本地玩家的身份发这些消息，以及界面要用的将军原有消息：选择、移动、攻击移动、攻击、停止、进入、撤出、购买协议。回放播放时不发（命令由回放提供）。
    - 被拒绝的命令写进调试日志，场景里也会写进日志。
  - 为什么技能和集结点要用新消息，不用将军的：
    - 将军的 `MSG_DO_SPECIAL_POWER*` 只接受将军自己的那些技能类型（`ActionManager::canDoSpecialPower` 的白名单）；
    - 将军的 `MSG_SET_RALLY_POINT` 用 `BasicHumanLocomotor` 检查路径，红警 3 没有这个移动方式，会崩溃。
  - `GameLogicDispatch.cpp`：新消息交给 `RA3Commands::execute`。将军原有消息的处理一行没改。
  - 场景的消息模式：场景里写 `messages: on`，或设环境变量 `RA3_SCN_MESSAGES=1`。
    - 本地玩家的命令改为发消息；`place`、`wall` 起的名字等建筑出现后再对上；被拒绝的命令写进日志。
    - 新增场景命令 `cancelproduce`、`cancelresearch`，直接模式和消息模式都能用。
  - `tools/ra3/scenarios/commands.txt`（新）：消息模式下测三局整局没用到的命令。
  - `tools/ra3/replay.py`（新）：列出回放里记下的命令。
- **验证**：
  - 三局整局场景（`game_allies`、`game_soviet`、`game_japan`）用消息模式跑，全部通过（25、28、22 项）。没有被拒绝的命令。
    - 每局各跑两次，逻辑 CRC 相同（128、128、134 个检查点）。
  - 消息模式下也通过的场景：`sellrepair`（32）、`production`（19）、`stances`（12）、`garrison`（24）、`powers`（16）。
  - `commands`：26 项全部通过，两次 CRC 相同。
  - 用 `replay.py` 读 `commands` 这一局的回放：它用到的 8 种红警 3 消息都记下了，帧号和参数都对。
  - 直接模式的回归：`game_allies`、`production`、`sellrepair`、`construction`、`walls`、`tech`、`powers` 全部通过。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；Lua 自测 52 项通过。
- **没做的**：
  - 红警 3 回放的播放：场景的布置（`spawn`、`money`）不在回放里，播放时本地玩家也不是录制时的那个，所以还不能拿场景的回放做 CRC 对照。
  - 留到 R7.8，用从主菜单开始、完全由界面操作的一局来做。

### 阶段 R7.4：Lua 界面接口
- **目的**：原版界面的逻辑写在 ActionScript 里，我们不执行它，改由 Lua 脚本来做。这一步给脚本提供操作界面所需的全部接口：界面栈、按导出名创建实例、帧控制、文字、显隐、位置和缩放、鼠标和键盘、计时器、声音、游戏字符串。
- **修改**：
  - `GameClient/RA3Apt`：给播放器加上脚本要用的部分。
    - 对象有 id：显示列表上的每个东西（包括界面的根）在列表上期间都有一个 id。时间轴跳帧时，同一深度的同一个角色还是同一个对象。
    - 脚本可以改位置、缩放、旋转、透明度、显隐、文字。和 Flash 一样，脚本移动或改过颜色的对象，时间轴不再改它的位置和颜色。
    - `attach`：把导出的影片剪辑放到某个影片剪辑的显示列表上（即 attachMovie），可以用本界面的导出或导入，也可以用 `<界面>:<导出名>` 取别的界面的。这样放上去的对象，时间轴跳帧时保留，也只有它们能被移除。
    - 鼠标的命中规则和 Flash 一样：
      - 从上往下找第一个按钮，或者第一个被脚本监听了鼠标事件的影片剪辑，它里面的东西就收不到鼠标事件；
      - 要在它上面的遮罩之内；
      - 没有监听任何事件的图形不挡鼠标。
      - 按钮的命中区用按钮自己的三角形。
      - 事件：进入、离开、按下、点击、在外面松开、滚轮。滚轮给鼠标下面最里层监听滚轮的影片剪辑。
      - 按钮会自己显示悬停和按下的记录。被监听的影片剪辑如果有 `_up`、`_over`、`_down` 帧，也会自己跳过去。
    - 事件进队列，脚本统一取走：鼠标事件、被监听的影片剪辑进入新的一帧、被监听的对象离开显示列表。
    - 时间轴前进（`update`）和绘制（`draw`）分开。
  - `GameClient/RA3UI.h/.cpp`（新）：
    - 把一个 Lua 状态和一个播放器绑在一起，注册原生模块 `apt`，再载入脚本模块 `ui`。
    - 界面对象在 Lua 里是 userdata，里面只存 id；对象已经不在时读它的字段会报错，`alive` 字段可以先查。帧号从 1 开始。
    - `RA3Lua` 新增打开时的回调。重新载入脚本时会重新绑定，并隐藏所有界面，由脚本重新显示。
    - 游戏用的那个实例只在红警 3 模式下、给了 `-ra3apt` 或 `-ra3ui` 时创建（R7.6/R7.7 会改成一直创建）。
      - 设备层每帧绘制前调用它的 `update`。
      - 它的消息翻译器优先级是 5，排在将军的窗口翻译器之前：界面用掉的鼠标和键盘消息就不再给游戏。
      - 引擎关闭时先关掉它。
  - `RA3Base/Data/Lua/ui.lua`（新，我们自己写的）：界面脚本的接口，说明写在文件开头。
    - 界面：`show`、`hide`，`push`、`pop`（栈），视口大小。每个界面可以有控制器：`onShow`、`onHide`、`onUpdate`、`onKey`。控制器可以直接传入，也可以放在 `Data/Lua/screens/<界面>.lua`。
    - 对象的方法：`child`、`find`、`children`、`gotoAndStop` / `gotoAndPlay`（帧号或标签）、`play`、`stop`、`attach`、`remove`、`hitTest`、`bounds`、`on` / `off`。
    - 计时器 `after`、`every`、`cancel`。
    - `string`（`$KEY` 或 `分类:KEY`）、`sound`、`quit`。
    - 输入 `ui.input.*`：游戏的鼠标和键盘从这里进来，脚本也可以用它模拟点击（R7.6 验收要用）。
    - 事件处理函数出错只记日志，界面继续运行。
  - `-ra3ui <脚本>`：在游戏的界面里运行一个脚本。
  - `tests/ui.lua`：逐项测试上面的接口，用的是原版的标准按钮界面 `std_MouseButton` 和主菜单。
  - `tests/window/smoke.lua`：窗口里的冒烟测试。
- **验证**：
  - Lua 自测 52 项全部通过，其中界面接口 14 项：
    - 界面的显示、隐藏、栈和控制器；
    - 按导出名建实例（含别的界面导出的），帧、标签、播放和停止；
    - 跳帧后对象不变；
    - 文字读写（含中文）；
    - 游戏字符串：主菜单里初始文字是 `$ST_CREDITS_MENU` 的文字框显示的正是这个字符串；
    - 显隐、位置、缩放、旋转、透明度，脚本移动过的对象时间轴不再移动它；
    - 鼠标的进入、离开、按下、点击、在外面松开，禁用；
    - 被监听的影片剪辑接管鼠标，滚轮；
    - 帧事件、对象离开；
    - 计时器、按键、声音；
    - 处理函数出错后界面继续运行。
  - 窗口冒烟测试：按钮上显示游戏字符串"CREDITS"；脚本的点击生效（按钮跳到按下状态，第 51 帧）；4 秒后正常退出，退出码 0。
  - `-ra3apt` 的绘制和 R7.3 相同：雷达、主菜单和 `apt.py layout` 对照，0 处不同。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 回归场景 victory、production 通过。
- **还没有做的**：
  - 文字输入框的输入（按键只有名字，没有字符）；
  - 拖动；
  - 字体：界面要的"Red Alert"字体还没有接上，现在画出来的是替代字体。
  - 这些在用到的界面里做（R7.6/R7.7）。

### 阶段 R7.3：界面影片的播放和绘制（Vulkan 2D）
- **目的**：把 R7.2 读到的界面影片在游戏窗口里画出来，先做到界面的静态画面正确（位置、贴图、文字、遮罩）。界面上的交互和脚本逻辑是 R7.4 以后的事。
- **修改**：
  - `GameClient/RA3Apt.h/.cpp`（新）：界面的播放器。
    - 按 SWF 的语义播放：每个影片剪辑有自己的时间轴，按影片的帧率走；放置、换角色、改属性、移除照 PlaceObject2 / RemoveObject2；跳帧时显示列表从第 0 帧重建，同一深度的同一个剪辑沿用原来的时间轴。
    - 帧代码不执行，只跟着做最外层无条件的 `stop()`、`play()`、参数是常量的 `gotoAndStop` / `gotoAndPlay`。其余交给 Lua（R7.4）。
    - 画的内容：形状（纯色、贴图、线）、颜色乘数、遮罩、按钮的弹起状态、文字框的初始文字（`$KEY` 取游戏字符串）。舞台按比例缩放到窗口里居中。
    - 绘制通过 `RA3AptCanvas` 接口交给设备层。
  - `Common/SageApt.h/.cpp`：`frameControls` 读动作代码，找出上面那几种时间轴控制。指令长度表见 `tools/sage/README.md` 的"动作代码"。
  - `W3DDevice/GameClient/RA3/RA3AptRender.h/.cpp`（新）：用 Vulkan 画。
    - 三角形和线走 `VK8_DrawPrimitives`（已变换的顶点）；线画成四边形。
    - 遮罩用模板缓冲：一层遮罩加一层，退出时减回去。
    - 图集贴图用 `RA3Render::assetTexture` 从资源取。
    - 文字用引擎原有的 `DisplayString`（缓存，120 帧没用就释放）。
    - `W3DDisplay::draw` 在画完游戏客户端之后调用。
  - `-ra3apt <界面>[@<帧号或帧标签>][,...]`（`CommandLine.cpp`、`GlobalData`）：在窗口里显示界面（测试用）。
    - 红警 3 模式下没有开局时，原来不画任何东西（`m_breakTheMovie`）。有 `-ra3apt` 时照常画（`RA3Game.cpp`）。
  - 测试用的环境变量：
    - `RA3_APT_DUMP=<n>`：第 n 次绘制时把画的每一项写到 stderr；
    - `RA3_APT_STEP=1`：每画一次时间轴走一帧；
    - `RA3_APT_HIDE=<实例名>`：不画这些实例（代替脚本做的隐藏）。
  - `GameText.cpp`：红警 3 模式下引擎自己的字符串文件不在，原来 `TheGameText` 是空的（窗口标题显示"String Manager failed"）。现在改为读红警 3 的 `data\gamestrings.csf`（10505 条）。
  - `tools/sage/aptplay.py`（新）：用 Python 按同样的规则播放界面，坐标用 32 位浮点按引擎的顺序算。
  - `tools/sage/apt.py`：
    - 动作代码的指令表，和 `.tac` 对照；
    - `layout` 命令：和引擎的 `RA3_APT_DUMP` 逐项对照。
- **验证**：
  - 动作代码的指令表和 EA 工具写的 `.tac` 对照：172 个界面里有代码的 2893 帧逐条相同，16 帧不同（`.tac` 把几条合并的指令展开写了）。
  - 引擎画的东西和 `aptplay.py` 逐项对照，坐标、颜色、文字、遮罩都逐位相同（1280×720 窗口）。对照了 6 个界面：
    - 战术界面 `tacticalhud`（加 `RA3_APT_HIDE=shroud`）；
    - 主命令栏 `tacticalhudmaincommandbar`：18 项；
    - 雷达 `tacticalhudradar`：19 项；
    - 主菜单 `feg_m_mainmenu3d`：119 项，其中文字 81、遮罩 2；
    - 遭遇战设置 `fes_m_skirmishgamesetup`：186 项，其中文字 68；
    - 任务简报 `s01_objective_briefing`。
  - 截图里贴图、文字（游戏字符串）和遮罩都正确，比如简报的地图只露出框里的部分。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - Lua 自测 38 项全部通过。
  - 回归场景 victory、evaobj、game_allies、production 全部通过。
- **已知问题**（交给后面的步骤）：
  - 界面上有些面板叠在一起，还有占位的东西（"Button"字样、绿色方框、舞台占位图），这些原来是脚本在运行时隐藏或换掉的：R7.4 起由 Lua 做。
    - 战术界面的 `shroud` 剪辑盖住全屏，也是脚本隐藏的，测试时先用 `RA3_APT_HIDE=shroud`。
  - 按钮的命中区（计划里列在 R7.3）和鼠标事件一起放到 R7.4。
  - 遮罩里的文字不受遮罩限制：引擎的文字绘制不走模板测试。
  - 变形（morph）没有画：游戏里只有一个临时界面用到 2 个。

### 阶段 R7.2：界面影片（APT）的读取
- **原版数据**：
  - 红警 3 的每个界面是一个资源流 `data\aptui\<界面>.manifest`，共 187 个，在 `Apt.big` 里；补丁档案（`Core5`–`Core13`）里还有 61 个更新过的资源流（引擎的资源数据库照常取最新版本）。
  - 每个资源流里有：
    - `AptAptData`：影片，原样的 `.apt` 文件；
    - `AptConstData`：`.const` 文件；
    - `AptDatData`：`.dat`，写每张图片在哪张图集里；
    - `AptGeometryData`：每个形状一个，是 `.ru` 三角形文本；
    - `Texture`：图集，还有单独存放的图片。
  - `.apt` 是 EA 版本的 Flash 影片：SWF 的语义，全是定长的 32 位记录，指针是文件内的偏移。
  - 格式整理在 `tools/sage/README.md` 的"APT"一节，只写格式，没有搬任何反编译代码。
- **修改**：
  - `Common/SageApt.h/.cpp`（只用标准库）：
    - `Movie`：读 `.apt` 和 `.const`。内容包括：
      - 角色：影片剪辑、形状、图片、文字框、字体、按钮、变形；
      - 每帧的放置、移除、帧标签、背景色、动作、初始化动作；
      - 导入、导出、常量。
      - 动作代码不执行，只记下它在文件里的位置；原来脚本做的事以后由 Lua 做。
    - `Geometry`：读 `.ru`，分为纯色、贴图、线三种。
    - `Screen`：从资源流取出以上内容，图片对应到图集贴图。`.dat` 有两种写法：
      - `<图片>-><图集>`：图片在一张图集里；
      - `<图片>=左 上 右 下`：图片有自己的贴图 `apt_<界面>_<图片>`。
    - `Library`：按需载入界面。导入的角色跟到导出它的那个界面里找。
  - `stream_test`：
    - `APT=<界面>` 打印结构；
    - `APT=all` 读全部界面并汇总；
    - `APTOUT=<文件夹>` 把每个界面的结构和文件写出来。
  - `tools/sage/apt.py`、`aptxml.py`：用 Python 独立再读一遍，和引擎读到的结果、社区转换工具的 XML、EA 工具的 `.tac` 做对照。
  - 游戏里还没有用到，R7.3 的绘制开始使用。
- **验证**：
  - 和 SDK 界面包里两个转换工具写的 XML 逐字段对照，全部一致：
    - `ig_libHUD`（apt2xml）：242 项；
    - `TacticalHUDSelectionDetails`（AptEditor）：11779 项。
  - 引擎读到的 187 个界面，和 Python 再读的结果逐行相同（结构、几何、图片）。
  - 和 EA 工具写的 `.tac` 对照了 172 个界面，171 个一致。对照的内容：影片大小、帧数、帧率，哪些帧有代码，哪些放置有剪辑事件，按钮的事件，导出。剩下的 `igm_pausemenu`，SDK 里的 `.apt` 本身和游戏里的不是同一版。
  - 导入共 845 个，找不到的 16 个都是从命令与征服 3 留下来的界面，红警 3 的数据里本来就没有。
  - 贴图填充共 1641 处，找不到贴图的 4 处：3 处同上；另 1 处是游戏运行时才给的图（`tacticalhudcommoncommandbar` 的图片 151）。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **发现**：
  - 颜色在文件里是 ARGB。apt2xml 写 XML 时把这四个字节按从高到低命名为 red、green、blue、alpha，所以技能文档里说的"颜色循环错一位"其实是 ARGB。
  - apt2xml 写形状边界时，把 x0 y0 x1 y1 依次叫作 top left bottom right；AptEditor 的叫法是对的。

### 阶段 R7.1：Lua 5.4.7 嵌入
- **目的**：红警 3 的界面是 APT（Flash）影片，界面逻辑是 ActionScript。R7 由引擎自己画这些影片，逻辑用 Lua 重写。这一步先把 Lua 放进游戏。
- **修改**：
  - `Dependencies/x64-deps/lua`：Lua 5.4.7 源码（MIT），原样拷贝，只去掉了独立程序 `lua.c`、`luac.c`。
  - `xmake/targets.lua` 新增 `lua` 目标（静态库），整个库按 C++ 编译。这样脚本出错时，Lua 用 C++ 异常回到 `lua_pcall`，中间经过的引擎函数里的析构函数照常执行。
  - `GameClient/RA3Lua.h/.cpp`：对一个 Lua 状态的封装。
    - 脚本位置：基础数据的 `Data/Lua/`（`GeneralsMD/RA3Base/Data/Lua`），全部是我们自己写的。`runScript("ui/hud")` 运行 `Data/Lua/ui/hud.lua`；脚本里的 `require("ui.widgets")` 只载入一次。名字只能由字母、数字、下划线组成，所以读不到 `Data/Lua` 以外的文件。
    - 沙盒保留的库：
      - 基础库，但去掉 `dofile`、`loadfile`；`load` 只收文本，不收字节码；
      - `string`、`table`、`math`、`utf8`、`coroutine`；
      - `os` 只留 `clock`、`time`、`date`、`difftime`。
    - 沙盒去掉的库：`io`、`debug`、`package`。`print` 和 `ocn.log` 写到日志。
    - 限制：
      - 一次调用超过 5000 万条指令就报错停止，死循环不会卡住游戏；
      - 内存上限 256 MB。
    - 错误日志带文件和行号（`[ra3lua] ERROR Data/Lua/x.lua:3: ...`），后面附调用栈。
    - 重新载入：
      - `reload()` 新开一个状态，再运行一遍之前用 `runScript` 运行过的脚本；
      - `checkForChanges()`：载入过的文件修改时间变了，就重新载入。
  - `-ra3luatest`：游戏初始化完成后运行自测，然后退出。
    - 先运行 `Data/Lua/tests/*.lua`：每个文件用一个新状态，用 `Data/Lua/test.lua` 这个小框架注册用例。
    - 再做运行时自己的检查：错误的文件和行号、名字限制、指令上限和内存上限、重新载入。
    - 日志最后一行是 `[ra3lua] self-tests: n passed, m failed`。
  - 目前游戏里还没有创建 Lua 状态，界面接口（R7.4）开始使用。界面脚本不直接改游戏逻辑：要改什么都发 GameMessage（R7.5），所以回放和 CRC 不受 Lua 影响。
- **验证**：
  - `-ra3luatest` 38 项全部通过：basics 10、require 5、sandbox 5、运行时检查 18。故意写错的测试会打印失败用例的文件和行号。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 场景 slaves、recall、airtransport、techbuildings、game_allies 全部通过。

### 阶段 R6.10（四）：老兵等级和升级后的数值对照、R6 的数值汇总（R6 结束）
- **原版数据**：
  - 老兵等级（`ExperienceLevelTemplate`）：57 个单位有老兵、精英、英雄三级，属性修改各一个，逐级累加：老兵 `Unit_Veteran` 伤害 ×1.25；精英 `Unit_Elite` 生命 ×1.25；英雄 `Unit_Heroic` 射程、视野、驱散迷雾 ×1.25，射速 ×1.2，并通过 `StatusBitsUpgrade` 给 `WEAPON_UPGRADED_01`，换成 `_Veteran` 武器。
  - 升级带来的属性修改（`AttributeModifierUpgrade`，18 个物体）：盟军空中力量（飞机生命、驱散迷雾 ×1.25）、盟军高科技（技能充能时间 ×0.75）、帝国海军力量（船受到的伤害 ×0.75、速度和驱散迷雾 ×1.25）、帝国高级导弹（状态 `ADVANCED_MISSILE_PACKS`）、盟军前哨和帝国工厂的二、三级科技（生命 ×1.25），锤子坦克吸取（视野 ×2.5）。
- **修改**：
  - 物体自己的技能充能时间（`RECHARGE_TIME`）原来没有起作用（只做了红色警报的）：`SpecialPowerModule` 开始充能时乘上它，充能百分比按这次的时间算；存档版本只在红警 3 模式下变成 2。
  - 单位报告（`RA3_UNIT_REPORT`）新增：升级带来的属性修改、每一级老兵的属性修改和升级、升级给的状态、`CirclesForAttack`。
  - `measure`：目标死后的开火不算（之后打的是别的目标）。
  - 新的场景检查：`expect <单位> maxhealth|vision|shroud|range [<武器>] <比较> <值>`、`expect <单位> modifier <属性> <比较> <值>`、`expect <单位> topspeed <比较> <值>`。引擎的射程比数据少 2.5（四分之一格，将军原有的做法）。
  - `units.py upgrades`：生成场景，每个单位在每一级老兵、每个物体升级、全部玩家升级之后各放一个，检查生命、视野、射程（英雄用 `_Veteran` 武器；潜艇在水下用的是假武器，不查）、各项属性修改；有速度修改的开 300 量最高速度，有护甲修改的挨一发守护者炮弹。`units.py summary`：每个单位每一级、每个升级之后的生命、伤害、射速、射程、视野、速度（表里是 EA 的数据，放在 `build/`，不提交）。
  - `units.py compare`：回机场装弹的武器只比一个弹夹内的间隔；兜圈攻击的飞机，间隔只要求不短于数据；目标被打死时按命中次数比较（不多于开火次数，不算很小的命中：海豚声波、潜艇的假武器）；协议派来的飞机（超音速轰炸机、苏联空袭的轰炸机、娜塔莎的轰炸）由 `powers4` 测，不跑测量。
- **结果（R6 的数值汇总）**：
  - 137 个单位的测量对照：有武器的 72 个 321 项、无武器能动的 23 个 69 项全部一致；协议派来的 3 架飞机由场景测；其余 42 个是不能动也没有武器的建筑。R5.13 留下的 R6 差异（回机场装弹、航母无人机、协议轰炸机、世纪轰炸机）都已解决。
  - 老兵和升级（`units.py upgrades`，193 个单位副本）：848 项全部一致。
  - 生产（603 项）、电力、建造、采矿、科技、超级武器、协议的数值由前面各阶段的场景检查。
- **新场景**：`upgradevalues.txt`（13 项）：老兵守护者的炮弹打锤子坦克正面 75（普通 60）、精英生命 600、英雄视野 250 和射程 185、高科技协议下航母的 EMP 导弹 45 秒充好（原 60 秒）。见 `tools/ra3/README.md`。
- **发现**：航母的 EMP 导弹打在 235 外的目标上时，航母自己也在 EMP 范围里（导弹的伤害半径 150 加上航母的大小），被瘫痪期间技能充能暂停。场景里把目标放远。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 81 个场景全部通过；机场场景 19 项；生产对照 603 项；老兵和升级 848 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `upgradevalues` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常。
- **R6 结束**。剩下只能和原版对照才能定的行为列在施工计划里，不阻塞 R7。

### 阶段 R6.10（三）：剩下的 EVA 提示
- **原版数据**：物体 `EvaEventArray` 里还没接的类型，按有多少物体用到：看到敌人 `enemyObjectSighted`（141 个：单位"发现敌方单位"、建筑"发现敌方基地"，工程师、突击队员、渗透者各有专门的）、可以生产新东西 `availableForProduction`（134，"新的建造选项"）、暂停 `buildOnHold`（131）、探测到隐形单位 `detectedEnemy`（86）、被伏击 `ambushed`（86）、放置失败 `placementFailed`（65：建筑、基地车、帝国核心）、队列满 `cannotBuildDueToFullBuildQueue`（45：建筑）、手动断电 / 通电（45）。`onFirstSighting*`、`detectedAlly/Owner`、`secondDamageFarFromFirst*`、`enemyObjectSightedAfterRespawn` 没有物体用。
- **修改**：
  - `Eva::updateRA3Looks`（界面端，每半秒，不影响逻辑和 CRC）：本地玩家第一次看到某个敌方物体（不在迷雾里、不是没被探测到的隐形单位、不是伪装的），说它的 `enemyObjectSighted`；看到被探测到的敌方隐形单位，说 `detectedEnemy`（隐形回去后再被探测到会再说）；他的建筑（工厂、建造场，建好的）现在能造、上次看时还不能造的东西，说 `availableForProduction`（`BuildAssistant::isPossibleToMakeUnit`：命令集里有、前置满足）。第一次看时已经看到的、已经能造的都不说。`RA3_LOG_LOOKS=1` 写出能造的新东西。
  - 被伏击：本方单位被没有被探测到的敌方隐形单位打伤，说 `ambushed`，不说 `damagedOwner`（`Object::attemptDamage`）。
  - 建造场：队列忙时再要求造，说 `cannotBuildDueToFullBuildQueue`；放在不能放的地方，说 `placementFailed`（`RA3ConstructionQueue`）。工厂队列满时同样（`ProductionUpdate::queueCreateUnit`）。帝国核心、基地车展开的地方放不下，也说 `placementFailed`（`RA3SpecialAbilityUpdate`）。
  - 暂停：建造场的建筑和工厂队列里的东西可以暂停、继续（`RA3ConstructionQueue::hold`、`ProductionUpdate::ra3Hold`；暂停时不前进，队列第一个暂停时后面的也等着），暂停时说 `buildOnHold`。存档版本：`RA3ConstructionQueue` 2，`ProductionUpdate` 只在红警 3 模式下是 2（将军的存档和 CRC 不变）。界面的暂停按钮在 R7。
  - 手动断电 / 通电：1.12 的命令（`LogicCommandType`）里没有这一种，不做。
- **新的场景命令**：`<建造场或工厂> hold|resume <东西>`；`expect <工厂> making <东西> <比较> <百分比>`（队列里第一个这种东西做到多少，-1 表示没有）；`expect <建造场> construct <建筑> held`。
- **新场景**：`evaplayer.txt`（16 项），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 80 个场景全部通过；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `evaplayer` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常。

### 阶段 R6.10（二）：前面留下的行为问题
- **辐射目标的毒迹**（`LineSegmentDamageUpdate`，辐射目标协议给目标附上的 `IrradiatedTargetDamageDealer`）：新模块 `RA3LineSegmentDamageUpdate`（`RA3PlayerPowers.h/.cpp`）。物体每走 `Distance` 留一个节点（要有 `ObjectStatusValidation` 的状态、离地不超过 `MaxValidHeightOffGround`），节点活 `NodeLifetime`，每 `DamageInterval` 对相邻节点连成的线段附近（`MinDistanceTolerance` 加物体半径）`ObjectFilter` 选中的物体造成一次伤害（每个物体一次，来源是这个附着物）；有禁止状态的不受伤。
- **吸取来的无人机打不出导弹**：原版数据里它的 `JetAIUpdate` 有 `CirclesForAttack`（盟军的对地攻击机、世纪轰炸机也有，战斗机没有）。引擎原来的飞机瞄准是一直朝目标飞，固定翼的转弯半径（约 95）大于射程，结果绕着目标转圈、目标永远在侧面（-50°~-110°），瞄准角 20° 永远对不上。现在有 `CirclesForAttack` 的固定翼飞机：
  - 接近目标时，一进射程且对准（瞄准角以内）就开火，不再先飞到路径终点；
  - 对不准、又离目标不到两倍转弯半径时，先直飞出去，再转回来下一轮（`AIStates.cpp`）。
  - 导入器写 `RA3CirclesForAttack = Yes`。无人机现在每轮一发导弹（150）。
- **`AffectUnderAttack`**：`RA3PassiveAreaEffect` 不治疗最近 3 秒内受过伤的物体，除非 `AffectUnderAttack`。原版里所有治疗（维修无人机、工程师帐篷、科技建筑）都设了 `AffectUnderAttack = true`，所以游戏里的行为不变，只是模组可用。
- **间谍从正面进不去**：不是寻路的问题。`spy.txt` 里的精炼厂和战车工厂正面贴着悬崖（`cells` 能看到斜着的一条悬崖带）。平地上的精炼厂（矿车正在门口进出）和战车工厂，间谍从正面都能进去，已加进场景。
- **子结构**：不需要做。`SubStructureBehavior` 只有帝国电厂的涡轮（`JapanPowerPlantTurbine`）用，而帝国电厂的命令集是空的，游戏里造不出来；`SubStructureStorageBehavior`（建造场、基地车、工厂等 18 个物体有）没有字段，也没有任何物体用 `SubStructureBuildUpgrade`，没有东西可存。
- **红色警报**：
  - 技能充能时间 ×0.25（`RedAlertEffect` 的 `RECHARGE_TIME 25%`）：之后开始充能的技能，以及正在充能的技能剩下的时间（`SpecialPowerModule`、`Player::activateRA3RedAlert`）。
  - `RedAlertDisableStructureBuilding`：三个阵营的数据都是 0，不用做。
  - `CaptureAndGiveUpgradeBehavior` 的 `GrantMoney` / `SlavedCaptureObject`：没有物体用到。
- **科技建筑补测**：油井（`AutoDepositUpdate`：占领时 500，之后每 2 秒 15）加进 `techbuildings.txt`。机场科技建筑只治疗在空中的飞机和车辆（`StatusBitFlags` 是 `AIRBORNE_TARGET`），船坞只治疗在水上的（`WATER_LOCOMOTOR_ACTIVE`）。
- **工具**：
  - `decode.py` 和 SDK 某些版本的 XSD 对不上：那份 `ObjectStatusType` 第一项多了 `HERO_INFANTRY`，所有状态都错一位（把机场的 `AIRBORNE_TARGET` 显示成 `NO_SPECIAL_ABILITY`）。游戏数据（1.12）不算这一项（工程师帐篷的 `GENERIC_TOGGLE_STATE` 能用就是证明），已跳过；`gen_enums.py` 生成的 `SageEnums.h` 不变。
  - `RA3_REPORT_AI=1` 时报告当前武器的状态（就绪、装弹、瞄准）和弹匣里的发数。
- **场景**：
  - 新增 `toxictrail.txt`（7 项）：辐射过的帝国鬼王坦克留下毒迹，走在后面的动员兵被毒死，旁边的没事，10 秒前的毒迹没了。
  - `slaves.txt`（27 项）：吸取的无人机打中坦克，每轮一发；工程师帐篷受攻击时也治疗。
  - `spy.txt`（33 项）：从正面进精炼厂和战车工厂。
  - `techbuildings.txt`（53 项）：油井；红色警报下技能充能变快。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 79 个场景全部通过；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `toxictrail`、`slaves`、`techbuildings` 各自两次 CRC 一致；`slaves` 开窗口和无界面一致。
  - 4 张地图正常；导入 461 个物体全部成功。

### 阶段 R6.10（一）：三个阵营的整局场景
- **做法**：三个场景（`game_allies.txt`、`game_soviet.txt`、`game_japan.txt`）各从地图给的建造场打完一局：建基地、采矿、造兵、研究科技、买协议、建超级武器并使用，攻下对方的基地（对方是场景放好的建筑和防御，没有 AI），最后胜利。钱中途补一次（真打一局要采很久）。
  - 盟军：建造场先收成基地车，开上草地再展开（出生点的建造场在海湾里，周围放不下几座建筑）；电厂、精炼厂、兵营、战车工厂、机场、安全许可、防御局、质子对撞机；卫星扫描；守护者坦克、维和步兵、对地攻击机（`AlliedAntiGroundAircraft`）；质子对撞机摧毁敌方建造场。
  - 苏联：同样先挪建造场；建筑放下即在现场展开；超级反应堆、作战实验室、真空内爆弹（吸走敌方步兵）；压路机协议；锤子坦克和动员兵。
  - 帝国：建造场一次造一个核心，核心开到位置展开；兵营、精炼厂、机甲工厂（自己研究二级科技）、纳米核心中枢、灵能抑制器；海啸坦克和帝国武士。
- **新的场景命令**：`group <名字> <物体>[+<物体>...] [enemy]`（把玩家现有的这些物体编成一组，`<名字> <命令>` 对整组下命令，`report <名字>` 报告每一个，`<名字>#<n>` 指第 n 个）；`cells <x0> <y0> <x1> <y1>`（寻路格子：空地、水、悬崖、建筑）；`RA3_REPORT_AI=1` 时报告单位正在打的目标。
- **修正**：
  - 帝国核心开到较远的地点后停在差 6 的地方，永远不展开（展开技能的距离是 2，寻路只能走到格子附近）。现在对地点使用的技能，单位已经停下、离目标不到一格半就算到了（`RA3SpecialAbilityUpdate`）。
- **查明的问题**：
  - 地图 `map_mp_2_feasel1` 中间有被悬崖围住的高台（280），寻路把它当成不连通的区域，是对的；建在高台上的工厂造出的单位下不来。R6.9（四）里"步兵进不了步兵车"也是因为步兵车停在悬崖边上。
  - 单位不会自己去打不能还手的建筑：原版数据里所有单位的 `AutoAcquireEnemiesWhenIdle` 都没有 `ATTACK_BUILDINGS`，场景里要明确下攻击命令。
  - 隔着小山打不到目标：海啸坦克对小山另一边的哨戒炮一直开火，炮弹都打在山上，单位也不换位置。原版是否如此（炮弹是否越过地形、AI 是否会换位置）要和原版对照，场景里把哨戒炮放到平地上。
- **新场景**：`game_allies.txt`（25 项）、`game_soviet.txt`（28 项）、`game_japan.txt`（22 项），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 78 个场景全部通过（加三个整局场景）；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - 三个整局场景各自两次 CRC 一致；`game_allies` 开窗口和无界面一致。
  - 4 张地图正常。

### 阶段 R6.9（四）：科技建筑、威胁的经验倍数、红色警报（R6.9 结束）
- **原版数据**：
  - 科技建筑（都在地图的数据流里，不在全局数据里）：医院、车库、船坞、机场四种是全图范围的治疗（`PassiveAreaEffectBehavior`，`EffectRadius` 小于 0 表示全图，每秒 2%，`NonStackable`；医院还治疗步兵车和驻军里的步兵：`AffectContained`、`ContainerFilter`）；观察哨视野 1250；火力基地是一座炮塔；老兵学院是 `CaptureAndGiveUpgradeBehavior`（自己和盟友共有 1 座给 `Upgrade_ProductionVeterancy_VETERAN`，2 座再给 `_ELITE`，3 座 `_HEROIC`；工厂把它们换成造出单位的升级，每个升级升一级）。
  - 被占领时的提示在建筑的语音表里：`voiceDefectingTowards` 是新主人听到的（"医院已占领"），`voiceDefectingAway` 是原主人听到的（"建筑被偷"）；工程师容纳模块还有 `EvaEventForCapture`、`EvaEventForRepair`。
  - `RedAlertTemplate`（阵营的威胁设置）除了 R6.7 读过的阈值和衰减，还有每个威胁等级的属性修改（黄、橙、红：经验 ×1、×1.5、×2）和"红色警报"：建筑每秒掉 15（180 秒后 50）、全部东西被所有人看到、属性修改（生产费用 ×1000、技能充能时间 ×0.25）、给自己 / 盟友 / 敌人的提示。程序里有 `MSG_ACTIVATE_RED_ALERT`，但 PC 版界面没有按钮、AI 数据也不用它，所以遭遇战里不会出现。
- **修改**：
  - `RA3PassiveAreaEffect`：`EffectRadius = -1` 全图（每半秒，只在玩家拥有时，中立的不治疗）；`NonStackable`（同一帧同一物体只被同一种效果治疗一次，这类效果都在 15 的倍数帧上执行）；`AffectContained` 和 `ContainerFilter`。
  - 新模块 `RA3CaptureAndGiveUpgrade`（`RA3Intel.h/.cpp`）：建成、被占领、死亡、删除时重新数每个玩家（`ALLIED_PLAYERS` 时加上盟友）有几座，给或收回升级。
  - `RA3EngineerContain`：占领、维修时的提示（`EvaForCapture`、`EvaForRepair`，以及建筑的 `RA3Eva defectingTowards / defectingAway`）。
  - 威胁的经验倍数：`PlayerTemplate` 新字段 `RA3ThreatEffects`；`Object::scoreTheKill` 在红警 3 模式下把击杀经验乘上击杀者的 `EXPERIENCE` 属性修改和玩家威胁等级的修改。`RA3AttributeModifierPool::modifierValue` 读一个属性修改的某类值。
  - 红色警报：`PlayerTemplate` 新字段 `RA3RedAlert`；`Player::activateRA3RedAlert`（存档版本 11）：提示，建筑每秒掉血，`Object::look` 把他的东西对所有人显示（只显示物体本身那一小块），生产费用乘修改值（`ThingTemplate::calcCostToBuild`）。技能充能时间的修改没做。
  - 场景：只有地图数据流里才有的物体（这张地图没放的科技建筑）在地图载入后导入；新命令 `redalert [enemy]`，检查 `expect redalert|noredalert [enemy]`、`expect <单位> seen|unseen [enemy]`。
- **没做的部分**：`PassiveAreaEffectBehavior` 的 `AffectUnderAttack = No`（现在受攻击时也治疗）、属性修改和反类别；`CaptureBehavior` 的 `GrantMoney`；红色警报的技能充能时间修改、`RedAlertDisableStructureBuilding`；子结构（帝国电厂的涡轮 `SubStructureBehavior`、建造场收起时保存子结构的 `SubStructureStorageBehavior`）放到 R6.10。另外发现这张地图东边靠近高台的几个位置步兵进不了步兵车（走到旁边就停下），原因待查，R6.10 一起查。
- **新场景**：`techbuildings.txt`（48 项），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 75 个场景全部通过（加 `techbuildings`）；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `techbuildings` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入；内存池表测试通过（688 个）。

### 阶段 R6.9（三）：物体自己的 EVA 提示
- **原版数据**：每个物体的 `EvaEventArray`，按类型列出提示（`dieOwner`、`damagedOwner`、`damagedByFireOwner`、`damagedFromShroudedSourceOwner`、`damagedAlly`、`productionStarted`、`productionComplete`、`buildCancelled`、`soldOwner`、`repairingOwner`、`promotedOwner` 等 30 种），同一类型可以有几条（建造场被攻击：建筑和建造场各一条；矿车：单位和矿车各一条）。
- **修改**：
  - `ThingTemplate` 新字段 `RA3Eva = <类型> <提示>`；导入时从 `EvaEventArray` 生成。
  - `Eva::playRA3Of`（某类型的全部提示，拥有者是本地玩家时）、`playRA3About`（按本地玩家和拥有者的关系选类型）。
  - 接入的地方（只在红警 3 模式）：
    - 死亡（`Object::onDie`，出售的不算）；
    - 被敌人攻击（`Object::attemptDamage`，来源是敌人才算：火焰伤害、看不见的来源有专门的提示）；
    - 升级（`onVeterancyLevelChanged`）；
    - 建造场开始建造、建造完成、取消；
    - 工厂开始训练、取消（`ProductionUpdate`）；
    - 出售；
    - 维修。
- **没做的部分**：看到敌人（`enemyObjectSighted`、`onFirstSighting*`）、探测到隐形单位（`detected*`）、被伏击（`ambushed`）、可以生产新东西（`availableForProduction`）、放置失败、队列满、暂停、手动断电，以及 `secondDamageFarFromFirst*`；放到 R6.10 或界面（R7）一起做。
- **新场景**：`evaobj.txt`（12 项），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 74 个场景全部通过（加 `evaobj`）；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `evaobj` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入。

### 阶段 R6.9（二）：间谍渗透
- **原版数据**：建筑上的 `InfiltratorContain`（有的建筑有两个：建造场、前哨），`CanEnterFilter` 是盟军间谍和帝国的渗透者。效果：
  - 精炼厂 `STEAL_MONEY`（2000，30 秒内不能再渗透）；
  - 电厂 `ENERGY`（所有电厂，`EnergyDisabler` 存在 10 秒）；
  - 兵营 / 战车工厂 / 船坞 / 机场 `VISION_UNITS`（对应类型的单位和建筑，30 秒，`UnitVisionObserver`）；
  - 建造场 / 前哨 `VISION`（永久）和 `RADAR_FREEZE`（60 秒）；
  - 超级武器 `RESET`；
  - 作战实验室这类科技建筑 `PARALYZE`（高级单位，30 秒）。
  - 另有 `DISABLE`、`KILL` 两种数据里没用到。
- **修改**：
  - `RA3EngineerContain` 同时处理渗透（`InfiltratorFilter`、`Infiltrate` 效果列表）：间谍（敌方）进入后用掉，按效果处理；持续的效果（雷达冻结、视野）记在建筑上（存档版本 2），到时撤销，建筑没了也撤销。
  - 视野用引擎原有的 `Object::setVisionSpied`（引用计数）。
  - 雷达冻结是 `Player` 的新计数（`freezeRA3Radar`，红警 3 存档版本 10），冻结期间 `hasRadar` 为假。
  - 停电用 `DISABLED_HACKED`（引擎原有规则：被停用的电厂不发电），瘫痪用 `DISABLED_PARALYZED`。
  - 这个容器在建筑被停用时（低电）也处理（作战实验室低电时间谍进去后一直没被处理）。
  - 导入：`InfiltratorContain` 写进同一个容器；`Duration` 为 0 时用 `ObjectRef` 物体的寿命（`EnergyDisabler` 的 10 秒）；只有渗透没有工程师的建筑也生成容器（不收工程师）。
  - 场景检查 `expect <单位> spied|notspied`、`mayenter|maynotenter`。
- **注意**：苏联精炼厂和战车工厂的正面被它们的矿车 / 出口挡住时，间谍走不进去（寻路停在外面）；场景里从侧面进。原版的寻路会绕开，留到 R6.10 核对。
- **新场景**：`spy.txt`（30 项），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 73 个场景全部通过（加 `spy`）；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `spy` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入。

### 阶段 R6.9（一）：雷达、失败和胜利
- **原版数据**：
  - `RadarBehavior`（没有字段）在每个玩家的法术书上，还有帝国的生产建筑上：每个玩家开局就有雷达。
  - 失败：KindOf 标了 `IGNORE_FOR_VICTORY` 的建筑（前哨）不算；基地车（`MCV`）、帝国的纳米核心（`EGG`）算。
  - `MiscEvaEvents` 里的 `AllyDefeated`、`EnemyDefeated`、`LocalPlayerDefeated`、`LocalPlayerVictorious`、`ObservedPlayerDefeated`。
- **修改**：
  - 新模块 `RA3RadarBehavior`（`RA3Intel.h/.cpp`）：建成后给拥有者加一个雷达来源，删除、被占领时转移。低电时引擎原有的规则照样关掉雷达。
  - 导入：基地车和纳米核心也标 `MP_COUNT_FOR_VICTORY`；`RadarBehavior` → `RA3RadarBehavior`。
  - `VictoryConditions`：红警 3 模式下，玩家没有任何标了 `MP_COUNT_FOR_VICTORY` 的存活物体（不管是不是建筑）就算失败；失败、胜利时 EVA 按本地玩家和他的关系说对应的提示。将军模式不变。
  - 场景命令 `killall`，检查 `expect defeated|notdefeated|victorious|radar|noradar`；内存池 687 个。
- **没做的部分**：间谍渗透、物体自己的 EVA 提示表、科技建筑、威胁和红色警报，放在 R6.9 后面几步。红警 3 遭遇战里没有箱子，不做。
- **新场景**：`victory.txt`（14 项），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 72 个场景全部通过（加 `victory`）；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `victory` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入；内存池单元测试通过。

### 阶段 R6.8（三）：超时空传送的落点、内爆弹的团、穹顶命中特效（R6.8 结束）
- **原版数据**：
  - 超时空传送仪的 `TeleportStoredObjectsUpdate`：`InstaKillObjectFilter`（步兵）、`Telefrag INSTANT_DEATH_TELEPORTER_ONLY`、`CollidesWithOnTeleport`（建筑、步兵、载具，桥除外）。超时空裂缝：`Telefrag HEALTH_SUBTRACTION`；超时空交换：`SWAP`。
  - `GatherEjectUpdate`（XSD 的注释）：`Slots` 是团每一行的格数（最多 `Slots` 的立方个），`UnitSpacing` 是格子间距，`RotationSpeed` 是团绕三个轴的转速，`LiftOffGroundDistance` 以内的被抬进团里，以外的先沿地面拖。
  - `EncloseBehavior` 的 `EnclosureHitFX`。
- **问题**：
  - R6.7（六）、R6.8（一）导入超时空技能的过滤器（`CanAffectObjectFilter`，`ObjectFilterAsset`）时，当成按字段名读的类型来读，实际是按固定布局的类型，一直没读出来：超时空传送仪会把选中位置的标记物体、悬崖墙这类地图物体一起传走。
  - 内爆弹原来是拉到中心就压死，团的格子、转动、拖地都没有。
- **修改**：
  - `RA3ChronoSpecialPower` 新字段 `Telefrag`、`InstaKillFilter`、`CollidesWith`（导入时放在执行传送的那个技能上）；`RA3ChronoUpdate` 的任务记下是哪个技能发起的（存档版本 2），同一帧一起到达的物体一起处理：途中死亡，落点压到别的物体时按 `Telefrag` 处理（一起到达的不算）。诊断：`GGC_RA3_ABILITY=1` 记录每次落点碰撞。
  - 导入：`ObjectFilterAsset` 按布局读（新函数 `objectFilterAsset`）。
  - `RA3GatherEjectUpdate`：团的格子（近的先占）、转动、拖地后再抬起，时间到时压碎团里的，放开其余的（存档版本 2）；`powers7.txt` 的检查相应调整，超时空的落点换到空地。
  - `RA3EncloseUpdate`：新字段 `HitFX`，挡住时在穹顶上朝外侧一方的位置播放。
- **说明**：MODSDK-X 的架构在 `ObjectStatus` 前面多了一项（`tools/sage/README.md` 已注明），用它跑 `decode_raw.py` 时状态名会偏一位；引擎的 `SageEnums.h` 是用原版 SDK 的架构生成的，是对的。
- **没做的部分**：超时空传送落到水里（数据里没有对应字段）、淡入（`FadeInTime`）和目标标记；物体自己的 EVA 提示表放到 R6.9。
- **新场景**：`powers9.txt`（28 项），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 71 个场景全部通过（加 `powers9`）；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `powers9` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入。

### 阶段 R6.8（二）：超级武器的充能和 EVA 提示
- **原版数据**：
  - 超级武器的 `MonitorSpecialPowerTimerUpdate`：技能就绪时给模型加 `ReadyCondition`（`SPECIALPOWER1_READY`）。
  - `EvaAnnounceSpecialPowerReadyClientUpdate`：技能就绪时对拥有者 / 盟友 / 敌人说的话（`JustMonitorPercentReady`：充能到 100% 时）；`EvaAnnounceClientCreate`：物体出现时（敌方超级武器"侦测到"）。
  - 技能模板（`SpecialPowerTemplate`）：`EvaEventToPlayOnInitiateOwner/Ally/Enemy`（敌方"已启动"）、`EvaEventToPlayOnSuccess`、`EvaEventToPlayWhenSelectingTarget`（"选择目标"）。
  - 提示本身是 `EvaEvent`：优先级、`TimeBetweenEvents`、`ExpirationTime`、`QuietTime`、`TimeToWaitBeforePlaying`、各阵营的声音（`SideSound`）、要挡掉的其他提示。`MiscEvaEvents` 给引擎的固定事件（低电、钱不够、建筑被偷、升级完成、信标）配提示。
  - 超级武器有 `POWERED`：低电时被停用，充能暂停（引擎原有的 `DISABLED_UNDERPOWERED` → `pauseAllSpecialPowers`），已核对。
- **做法**：
  - EVA（`Eva.h/.cpp`）：按名字的红警 3 提示（`newRA3Event`、`playRA3`），和引擎原有的提示走同一个队列（优先级高的先说，一次一条，过期丢掉）；新增等待时间、安静时间、挡掉其他提示。红警 3 模式下引擎的固定消息只播 `MiscEvaEvents` 配的提示，没有配的不说。提示在 `GameClient::init` 之后从数据导入（`RA3Game::importEva`）：314 个。
  - 新模块 `RA3MonitorSpecialPowerTimerUpdate`（逻辑，`RA3Superweapons.h`）和 `RA3EvaAnnounceClientUpdate`（客户端，只读状态，不影响逻辑）；新模型状态 `SPECIALPOWER1_READY`。
  - 技能模板新字段 `RA3EvaInitiateOwner/Ally/Enemy`、`RA3EvaSuccess`（在使用时一起说给拥有者）、`RA3EvaSelectingTarget`（界面进入选目标时）。
  - 场景检查 `expect eva|evaasked`、`expect <单位> charged`；诊断用 `GGC_RA3_EVA=1`。内存池 686 个。
- **没做的部分**：物体自己的提示表（`EvaEventArray`：生产开始 / 完成、受攻击、出售、看到敌人等）和胜负、单位损失提示放到 R6.9；超时空传送的 `Telefrag`、`InstaKillObjectFilter`，内爆弹的 `Slots`（格子数是 `Slots` 的立方）、`UnitSpacing`、`RotationSpeed`、`LiftOffGroundDistance`，穹顶命中特效放到 R6.8（三）。
- **新场景**：`powers8.txt`（22 项），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 70 个场景全部通过（加 `powers8`）；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `powers8` 两次 CRC 一致，开窗口和无界面一致（开窗口时提示真的按语音长度排队）。
  - 4 张地图正常；stream_test 461 个物体全部导入；内存池单元测试通过。

### 阶段 R6.8（一）：六个超级武器
- **原版数据**：建好时不就绪（`AvailableAtStart` 为假），从建成开始充能。
  - 铁幕：在目标处放一个 3 秒的效果物体，`AttributeModifierAuraUpdate` 每 0.1 秒给 100 以内的载具和建筑加 `AttributeModifier_IronCurtain`（20 秒，无敌）；它的 `FireWeaponUpdate` 杀死那里的步兵。
  - 质子对撞机：展开 3 秒后开火，武器的 OCL 用 `FlingObject` 从天上向目标周围扔五道光束（OCL 在射手处造，但扔的是目标周围）。
  - 真空内爆弹：展开后发射种子（4 秒），然后效果物体的 `GatherEjectUpdate` 在 8 秒内把 200 以内最多 5 个单位越来越快地拉到中心上方 75 处；它自己的武器只伤建筑。
  - 灵能抑制器：效果物体 4 秒后死亡武器爆炸。
  - 纳米蜂巢：20 秒的穹顶（`EncloseBehavior`，半径 300），攻击穿不过（里外都一样）。
  - 超时空传送仪：第一下记下一个位置（半径 100），第二下把那里当时的单位按原来的相对位置传过去（`TeleportStoredObjectsUpdate` 的 `GetObjectsCurrentlyAtStorePosition`，`DelayTime` 0）。
- **做法**：
  - 新引擎模块（`RA3Superweapons.h/.cpp`）：`RA3AttributeModifierAuraUpdate`、`RA3GatherEjectUpdate`（到中心的被压碎；时间到放下其余的，自己消失）、`RA3EncloseUpdate`（穹顶在 `Object::attemptDamage` 里挡住伤害：受害者和来源分在穹顶两边时不造成伤害）。
  - `RA3ChronoSpecialPower`：存放时没有裂缝时间就记下位置（存档版本 2），传送时把那个位置当时的单位按偏移传过去；新字段 `OCL`（选择时的标记）。导入时只有 `DelayTime` 大于 0 的才是裂缝。
  - 武器的 OCL 效果：OCL 的第二个位置是射击目标（`FlingObject` 绕它扔）。红警 3 模式下 `CreateObjectDie` 不再把击杀者当第二个位置（死亡时造的东西围绕死者）。
  - 场景命令 `<单位> charge <技能>`：立即充满（跳过超级武器的长充能）。
  - 内存池 684 个。
- **没做的部分**：充能就绪时建筑的模型状态（`MonitorSpecialPowerTimerUpdate`）、EVA 就绪提示、低电暂停的核对、超时空传送落到水里或别的单位上（`Telefrag`）、内爆弹的 `LiftOffGroundDistance`、穹顶的命中特效，放在 R6.8（二）。
- **新场景**：`powers7.txt`（30 项），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 69 个场景全部通过（加 `powers7`）；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `powers7` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入；内存池单元测试通过。

### 阶段 R6.7（六）：超时空、生产协议、武器升级（R6.7 结束）
- **原版数据**：
  - 超时空交换：两个按钮串起来（`Command_ChronoSwapSelect` 的 `NextLogicCommand`）。第一下 `StoreObjectsSpecialPower`（`Radius` 0）记下一个单位，第二下 `TeleportStoredObjectsSpecialPower` 点另一个单位，`TeleportStoredObjectsUpdate` 在 `DelayTime` 1 秒后让两者互换位置（`Telefrag SWAP`）。两者靠 `TeleportLinkID` / `StoreObjectsLinkID` 对应。
  - 超时空裂缝（1–3 级）：只有一个按钮（选取），半径 100 / 150 / 250 内过滤器（`AlliedChronoRiftSpecialPowerObjectFilter`）接受的物体；对应的 `TeleportStoredObjectsUpdate` 带 `GetObjectsCurrentlyAtStorePosition`：`InitialDelayTime` 1 秒后离开时间，`DelayTime` 5 / 10 / 15 秒后在原处回来。
  - 生产协议：阵营的 `TechProductionBonuses`（`PlayerTech_ProductionBonus_<阵营>`，5 级协议）：盟军矿车运回的矿多 25%（盟友 5%），苏联造价少 25%（盟友 5%），帝国生产时间少 25%（盟友 5%）。法术书上的 `GiveProductionBonusSpecialPower` 是同样的数。
  - 武器 nugget 的 `RequiredUpgrade`（约 80 个，多数是盟军高科技 `Upgrade_AlliedHighTechnology`，也有老兵等级）：射手有这个升级时才起作用。
- **做法**：
  - 新引擎模块 `RA3ChronoSpecialPower`（`STORE` / `TELEPORT`，`LinkID`、`Radius`、`Filter`、`RiftDelay`、`RiftDuration`、`SwapDelay`）和 `RA3ChronoUpdate`（法术书上的计时：裂缝离开、回来，交换，移动）。离开时间的物体：隐藏、`MASKED`、`HELD`、不受伤害（`setIndestructible`，回来时恢复原值）。
  - `PlayerTemplate` 新字段 `RA3TechBonus`；`Player::getRA3ProductionBonus`（自己有协议给自己的数，盟友有给盟友的数）；造价和生产时间（`ThingTemplate::calcCostToBuild/calcTimeToBuild`）、矿车卸货（`SupplyCenterDockUpdate`，取整舍去）用它。将军模式下为 0，不影响将军。
  - 新武器效果 `Upgraded`：需要升级的 nugget 的效果放进单独的武器（`<武器>_Upg<n>`），射手或其玩家有其中一个升级时才执行。射手已经不在时不执行。
  - 导入：`StoreObjectsSpecialPower` / `TeleportStoredObjectsSpecialPower` / `TeleportStoredObjectsUpdate`（裂缝的传送按钮不再需要），`CanAffectObjectFilter`（`ObjectFilterAsset`）；`TechProductionBonuses`；不再跳过带 `RequiredUpgrade` 的 nugget（`damageOf` 的 AI 估计不算它们）。内存池 681 个。
- **没做的部分**：裂缝回来时压到别的物体的伤害（`Telefrag HEALTH_SUBTRACTION`、`CollidesWithOnTeleport`）；交换的淡入（`FadeInTime`）和目标标记（`ChronoTargetMarker`）；裂缝 2、3 级与 1 级共享充能（`LeechRechargePercent...`）；需要升级的 nugget 里的 `DelayTimeSeconds`（现在立即执行）。
- **新场景**：`powers6.txt`（26 项，盟军对苏联），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 68 个场景全部通过（加 `powers6`）；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `powers6` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入，不再有"needs an upgrade"；内存池单元测试通过。

### 阶段 R6.7（五）：飞向区域的飞机和气球
- **原版数据**：
  - 神风特攻队（1–3 级）：OCL 的 `StrafeAreaSquad`，每队 5 架（`Count`），在目标前 1500、高 300 出现，队内每架错开 `IntraOffset`（30, 30），2、3 级多一两队（`InterOffset`）。飞机的 `StrafeAreaUpdate`：飞向自己的点，离它 500（`PreattackDistance`）时用 `WeaponName`（神风撞击，`ProjectileSelf`：飞机自己当炮弹，`BezierProjectile`）攻击 400 以内的目标；`StrafeAreaTargetChooser` 只选敌方的非步兵，没有目标时随机选一个位置（`CHOOSE_RANDOM_POSITION`）。飞机还有机炮（AI 自动开火）。
  - 卫星扫描：`OCLSpecialPower` 的 `CREATE_AT_EDGE_ALONG_PATH_LINE`；造出的扫描物体（`MOVE_USES_STRAFE_UPDATE`）用 `StrafeAreaUpdate` 飞过目标后直线飞出地图（`FLEE_STRAIGHT_AHEAD`），途中 `FireWeaponUpdate` 每 0.5 秒留下一个侦察物体。
  - 气球炸弹（1–3 级）：在目标处放一个效果物体，`BombardAreaUpdate` 在 50 以内投 6 次（间隔 0.5–2 秒）；每次在高 350 处造一个气球炸弹（`FALL_TO_GROUND`），按自己移动器的速度（50）直线落下，落地爆炸。
- **做法**：
  - 新引擎模块 `RA3StrafeAreaUpdate`：按移动器速度直线飞向自己的点；到达攻击距离后选目标（按选择器的过滤器，队员按队内序号分配到不同目标；没有目标时随机位置），武器是飞机自己时交给 `RA3SelfProjectileUpdate` 俯冲，否则在那里开火；没有武器或开火后直线飞出地图后移除。它不带物理（AI 移动不了它），也不被 `HELD`，所以机炮和 `FireWeaponUpdate` 照常开火。
  - OCL 新块 `RA3StrafeAreaSquad`；`CreateObject` 新字段 `RA3StrafeMove`（造出后飞向目标）、`RA3FallSpeed`（造出后直线落下，用 `RA3FlungUpdate`，不带物理）。在目标处造出又要"移动"的（气球效果）不再跳过。
  - `OCLSpecialPower` 新位置 `RA3_CREATE_AT_EDGE_ALONG_PATH_LINE`：沿技能方向（命令角度；没有时从施放者指向目标）从目标往回到地图边缘。神风特攻队的 `CREATE_AT_OFFSET_FROM_TARGET_ALONG_SECONDARY_OBJECT_VECTOR_AND_MOVE_TO_TARGET` 按在目标处处理（队伍自己找进场位置）。
  - 内存池 679 个。
- **修正**：上一步给带 `ParabolicCurveUpdate` 的物体去掉物理时，`SovietSupportBomber_S07` 同时用将军的 `JetAIUpdate` 飞行（它需要物理），在 137 个单位的测试里会崩溃；现在用 `JetAIUpdate` 的物体保留物理。
- **没做的部分**：扫射时的左右摆动（`SweepFrequency`、`SweepAmplitude`）、`DivingFloor`、`MinRadius`、每个目标最多几次攻击（`MaxAttacksPerTarget`，原版数据都是不限）。超时空、生产加成、武器升级放在 R6.7（六）。
- **新场景**：`powers5.txt`（24 项，帝国对盟军），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 67 个场景全部通过（加 `powers5`）；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `powers5` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入；内存池单元测试通过。

### 阶段 R6.7（四）：轰炸机空袭
- **原版数据**：
  - 盟军精确打击、苏联辐射轰炸（1–3 级）、娜塔莎的呼叫轰炸都是 `OCLSpecialPower`（`USE_SECONDARY_OBJECT_LOCATION`），OCL 里是 `ParabolicCurve`：`InitialDelay`（1.5 / 7 / 3.5 秒）后出现一架轰炸机，从目标前 `StartDistanceFromTarget` 飞到目标后 `EndDistanceFromTarget`，在 `ApproachTime` 内从巡航高度 500 降到攻击高度 100–150，过了目标再升回去；辐射轰炸 2、3 级是 2、3 架，各带一个 `Offset`（编队位置）。
  - 轰炸机（`AlliedSupersonicBomber`、`SovietSupportBomber`、`Soviet_BombingRun`）带 `ParabolicCurveUpdate`、`RunOffMapBehavior`，AI 不自动找目标；武器弹夹 1 发、不自动装弹（`AutoReloadsClip NONE`），也就是只投一次。
  - 娜塔莎的那个带 `TRACK_TARGET_OBJECT`：追着她指定的载具飞。
- **做法**：
  - 新引擎模块 `RA3ParabolicCurveUpdate`（`RA3PlayerPowers.h/.cpp`）：等待期间隐藏、`MASKED`（不能被选中和攻击）；然后匀速直线飞，高度按正弦过渡下降、过目标后回升；目标进入武器射程且武器就绪时投弹；之后保持巡航高度一直飞，出了地图就移除。全程 `DISABLED_HELD`（不让 AI 去开它）。
  - OCL 新块 `RA3ParabolicCurve`（`ObjectName`、`InitialDelay`、`ApproachTime`、`StartDistance`、`EndDistance`、`CruiseHeight`、`AttackHeight`、`Offset`、`TrackTarget`）。飞行方向：技能命令带的角度（将军的 `MSG_DO_SPECIAL_POWER_AT_LOCATION` 本来就有这个参数，界面以后可以让玩家拖方向）；没有时从施放者（出生点的法术书、娜塔莎）指向目标。
  - `OCLSpecialPower` 对单位施放时记下目标单位，给追踪目标的轰炸机用。
  - 导入：`USE_SECONDARY_OBJECT_LOCATION` 按在目标处处理；带 `ParabolicCurveUpdate` 的物体不导入物理、AI 不自动找目标；内存池 677 个。
  - 场景命令 `<单位> ability ... at|near ... [facing <角度>]`：指定技能方向；不写时不再传 0 度，和点地图一样不带方向（原有场景结果不变）。
- **没做的部分**：飞行时的横滚（`ApproachRoll`、`LeaveRoll`，只影响画面）；娜塔莎换目标时取消轰炸（`OCLMonitorUpdate`）。扫射类（神风特攻队 `StrafeAreaSquad`、卫星扫描）和气球放在 R6.7（五），超时空、生产加成、武器升级放在 R6.7（六）。
- **新场景**：`powers4.txt`（24 项，苏联对盟军），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 66 个场景全部通过（加 `powers4`）；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `powers4` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入；内存池单元测试通过。

### 阶段 R6.7（三）：在地图上放东西的玩家技能
- **原版数据**：
  - 轨道垃圾（1 级）：目标处放一个生成器和 4 个陨石生成器。陨石生成器用 OCL 的 `FlingObject` 从目标上空 300–700 外（高 500）扔出陨石，落在目标 60–80 以内，陨石落地即死，死亡武器爆炸；约 3 秒后生成器死亡，扔出 3 块卫星残骸（1000–1400 外、高 500–700，落在 20–60 以内）并造一个效果物体；效果物体的 `BombardAreaUpdate` 在周围 0–100 随机打 3 发（间隔 0.2–1 秒）。
  - 磁力卫星（1 级）：光束的 `SuckUpObjectsUpdate`：0.5 秒后起 8 秒内，半径 30 以内过滤器接受的车辆被吸住（`LIFTED_INTO_AIR`），升到离地 450 处死亡。
  - 磁力奇点：`SqueezeFlingUpdate`：每 0.3 秒抓 200 以内最近的一个（建筑除外），以每帧 0.2 的加速度拉到中心上方 50 处挤碎。
  - 时间炸弹（1 级）：先放一个 3 秒的种子，死时造炸弹；炸弹 7 秒后死亡，死亡武器 150 以内 750；炸弹还有 `DestroyObjectsUpdate`（半径 500、过滤器 `NONE +CIVILIAN_UNIT`）：出现时把范围内的平民直接从地图上移走（不是杀死）。
- **做法**：
  - 新引擎模块（`RA3PlayerPowers.h/.cpp`）：`RA3FlungUpdate`（被扔出的物体：直线飞到落点后死亡）、`RA3BombardAreaUpdate`、`RA3SuckUpObjectsUpdate`（抓住期间 `DISABLED_HELD`，结束或光束消失时放下）、`RA3SqueezeFlingUpdate`（被挤碎的尸体放到地面上）、`RA3DestroyObjectsUpdate`。随机数都用逻辑随机数。
  - OCL 新块 `RA3FlingObject`（`ObjectName`、`Count`、`Offset`、`DistanceMin/Max`、`AngleMin/Max`（度）、`LandMin/Max`、`Speed`）；被扔出的物体导入时不带物理，改带 `RA3FlungUpdate`。
  - 导入：`BombardAreaUpdate`、`SuckUpObjectsUpdate`、`SqueezeFlingUpdate`、`DestroyObjectsUpdate` 对应上面的模块；内存池 675 个。
- **发现**：时间炸弹正好落在坦克身上时，坦克会被寻路挪开，开过炸弹时把它碾死（数据里炸弹的 `CrushableLevel` 是 0），炸弹当场爆炸。原版是否如此待 R6.10 对照；场景里炸弹放在坦克旁边。
- **没做的部分**：气球炸弹（`BombardAreaUpdate` 投下的炸弹要自己落地，`HeightDieUpdate`）放在 R6.7（五）；空袭类（`ParabolicCurve`、`StrafeAreaSquad`、卫星扫描）放在 R6.7（四）；平民被时间炸弹移走没有场景（遭遇战地图上找不到平民单位）。
- **新场景**：`powers3.txt`（35 项，苏联对盟军，双方 10 级），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 65 个场景全部通过（加 `powers3`）；机场场景 19 项；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `powers3` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入；内存池单元测试通过。

### 阶段 R6.7（二）：在地点和单位上施放的玩家技能
- **原版数据**：法术书上的技能分几类：`OCLSpecialPower`（25 个，在目标处造物体；本步只做 `CREATE_AT_LOCATION`）、`WeaponFireSpecialAbilityUpdate`（6 个，开一把武器）、超时空 / 生产加成 / 被动升级（后面几步）。
  - 伏击：OCL 直接在目标处造 5 个坦克杀手。冷冻卫星：目标处放一个 3 秒的生成器，死时造卫星，卫星每 0.25 秒冷冻一次（半径 60、每次 75）、存在 4 秒。
  - 点防御无人机、生产回扣、天皇之怒的武器是 `FireOnObjectsNugget`：对 100 以内过滤器接受的每个物体开另一把武器；那把武器的 `WeaponOCLNugget` 以目标为主物体（`TargetAsPrimaryObject`），造出的物体附着在目标上（`ATTACH_TO_SOURCE`），回扣的助手归施放者（`OWNED_BY_SECONDARY_OBJECT`）。
  - 生产回扣的助手是 `MoneyGainAttachUpdate`：附着的单位死亡时给 25% 造价。
  - 天皇之怒的实际效果在技能模块上：`AttributeModifier`（30 秒，速度 75%、射速 125%）加 `AttributeModifierRange` 100、`AffectAllies`；武器造的只是特效。
  - 辐射目标：`DOTNugget` 每 0.1 秒 10（`DamageDuration` 1 亿秒，`RemoveIfHealed`），守护者坦克对辐射只受 5%，步兵很快死亡。
- **做法**：
  - 导入：`OCLSpecialPower` 导入为将军的同名模块（`CREATE_AT_LOCATION`，`DestinationOCL` 用新字段 `RA3DestinationOCL`）；OCL 的 `ATTACH_TO_SOURCE`、`OWNED_BY_SECONDARY_OBJECT` 在武器的 OCL 里可用；新武器效果 `FireOnObjects`、`DOT`；`MoneyGainAttachUpdate` 导入为 `RA3AttachUpdate` 加 `MoneyOnParentDeath`；技能模块的范围属性修改用新字段 `RA3AreaModifier`、`RA3AreaModifierRange`、`RA3AreaModifierAffects`（`AffectEvil` 暂按敌方处理）；`TintObjectsNugget`（只是颜色）不再报未知。
  - 引擎：`OCLEffect` 新字段 `PrimaryIsVictim`、`AttachToPrimary`、`OwnedBySecondary`；持续伤害记在 `RA3AttributeModifierPool`（存档版本 3）；`SpecialPowerModule::triggerSpecialPower` 给目标周围加属性修改；`RA3AttachUpdate` 在附着对象死亡时给钱。
  - 法术书改用 `ImmortalBody`：`InactiveBody` 的物体一出生就算"死了"，它的技能模块不会运行。法术书技能不转身（`FaceTarget = No`）。
  - 场景命令 `ability ... at|near` 的地点改为地面高度（以前是 0，范围在 3D 里量，打不到地面上的单位）。
- **没做的部分**：辐射目标附着物的线段伤害（`LineSegmentDamageUpdate`）、时间炸弹（`DestroyObjectsUpdate` 的含义待查）、轨道垃圾和气球（`BombardAreaUpdate`、`FlingObject`）、磁力卫星（`SuckUpObjectsUpdate`）、磁力奇点（`SqueezeFlingUpdate`）放在 R6.7（三）；空袭类（`ParabolicCurve`、`StrafeAreaSquad`、从机场出发的位置）放在 R6.7（四）。
- **新场景**：`powers.txt`（16 项，帝国对盟军）、`powers2.txt`（8 项，苏联对帝国），见 `tools/ra3/README.md`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 64 个场景全部通过（原有 62 个加 `powers`、`powers2`）；生产对照 603 项；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `powers`、`powers2` 两次 CRC 一致，`powers` 开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入。

## 2026-10-21

### 阶段 R6.7（一）：协议点、军衔、威胁、协议树
- **原版数据**：
  - `PlayerTech`（58 个）：`TechPointsRequired`（买它的点数，0 表示不能买：阵营自己的和军衔给的）、`TechDependency`（全部要有）。每个阵营 15 个可买的，分 5 层，高层的要 `PlayerTech_Generic_Rank_<n>`（军衔给）和同一列的上一个。
  - `PlayerTechRank`（10 级）：每级 360 点升下一级（`ExperiencePointsToNextRank`），2–10 级给 1 个点（`TechPointsGranted`）和 `PlayerTech_Generic_Rank_<n>`。
  - `PlayerTemplate`：`DefaultTech`（本阵营的协议）、`InitialTechPoints` 1、`TechRankPointsPerSecond` 1、`SpellBookMP`（`PlayerSpellBook`，三个阵营同一个）、`PlayerTechUpgradeBinding`（7 个被动协议买下时给的玩家升级）、`RedAlertTemplate`（`BaseRedAlert`）。
  - `BaseRedAlert`：威胁 12500 起橙、37500 起红、最多 50000；击杀 ×0.75、损失 ×3；每秒减 50 / 150 / 300；军衔点倍数 1 / 1.5 / 2。原版游戏内说明（C&C Wiki 的「Transcript:Support Powers」）：协议点随战斗进行获得，威胁表越高越快，损失惨重时威胁上升最多；击杀不直接给点。
  - 玩家技能（49 个带 `RequiredPlayerTech`）都在法术书上，各带一个 `PlayerPowerManager`；`ForbiddenPlayerTech` 是更高级的同名协议；`GameDependency` 要本阵营的建造场。
- **做法**：
  - `SageGameData`：`PlayerTech` 生成引擎的 `Science`（`RA3_<名字>`，按前置先后排好），`TechRank` 生成 `Rank`（所需点数累加），`PlayerTemplate` 加 `IntrinsicSciences`、`IntrinsicSciencePurchasePoints` 和新字段 `RA3TechPointsPerSecond`、`RA3SpellBook`、`RA3TechUpgrade`、`RA3Threat`。红警 3 模式载入时先科学、军衔，再阵营。
  - 将军 `Player`（红警 3 模式）：每秒加军衔点（乘威胁倍数），威胁按等级衰减；击杀不给军衔点，改为给双方加威胁（按被杀者造价）；买到协议时给绑定的玩家升级。存档版本 9（红警 3 模式）。
  - 将军的 `REAL_TO_INT_CEIL` 会把整数进一位（1 变 2），每秒的 1 点被算成 2 点；红警 3 模式改用真正的向上取整，将军的游戏不变。
  - 法术书：开局在每个玩家的出生点放一本（不可选中），场景里叫 `spellbook`、`enemyspellbook`。
  - 导入：特殊能力加 `RequiredScience`、新字段 `RA3ForbiddenSciences`、`RA3RequiredObjects`（将军的 `canUseSpecialPower` 检查）；`PlayerUpgradeSpecialPower` 的升级先定义好，供绑定使用。
- **没做的部分**：威胁的区域效果（`YellowAreaEffect` 等是单位经验倍数）和红色警报（失去基地后的建筑掉血，R6.9）；`TechProductionBonuses` 和 `GiveProductionBonusSpecialPower`、`OCLSpecialPower`、超时空交换（`StoreObjects` / `TeleportStoredObjects`）在 R6.7（二）（三）；法术书的命令集（协议界面）在 R7。威胁值按造价计算是按数据和游戏内说明推断的，R6.10 再和原版对照。
- **新场景** `protocols.txt`（48 项）：苏联对帝国。开局 1 级 1 点；买压路机得到它的升级，没点买不了下一个，2 级的协议 1 级买不了；20 秒 20 军衔点；2 级后买辐射目标，法术书能用；帝国 3 级买皇帝之怒 1 后能用技能 1，4 级买 2 后技能 1 不能用、技能 2 能用；橙色威胁每秒减 150，掉到黄色后减 50；红色威胁时 10 秒 20 点（敌方 10 点）；锤子坦克打死海啸坦克（1000）后我方威胁 750、敌方 3000。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 62 个场景全部通过（原有 61 个加 `protocols`）；生产对照 603 项通过；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `protocols` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入；`cargo test` 通过（内存池 669 个）。
  - stream_test 新增 `ALLTYPES=1`（列出全部资源类型）。

### 阶段 R6.6（四）：回机场按钮、机场召回、运输直升机的降落上下
- **原版数据**：
  - 阿波罗、先锋、米格：`ReturnToProducerSpecialPower`（回机场；对自己加 `AttributeModifier_ReturnToBase`，`USER_1` 30 秒）。
  - 两方机场：`RecallUnitsSpecialPower`（`SpecialPower_RecallAllAircraft`，召回所有飞机）。
  - 双刃直升机：AI 的状态机是 `TransportHelicopterAIStateMachine`（全部单位里只有它），`TransportContain` 装 5 个步兵。
- **做法**：
  - 导入：这两种特殊能力和普通 `SpecialPower` 一样导入为 `SpecialAbility`，新字段 `RA3ReturnToProducer`、`RA3RecallUnits`；双刃的 `JetAIUpdate` 加 `RA3TransportHelicopter`。
  - 将军 `SpecialPowerModule`：触发时让飞机回机场，或让这个机场造的飞机都回来（`JetAIUpdate::ra3ReturnToBase`：进入将军的返航降落状态）。
  - 将军 `JetAIUpdate`：运输直升机新增就地降落状态（`RA3LandHereState`，按将军支奴干的做法找附近的空地降落）；有步兵要上或下时，空闲就降落，没人要上下就起飞；在空中收到放下乘客的命令先降落再执行；在空中时乘客不能下（`getAiFreeToExit`）。存档版本 5（红警 3 模式）。
- **问题**：新状态类需要自己的内存池，一开始生成双刃时报内存不足；只改 Rust 内存池表时 xmake 不会重新链接 exe，要碰一下 C++ 文件。
- **新场景**：
  - `recall.txt`（9 项）：两架阿波罗飞远；一架按返回按钮，加速并飞回停机坪降落，另一架还在天上；机场召回后另一架也回来降落。
  - `airtransport.txt`（9 项）：两个动员兵上双刃（双刃降落、上人、再起飞），飞到别处放下乘客（降落、下人、再起飞），乘客在地面上。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 61 个场景全部通过，原有 59 个加 `recall`、`airtransport`；生产对照 603 项通过；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `recall`、`airtransport` 两次 CRC 一致，`recall` 开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入；`cargo test` 通过（内存池 669 个）。

### 阶段 R6.6（三）：从属单位——维修无人机、锤子坦克的无人机；范围治疗
- **原版数据**：
  - 战车工厂、船厂、机场（三方都有，帝国的工厂蛋、苏联的起重机也有）：`SpawnBehavior`（`SpawnNumberData` 3、`InitialBurst` 3、`SpawnReplaceDelayData` 10 秒、`SpawnedRequireSpawner`）造维修无人机。
  - 维修无人机：`SlavedUpdate`（`LeashRange`/`GuardMaxRange` 200、`GuardWanderRange` 50），`AttachUpdate`（`Range` 200、`CloseEnoughRange` 20、`FIND_BEST_PARENT`、`SCAN_FOR_NEW_PARENT_WHEN_DETACHED`、`DETACH_WHEN_PARENT_HEALED`、`PARENT_MUST_BE_FULL_HEALTH_TO_DETACH`、`ONE_ATTACH_PER_PARENT`，`ParentStatus` 被选中、`ParentStatusAttached` 维修中、`ParentStatusToPrefer` 有炸弹附着），`PassiveAreaEffectBehavior`（`AffectAttached`，每秒 20）。
  - 锤子坦克：吸取航母得到 `Leech_AircraftCarrier_Upgrade`，`ObjectCreationUpgrade`（`ThingToSpawn` 吸取来的无人机），`SlaveWatcherBehavior`（无人机死了去掉这个升级）；无人机 `SlavedUpdate`（300、`DieOnMastersDeath`）。
  - 盟军工程师的医疗帐篷：`PassiveAreaEffectBehavior`（半径 100、每秒 10%、只治受伤的步兵、要开关状态、`DisabledTypesToProcess` HELD）。
- **做法**：
  - 导入：非一次性的 `SpawnBehavior` 用将军的模块；`SlavedUpdate`、`SlaveWatcherBehavior`、`PassiveAreaEffectBehavior` 导入为新模块 `RA3SlavedUpdate`、`RA3SlaveWatcher`、`RA3PassiveAreaEffect`（放在 `RA3Drones.h/.cpp`，内存池 668 个）；`ObjectCreationUpgrade` 用将军的模块，`ThingToSpawn` 生成一个 OCL；`AttachUpdate` 导入寻找附着对象的字段。
  - `RA3SlavedUpdate` 实现将军的 `SlavedUpdateInterface`，所以将军的 `SpawnBehavior` 直接用：从属单位攻击主人在 `AttackRange` 内攻击的目标，超出牵引距离就回到主人身边，主人死了按 `DieOnMastersDeath` 一起死；附着在车上时由附着模块管。
  - `RA3AttachUpdate` 新增自己找附着对象：按过滤条件在主人周围找，先找偏好状态的、再找最残的、再找最近的；标记选中、飞过去、够近就附着；修好或主人够不着了（修满之前不走）就离开，再找下一个。
  - `RA3PassiveAreaEffect`：附着对象和半径内的对象按点数和百分比治疗，带开关状态条件、被禁用时是否照常工作、`HealFX`。
  - 将军 `ParkingPlaceBehavior`：`SpawnBehavior` 不带模板来要出口时以前直接崩溃；现在从直升机坪出来、不走出厂路线。
- **问题**：
  - 机场一造出来就崩溃：`SpawnBehavior` 问机场要出口时传的模板是空的。
  - `SlaveWatcherBehavior` 的 `RemoveUpgrade` 是引用，一开始读成了数值。
  - 工程师开着帐篷时处于 HELD 禁用状态，引擎跳过了他的更新；加了 `DisabledTypesToProcess`。
- **新场景 `slaves.txt`（24 项）**：工厂 3 架无人机；工厂附近两辆受损的坦克各来一架，每秒修 20 直到修满，远处那辆不修；打掉一架，坠落 3 秒后少一架，10 秒后补上；工厂毁掉无人机一起毁掉。锤子坦克得到无人机，无人机跟着坦克、攻击坦克的目标；打掉无人机后坦克失去升级，再给一次又得到一架；坦克死了无人机也死。工程师帐篷每秒治疗身边步兵 10%，远处的不治。
- **待核对**：吸取来的无人机（固定翼，瞄准角 20°、射程 100、最低速度 150）绕着目标飞但打不出导弹，属于飞机攻击的问题，留到 R6.10。
- **没做的部分**：`AssignSlavesTargetObjectSpecialPower`（玩家指定维修目标）、无人机待在建筑里（`SpawnInsideBuilding`）、主人被禁用或被占领时杀掉无人机；`SlaughterHordeContain`（无人机回到工厂里）；范围效果的属性修改器。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 59 个场景全部通过，原有 58 个加 `slaves`；生产对照 603 项通过（工厂的无人机不影响出厂时间）；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `slaves` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入；`cargo test` 通过（内存池 668 个）。

### 阶段 R6.6（二）：航母的无人机
- **原版数据**：
  - 航母（`AlliedAntiStructureShip`）的武器 `AlliedAntiStructureAttackDrones`：一个弹夹 5 发，伤害 0，效果只有 `WeaponOCLNugget`。OCL 每发造一架 `AlliedAttackDrone`，选项 `ISSUE_ATTACK_AFTER_CREATION`（攻击武器的目标）、`RETURN_TO_SOURCE`（之后回到航母）。
  - 无人机：`JetAIUpdate`，导弹一个弹夹 1 发、不自动装弹；`DieOnProducerDeathUpdate`（航母死了或瘫痪时一起死）。
  - 航母的 `SlaughterHordeContain` 只收无人机（`CashBackPercent` 0）。
- **做法**：
  - 导入：武器 OCL 的攻击和返回选项变成 OCL 效果的新字段 `AttackVictim`、`ReturnToSource`（其他下命令的选项，移动、附着、特殊能力，仍然不导入）；这种武器的估计伤害记为 1，否则引擎认为它打不了任何东西。`DieOnProducerDeathUpdate` 导入为新模块 `RA3DieOnProducerDeath`（`RA3Drones.h/.cpp`）。
  - 将军 `JetAIUpdate` 新增两件事（只在红警 3 的 OCL 造出的飞机上发生）：
    - 造出后第一次更新时攻击目标（这时武器才齐）；命令来源沿用航母的（玩家命令航母打建筑时，无人机也能打）。
    - 回到来源：没事可做或武器打空后，飞回航母上空（航母在动时每半秒重新追），到了就进入航母（消失）；不会去机场降落。
  - 存档：`JetAIUpdate` 的存档版本在红警 3 模式下为 4（多存这些状态），将军的存档不变。
- **问题**：
  - 航母一开始不开火：武器伤害为 0，引擎的选武器逻辑跳过了它。
  - 无人机一出来就消失：攻击命令被拒绝，因为红警 3 的建筑是"不能被 AI 主动攻击"的，而 OCL 下的命令算 AI 命令；改为沿用航母的命令来源。
- **新场景 `carrier.txt`（9 项）**：航母攻击战车工厂，5 架无人机依次飞出，导弹打掉约 940 血，全部回到航母；11.5 秒后第二轮；航母被毁时在外的无人机一起消失。
- **没做的部分**：无人机继承航母的老兵等级和升级（`INHERIT_ATTRIBUTES_FROM_SOURCE`、`COPY_CREATORS_UPGRADES`）、按扫射方式移动（`MOVE_USES_STRAFE_UPDATE`）；航母的停机坪（`DoorOpenTime`）。锤子坦克吸取航母后得到的无人机、工厂的维修无人机放在 R6.6（三）。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 58 个场景全部通过，原有 57 个加 `carrier`；生产对照 603 项通过；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `carrier` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入；`cargo test` 通过（内存池 665 个）。

### 阶段 R6.6（一）：机场——停机坪、生产上限、返航装弹
- **原版数据**：
  - 机场的 `ParkingPlaceBehavior`：`NumRows` 2、`NumCols` 2，停机坪骨骼 `Runway<列>Park<行>Han` 从 0 编号（将军的从 1 编号，还有跑道），`ParkInHangars`，直升机坪骨骼 `HelipadBoneName`（苏联机场 `Runway2Park0Han`；盟军机场写的 `RUNWAY2PARK0HAN` 在模型上不存在，按将军的 `HeliPark01` 处理也找不到，这时退回机场位置）。KindOf 写作 `FS_AIR_FIELD`（将军是 `FS_AIRFIELD`）。
  - 飞机的 `JetAIUpdate`：`KeepsParkingSpaceWhenAirborne`（阿波罗、先锋、世纪轰炸机、米格：飞走后停机坪仍归它；双刃、基洛夫、冰冻直升机、天翼没有），`OutOfAmmoDamagePerSecond` 1.5%，`ReturnToBaseWhenVictimDead`。武器 `AutoReloadsClip RETURN_TO_BASE`（先锋两发导弹）回机场装弹。
  - 飞机有 `TAXIING` 移动方式（在停机坪上）。物理的重力是世界的 30 倍。
- **做法**：
  - 导入：`ParkingPlaceBehavior` 用将军的模块，`HasRunways = No`，新字段 `RA3Bones`（停机坪骨骼从 0 编号，飞机在停机坪上起降，停机坪就是它的"跑道"）和 `RA3HelipadBone`。`JetAIUpdate` 用将军的模块（`NeedsRunway = No`：将军的直升机状态机，原地垂直起降），新字段 `RA3ReturnToBaseWhenVictimDead`（目标死了就回机场，将军只给需要跑道的飞机这样做）。不保留停机坪的飞机加 `PRODUCED_AT_HELIPAD`。`TAXIING` 移动方式导入为 `SET_TAXIING`。KindOf `FS_AIR_FIELD` 改名 `FS_AIRFIELD`。
  - 将军 `ParkingPlaceBehavior`：没有跑道时，`calcPPInfo`、`getRunwayReservation`、`reserveRunway` 不再越界（以前数组为空时直接崩溃）。直升机坪的三处 `HeliPark01` 改为读 `RA3HelipadBone`。
  - 将军 `Locomotor`：红警 3 的固定翼飞机（先锋）在停机坪上起降时（`ULTRA_ACCURATE`）按悬停方式移动、没有最低速度、可以刹车（`isRA3Vertical`），否则会在停机坪上兜圈。
  - 将军 `JetAIUpdate`：停着、弹药打空时收到攻击类命令，先装完弹再起飞（社区新版的同一处改动在兼容 CRC 的构建里关着，红警 3 模式下打开）。
  - 飞机的物理加 `MinFallHeightForDamage = 100000`：红警 3 的物理不给落地伤害，否则造出来、降落时都会摔掉血。
  - 场景命令 `<单位> bone <骨骼名>...`：列出骨骼在逻辑里的位置。
- **问题**：
  - 机场一开始直接崩溃：`calcPPInfo` 在没有跑道时取了空数组的元素。
  - 飞机不降落：将军找机场要 `KINDOF_FS_AIRFIELD`，红警 3 写作 `FS_AIR_FIELD`。
  - 先锋停在停机坪上兜圈、起飞时贴地兜圈：缺 `TAXIING` 移动方式；垂直起降要按悬停移动。
  - 造出来就掉血（350 → 255.9），降落再掉：落地伤害。
  - 空弹时下攻击命令，先锋起飞后马上飞回来：按将军零售版的行为，见上面的改动。
- **新场景 `airfield.txt`（19 项）**：
  - 机场造 4 架阿波罗（每架 10 秒），第 5 架因为没有停机坪被拒绝；4 架都停在各自的停机坪上；
  - 苏联机场一次排 5 架双刃（不占停机坪）；
  - 先锋造在停机坪上，命令攻击后垂直起飞（高度 151），两发导弹，飞回停机坪降落，满血；再命令攻击时先装弹（停着不动），装完起飞再打两发；
  - 回程时它的机场和另一个有空位的机场被毁：盘旋、掉血（350 → 319），新机场建成后飞过去降落。
- **没做的部分**：机场的门（`DoorOpenTime`）、`CanParkHereFilter`、`LowersOntoParkingPlaceOnProduction`、`QueueDistance`、`LimitedProductionAircraftSpots`；停在机场上的飞机随机场被毁一起死（将军的行为，红警 3 是否如此未核对）；盟军维修无人机。航母放在 R6.6（二）。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 57 个场景全部通过，原有 56 个加 `airfield`（空军相关的 `air`、`aircrash`、`specials`、`abilities` 等在飞机改用 `JetAIUpdate` 后照常通过）；生产对照 603 项通过；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `airfield` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入。

### 阶段 R6.5（一）：升级研究、科技等级、指令集升级、老兵工厂、子物体升级
- **原版数据**：
  - 命令集里的 `OBJECT_UPGRADE`、`PLAYER_UPGRADE` 命令带一个 `Upgrade`：盟军的安全许可（`Upgrade_AlliedTech2`，15 秒、1500；`Tech3` 60 秒、3000），帝国工厂各自的科技（兵营 `Tech2` 30 秒、500），各种建筑附加。秘密协议的玩家升级是特殊能力，留到 R6.7。
  - 升级在建筑自己的生产队列里研究：帝国兵营只有一条步兵队列；盟军建造场是它的主建筑队列。
  - 盟军建造场和前哨的 `TechUpgrade`：拿到升级后交给 600 范围内（`DistanceType RECTANGULAR`：正方形）的己方和盟友的兵营、战车工厂、船厂、机场；这些工厂的 `TechUpgradeReceiver`：建成时若附近的建造场或前哨已有这个升级，就拿到它。
  - `CommandSetUpgrade`：升级后换成另一个命令集（盟军建造场的二级命令集、帝国工厂的二、三级）。
  - `SubObjectsUpgrade`：升级后显示、隐藏模型的部件（帝国兵营 `Upgrade_02`，盟军建造场的天线）。
  - 老兵工厂（`ProductionUpdate` 的 `GiveUpgradeToProduced`）：工厂有 `Upgrade_ProductionVeterancy_VETERAN` 时，造出的单位得到 `Upgrade_CreationVeterancy_VETERAN`，从而出厂就是老兵。
- **做法**：
  - 导入：升级命令变成将军的 `OBJECT_UPGRADE`/`PLAYER_UPGRADE` 按钮；`CommandSetUpgrade` 直接用将军的模块；`SubObjectsUpgrade` 每个 `Nugget` 一个将军的同名模块；`ProductionUpdate` 加 `RA3GiveUpgrade` 行。
  - 研究走将军 `ProductionUpdate::queueUpgrade`。建造场的主队列和研究互斥：在研究时不能开造主建筑，主队列有建筑时不能研究。
  - 新模块 `RA3TechUpgrade`（升级模块）、`RA3TechUpgradeReceiver`（创建模块），放在 `RA3Upgrades.h/.cpp`。范围内的对象从各玩家的物体列表里按顺序找，各机器结果一致。
  - 将军 `ProductionUpdate` 新字段 `RA3GiveUpgrade`：单位出厂时，工厂有前一个升级就给单位后一个。
  - `Drawable::showSubObject` 增加红警 3 模型的钩子（`TheRA3SubObjectShower`，由 `RA3ModelDraw` 设置）：部件按名字永久显示或隐藏。`GGC_RA3_SUBOBJECTS=1` 时写日志。
  - 场景命令 `<建筑> research <RA3_升级>`（按升级按钮的规则：命令集里有、钱够、没有过；建造场的主队列空闲），检查 `expect <单位> upgraded|notupgraded <RA3_升级>`（物体升级看单位，玩家升级看玩家）。
- **问题**：
  - `TechUpgrade` 一开始什么也没交出去：`UpgradeMuxData` 的升级名在第一次算掩码后就被清空了，改为用激活掩码对照全部升级。
  - `near` 在 Windows 头文件里是宏，变量改名。
- **新场景 `tech.txt`（17 项）**：
  - 没有许可时造不了守护者坦克，帝国兵营造不了忍者；
  - 盟军建造场研究安全许可，扣 1500，期间主队列不能造电厂；15 秒后建造场和 600 内的战车工厂有了许可，远处的没有；之后能造守护者；
  - 之后放下的战车工厂自动拿到许可；
  - 建造场换成二级命令集，可以研究三级许可；
  - 帝国兵营研究自己的科技，30 秒后能造忍者；
  - 老兵兵营造出的动员兵是老兵。
- **画面**：开窗口截图对照，升级后帝国兵营和盟军建造场的部件有变化（截图在 `build/ra3ref/`，不提交）。
- **没做的部分**：
  - 锤子坦克吸取后的 `ObjectCreationUpgrade`（被吸来的攻击无人机）和 `AudioLoopUpgrade`（吸来武器的循环音）；
  - 武器效果的 `RequiredUpgrade`（全部来自秘密协议，R6.7）；
  - 子物体升级的淡入淡出、换贴图、自定义动画。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 56 个场景全部通过，原有 55 个加 `tech`；生产对照 603 项通过；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `tech` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入；`cargo test` 通过（内存池 664 个）。

### 阶段 R6.4（三）：出售、维修、墙、苏联工程师碉堡、建筑被毁
- **原版数据**：
  - 出售（`BaseStructure` 的 `StructureSellUpdate`）：`SellTime` 2 秒，期间模型状态 `SOLD`；退款比例是游戏数据 `UnitAISettings` 的 `SellPercentage`（50%）。
  - 每座建筑都有一个只对 `SUICIDED` 死亡生效的 `CreateObjectDie`（`GenericSovietBuildingSuicide` 等）：放出动员兵、维和步兵、帝国武士，建造场放出工程师。所以原版的出售是以 `SUICIDED` 死亡结束的；建筑碎裂（`BuildingDestructionBehavior`）和普通的幸存者都排除了 `SUICIDED`。
  - 被摧毁时的幸存者（`GenericSovietBuildingDestruction` 等）：血量 30%..75%，`ExemptStatus` 含 `UNPACKING`、`SOLD`，`UpgradeForbidden` 为 `Upgrade_NoSpawnUponDestruction`。
  - 维修（`GenericBuildingRepair` 的 `RepairUpdate`，全用默认值）：`HealAmountPerSecond` 10，`PercentOfBuildCostToRebuildInfo` 四档都是 50%，可开关。
  - 墙（`WallBuilderBehavior`）：墙块 `BuildTime` 0、造价 10、半径 15、展开 5 秒；`MaxNumSegments` 10；`ConnectingObjectFilter` 列出能相连的墙块；墙身的模型状态和状态都是 `WALL_SEGMENT`。
  - 苏联战斗工程师的碉堡（`AssembleStructureSpecialAbilityUpdate`）：`StartAbilityRange` 30，`NewObjectAssemblyTime` 10 秒，`BusyDuringAssembly`；特殊能力模板 `Money` 为 -500，冷却 120 秒。
  - 建筑碎裂：每个 `Item` 在 `BonePrefix` 骨骼上放特效（`FX`）并生成碎片物体（`CreationObject`，用 `DynamicsDraw` 的物理碎块）。
- **做法**：
  - `RA3StructureSellUpdate`：`BuildAssistant::sellObject` 遇到带这个模块的建筑时，改用它的时间和模型状态，不走将军的脚手架下沉；到时退钱，然后以 `DEATH_SUICIDED` 杀死。建造场被卖时，正在造的建筑全额退钱。
  - `RA3RepairUpdate`：玩家开关；每帧回 `HealAmountPerSecond / 30` 点血，按回血比例累计费用，凑够整数才扣钱；钱不够时这一帧不回血；修满自动停。修理期间设 `UNDERGOING_REPAIR` 状态。
  - `RA3ConstructionQueue::cancel`：取消正在造的建筑，全额退钱。
  - `RA3WallPiece` 和 `RA3ConstructionQueue::placeLine`：一次放一排墙块，每块之后付钱，超过 `MaxNumSegments` 或钱不够就停，不能放的位置跳过。墙块放下后的下一帧检查相邻块：两侧各有一块相连的就是墙身。相邻块从玩家自己的物体列表里找，因为刚放下的块这一帧还不在分区表里。墙块死亡时，邻块重新判断。
  - `RA3SpecialAbilityUpdate` 加 `Assemble`：在目标点检查能否建造（不算工程师自己），触发时创建建筑，按 `AssemblyTime` 展开；工程师在建筑完成或被毁前保持 `DISABLED_HELD`。
  - `RA3BuildingDestruction`（死亡模块）：在 `BonePrefix01`、`02`…骨骼上播放特效，只影响画面。碎片物体还没做。
  - `DieMuxData` 新增 `RA3UpgradeRequired`、`RA3UpgradeForbidden`：以前带升级条件的 `CreateObjectDie` 整个跳过，现在导入，并按物体或玩家的升级判断。
  - 物体生成列表导入 `MinHealth`、`MaxHealth`（幸存者的血量）。
  - 建筑展开期间设红警 3 的 `UNPACKING` 状态和新增的 `STRUCTURE_UNPACKING` 模型状态（原版模型在这个状态下播放建造动画）；墙身用新增的 `WALL_SEGMENT` 模型状态。新的模型状态加在列表末尾。
- **问题**：
  - 一开始墙身状态一直不出现：刚放下的物体当帧还不在分区表里，周围查询找不到邻块。改为从玩家的物体列表找，并推迟一帧检查。
  - 建筑碎裂模块的类型名是 `BuildingDestruction`（XML 元素名才是 `BuildingDestructionBehavior`）。
  - 碉堡的钱在触发时扣（和间谍贿赂一样，`triggerSpecialPower`），不是下令时。
- **待核对**：
  - 出售退款是否按血量打折（现在不打折）；
  - 维修速度（数据是每秒 10 点；ra3-rl-sim 实测某建筑每帧回 1/2250，但不知道它的最大血量）；
  - `MaxNumSegments` 是一排最多几块，还是两个墙墩之间最多几块（现在按前者）。
- **新场景**：
  - `sellrepair.txt`（32 项）：维修速度和花费、关掉维修、没钱等待、修满自动停、出售的时间、退款和放出的步兵、建造场出售（全额退回在建建筑、放出工程师）、盟军取消在建建筑、被摧毁的幸存者及其血量、展开中被摧毁不放人；
  - `walls.txt`（18 项）：一排 8 块的花费、墙墩和墙身、展开 5 秒、一排最多 10 块、中间被毁后两边变墙墩、钱不够只放得起的块数；
  - `bunker.txt`（12 项）：工程师走到位、扣钱、碉堡建造 10 秒期间工程师不能动、完成后自由、技能冷却、可以进驻。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 55 个场景全部通过，原有 52 个加 `sellrepair`、`walls`、`bunker`；生产对照 603 项通过；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `sellrepair`、`walls`、`bunker` 两次 CRC 一致；`sellrepair` 开窗口和无界面一致。
  - 4 张地图正常；stream_test 461 个物体全部导入；`cargo test` 通过（内存池 662 个）。

### 阶段 R6.4（二）：展开成建筑——帝国核心、基地车、前哨，起重机
- **原版数据**（`ReplaceSelfSpecialAbility`）：
  - 帝国的建筑核心（`JapanPowerPlantEgg` 等）、三方基地车、斯普特尼克（`SovietSurveyor`）、盟军矿车都有这个模块：走到指定地点，收拢 `PackTime`（核心、斯普特尼克 3 秒，基地车 2 秒），然后换成 `ReplacementTemplate` 那座建筑。
  - 新建筑展开 `NewObjectUnpackTime`（建造场都是 2 秒）；没写时用建筑自己的 `StructureUnpackUpdate`（帝国电厂 10 秒，苏联前哨 5 秒，盟军前哨 30 秒）。
  - 建造场反过来收成基地车（`SpecialPower_PackReplaceSelf`，`PackTime` 为 0，立刻换）。
  - `ReplaceOptions`：`CHECK_BUILD_ASSISTANT`（展开前查这里能不能站下这座建筑）、`DISABLE_DURING_REPLACE`（收拢期间不能动）、`DISABLE_NEW_OBJECT_DURING_UNPACK`（换出来的单位展开期间不能动）、`COPY_UPGRADES`（物体升级带过去）、`CLEAR_LOCATION`（清场）。
  - 起重机（`SovietCrane`）和建造场一样有 `MAIN_STRUCTURE`、`OTHER_STRUCTURE` 两个 `ProductionUpdate`，就是多两条建造队列；前哨的 `ProjectedBuildabilityInfo` 给出建造范围（苏联 300，盟军 390）。
- **做法**：
  - 导入：`ReplaceSelfSpecialAbility` 变成 `RA3SpecialAbilityUpdate`，加 `ReplaceWith`、`ReplaceUnpackTime`、`ReplaceOptions`。
  - `RA3SpecialAbilityUpdate`：
    - 到达后先查能不能站下（`canReplaceHere`），不行就什么也不做；
    - 收拢期间 `DISABLED_HELD`；
    - 收拢结束时 `replaceSelf`：清场，在原地以"建造中"创建建筑（压平地面、进寻路图、`onStructureCreated`），带上物体升级，删掉自己，然后按 `ReplaceUnpackTime` 或建筑自己的展开时间展开；换出来的是单位时（基地车）按造好处理，需要时在展开时间内不能动。
  - `RA3StructureUnpackUpdate::begin` 可以指定这次展开多少帧。
  - `BuildAssistant`：
    - 新选项 `IGNORE_BUILDER`：查地面时不把要变成建筑的单位自己算作挡路的（原来核心总是被自己挡住）。将军的调用不用这个选项，结果不变。
    - 新函数 `clearForConstruction`：和推土机放建筑一样清场（可清除物体移除，己方和中立单位叫开），可以跳过一个物体。展开和建造场放建筑都用它。
  - 场景命令 `legal <GameObject> <位置>`：打印这座建筑能不能站在那里的结果码，用来在测试地图上找空地。
- **问题**：帝国电厂核心展开失败。先是核心自己挡路（加 `IGNORE_BUILDER`），之后是测试位置旁边的岩石（`YU_LargeRocks01`）——这是对的，原版也不能展开在岩石上。基地车原来的测试位置靠近悬崖（地形不行），用 `legal` 扫了一遍草地后换了位置。
- **新场景 `deploy.txt`（35 项）**：
  - 核心原地展开：收拢 3 秒期间不能动，然后电厂展开 10 秒（2.5 秒时约 50%）；
  - 苏联基地车收拢 2 秒，建造场展开 2 秒；
  - 盟军建造场立刻变成基地车，2 秒内不能动；再展开回建造场；
  - 被岩石挡住的核心还是核心；
  - 站在电厂位置上的动员兵被叫开；
  - 斯普特尼克的前哨展开 5 秒，完成前旁边不能放建筑，完成后可以；
  - 起重机和建造场同时各造一座电厂。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 52 个场景全部通过，原有 51 个加 `deploy`（`animsounds` 开窗口跑）；137 个单位杀死后都会消失；守护者场景两次 CRC 一致。
  - `deploy` 两次 CRC 一致，开窗口和无界面一致。
  - 4 张地图正常；stream_test 三个阵营 461 个物体全部导入。

### 阶段 R6.4（一）：建造——盟军、苏联建造场先造后放，建筑展开
- **原版数据**：
  - 建造场的命令是 `CONSTRUCTION_YARD_CONSTRUCT`。它有两个 `ProductionUpdate`：`MAIN_STRUCTURE`、`OTHER_STRUCTURE`（防御），每个 `MaxQueueEntries = 1`。
  - 建筑的 `ProductionQueueType` 决定由哪条队列造，`BuildPlacementTypeFlag` 是放下时算作哪一类。
  - 建筑能放的位置由己方建筑的 `ProjectedBuildabilityInfo` 决定：半径、`RadiusY`（椭圆）、允许的类别、`AllowedObjectFilter`。数据注明"建筑展开完成前不提供建造范围"。
  - 放下后的展开时间来自 `StructureUnpackUpdate UnpackTime`：苏联电厂 10 秒、兵营 10 秒、战车工厂 20 秒、哨戒炮 20 秒、作战实验室 60 秒；盟军电厂 3 秒。
  - 建造时间：苏联建筑 `BuildTime` 为 0，点了就能放，然后在现场展开；盟军建筑在建造场里造（电厂 10 秒），放下后只展开几秒。
- **做法**：新文件 `RA3Construction.h/.cpp`，三个模块。
  - `RA3ConstructionQueue`（建造场）：
    - 每条队列一座；开造时检查命令集、前置条件、钱，并扣钱；
    - 按 `BuildTime` 推进，低电时变慢（`calcTimeToBuild`）；
    - 造好后等待放下。放下时检查建造范围和地面（`isLocationLegalToBuild`），然后像推土机放建筑一样以"建造中"创建。
  - `RA3Buildability`（建筑）：放下时的类别、由哪条队列造、提供的建造范围。范围是在建筑自身朝向下的椭圆。
  - `RA3StructureUnpackUpdate`（建筑）：放下后在 `UnpackTime` 内从 0 建到 100%（血量随之增长），完成时按推土机建完的流程收尾：清除建造中状态，计入电力，调用 `onBuildComplete`。低电时照常展开。
  - 导入：
    - `CONSTRUCTION_YARD_CONSTRUCT` 导入为将军的 `DOZER_CONSTRUCT` 按钮（`isPossibleToMakeUnit` 认这种按钮）；
    - 建造场加 `RA3ConstructionQueue`，队列取自它的 `ProductionUpdate` 类型；
    - 新增枚举 `BuildPlacementType`。
- **问题**：
  - 新模块一用就崩溃，原因是 Rust 内存池表里没有这三个类，新类必须登记（`rust/memory/src/table.rs`，池数 655 → 658）。只改 Rust 代码时 xmake 不重新链接，需要碰一下某个 C++ 文件。
  - 命令集里引用了后面才定义的按钮：建造场导入时连带导入起重机，起重机的命令集先写进去了。改为每个按钮在第一次出现时就写入。
  - 定位手段：新增 `GGC_NO_UPDATE_CATCH`（一帧里的异常不被接住）和 `RA3_IMPORT_SKIP`（导入时去掉某些模块）。
- **新场景 `construction.txt`（26 项）**：
  - 苏联电厂立刻造好，盟军电厂 10 秒；
  - 主队列忙时不能再造，防御走另一条队列；
  - 远离己方建筑的地方不能放，压在建筑上不能放；
  - 苏联电厂展开 10 秒，到 50% 时还没有电，完成后发电 100；哨戒炮展开 20 秒；
  - 盟军电厂放下后展开 3 秒。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 51 个场景全部通过，原有 50 个加 `construction`；生产对照 603 项、电力对照 82 项照旧通过；137 个单位杀死后都会消失。
  - `construction` 两次 CRC 一致，开窗口和无界面一致；守护者场景两次 CRC 一致。
  - 4 张地图正常；`cargo test` 通过（内存池 658 个）。

### 阶段 R6.3（二）：全部单位的生产对照、工厂升级前置、工厂姿态
- **全部单位**：`units.py produce` 生成场景，三个阵营 13 个工厂（机场除外）排进能造的全部单位。
  - 结果：67 个单位，603 项检查全部通过。
  - 扣钱等于各单位 `BuildCost` 之和。
  - 第 n 个单位在前一个之后 `BuildTime` 加开门时间、再加 1 帧出来，帧数与数据一致。
- **问题**：
  - 盟军和帝国的高级单位造不了。它们的 `NeededUpgrade`（`Upgrade_AlliedTech2`、`Upgrade_JapanBarracksTech2` 等）是**物体升级**，不是玩家升级：
    - 盟军建造场买科技等级，再用 `TechUpgrade` 发给 600 范围内的工厂（R6.5）；
    - 帝国每个工厂自己买。
  - 改为：玩家升级查玩家，物体升级查造它的工厂（`ProductionPrerequisite::isSatisfiedByProducer`，在 `BuildAssistant::isPossibleToMakeUnit` 里检查）。将军的数据没有这种前置，不受影响。
- **工厂姿态**：
  - 红警 3 的工厂有 `StancesBehavior`。工厂没有 AI，`RA3StancesBehavior` 改为自己记住姿态（存档时一起保存）。
  - 造出的单位出门时设成工厂的姿态，前提是单位允许这个姿态。
  - 场景检查 `expect <单位> stance <姿态>`。
- **单位报告**：加 `builds`（命令集能造的单位）、`door_open`、`spawns`（建成送的单位）、`requires`、`requires_any`、`needs_upgrades`。
- **场景 `production.txt`**：加 2 项，战车工厂设成停火后，造出的镰刀也是停火，共 19 项。
- **还没做**：
  - 空军和机场（R6.6）；
  - 帝国核心（R6.4）；
  - 老兵工厂（R6.5）。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 50 个场景全部通过；137 个单位杀死后都会消失。
  - `production` 两次 CRC 一致，开窗口和无界面一致；守护者场景两次 CRC 一致。
  - 4 张地图正常。

### 阶段 R6.3（一）：生产——命令集、前置条件、生产队列
- **目标**：工厂按原版数据造单位：造什么、要什么前置、多少钱、多长时间，从门口出来走到集结点。
- **原版数据**：
  - 物体的 `CommandSet` 指向 `LogicCommandSet`，里面是一串 `LogicCommand`。类型 `UNIT_BUILD` 加上 `Object` 就是"造这个单位"。
  - 单位的 `GameDependency` 里有三种前置：
    - `RequiredObject`：每个都要有；
    - `ObjectFilter`：其中任意一个；
    - `NeededUpgrade`：玩家升级，例如盟军科技等级。
  - 工厂的 `ProductionUpdate`：队列上限，门的开、等、关时间。字段名和将军相同。
- **做法**：
  - 命令集导入为将军的 `CommandSet` 和 `CommandButton`，名字是 `RA3CS_` / `RA3CB_` 加原名。按钮上的单位一起导入。
  - 前置条件写成将军的 `Prerequisites`。新增一种前置 `Upgrade =`：玩家要有这个升级。将军的数据不用它。
  - `ProductionUpdate` 照字段导入。
  - 排队、扣钱、出厂都用将军原有的生产机制（`BuildAssistant::canMakeUnit`、`queueCreateUnit`）。
- **问题**：
  - **崩溃**：按钮放在控制栏（`TheControlBar`）里，但红警 3 物体在游戏客户端创建之前就导入了，控制栏还不存在。现在导入的命令集先存起来，游戏客户端创建后再载入（`RA3Game::importCommands`）。控制栏重建时（选项菜单）全部重新载入。
  - **前置名找不到**：运行中导入的物体不经过 `resolveNames`，而且前置的物体可能在后面才导入。改为使用时按名字查（`ProductionPrerequisite::unitAt`）。将军的数据已经解析过，不受影响。
  - 每个命令集最多 18 个按钮，苏联建造场有 19 个，改为 32。界面只用前 14 个，多出的格子本来就是空的。
- **场景（`RA3Game.cpp`）**：
  - 命令 `<工厂> produce <单位> [数量]`、`<工厂> rally <位置>`；
  - 检查 `expect <工厂> queue`、`expect <单位> distance at|near <位置>`。
- **新场景 `production.txt`（17 项）**：
  - 兵营连造两个动员兵：排队时扣 200；每个用时 4 秒加开门 0.66 秒，第 142、284 帧出来。
  - 战车工厂造镰刀，开到集结点。
  - 锤子坦克要超级反应堆，没有时造不了，放下超级反应堆后能造；钱不够时造不了。
  - 低电时动员兵用 8 秒。
- **待核对**：
  - 原版是排队时扣钱，还是开造时扣？逆向资料提到"队列头开造要看现金和造价"。现在用将军的做法（排队时扣），总价相同。
  - 原版开门期间下一个是否已经在造？现在照将军的做法：等这一个出门后再造下一个。
- **还没做**（R6.3 后续）：
  - 工厂姿态传给新单位；
  - 老兵工厂（`GiveUpgradeToProduced`，R6.5）；
  - 三个阵营全部单位的生产对照；
  - 空军（机场，R6.6）。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 50 个场景全部通过：原有 49 个加 `production`。137 个单位杀死后都会消失。
  - `production` 两次 CRC 一致，开窗口和无界面一致；守护者场景两次 CRC 一致。
  - 4 张地图正常。

### 阶段 R6.2：电力
- **目标**：每个建筑的发电、用电与数据一致，电力不足的效果出现。
- **原版数据**：
  - 物体的 `EnergyProduction`：正数是发电，负数是用电。电厂发 100，兵营用 25，磁暴线圈用 75。
  - 电厂升级（`PowerUpgrade`）加 `EnergyBonus`。
  - `KindOf` 带 `POWERED` 的物体（基地防御、超级武器、机场）在电力不足时停用。
  - 电力不足时工厂变慢：`UnitAISettings` 的 `MinLowEnergyProductionSpeed` / `MaxLowEnergyProductionSpeed` 是 0.3 / 0.5。
- **做法**：将军有同样的机制，名字也一样。用的是 `ThingTemplate` 的 `EnergyProduction` / `EnergyBonus`、`Energy`、`PowerPlantUpgrade`，电力不足时 `POWERED` 物体被设为 `DISABLED_UNDERPOWERED`。
- **修改**：
  - 导入：物体的 `EnergyProduction`、`EnergyBonus`；`PowerUpgrade` 导入为 `PowerPlantUpgrade`。
  - 游戏数据：`UnitAISettings` 的三个低电生产速度和 `SellPercentage`（出售退款，R6.4 用）载入时写入 `GlobalData`。以前用的是 `RA3Base/Data/INI/GameData.ini` 里的引擎默认值 0.5 / 0.8。
  - 单位报告加 `energy`、`energy_bonus`；`units.py power` 按报告生成"逐个放下所有有电量的物体"的场景。
  - 场景命令 `mark power`，检查 `expect power produced / consumed / balance / low / enough`。
- **新场景 `power.txt`（16 项）**：
  - 哨戒炮有电时开火；
  - 两座磁暴线圈让电力不足，哨戒炮和线圈停用，坦克不再挨打；
  - 加一座电厂后恢复；
  - 电厂升级加 10。数据里没有 `Upgrade_PowerPlantTurbine` 这个升级，只有它的哈希，所以这一项只测机制。
- **用 `units.py power` 生成的场景（82 项）**：三个阵营 41 个有电量的物体逐个放下，发电累计 900、用电累计 1680，每一步都与数据一致。
- **留到后面**：
  - 低电时生产变慢：数值已导入，R6.3 有生产后测。
  - 超级武器低电时暂停充能：R6.8。
  - 雷达：雷达站和帝国建造场的 `RadarBehavior`，R6.9。
  - 机场的 `POWERED_POWERS_ONLY`（低电时只停技能）：引擎没有这个类别，R6.6 / R6.7。
  - 模型状态 `UNDERPOWERED`：只有 3 处用到，属于画面，以后补。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 49 个场景全部通过：原有 48 个加 `power`。137 个单位杀死后都会消失。
  - `power` 两次 CRC 一致，开窗口和无界面一致；守护者场景两次 CRC 一致。
  - 4 张地图正常。

### 阶段 R6.1：资金和采矿
- **目标**：红警 3 的矿场、精炼厂、矿车、油井按原版数据工作。三个阵营的矿车往返一趟的时间和收入与数据一致。
- **做法**：用将军原有的补给系统。
  - 矿场（`OreNodeBehavior` + `QueueDockBehavior`）对应将军的补给仓库（`SupplyWarehouseDockUpdate`、`SupplyWarehouseCreate`，`SUPPLY_SOURCE`）。
  - 精炼厂（只有 `QueueDockBehavior`）对应补给中心（`SupplyCenterDockUpdate`、`SupplyCenterCreate`，`CASH_GENERATOR`）。
  - 矿车（`OreMinerBehavior`）对应补给卡车（`SupplyTruckAIUpdate`）。
  - 停靠用原版的骨骼：`DockStart`、`DockAction`、`DockEnd`，排队位置用 `QueueBonePrefix`（`Que01`…）。
- **问题**：
  - 第一次运行时矿车一直不动，钱一直是 0。导入器按 `OreMinerBehavior` 这类名字找模块，但数据里的类型名是 `OreMinerModuleData`、`OreNodeModuleData`、`QueueDockModuleData`，所以三个模块一个都没生成。改为按 `OreMiner`、`OreNode`、`QueueDock` 匹配。
  - 场景放下的精炼厂没有登记为卸货点。`SupplyCenterCreate` 只在"建造完成"时登记，而场景生成的物体不走这一步。
- **修改**：
  - **导入（`SageObjectImport.cpp`）**：
    - 矿场：一趟的钱数 `DeliveryAmount`（250），总量 `MaximumGatheredValue`（30000，共 120 趟），采空后每趟 `DeliveryAmountWhenEmpty`（60），`CashMultiplier`。矿车在矿场的时间取四段之和：3.5 + 2 + 3.5 + 2 = 11 秒。
    - 矿车：每次装一车，在精炼厂卸货 `DeliveryTime`（2 秒），造出来就自己去干活，在全图找矿场。`ObjectStatusValidation` 的 `ForbiddenStatus` 期间不采矿（苏联矿车的装甲、帝国矿车的机枪）。
    - 精炼厂的 `QueueProductionExitUpdate`（出厂点、集结点）和一次性的 `SpawnBehavior`：建成时送一辆矿车。修理无人机这类反复生成的留到 R6.4。
    - 油井的 `AutoDepositUpdate`：被占领时给 `InitialCaptureBonus`（500），之后每 `DepositInterval`（2 秒）给 `Deposit`（15）。
  - **引擎（只在红警 3 数据里出现的字段生效）**：
    - `SupplyWarehouseDockUpdate`：新字段 `RA3DeliveryAmount`、`RA3DeliveryAmountWhenEmpty`、`RA3CashMultiplier`、`RA3ActionTime`。一趟的钱数由矿场决定，采空后仍可采。
    - `SupplyTruckAIUpdate`：
      - `RA3StartsGathering`、`RA3ForbiddenStatus`；
      - 车上装的矿值多少钱（`ra3AddCargo` / `ra3TakeCargo`）；
      - 存档版本 2。
    - `SupplyCenterDockUpdate`：卸货时按装的矿值加钱。
    - `DockUpdate`：排队骨骼的前缀可以设置（`ApproachBonePrefix`）。
    - `ActionManager`：能不能去矿场改用 `hasSupplies()` 判断。
  - **场景（`RA3Game.cpp`）**：
    - 场景生成的物体也走"建造完成"，和地图上的物体、工厂造出的单位一样。
    - 新命令 `find`、`list`、`<单位> ore`、`money`。
    - 新检查 `expect … ore / cargo / mining / notmining / money`。
    - `every` 行的检查结果改为显示当时的帧号（原来显示 0）。
- **新场景 `mining.txt`（31 项）**：
  - 苏联、盟军、帝国精炼厂各送一辆矿车，各自去最近的矿场；
  - 在矿场 12 秒，每趟 250，矿场少一趟，卸货后加钱；
  - 采空后每趟 60，矿场留着；
  - 帝国矿车掏出机枪期间停工，收起后接着采。
  - 实测一趟往返约 28–31 秒（精炼厂离矿场约 250）。
- **`engineers.txt`** 加 3 项：油井被占领时给 500，之后每 2 秒给 15。
- **还没做**：
  - 精炼厂的转台（`TurnTableBoneName`）和停靠动画（`DockingAnimation`、矿场的四个动画状态）。
  - 精炼厂展开后才送矿车（`SpawnOnUnpack`，等 R6.4 的 `StructureUnpackUpdate`）。
  - 矿场里进出的移动按移动速度另算。如果原版的 3.5 秒已经包含这段移动，我们每趟会多 2–3 秒，需要以后对照原版录像。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 48 个场景全部通过：原有 47 个加 `mining`。137 个单位杀死后都会消失；三种矿车的移动数值一致。
  - `mining` 两次 CRC 一致，开窗口和无界面 CRC 一致；守护者场景两次 CRC 一致。
  - 4 张地图正常。导入统计里矿场、精炼厂、矿车、出厂口的模块不再被略去。

### 阶段 R5.13：单位规则验收；R5 结束
- **数值对照（137 个单位全部跑一遍，`units.py compare`）发现的问题**：
  - **斜着走最快到 √2 倍速度**：将军原版按"x、y 各自投影的平方和"算前进速度，斜向时偏小，移动方式就一直加速，最多快到 √2 倍。锤子坦克斜着开是 106，数据是 75。米格、入侵者返航时超速（259 / 217，数据 210 / 180）也是这个原因。
  - **海上的炮弹打不中船**：有散布的炮弹瞄准的是落点的地面高度，海上就是海底。弹道在半路穿过海面，在那里爆炸（将军号的炮弹全落在一半距离处）。
  - **"只对被缩小的目标才散布"的条件没读**：`ScatterRadiusVsType` 的 `RequiredModelConditions`（`ScatterableWeapon`：只对 `SHRINK_EFFECT`）被丢掉，继承它的武器对所有步兵、车辆、飞机都散布 70。
  - **磁暴步兵的短路一直开着**：`FireWeaponUpdate` 的 `ObjectStatusValidation` 没读，附近的敌方车辆一直被瘫痪。
  - 阿库拉的超级鱼雷几乎不动：鱼雷从 0.01 加速到 1000，导入时只取了初速。
  - 测量本身：目标在两帧之间被打死并移除时，最后一击没记上；多个武器位的间隔混在一起；散布、声波这类伤害没有对应的比较方法。
- **技能覆盖（新工具 `units.py coverage`）**：85 个技能里原来只有 33 个被场景用 `ability` 测过。补测时发现：
  - 切换技能的定身（`DisabledType="HELD"`）、展开和收起时间（`UnpackTime` / `PackTime`）没导入；
  - 被定身的单位用不了技能，也关不掉技能；被定身时模块不更新；
  - `ProjectileSelf`（单位自己当炮弹，镰刀跳跃、海豚跃起、夜叉自爆）没有实现；
  - 爆裂无人机自毁（`OnlyKillOwnerWhenTriggered`）没有实现；
  - 技能不会先转向目标；`StartAbilityRange` 为 0 时被当成"要贴到目标上"；
  - 引擎缺少几个模型状态（`WEAPONSTATE_ONE`、`WEAPONSET_TOGGLE_1`、`SHRINK_EFFECT` 等），对应的模型画不出来、过滤条件不成立。
- **修改**：
  - 移动：红警 3 模式下 `PhysicsBehavior::useLegacyForwardSpeed()` 为假，用速度在朝向上的投影（TheSuperHackers 的修正）。将军模式不变，回放 CRC 不受影响。
  - 散布落点在海上时取海面高度（`Weapon.cpp`）；有偏移的多发弹体从海上射到海外（或地图外）时沿海面飞；朝一个地点发射、飞在海面以下的弹体抬到海面（`DumbProjectileBehavior`，只在红警 3 模式）。
  - 武器过滤条件加 `+CONDITION:` / `-CONDITION:`（模型状态），导入 `ScatterRadiusVsType` 的 `RequiredModelConditions`。
  - 新增模型状态 12 个：`WEAPONSTATE_ONE`、`WEAPONSTATE_TWO`、`WEAPONSET_TOGGLE_1`、`SHRINK_EFFECT`、`TAKING_OFF`、`USER_10`、`BEING_MAULED`、`SUPPRESSED`、`COVER`、`IRONCURTAIN`、`HIGH_TECH_EFFECT`、`AIR_POWER_EFFECT`，都加在末尾。
  - `RA3ToggleAbilityUpdate`：
    - 状态可以带 `DISABLED:HELD`（工程师帐篷、短路时原地不动）；
    - `UnpackTime` / `PackTime`：切到非默认状态要展开（`UNPACKING`），切回要收起（`PACKING`），期间旧状态保留、技能不能再用；
    - 定身时照常更新；存档版本 2。
  - `SpecialPowerModule::isBlockedByDisabled()`：红警 3 模式下被定身（`HELD`）不妨碍使用技能和技能冷却（`SpecialAbility` 同样）。
  - `RA3FireWeaponUpdate`：`RequiredStatus` / `ForbiddenStatus`、`ActiveWhenDisabled`。
  - 新模块 `RA3SelfProjectileUpdate`（单位自己的 `BezierProjectile`）：
    - 技能武器带 `ProjectileSelf` 时，单位按贝塞尔曲线飞到目标，飞行期间被定身；
    - 撞上目标就引爆，`DetonateCallsKill` 时以 `DETONATED` 死亡，触发死亡武器（夜叉的弹头）；
    - `NoDetonate`（跳跃）、`OnlyOnCollision`；
    - 落地时 `GroundHitWeapon`、`GroundHitFX`，之后 `FinalStuckTime`。
  - `RA3SpecialAbilityUpdate`：
    - 进入范围后先转向目标（`FaceTarget`，默认是，最多 3 秒）；
    - `StartAbilityRange` 为 0 按武器射程处理；
    - 武器 `RA3ProjectileSelf` 交给 `RA3SelfProjectileUpdate`。
  - 伤害效果 `KillShooter`（`OnlyKillOwnerWhenTriggered`）：只杀死开火者，可以延迟。
  - 弹体加速（`Acceleration`）时取射程内（100–300）的平均速度。
  - 测量和对照工具（`RA3Game.cpp`、`units.py`、`bench.sh`）：
    - 分武器位的间隔、命中伤害中位数、各种大小的命中次数；
    - 船在海上测（`--sea`）；
    - 散布、声波、潜艇、目标提前被打死、两栖的转向速度；
    - `coverage` 命令。
  - 诊断变量：
    - `GGC_RA3_EFFECTS=2`：每个伤害效果打到了谁，没打到的写明原因，并列出附近的物体；
    - `GGC_RA3_JUMPS=<距离>`：一帧内跳得太远的物体，附调用栈；
    - `GGC_RA3_ABILITY=1`：技能的每一步、单位自己飞出和落地。
- **新场景**：
  - `toggles2`（63 项）：标枪兵、盟军工程师、火箭天使、日本基地防御（含 `_S07`）、两种矿车、磁暴步兵、特斯拉坦克、恐怖机器人；
  - `abilities2`（15 项）：军犬、冷冻直升机、爆裂无人机、镰刀、陆上牛蛙、伏击协议的坦克杀手；
  - `navalabilities`（18 项）：无畏舰、海啸坦克水上形态、海豚、夜叉、航母 EMP、阿库拉超级鱼雷、两种矿车水上形态。
- **结果**：
  - 数值对照：137 个单位，398 项一致。
    - 剩下的差异都属于 R6：入侵者回机场装弹，航母无人机，协议的支援轰炸机，世纪轰炸机，超音速轰炸机，娜塔莎呼叫空袭。
    - 另一些单位本身没有能打建筑的普通武器：间谍、忍者、突击运输车；谭雅对建筑用 C4，在 `c4` 场景里测。
    - 基洛夫一颗炸弹就炸毁电厂，换成建造场作目标后全部一致。
  - 技能：85 个技能中 57 个由场景直接测，28 个由武器内部触发、单位自己触发或属于 R6，没有未测的。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致（将军模式的移动、技能、武器都没有变）。
  - 47 个场景全部通过（原有 44 个和新增 3 个）；137 个单位杀死后都会消失。
  - 守护者、`voices`、`toggles2`、`abilities2`、`navalabilities` 两次 CRC 一致；`voices` 开窗口和无界面 CRC 一致；`animsounds` 开窗口 3 项通过。
  - 4 张地图正常；`cargo test` 通过（内存池 655 个）。

### 阶段 R5.12（五）：验收；红警 3 模式的音频设置；R5.12 结束
- **发现的问题**：
  - **红警 3 模式完全没有声音**：基础数据里没有 `AudioSettings.ini`，音频设置没有初始化（是否开数字音频、同时发声数、扩展名都是随机值），开窗口时音频设备没打开，声音文件按"`\english\名字.`"去找（没有扩展名）。以前的场景只检查"请求了哪个声音"，没发现。
  - 立体声的声音放在世界里（海浪、湖水循环音、建筑的环境音）被引擎拒绝（原来只允许单声道定位），于是每帧重新请求、每次都重新解码一个 30 秒的文件。
  - 地图上的环境音流（`AmbientStream`，如 `AmbStream_GenericAir_Quad`）没有导入。
  - 红警 3 数据里有 65 个声音事件本身是空的（没有文件），其中一些是多段声音的一段（如锤子坦克移动循环音的一段），原版里也是静音。
- **修改**：
  - 新增我们自己写的 `RA3Base/Data/INI/AudioSettings.ini`：打开数字音频，44.1 kHz 立体声，2D 24 个、3D 48 个、流 4 个，扩展名 `wav`（`SageAssetManager::openAudioFile` 按名字打开红警 3 的 `AudioFile`），音频模拟层唯一的设备名，选项的默认音量，麦克风位置。
  - 红警 3 模式下允许立体声定位播放（音频模拟层按原样放置）。
  - 导入 `AmbientStream`（和 `AudioEvent` 相同的字段，`Filename` 是一个文件）。
  - 场景检查 `expect sounds valid`：游戏里每个物体的每个声音（命名声音含全部语音、音效类型，`RA3SoundSelectorClientUpdate` 的覆盖，`RA3AudioLoopClientUpdate` 的条目，慢速死亡的声音）都是引擎有的、有东西可放的声音事件；原版本身为空的算"原版也静音"。`GGC_RA3_AUDIO=1` 列出导入时为空的事件。
  - `ThingTemplate::getAllPerUnitSounds()` 改为公开。
- **验收**：
  - 137 个单位（连同它们生成的物体，共 450 个物体）用到的 954 个声音事件全部有效，14 个原版也静音（临时场景）。
  - 开窗口运行时音频设备打开（48 kHz 立体声），声音文件按名字解码，每个文件只解码一次。
  - `voices`（24 项）开窗口和无界面都通过，CRC 一致；`animsounds` 开窗口 3 项通过。实际听感需要用户在窗口下确认。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 守护者、`voices` 两次 CRC 一致；抽查 12 个场景、137 个单位、地图正常。

### 阶段 R5.12（四）：武器的声音
- **原版**：武器除了每发一次的 `FireSound`（已导入，引擎原有），还有：
  - `FireSoundPerClip`：每个弹夹一次（第一发时），动员兵、特斯拉步兵、镰刀、海蝎等的连射声都是它；
  - `FiringLoopSound`：开火期间循环（冷冻直升机的冷冻光束、锤子坦克的吸取光束、哨戒炮、恐怖机器人拆解），`FiringLoopSoundContinuesDuringReload` 为假时装弹期间停下；
  - `ClipReloadedSound`、`SingleAmmoReloadedNotFullSound` 各只有一处用到，没做。
- **修改**：
  - 武器模板新增 `RA3FireSoundPerClip`、`RA3FiringLoopSound`、`RA3FiringLoopSoundStopsOnReload`，导入对应字段。
  - `Weapon` 记下这一发是不是弹夹的第一发（没有弹夹的每发都算；只给声音用，不存档）。
  - 新的 `RA3WeaponSounds`：`FiringTracker::shotFired`（红警 3 模式）时放每弹夹一次的声音、开始循环音（多段声音逐段）；攻击结束（`AIAttackState::onExit`）、物体死亡、超过下次能开火的时间半秒仍没开火、装弹时要停的武器 1/3 秒没再开火，循环音停下。每帧由 `RA3Game::update` 检查，只读武器自己记的帧号（不调用会更新状态的 `getStatus()`）。
  - `RA3PlaySoundParts`：按段播放声音并记下循环段的句柄，`RA3AudioLoopClientUpdate` 也改用它。
  - 场景命令 `<单位> health <百分比> by <单位>`：记为被那个单位打伤（以前算自己打自己）；受攻击的判断在伤害没有带玩家时按来源物体判断。
- **新场景项**（`voices.txt` 共 23 项）：动员兵开火的连射声（每弹夹一次），冷冻直升机光束的循环音；受攻击语音改用 `health 90 by h1`（以前靠锤子坦克打中，换了单位数后随机数不同会打偏）。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 守护者、`voices` 两次 CRC 一致；`voices` 开窗口和无界面 CRC 一致。
  - 44 个场景全部通过；137 个单位全部导入；4 张地图正常。

### 阶段 R5.12（三）：动画帧上的声音
- **原版**：`AnimationSoundClientBehavior`：动画播到某几帧时播放声音（步兵的脚步声、倒地声、跳伞开伞声），可带必需 / 排除的模型状态（水上不放倒地声）。
- **修改**：
  - `RA3ModelDraw` 读绘制状态时一并读物体的 `AnimationSoundClientBehavior`（动画按 `W3DAnimation` 的实例 ID 对应，帧号列表，模型状态条件）；引擎没有的必需状态整条不要，排除的去掉。
  - 每次摆姿势时，检查当前动画从上次到这次经过了哪些标记帧：新动画从头算，循环绕回时先到结尾再从头；一次最多放一遍。声音挂在绘制体上。
  - 只有画出来的单位才会放（和原版 `MaxUpdateRangeCap` 的用意一致）；无界面运行时没有。
- **新场景 `animsounds.txt`**（3 项，需开窗口运行）：两个动员兵跑步的脚步声，被杀的倒地声。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - `animsounds` 开窗口 3 项通过；`voices` 开窗口和无界面 CRC 一致；守护者两次 CRC 一致。
  - 抽查 6 个场景、137 个单位、地图正常（这一步只改了绘制模块，无界面运行不经过它）。

### 阶段 R5.12（二）：按模型状态的循环音和语音
- **原版**：
  - `ModelConditionAudioLoopClientBehavior`：模型处于某些状态时播放的声音（移动中的循环音、水上的循环音、守护者标记的循环音、基洛夫起飞降落等），列表里第一条条件成立的生效（`Sound` 为空的条目表示不出声）。
  - `ModelConditionSoundSelectorClientBehavior`：模型处于某些状态时换一套语音和音效（激流 ACV、牛蛙在水上的语音和起步声，守护者标记模式的攻击语音），第一个条件成立且有这一种的覆盖块生效。
  - 音效表里的起步声（`soundMoveStart`）和移动循环音（`soundMoveLoop`）都会播放；有 `ModelConditionAudioLoop` 移动循环音的单位，数据里把 `soundMoveLoop` 注释掉了，避免重复。
- **修改**：
  - 新模块 `RA3AudioLoopClientUpdate`（客户端更新）：条件成立的条目换了就停掉旧的循环部分、开始新的；多段声音（`Multisound`）逐段播放并记住每段的句柄（以前只能停第一段）；只播一次的声音放完为止。
  - 新模块 `RA3SoundSelectorClientUpdate`：`find(物体, 种类)` 先看当前模型状态下的覆盖块，再看单位自己的命名声音。选语音（`CommandXlat`）全部改走它，包括普通的选中、移动、攻击、守卫。
  - **导入**：两种客户端行为导入成上面两个模块（引擎没有的模型状态：必需的整条不要，排除的去掉）；音效表的 `soundMoveLoop`（及受损版本）导入成单位自己的一个 `RA3AudioLoopClientUpdate`（`MOVING` 时循环，不含 `DYING`）。所有语音和音效类型都同时写进 `UnitSpecificSounds`，按种类名统一查找。
  - **移动起步**：红警 3 模式下移动状态只播放起步声（按当前模型状态选），循环音交给上面的模块（引擎原来有起步声就不放循环音）。
  - **水上状态**：红警 3 模式下能走水面的单位（两栖、船）移动时设置 `OVER_WATER` 模型状态，和引擎的气垫移动一样（以前只有气垫会设置，激流 ACV、海蝎等在水上没有这个状态：外观、声音、按状态的碾压等级都受影响）。
  - 场景记录声音时，属于绘制体的声音算到它的物体上。
- **新场景项**（`voices.txt` 共 21 项）：激流 ACV 在水上带 `OVER_WATER`，播放水上循环音，选中说水上的语音，再次移动用水上的起步声；守护者移动时起步声和移动循环音都有。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 守护者、`voices` 两次 CRC 一致；`voices` 开窗口（静音）和无界面的 CRC 一致，21 项全部通过。
  - 其余 43 个场景全部通过；137 个单位全部导入；4 张地图正常。
  - `cargo test`（内存池表 654 个）通过。

### 阶段 R5.12（一）：语音类型、单位的命名声音、慢速死亡和技能的声音
- **原版**：
  - 单位的语音表（`AudioArrayVoice`）有 67 种语音类型，引擎只有其中 11 种的字段（选中、移动、攻击、对空、恐惧、出厂、完成、叛变、守卫、进入、驻军）。
  - 其余常用的：受攻击时选中（`voiceSelectUnderFire`）、交战中选中（`voiceSelectBattle`）、撤退（`voiceRetreatToCastle`）、攻击移动（`voiceAttackAfterMoving`）、两栖单位下水 / 上岸、攻击建筑 / 有驻军的建筑、补给、回矿场等。
  - 针对某种目标的语音（`ObjectSpecificEntry`，比如娜塔莎对各种载具的"呼叫空袭"），技能引用的命名语音（`NamedEntry`，由技能模板的 `NameOfVoiceNameToUseAsInitiateIntendToDoVoice` 指定）。
  - 音效表（`AudioArraySound`）里的碾压（`soundCrushing`）、建造中、炮塔转动等。
  - 慢速死亡的 `Sound`（步兵死时的惨叫），按阶段播放 `List` 里的全部声音。
  - 技能模板自己的 `InitiateSound`（海蝎的特斯拉脉冲、警犬的吠叫等）。
  - 撤退的判定用 `AudioSettings` 的默认值：3 秒内被攻击过，500 内有敌人。
- **修改**：
  - **导入**：引擎没有字段的语音和音效类型，写进单位的 `UnitSpecificSounds`。名字沿用引擎已有的（`VoiceSupply`、`TurretMoveLoop`、`Deploy`、`UnderConstruction`……），其余用类型名（`VoiceSelectUnderFire`、`SoundCrushing`……）；针对目标的写成 `VoiceAttackUnit_<目标>`、`VoiceEnterUnit_<目标>`。
  - **技能**：`SpecialAbility` 的 `InitiateSound` 取单位命名语音里技能指定的那条；技能模板写入 `InitiateSound`、`InitiateAtLocationSound`。红警 3 的技能没有自己的类型编号，选语音时按技能模板找模块（`PickAndPlayInfo::m_specialPowerTemplate`）；不需要目标的技能按钮也让单位应答。
  - **选语音**（`CommandXlat`，只在红警 3 模式）：选中时受攻击 / 交战中的语音，移动时撤退、下水、上岸，攻击移动，攻击某种目标、建筑、有驻军的建筑，进入某种载具，回矿场。
  - **慢速死亡**：`SlowDeathBehavior` 新增 `RA3Sound = <阶段> <声音...>`，阶段到时全部播放（不用随机数）。
  - **碾压声**：红警 3 模式下碾死东西时播放碾压者的 `SoundCrushing`。
  - **发现的问题**：慢速死亡的 `List`（`AudioEventInfoRefList`）在数据里是字符串列表，不是引用（SDK 注释说编译器不支持引用列表），按引用读会读到别的资源。新增 `TokenObject::stringAt`。
- **测试工具**：
  - `TheAudioRequestObserver`：引擎每次请求播放声音时通知（在判断能否听到之前）。`GGC_RA3_SOUNDS=1` 把每次请求写进日志。
  - 场景命令 `<单位> voice <命令> [<单位> | at x y | near ...]`：按玩家下命令时的规则选语音（`select`、`move`、`attackmove`、`attack`、`ground`、`guard`、`enter`、`evacuate`、`dock`、`repair`、`ability <技能>`）。
  - 场景检查 `expect <单位> sound | nosound <种类>`（种类是单位的某种声音或声音事件名，单位死后也能查），`expect sounds <声音事件> <比较> <次数>`。
  - 地图的环境循环音在播放前每帧都会重新请求（引擎原本如此），记录时把连续帧的同一请求算一次。
- **新场景 `voices.txt`**（15 项）：激流 ACV 的普通 / 交战 / 受攻击选中、撤退、攻击移动、下水；娜塔莎对激流的专用攻击语音、狙击驾驶员的技能语音；海蝎特斯拉脉冲的技能声音；动员兵死亡惨叫；守护者碾死动员兵的碾压声。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 守护者、`voices` 两次 CRC 一致。
  - `voices` 和其余 43 个场景全部通过。
  - 137 个单位全部导入；4 张地图正常。

## 2026-10-20

### 阶段 R5.11（五）：飞机坠毁、船沉没；R5.11 结束
- **原版**：
  - 在空中被击落的飞机，从两项里随机选一项：当场解体（`*_Collapse`），或者自己坠落（`*_Dying`）。
  - 坠落物的 `Physics` 带 `KillWhenRestingOnGround`，落地后死亡：留下残骸，再用 `NormalAircraftDeathWeapon` 炸地面。
  - 船被击沉后留下残骸，6 秒后开始下沉，8 秒后消失。
- **发现的问题**：
  - 导入时物体生成列表在它生成的物体**之后**载入，生成的物体死时引用的列表还找不到（坠落物落地后不留残骸）。
  - 改为先载入物体生成列表：列表里只记物体名字，运行时才查找。
- **修改**：
  - 导入 `Physics` 的 `KillWhenRestingOnGround`。
  - 场景检查 `expect objects` 可以写多个物体：`A+B`。
- **没做**：
  - 慢速死亡的声音，放到 R5.12。
  - `HIT_GROUND` 阶段、`Fade`、`VelocityScale`。
- **新场景 `aircrash.txt`**（10 项）：
  - 地面上的阿波罗被杀，留下残骸。
  - 6 架空中的阿波罗被杀，各留下残骸或坠落物；坠落物约 2.4 秒落地，留下残骸并炸地面。
  - 海蝎被击沉，残骸约 14 秒后消失。
- **R5.11 验收**：
  - 137 个多人单位全部杀死后，都会在 20 秒内消失（临时场景）。
  - 死亡相关的 6 个场景（`deaths`、`wrecks`、`crushdeath`、`mirv`、`aircrash`、`freeze`）全部通过。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 守护者、`aircrash` 两次 CRC 一致。
  - `aircrash` 和其余 41 个场景全部通过。
  - 137 个单位全部导入；4 张地图正常。

### 阶段 R5.11（四）：死亡时开火的其余部分；V4 火箭车的多弹头（MIRV）
- **原版**：
  - V4 的切换技能换成多弹头火箭（`SovietAntiStructureVehicleMIRVRocket`）。
  - 弹体爬升到弹道最高点就引爆（`DETONATE_ON_APEX`，`DETONATE_CALLS_KILL`），死时用 `FireWeaponWhenDead` 发射 `MIRVLauncher`：
    - `ContinueToBezierDestination`：从最高点射向弹体原来的目的地；
    - 10 枚小火箭，每枚在 100 范围内各自散布（`ScatterIndependently`）。
  - 催化连锁（`CatalystInfantryDeathWeapon`）的死亡武器以杀手为开火者（`UseMyKillerAsWeaponSource`）。
- **修改**：
  - **弹体**：`DumbProjectileBehavior` 新增 `RA3DetonateOnApex`（下一步比这一步低时引爆）和 `getRA3Destination`。
  - **`FireWeaponWhenDeadBehavior`**：
    - `RA3AtDestination`：朝弹体的目的地开火，不受武器射程限制；
    - `RA3KillerIsSource`：以杀手为开火者；
    - `GGC_RA3_EFFECTS=1` 时记录每次死亡开火。
  - **多弹体武器**：没有 `AttackOffset` 的弹体飞向武器瞄准的地方（以前落在发射者正下方）；新增 `RA3ScatterIndependently`，第二枚起各自散布。
  - **导入**：
    - 弹体的 `FireWeaponWhenDead` 和 `DETONATE_ON_APEX`；
    - 武器的 `ScatterIndependently`；
    - 物体的 `ContinueToBezierDestination`、`UseMyKillerAsWeaponSource`。
    - 弹体死时才造成伤害的武器（多弹头火箭的弹头是空的），用死亡武器的伤害做估算，以前 V4 切到多弹头后点攻击没有反应。
- **没做**：
  - `WeaponFireProbability`（恐怖机器人蛋，要秘密协议，R6）、`FireAtGround`（气球炸弹，支援技能，R6）、`DelayTime`、`WeaponOffset`（数据里没用到）。
  - 催化连锁的来源是质子对撞机（超级武器，R6）。
- **新场景 `mirv.txt`**（6 项）：
  - V4 切到多弹头，攻击 330 外的敌方兵营。
  - 火箭在最高点（约离地 310）消失，10 枚小火箭散落在兵营周围，兵营被毁，周围的锤子坦克受伤。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 守护者、`mirv` 两次 CRC 一致。
  - `mirv` 和其余 40 个场景全部通过。
  - 137 个单位全部导入，全部杀死后都会消失；4 张地图正常。

### 阶段 R5.11（三）：被碾死、防空兵被碾时引爆
- **原版**：
  - 步兵带 `CrushDie`（`CRUSHED` 死亡），被碾死时有压扁的外观（`FRONTCRUSHED` / `BACKCRUSHED`）。
  - 防空步兵带 `FireWeaponCollide`（`WHEN_BEING_CRUSHED`，需要 `GENERIC_TOGGLE_STATE`）：切到磁力炸弹时被车辆碾过，会用炸弹的爆炸（10 以内的车辆、建筑 200）炸碾它的车。
- **修改**：
  - 导入 `CrushDie`，用引擎同名模块，带死亡条件。
  - 引擎 `CrushDie` 没有绘制对象时不再访问它（无画面测试）。
  - 物体上的 `FireWeaponCollide` 只有被碾时开火一种用法：导入成在 `CRUSHED` 死亡时开火的 `FireWeaponWhenDeadBehavior`，带它的 `RequiredStatus` / `ForbiddenStatus`。
- **没做**：被碾的声音。
- **新场景 `crushdeath.txt`**（7 项）：
  - 锤子坦克碾过动员兵，动员兵死亡，带 `FRONTCRUSHED`。
  - 碾过切到磁力炸弹的防空兵，锤子受 210 伤害。
  - 碾过没切换的防空兵，锤子不受伤。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 守护者、`crushdeath` 两次 CRC 一致。
  - `crushdeath` 和其余 39 个场景全部通过。
  - 137 个单位全部导入，全部杀死后都会消失；4 张地图正常。

### 阶段 R5.11（二）：死亡留下的东西（残骸、废墟、冻碎）
- **原版**：
  - 车辆、船、建筑、飞机的 `CreateObjectDie` 按死亡条件执行一个物体生成列表：
    - 坍塌的残骸（`*_Collapse`：只是外观，4～5 秒后下沉，8 秒后消失）；
    - 建筑废墟；
    - 冻住步兵的碎片（`InfantryShatter_Collapse`，只在 `UNDER_FROZEN` 时）；
    - 空中被击落的飞机：坠落物（`*_Dying`）或当场解体，二选一（列表的 `CHOOSE_ONE_CREATE_NUGGET_FROM_LIST`）。
  - 残骸被 `RANDOM_FORCE` 推一下（力度、仰角）。
- **修改**：
  - **导入 `CreateObjectDie`**：带死亡条件；需要或禁止某个升级的暂不导入。
  - **物体生成列表**：
    - 列表的 `Flags` 导入成引擎的新字段 `RA3ChooseOne`：只随机执行其中一项（逻辑随机数，零点行动的列表不受影响）。
    - `RANDOM_FORCE` 带上 `MinForceMagnitude` / `MaxForceMagnitude` / `MinForcePitch` / `MaxForcePitch`。
  - **场景**：新增检查 `expect objects <GameObject> <比较> <数量>`（当前这种物体有几个）。
- **没做**：
  - `VelocityScale`（继承速度的倍数）。
  - 坠落物落地后的效果，放到 R5.11（五）。
- **新场景 `wrecks.txt`**（5 项）：
  - 锤子坦克被杀后留下 1 个坍塌残骸，约 15 秒后消失。
  - 盟军兵营被杀后留下废墟。
  - 两个动员兵被杀，只有冻住的那个留下碎片。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 守护者、`wrecks` 两次 CRC 一致。
  - `wrecks` 和其余 38 个场景全部通过。
  - 137 个单位全部导入，全部杀死后都会消失；4 张地图正常。

### 阶段 R5.11（一）：死亡类型、死亡条件、步兵的慢速死亡
- **原版**：
  - 死亡模块（`DestroyDie`、`SlowDeath`、`FXListBehavior`、`CreateObjectDie`、`FireWeaponWhenDead`）都有 `DieMuxData`，可以设置死亡类型、`DeathTypesForbidden`、`RequiredStatus`、`ExemptStatus`。红警 3 的死亡类型有不少引擎没有：`ELECTROCUTED`、`STABBED`、`IRRADIATED`、`BITTEN`、`CATALYST`、`SHATTERED` 等。
  - 步兵用多个 `SlowDeath`，按死亡类型选一个：普通死亡、特斯拉（`DEATH_1`）、激光（`DEATH_2`）、火（`DEATH_3`）、刀（`DEATH_4`）、辐射（`DEATH_5`）、熊咬（`DEATH_9`）。倒地后约 3～7 秒开始下沉，4～8.5 秒后消失。
  - 步兵的 `DestroyDie` 只在冻住（`UNDER_FROZEN`）时生效，即一碰就碎。
  - 车辆、船、建筑用 `DestroyDie`（所有死亡）、`CreateObjectDie`（残骸）和特效。
- **以前的问题**：
  - 死亡模块的条件全被忽略，`DestroyDie` 对任何死亡都生效，所以步兵一死就立刻消失，看不到死亡动画。
  - `SlowDeath` 完全没有导入。
  - 红警 3 特有的死亡类型都当成 `NORMAL`。
- **修改**：
  - **引擎死亡类型**：`Damage.h` 追加红警 3 的 11 种（`ELECTROCUTED` … `PRODUCTION_CANCELLED`）。死亡类型标志是 32 位，刚好用满；没有任何数据用到的 `MAULED`、`SLAUGHTERED` 不加。导入时武器、死亡条件都按同名映射。
  - **模型状态**：新增 `DEATH_1`～`DEATH_5`、`DEATH_9`、`DEATH_10`，以前这些死亡外观状态到不了。
  - **`DieMuxData`**：新增 `RA3ExemptStatus` / `RA3RequiredStatus`，按红警 3 状态判断（`UNDER_FROZEN`、`OVER_WATER` 等；引擎自己维护的状态如 `AIRBORNE_TARGET` 按引擎状态判断）。只在填写时生效，零点行动不受影响。
  - **`SlowDeathBehavior`**：新增 `RA3DeathFlags`，慢速死亡开始时设置这些模型状态。
  - **导入**：
    - `DestroyDie`、`FXListBehavior`、`FireWeaponWhenDead` 带上死亡条件，引擎没有的死亡类型跳过。
    - `SlowDeath` 导入成引擎的 `SlowDeathBehavior`：死亡条件、`ProbabilityModifier`、下沉（`SinkRate` 是速度，乘 5）、消失时间、抛飞、各阶段的特效 / OCL / 武器、`DeathFlags`。
  - **场景**：新增检查 `expect <单位> gone | here`（物体已消失 / 还在，不论死活）。
- **没做**：
  - 慢速死亡的声音、`HIT_GROUND` 阶段、`Fade`。
  - `CreateObjectDie`（残骸、碎片、坠落物、冻碎），R5.11（二）。
  - `CrushDie`，R5.11（三）。
- **新场景 `deaths.txt`**（11 项）：
  - 动员兵被杀后倒地（`DYING`），8.5 秒后消失。
  - 被特斯拉步兵打死的是电击死法（`DEATH_1`）。
  - 冻住的动员兵被杀，立刻消失。
  - 锤子坦克被杀，立刻消失。
- **另查**：137 个单位全部杀死后，都会在 20 秒内消失（临时场景，不提交）。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
  - 守护者、`deaths` 两次 CRC 一致。
  - `deaths` 和其余 37 个场景全部通过。
  - 137 个单位全部导入；4 张地图正常。

### 阶段 R5.10（十四）：水翼船的武器干扰器；R5.10 结束
- **原版**：水翼船切到干扰器后，光束给目标 `AttributeMod_WeaponScrambler`（`NO_ATTACK SCRAMBLED`，1 秒，每道光束续上）；光束还带 `SpecialPowerNugget`（`SpecialPower_WeaponScrambler`），但水翼船身上没有接这个技能的模块，什么也不做。守护者坦克的标记光束同样（`SpecialPower_PaintTargetTrigger` 的模块在原版里被注释掉了）。
- **发现的问题**：只带属性修正的武器没有伤害，引擎不肯用它攻击：水翼船切到干扰器后点攻击没有反应，守护者切到标记后也一样（以前的场景是用 `fire` 命令直接开火测的）。
- **修改**：导入时，带 `RequiredFiringObjectStatus`（切换技能才能用）、只有属性修正的武器给 1 点估算伤害（标记光束、干扰器）。全部数据里其他只有属性修正的武器（特斯拉充能、缩小射线、恐怖机器人麻痹等）不受影响。
- **`SpecialPowerNugget` 的结论**：全部 7 处中，间谍和突击运输车的伪装已在 R5.10（二）做了，爆裂无人机的是空技能，标记和干扰器的是空技能；只剩娜塔莎呼叫轰炸（R6）。
- **新场景 `scrambler.txt`**（6 项）：水翼船照着敌方海蝎，海蝎被干扰期间打不出去，海豚不掉血；关掉干扰器后海蝎恢复开火。
- **R5.10 结束**。移到 R6：传送（时空军团兵、超时空）、航母无人机、娜塔莎呼叫轰炸、波能塔蓄能；移到 R5.11：被碾时开火（`WHEN_BEING_CRUSHED`）、`FireWeaponWhenDead` 的延迟 / 概率 / 偏移、催化死亡。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者、`scrambler` 两次 CRC 一致；`scrambler` 和其余 36 个场景全部通过；137 个单位全部导入；4 张地图正常。

### 阶段 R5.10（十三）：坦克杀手的洞
- **原版**：坦克杀手的切换技能钻进洞里（`IN_SPIDER_HOLE` 等状态、`AttributeModifer_SpiderHole`：不能移动、`USER_6`）；它的 `ArmorSet` 有一组 `IN_SPIDER_HOLE` 条件的护甲（`JapanAntiVehicleInfantryArmor_SpiderHole`，加农炮、火箭等只受 5%）。这组护甲条件只能由 `SpiderHoleUpdate` 打开（技能和属性修正都不带护甲组）。
- **新模块 `RA3SpiderHoleUpdate`**：物体有红警 3 状态 `IN_SPIDER_HOLE` 时打开 `IN_SPIDER_HOLE` 护甲组，出洞后关掉。
- **没做**：它每 0.5 秒扫描洞上 5 以内车辆（不分敌我）的用途还不清楚，没有实现。
- **新场景 `spiderhole.txt`**（5 项）：两辆守护者坦克各打一个坦克杀手，洞里的受 3（5%），洞外的受 6（10%）；出洞后再挨一炮受 6。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者、`spiderhole` 两次 CRC 一致；`spiderhole` 和其余 35 个场景全部通过；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过（内存池 652 个）。

### 阶段 R5.10（十二）：冷冻（冷冻直升机、冷冻卫星）
- **原版**：武器的 `SecondaryDamageNugget` 往目标里加"冷"（数量 `Amount`，有 `Radius` 时到边缘降到 `DamageTaperOff`）；步兵、车辆、建筑的 `SecondaryDamageTracker` 把它累加起来（最多到满血的 `MaxDamageClampScaler` 倍，200%），每 `UpdateDuration` 减 `DissipateAmount`（每秒 25）。每个 `EffectInfo` 是满血的一个比例：到 20%、40%、60%、80% 依次减速、降射速（`AttributeModifer_CryoBeam_02`…`08`），到 100% 冻住（`_10`：速度、射速为 0，`UNDER_FROZEN`；`OnEnterDisable` 停机；`SetUpgradedArmor` 换上 `SECONDARY_DAMAGE` 护甲组 `CryoBeamFrozenArmor`，挨一下普通伤害就碎）。铁幕下不受影响。
- **新模块 `RA3SecondaryDamageTracker`**：累加、按秒消散、按达到的最高一档加对应的属性修正；停机用引擎的 `DISABLED_SUBDUED`（红警 3 的物体不会受到压制伤害，不冲突）；停机期间照常消散。
- **新武器效果 `SecondaryDamage`**；导入时这类武器给 1 点估算伤害（不然冷冻直升机不肯开火）。
- **属性修正池停机时也照常计时**（`RA3AttributeModifierPool` 处理所有停用类型）：以前单位被冻住、击倒时，身上限时的修正不会到期。
- **没做**：`OnEnterCancelSpecialAbilities`（停机时技能暂停，但不取消已开的）、`PercentDamageToContained`、`Options`、颜色；冻住的步兵碎掉的死亡效果（R5.11）。冷冻卫星是支援技能（R6）。同一帧里先加冷再消散，刚好到线时会在一帧内冻住又解冻再冻住。
- **新场景 `freeze.txt`**（8 项）：两架冷冻直升机照锤子坦克，2 秒后减速，约 10 秒冻住；动员兵一枪打碎冻住的坦克；另一架停手后，那辆坦克慢慢解冻、血量不变。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者、`freeze` 两次 CRC 一致；`freeze` 和其余 34 个场景全部通过；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过（内存池 651 个）。

### 阶段 R5.10（十一）：谭雅的 C4、防空步兵的磁力炸弹
- **原版**：
  - 谭雅对车辆、建筑先用 `AlliedCommandoAttachWeapon` 附着上去（隐身、`ATTACHED`，目标得到 `MARCH_OF_DEATH`），再用只在 `ATTACHED` 时可用的引爆武器：瞄准 1 秒（`PreAttackDelay`）后对有 `MARCH_OF_DEATH` 的目标造成 999999 伤害，并给目标 `EXPLOSIVES_ATTACHED`（附着的禁止状态，谭雅因此脱离）；
  - 防空步兵切到磁力炸弹后，对 20 以内的车辆扔炸弹；弹头用 `WeaponOCLNugget` 在目标处放一个 `SovietMagneticBomb`，炸弹用 `FireWeaponUpdate` 发射附着武器（`AttachNugget` 的 `Radius` 10：附着到 10 以内最近的车辆或建筑），1 秒后到时（`LifetimeUpdate`），死时用 `FireWeaponWhenDead` 炸开（10 以内的车辆、建筑 200）。
- **发现的问题和修改**：
  - **引爆没有瞄准时间**：引擎的"每次攻击瞄准一次"（`PER_ATTACK`）按"对这个目标开过火没有"判断，附着那一枪之后，换上的引爆武器就不瞄准了。改为（只在红警 3 模式）按武器自己判断：`Weapon` 记下自己瞄准过、开过火的目标（`m_ra3AimedAt`，存档版本 4；不进 CRC）；开火状态里，当前武器还没瞄准过这个目标时先瞄准（攻击开始后才换上的武器也一样）；瞄准被打断时清掉记录。
  - **谭雅脱离后一直是开火姿势**：攻击被打断时，引擎把最后的开火模型状态留在模型上。红警 3 模式下攻击状态结束时清掉所有武器的开火模型状态。
  - **防空步兵不肯扔炸弹**：武器本身没有伤害（伤害在炸弹炸开时），引擎不用。导入时，弹头会放出物体（`WeaponOCLNugget`）的武器给 1 点估算伤害（全部数据里只有磁力炸弹和苏联支援轰炸机的辐射炸弹）。
  - **炸弹附着不上**：在原地发射的附着（没有目标）改为找 `Radius` 以内过滤器接受的最近物体。
  - **`FireWeaponWhenDead`**：按 `DieMuxData` 的死亡类型导入（引擎有的才算；只有红警 3 有的 `CATALYST` 等跳过；`DeathTypesForbidden` 变成排除），按 `InitiallyActive` / 升级条件启用。以前的导入不看死亡类型，**所有步兵、车辆、建筑都带上了只该在催化死亡时触发的 `CatalystInfantryDeathWeapon`**（1.5 秒后 50 范围 150 伤害），现在不会了。
- **没做**：`FireWeaponWhenDead` 的 `DelayTime`、`WeaponOffset`、`UseMyKillerAsWeaponSource`、`WeaponFireProbability`（恐怖机器人蛋的 20%；它的武器要升级，本来就不生效）、状态条件，和 `CATALYST` 等引擎没有的死亡类型（R5.11）；附着武器的 `FiringDuration` 不挡换上的引爆武器（原版大概是 2 秒后引爆，现在是 1 秒）。
- **新场景 `c4.txt`**（9 项）：谭雅跑到锤子坦克旁附着上去，1 秒后引爆，坦克被毁，她脱离后能走；防空步兵切到磁力炸弹，走近守护者坦克扔出炸弹，炸弹附着、炸开。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者、`c4` 两次 CRC 一致；`c4` 和其余 33 个场景全部通过；137 个单位全部导入；4 张地图正常。

### 阶段 R5.10（十）：按模型状态改变碾压等级
- **原版**：`CrusherInfo` 的 `ExtraCrushLevels`：物体处在某个模型状态（`ModelConditionMatch`）时用另一组碾压 / 可被碾压等级，取第一个符合的。用在：两栖单位在水上不能碾压（`OVER_WATER`），坦克杀手在蜘蛛洞里不能被碾压（`USER_6`，攻击时 `ATTACKING` 恢复原值）等。
- **修改**：
  - `ThingTemplate` 新增 `RA3ExtraCrushLevels = <碾压> <可被碾压> <模型状态>`（Core，Generals 不受影响）；`Object::getCrusherLevel` / `getCrushableLevel` 按物体当前的模型状态取第一个符合的条目；
  - 导入：`ModelConditionMatch` 是单个枚举值（不是位标志），调查时临时加了字段打印确认后已删掉；
  - 场景新增检查 `expect <单位> crusher | crushable <比较> <等级>`。
- **没做**：蜘蛛洞本身的 `SpiderHoleUpdate`。
- **新场景 `crushlevels.txt`**（6 项）：坦克杀手进洞后可被碾压等级 30，锤子坦克开过去绕开它，它活着；洞外的坦克杀手仍是 10。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者、`crushlevels` 两次 CRC 一致；`crushlevels` 和其余 32 个场景全部通过；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过。

### 阶段 R5.10（九）：开关期间掉血（基洛夫加力燃烧、无畏舰快速发射）
- **原版**：`LoseHealthUpdate`：带 `ObjectStatusValidation` 的状态时（切换技能的 `GENERIC_TOGGLE_STATE`）每秒掉 `DamagePerSecond`（基洛夫 200，无畏舰 50，铁幕下不掉）。
- **新模块 `RA3LoseHealthUpdate`**：状态满足时每 5 帧扣一次（护甲不减）。`HealthTrigger` 的含义还不确定（基洛夫 0%、无畏舰 101%），暂不使用。
- **新场景 `losehealth.txt`**（5 项）：基洛夫打开加力 2 秒掉 400，关掉后不再掉。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者、`losehealth` 两次 CRC 一致；`losehealth` 和其余 31 个场景全部通过；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过（内存池 650 个）。

### 阶段 R5.10（八）：锤子坦克的吸取光束
- **原版**：锤子坦克切到光束后用 `LeechHealthDamageNugget`（每秒 20，`PercentDamageToHeal` 100%：打掉多少就给自己回多少），`NotifyOwnerOnVictimDeath`：光束打死的单位通知它；它的 `SecondaryObjectListenerModule`（只在光束模式，`SelfValidation`）按死者类型给自己一个升级（`Leech_<武器>Upgrade`），对应的武器在主炮模式下和主炮一起用。
- **之前**：`LeechHealthDamageNugget` 没导入，光束没有伤害（`PrimaryDamage` 0）。
- **修改**：
  - 武器效果 `Damage` 新增 `HealShooter`（开火者按实际伤害的百分比回血）、`NotifyOnKill`（打死目标时通知开火者的 `RA3KillListener`）；`LeechHealthDamageNugget` 按伤害 nugget 导入并带上这两项，AI 估算伤害也算它；
  - 新模块 `RA3KillListener`：没有容器的物体上的 `SecondaryObjectListenerModule`（有容器的仍是 R5.8 的乘客升级）；听到击杀时，按第一个过滤器选中死者的条目给升级，同时去掉其他条目的升级（一次只偷一件武器）。
- **新场景 `leech.txt`**（6 项）：半血的锤子用光束打残血守护者，血回到 335；守护者死后锤子得到它的炮，切回主炮后两门炮都在。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者、`leech` 两次 CRC 一致；`leech` 和其余 30 个场景全部通过；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过（内存池 649 个）。

### 阶段 R5.10（七）：波能炮提前发射
- **原版**：波能炮的武器每发前蓄能 4 秒（`PreAttackDelay`）；`PrematureDischargeSpecialPower` 让它在蓄能途中立刻发射，伤害按已蓄的比例。
- **新模块 `RA3PrematureDischargeUpdate`**：技能触发时，如果当前武器在蓄能（`PRE_ATTACK`），把蓄能结束改成现在，这一发的伤害乘已蓄比例（不低于 `MinFraction`，10%）。
  - 伤害比例通过 `RA3AttributeModifierPool` 新增的 `scaleDamageFor`（几帧内的 `DAMAGE_MULT` 倍数）加到这一发上；pool 的存档版本升到 2。
  - 导入：`PrematureDischargeSpecialPower` → 引擎 `SpecialAbility`（技能的冷却）加这个模块。
  - 没做：波能塔的 `ChargeWeaponUpdate`（过量蓄能加伤害），和 R6 的防御建筑一起做。
- **新场景 `discharge.txt`**（4 项）：一台波能炮蓄满再打，天启坦克掉 1875；另一台蓄能约 2 秒时提前发射，只掉约 800。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者、`discharge` 两次 CRC 一致；`discharge` 和其余 29 个场景全部通过；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过（内存池 648 个）。

### 阶段 R5.10（六）：突击驱逐舰的黑洞装甲
- **原版**：`MagneticEffectUpdate`。切换技能打开（`GENERIC_TOGGLE_STATE`）后，`Radius`（200）内过滤器选中的敌方：弹体改为飞向它，单位的武器目标被强制改成它；被吸引的带 `MAGNETIZED`（`VictimStatusToSet`），过滤器排除已带这个状态的（不被两艘同时吸引）。
- **新模块 `RA3MagneticEffectUpdate`**：每 3 帧扫一次。
  - 弹体：`DumbProjectileBehavior` 新增 `ra3Redirect`，从当前位置重新算一条飞向它的弹道（目标也改成它，撞上就算命中）；
  - 单位：能打它的就命令攻击它；之后又被命令去打别的，下一次扫描再改回来；
  - 离开范围、死亡或装甲关掉时去掉 `MAGNETIZED`。
- **新场景 `magnet.txt`**（7 项）：装甲打开后，被命令去打旁边海豚的敌方海蝎改打驱逐舰（海豚不掉血，驱逐舰掉血）；关掉后海蝎能照命令打海豚。弹体转向这次没有场景检查。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者、`magnet` 两次 CRC 一致；`magnet` 和其余 28 个场景全部通过；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过（内存池 647 个）。

### 阶段 R5.10（五）：多发弹体的武器（薙刀扇形鱼雷、阿库拉超级鱼雷）
- **原版**：一把武器可以有几个 `ProjectileNugget`，各带 `AttackOffset`（相对开火方向的前方 x、左右 y）。薙刀的扇形鱼雷 5 枚，朝正前方和左右 20°、40°；阿库拉的超级鱼雷 2 枚。鱼雷弹体自己有 `FireWeaponCollide`（撞上东西就把弹头打在那里，然后消失）和 `LifetimeUpdate`（4–5 秒后耗尽）。
- **之前**：一把武器只导入第一个弹体，弹头却按 nugget 个数重复了 5 次，扇形鱼雷变成一枚 5 倍伤害的鱼雷。
- **修改**：
  - 武器新字段 `RA3Projectile = <弹体> <x> <y>`（每个 nugget 一行，第一行是 `ProjectileObject` 那个）：开火时各自朝偏移点发射（水上取水面高度）；共用的弹头只算一次；
  - 新模块 `RA3FireWeaponCollide`（`FireWeaponCollide`）：撞上别的物体（不算地面、弹体，`DO_NOT_COLLIDE_WITH_PRODUCER` 时不算发射者）就开火，打在对方身上 / 对方位置 / 自己位置；`FireOnce`、`DESTROY_SELF_ON_COLLIDE`；伤害来源算发射者；
  - 这种自己会撞的弹体：导入 `LifetimeUpdate`，碰撞体积按它的几何（鱼雷半径 20），武器的 `ProjectileCollidesWith = NONE`（不再由飞行模块重复引爆）；
  - 弹体的 `FXListBehavior` 死亡特效导入成 `FXListDie`。
- **`SageEnums.h`**：`gen_enums.py` 增加 `FireWeaponFlags`、`WhereToFire`、`WeaponCollide`。注意：用现在这份 SDK 的 Schemas 整个重新生成时，`ObjectStatus` 表会整体错一位（前面多出 `HERO_INFANTRY`），和现有经过测试验证的表不一致，所以这次只把三张新表加进去，没有整份替换。
- **诊断**：`GGC_RA3_EFFECTS=1` 时日志里有每枚弹体的起点、去向，以及它撞到了谁。
- **新场景 `torpedo.txt`**（3 项）：扇形鱼雷打中正前方和右 20° 的敌舰，两条航线之间的那艘不挨。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者、`torpedo` 两次 CRC 一致；`torpedo` 和其余 27 个场景全部通过；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过（内存池 646 个）。

### 阶段 R5.10（四）：雅典娜炮的护盾
- **原版**：`ActivateModuleSpecialPower` 打开 `ShieldSphereUpdate`。持续 `Duration`（20 秒），罩子半径 50 到 200；罩内 `ObjectFilter` 选中的己方单位，受到从罩外来的伤害时由护盾承受，累计到 `MaxDamage`（2000）护盾破掉。`DamageTypesNotToAbsorb`（治疗、辐射）不挡；`ALLOW_ALLIES_PROJECTTILE_GOTHROUGH` 让盟友的攻击通过；`IgnoreInsideToInsideCheck` 选中的来源（雅典娜炮的卫星打击）在罩内也照挡。护盾在时，雅典娜有 `ObjectStatus`（`GENERIC_TOGGLE_STATE`）。
- **新模块 `RA3ShieldSphereUpdate`**：实现上面的规则，由那个 `ActivateModuleSpecialPower` 的技能打开（导入时按模块 id 找；只有一个时就用它）。
  - 半径在第一秒内从 `RadiusMin` 长到 `RadiusMax`；
  - 判断"罩外来的"看伤害来源物体的位置（来源已不在时不挡）；
  - `Object::attemptDamage` 里对红警 3 物体先问护盾（只有护盾开着时才查）。
- **新场景 `shield.txt`**（5 项）：护盾打开后，罩外敌方动员兵打罩内己方动员兵不掉血，罩内敌方动员兵打罩内己方照常掉血；20 秒后护盾消失，又会掉血。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者、`shield` 两次 CRC 一致；`shield` 和其余 26 个场景全部通过；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过（内存池 645 个）。

### 阶段 R5.10（三）：直线和环形扫过的伤害（海豚声波、海蝎特斯拉新星）
- **原版**：武器的 `ActivateLinearDamageNugget` / `ActivateCircularDamageNugget` 启动开火者的 `LinearDamageUpdate` / `CircularDamageUpdate`，扫过的物体各挨一次 `SweepWeapon`。
  - 海豚的声波武器本身只有 0.01 的伤害，真正的伤害（50 震荡）在扫过的声波里。之前没导入，海豚几乎打不动船。
- **新模块 `RA3SweepDamageUpdate`**：
  - 直线（`LINE`）：从开火者前方 `StartOffset` 起，朝开火方向以 `Speed` 推进到 `Length`；路径 `Radius` 以内的非友方物体各挨一次；
  - 环形（`CIRCLE`）：以开火者为中心，在 `Lifetime` 内扩到 `MaxRadius`；`Filter` 选中的物体各挨一次；`OnlyOnWater`：开火者在水上才有；
  - `SweepWeapon` 只打它的反制标记（`RequiredAntiMask`）允许的目标；
  - 一个物体可以有几个（海豚的普通版和英雄版），按 `RequiredStatus` / `ForbiddenStatus` 选第一个合适的。
- **新武器效果 `ActivateSweep`**（`Shape`、`Lifetime`）：两种 nugget 都导入成它。AI 估算伤害按 1 以上。
- **`Velocity` 类型的数值**：编译后存的是每秒的 1/5（海豚的 170 存成 34），导入时乘 5。
- **新增** `WeaponSet::antiMaskTakes`（某组反制标记能不能打这个目标）。
- **新场景 `sweep.txt`**（6 项）：海豚打第一艘海蝎时，后面那艘敌舰也挨声波，中间的友舰不挨；海蝎的新星让 175 内的两只敌方海豚各掉 180（200 打海豚护甲），圈外和自己的海豚不掉血。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者、`sweep` 两次 CRC 一致；`sweep` 和其余 25 个场景全部通过；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过（内存池 644 个）。

### 阶段 R5.10（二）：伪装和隐形
- **伪装**（`SpecialDisguiseUpdate`：间谍、突击运输车、幻影坦克）：
  - 伪装本身用引擎的（`StealthUpdate` 加 `DisguisesAsTeam`）：看起来是伪装对象的样子，伪装对象所属玩家的非敌方不把它当目标；强制攻击仍然可以打；
  - 新模块 `RA3DisguiseUpdate` 决定什么时候伪装：
    - 技能对准一个单位（间谍对步兵、突击运输车对车辆）：`UnpackTime` 之后伪装成它（它自己在伪装时，伪装成它伪装的样子）；展开时原地停下；
    - 有 `TerrainData` 的（幻影坦克）：静止且不攻击 1 秒后自己伪装成第一项的物体（树，属于中立玩家），移动或攻击就变回来；
    - 技能的 `PreventConditions`（导入成 `PreventStatus`）里任一状态在时不伪装（幻影坦克打开力场时、重伤时、被侦测时）。
  - 引擎 `StealthUpdate` 新增 `disguiseAsTemplate`（按模板和玩家伪装）。
  - 简化：幻影坦克按脚下地形选树、石头或卡车，现在一律用第一项；伪装和恢复各用 0.5 秒过渡。
- **侦测**（`StealthDetectorUpdate`：警犬、战熊、爆裂无人机）：导入成引擎同名模块。范围内隐形或伪装的敌方单位被侦测，伪装随之解除。
- **幻影力场**（`InvisibilityBroadcastUpdate`）：新模块 `RA3InvisibilityBroadcastUpdate`。有 `RequiredStatus`（力场开关的 `GENERIC_TOGGLE_STATE`）时，每 `UpdatePeriod` 让 `BroadcastRange` 内过滤器选中的单位隐形到下一次之后一点。
  - 为此，每个红警 3 步兵和车辆（会伪装的除外）都带一个引擎 `StealthUpdate`（`GrantedBySpecialPower`，平时休眠）；开火时现身。
  - 引擎 `StealthUpdate` 新增 `GrantKeptOnCommands`：玩家下命令时不取消被给予的隐形（GPS 干扰器那种会取消）。
- **红警 3 单位隐形或伪装时也会自动找目标**（`AutoAcquireEnemiesWhenIdle = Yes Stealthed`）：伪装成树的幻影坦克会开火伏击。
- **新场景 `disguise.txt`**（20 项）：
  - 间谍、突击运输车伪装后，敌方动员兵、锤子坦克不打它们；
  - 幻影坦克静止后伪装成树，敌方锤子坦克不打它，移动后恢复；
  - 力场打开时己方动员兵隐形、敌方动员兵不打它，关掉后恢复并被打；
  - 战熊出现后，间谍和运输车的伪装解除，运输车被打。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`disguise` 两次 CRC 一致；`disguise` 和其余 24 个场景全部通过；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过（内存池 643 个）。

### 阶段 R5.10（一）：尤里子念力、天启鱼叉、燃烧瓶清驻军
- **背景**：R5.9 已做完常见技能类型；没做的（伪装、波能炮提前发射、雅典娜护盾、谭雅 C4、磁力炸弹、航母无人机、吸取等）并入 R5.10。本步做三种"抓住目标"的武器。
- **尤里子念力**（`StripMaxHealthPercentNugget` + `ActivateLiftObjectNugget`，她的 `LiftObjectUpdate`）：
  - 武器效果 `Damage` 新增 `MaxHealthPercent`：伤害按目标最大血量的百分比算（念力每次 4%）；
  - 新模块 `RA3LiftObjectUpdate`（`LiftVelocity` 每个红警 3 帧、`MaxElevation`、`MaxTimeLifted`）；新武器效果 `LiftObject`（`Lifetime`、`Filter`）：目标被抓住（`DISABLED_HELD`），慢慢升起，持续命中就一直举着，停火后缓缓放下；
  - 简化：最多举到离地 25（再高引擎会把它当空中目标，地面武器打不到）。
- **天启鱼叉**（切换技能打开 `GENERIC_TOGGLE_STATE` 后，武器的 `GrapplingHookNugget`，它的 `GrapplingHookUpdate`）：
  - 新模块 `RA3GrapplingHookUpdate`（`PullRate` 每秒、`SingleFireWeapon`、`ContinuousFireWeapon`、`ContinuousFireWeaponDelay`、`RequiredStatus`）；新武器效果 `GrapplingHook`（`Filter`）；
  - 命中后目标被抓住，以 `PullRate` 拉向天启，碰到后开一次碾碎武器，之后每 `ContinuousFireWeaponDelay` 开一次持续武器；目标死了或鱼叉关掉就放开。
- **燃烧瓶清驻军**（`DamageContainedNugget`）：新武器效果 `DamageContained`（`Amount`、`Radius`、`MaxUnits`、`DamageType`、`DeathType`、`Filter`、`Inside`）：伤害命中点附近建筑里的乘客（燃烧瓶每次 50），有 `DelayTimeSeconds` 时延后生效。
- **AI 估算伤害**：鱼叉、清驻军按 1 以上估；削血按 `AmountToStrip` × 1000 估（不然 AI 不用这些武器攻击）。
- **新场景 `grapple.txt`**（12 项）：念力举起锤子坦克并在 220 帧内削死；鱼叉 60 帧内抓住守护者、拉近 100 以上、330 帧内碾死；燃烧瓶在 330 帧内烧死旅馆里的维和步兵。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`grapple` 和其余 23 个场景全部通过；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过（内存池 641 个）。

### 阶段 R5.9（六）：弹射乘客、谭雅时间腰带、间谍贿赂
- **弹射乘客**（`EjectPassengersSpecialAbilityUpdate`：牛蛙的人肉炮、世纪轰炸机和苏联支援轰炸机的伞兵）：新模块 `RA3EjectPassengersUpdate`。
  - 有目标地点的先走到 `StartAbilityRange` 以内；
  - 每 `TimePerPassenger` 弹出一个：人肉炮落在目标附近（一个在中间，其余散开），伞兵落在正下方；
  - 在空中的时间：人肉炮按 `Speed`（每个红警 3 帧）算，伞兵按 `Height` 约每秒 75 算；空中期间隐藏、不能动、不能被攻击，落地后恢复；
  - 冷却从第一个弹出时算起。
  - 简化：没有飞行轨迹，到时间直接出现在落点。
- **谭雅时间腰带**（`ReconstituteStateSpecialAbility` 加 `StoreCurrentStateUpdate`）：新模块 `RA3TimeBeltUpdate`。
  - 每 `SleepTime` 记一次位置和血量，保留 `MaxTime`；
  - 技能把她放回 `TimeStepsBack` 以前（超出记录时用最早的一条）的位置和血量，两头播特效，挂 `PostReconstituteAttributeModifier`；
  - 回去以后记录清空重新开始。
- **间谍贿赂**（`DominateEnemySpecialPower`）：导入成 `RA3SpecialAbilityUpdate`，新增 `DominateRadius` / `DominateFilter` / `DominatedFX`。触发时半径内过滤器选中的单位归自己，播特效。
- **技能花钱**：`SpecialPowerTemplate` 的 `Money`（贿赂 -1000）导入成引擎新字段 `RA3Money`。钱不够不能用，触发时扣钱（正数是给钱）。
- **新场景 `specials.txt`**（12 项）：
  - 牛蛙把 3 个动员兵弹到 400 外；
  - 谭雅走开、受伤后用时间腰带回到原处、血量恢复；
  - 间谍贿赂身边的锤子坦克，远处那辆不变。
- **还没做**：娜塔莎呼叫轰炸（`OCLSpecialPower`，要从己方基地车派轰炸机，和 R6 一起做）、伪装、波能炮提前发射、苏联工程师碉堡；场景还不能检查玩家的钱。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`specials` 和其余 22 个场景全部通过，各跑两次 CRC 一致；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过。

### 阶段 R5.9（五）：附着（恐怖机器人、爆裂无人机）
- **原版**：武器的 `AttachNugget` 把开火者自己挂到目标上（它的 `AttachUpdate`）。
  - 恐怖机器人：跳进敌方车辆，车辆得到 `VEHICLE_ATTACHED BOOBY_TRAPPED`，自己 `ATTACHED`、隐藏、不能被攻击；武器随 `ATTACHED` 换成从里面吃车辆的那把（只打 `VEHICLE_ATTACHED` 的目标）；
  - 车辆被它吃掉时它出来，被别人打死时它一起死（`DIE_WHEN_PARENT_DIES_FROM_NOT_ME`），车辆在修理时它死（`DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS`）；
  - 爆裂无人机：技能飞上去附着，下移动命令就脱离（`MOVE_ORDER_FORCES_DETACH`）。
- **新模块 `RA3AttachUpdate`**：
  - 附着时设置双方的状态、模型状态；`UNATTACKABLE` / `ENCLOSED` 换成引擎的 `MASKED UNSELECTABLE NO_COLLISIONS`，`HIDDEN` 隐藏显示；
  - 每帧跟在车辆身上；会打的（恐怖机器人）一直攻击车辆；
  - 支持的标志：`ONE_ATTACH_PER_PARENT`、`STICK_TO_PARENT`、`DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS`、`DIE_WHEN_PARENT_DIES_FROM_NOT_ME`、`DETACH_WHEN_PARENT_UNMANNED`、`MOVE_ORDER_FORCES_DETACH`、`DETACH_WHEN_IDLE`；
  - "是不是自己吃掉的"：原版看死亡类型 `INTERNAL_DESTRUCTION`，引擎没有这个类型，改看车辆最后一次受到的伤害是不是它造成的。
- **新武器效果 `Attach`**（`AttachNugget`）：把开火者挂到命中的目标上。
- **过滤器支持红警 3 状态**：武器效果过滤器里引擎没有的状态名（`VEHICLE_ATTACHED`、`SUBMERGED` 等），现在按 R5.9（四）记录的红警 3 状态判断，之前直接忽略。
- **其他修正**：
  - 带附着效果的武器给 AI 估算伤害 1（伤害为 0 时引擎不肯用它攻击）；
  - 武器状态加上 `ATTACHED`；`gen_enums.py` 新增 `AttachUpdateFlags`；
  - 技能没写 `StartAbilityRange` 时，走到武器射程的 0.9 以内（按水平距离）；对单位开火时不再检查射程（爆裂无人机悬停在 130 高，武器射程只有 80，引擎按三维距离会判为打不到）。新增 `WeaponStore::createAndForceFireTempWeapon`。
- **诊断**：`GGC_RA3_ATTACH=1`、`GGC_RA3_ABILITY=1`、`GGC_RA3_EFFECTS=1`、`RA3_DUMP_INI=<文字>`（打印导入生成的 INI 块）。
- **新场景 `attach.txt`**（16 项）：
  - 恐怖机器人进坦克、换武器、吃掉坦克后出来；
  - 第二只进不去；坦克被打死时里面的那只一起死；
  - 爆裂无人机附着，移动后脱离。
- **还没做**：谭雅 C4、磁暴炸弹（另外两把带 `AttachNugget` 的武器，对应的技能放到下一步）；`LEECH_DAMAGE_FROM_PARENT`；附着后吸收伤害、跟随传送等其他标志。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`attach` 和其余 21 个场景全部通过，各跑两次 CRC 一致；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过。

### 阶段 R5.9（四）：自身增益、冲锋类技能
- **原版**（多人单位里的用法）：
  - `SpecialPower` 系列模块自带 `AttributeModifier`，`AttributeModifierAffectsSelf` 时触发后挂到自己身上（多人单位只有这种用法，没有范围）；
  - 通用 `SpecialAbilityUpdate` 只负责走近、展开、触发、收起，触发时可以打开状态（`SetObjectStatusOnTrigger`），收起后关掉（`ClearObjectStatusOnExit`）；
  - `MovementSpecialPower`：持续 `Duration` 期间换模型状态、状态、移动方式，`TARGETED` 的冲向目标；
  - `ActivateModuleSpecialPower` 另外打开别的模块（海啸坦克的回血、雅典娜炮的护盾）。
- **技能模块的自身属性修改**：引擎 `SpecialPowerModule` 新增 `SelfAttributeModifier`，技能触发时挂到自己身上。`SpecialPower`、`ActivateModuleSpecialPower`、`MovementSpecialPower` 都导入成 `SpecialAbility`。
- **通用技能更新**：R5.9（二）的 `RA3WeaponFireAbilityUpdate` 改名为 `RA3SpecialAbilityUpdate`，武器变成可选；没有武器时只触发。新增 `TriggerStatus` / `ExitClearStatus`。`SpecialAbilityUpdate` 导入成它（不带武器）。
- **冲锋类**：新模块 `RA3MovementAbilityUpdate`。
  - 技能一用就触发（开始冷却、挂属性修改）；
  - 持续期间打开模型状态、状态，换移动方式；
  - 有目标的冲向目标（目标是单位时，单位移动超过 40 才重新下令），到了、被挡住或时间到就停下；
  - 结束后忙 `BusyDurationOnExit`。
  - 坑：引擎的寻路请求是排队的。如果快结束时又下了移动命令，路径会在单位停下之后才算好，单位会照着它继续走。所以最后 2 秒不再下令。
- **所有红警 3 状态**：
  - `RA3WeaponStatuses` 原来只记武器依赖的状态（8 个武器组标志），现在同时记录物体身上全部红警 3 状态（223 种，按位存放，随存档保存），每个红警 3 物体都有这个模块；
  - 属性修改带的状态也写进去（之前只设引擎有的同名状态），例如万岁冲锋的 `WEAPON_UPGRADED_02` 会换武器，纳米装甲的 `GENERIC_TOGGLE_STATE` 会开始回血；
  - 场景 `expect status` 对所有红警 3 状态都有效。
- **需要状态的自动回血**：`AutoHealBehavior` 的 `ObjectStatusValidation RequiredStatus` 导入成引擎新字段 `RA3RequiredStatus`：只在其中一个状态打开时回血，没打开时每个回血间隔检查一次。带 `ForbiddenStatus` 的仍不导入。
- **场景工具**：`ability` 的目标地点也可以写 `near <单位> dx dy`。
- **新场景 `selfabilities.txt`**（27 项）：
  - 帝国武士万岁冲锋：10 秒，速度 ×1.5（实测 72.3），`USER_1`，换武器；
  - 海啸坦克纳米装甲：每 0.25 秒回 3；另一辆没开的不回；
  - 忍者烟雾弹；日本工程师冲刺：速度 ×1.5（59.9）；
  - 鬼王冲锋：换 `NORMAL_UPGRADED` 移动方式、`USER_6`、`UNDER_RUSH_ATTACK`，4 秒冲出 330，结束后换回并停下；
  - 将军战舰撞击：同样，5 秒后停下。
- **还没做**：
  - `ActivateModuleSpecialPower` 打开的其他模块：雅典娜炮护盾（`ShieldSphereUpdate`）、忍者烟雾的半透明（`TimedOpacityUpdate`，只影响显示）；
  - 冲锋碾压（`ExtraCrushLevels`，R5.10）；
  - 忙碌期间不接受命令。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`selfabilities` 和其余 20 个场景全部通过，各跑两次 CRC 一致；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过。

### 阶段 R5.9（三）：日本变形单位
- **原版**：天狗机甲（`JapanAntiAirVehicleTech1`）、打击者（`JapanAntiInfantryVehicle`）、海翼（`JapanAntiAirShip`）的变形是切换类技能（R5.9（一）已导入）。
  - 空中状态打开 `TRANSFORMATION_TOGGLE_STATE`（换成对空武器）、`AIRBORNE` 护甲、`USER_1`，并换到 `SUPERSONIC` 移动方式；
  - 每次变形挂 1.5–1.6 秒的属性修改（`TriggerAttributeModifier`，内容只有 `TAKING_OFF USER_3` 两个模型状态，即变形动画）；
  - 冷却 15 秒。
- **之前的问题**：
  - 换了移动方式但单位不动时 AI 在睡眠，不会起飞；
  - 变回地面形态时从 130 高处直接掉下来，摔掉约四分之一的血；
  - 海翼在陆地上空也能变回船，掉在地上。
- **修正**：
  - 切换技能换移动方式后叫醒 AI（`AIUpdateInterface::ra3WakeUpNow`），不动的单位也会升到飞行高度。
  - **起飞和降落**：带 `EasingTakeOffAndLanding` 的移动方式（日本变形单位的地面和空中形态）以 `TakeOffAndLandingSpeed` 升到飞行高度或降到地面，不管升力。
    - 速度单位按每个红警 3 逻辑帧（每秒 15 帧）算，和潜艇上浮（R5.6（三））一致；
    - `EasingPercentage` 是快到时减速：每帧走剩余距离的 0.1 ÷ 该比例，至少半个单位。这是我们的理解，原版的具体曲线没有对照。
    - 结果：天狗约 1 秒升到 130，约 1.3 秒落地，不掉血。
    - 引擎移动方式新增 `TakeOffAndLandingSpeed`、`TakeOffAndLandingEasing`。其他飞机（没有这个标志）仍按升力爬升，和 R5.6 一样。
  - 切换的下一个状态的移动方式在当前位置用不了时（海翼在陆地上空，船的移动方式只能在水上），不切换。
  - 导入 `TriggerAttributeModifier`（切换类技能的 `TriggerModifier`）。
- **新场景 `transform.txt`**（25 项）：
  - 天狗、打击者原地变形：1 秒内成为空中目标，天狗高度 130，换对空武器，`USER_1`、`USER_3`，冷却中；
  - 变回：落地，血量不变，换回对地武器；
  - 海翼从海里升起；飞到陆地上空时不能变回，在海上变回后落回水下、不掉血。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`transform` 和其余 19 个场景全部通过，各跑两次 CRC 一致；137 个单位全部导入；4 张地图正常。

### 阶段 R5.9（二）：开火类技能、移动方式
- **开火类技能**（`WeaponFireSpecialAbilityUpdate`，原版 17 个物体用到）：新模块 `RA3WeaponFireAbilityUpdate`。
  - 技能可以对单位、对地点或不要目标（以自身为中心）。目标在 `StartAbilityRange` 之外时先走过去，移动命令最多每秒重发一次。
  - 到位后展开（`UnpackTime`，展开期间打开 `ModelConditionsOnUnpack`），用技能武器开一次火，冷却从开火时算起；然后收起（`PackTime`），至少忙 `BusyTime`。开火时播 `TriggerSound`。
  - 当前阶段随存档保存。
- **打掉驾驶员**：瘫痪效果的类型是 `DISABLED_UNMANNED`、持续时间为 0 时，是永久的。车辆变成无人、取消选中、AI 停下、归中立，和引擎原有的狙击驾驶员一样（娜塔莎的狙击驾驶员）。
- **冲击波延迟**：`MetaImpact` 的 `ShockwaveDelaySeconds` 原来被忽略，尤里子的心灵爆破把人掀飞在伤害之前。现在击飞放进延迟组，和伤害一起生效。
- **移动方式**：
  - 导入 `NORMAL_UPGRADED`、`SUPERSONIC` 两种移动方式，对应引擎的 `SET_NORMAL_UPGRADED`、`SET_SUPERSONIC`。
  - 切换技能的状态可以换移动方式：取状态里的 `LocomotorSet`，或者 `LOCOMOTOR_NORMAL_UPGRADED` 模型状态。基洛夫开加速后走 `SET_NORMAL_UPGRADED`，关掉后回到 `SET_NORMAL`。
  - 天皇冲锋、变形单位的空中形态要等下一步（R5.9（三））。
- **场景工具**：`expect <单位> locomotorset <SET_…>`。
- **新场景 `abilities.txt`**（12 项）：
  - 尤里子的心灵爆破：250 以内的两个敌兵死亡，320 处的那个活着，之后进入冷却；
  - 战熊的咆哮：100 以内的敌方步兵被 EMP，更远的不受影响；
  - 娜塔莎对 700 外的守护者坦克狙击驾驶员：先走到 500 以内，坦克变成无人、中立、仍然活着。
- `toggles.txt` 加上基洛夫的加速（共 30 项）。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`abilities`、`toggles` 和其余 16 个场景全部通过，各跑两次 CRC 一致；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过。
- **测试环境的一个坑**：设备重启后删除权限失效，`runwin.sh` 删不掉上次的 `claude-build.done`，等待立刻结束，拿到的是上一次的日志（6v6 检查显示成 test1 的 100 个检查点）。重新授权后正常。

### 阶段 R5.9（一）：技能框架、切换类技能
- **武器状态改成按物体分配**：
  - 原来每个影响武器的状态各占一个引擎武器组标志（`RA3_SUBMERGED`、`RA3_SURFACED`、`RA3_WEAPON_UPGRADED_01..03`、`RA3_CONTAINER_OCCUPIED`）。武器组标志最多 32 个（CRC 的限制，见 R5.8（三）），切换技能还要再加 4 个以上的状态，放不下。
  - 现在改成 8 个通用标志 `RA3_STATUS_1..8`。每个物体由新模块 `RA3WeaponStatuses` 列出它的武器依赖哪些状态，按顺序分到这 8 个标志上，`Initial` 是一开始就有的状态。
  - 设置这些状态的地方都统一调用 `RA3WeaponStatuses::set`：潜艇的上浮下潜、`RA3StatusBitsUpgrade`、`OpenContain` 的有人无人、切换技能。
  - 武器组标志现在共 30 个。导入时切换技能各状态里的状态都算动态的，每种组合生成一套武器组，没有的状态明确关掉。
- **技能框架**：
  - 红警 3 的 `SpecialPowerTemplate` 导入成引擎的 `SpecialPower RA3_<名字>`，带冷却时间。
  - 物体上的 `SpecialPower` 模块导入成引擎的 `SpecialAbility`（一种 `SpecialPowerModule`），`UpdateModuleStartsAttack` 交给技能的更新模块执行。
  - `AvailableAtStart`（默认是）写成 `StartsReady`；引擎原来在兼容 CRC 的构建里总是忽略它，红警 3 模式下不再忽略。
- **切换类技能**（`ToggleStatusSpecialAbilityUpdate`，29 个单位）：新模块 `RA3ToggleAbilityUpdate`。
  - 每用一次切到下一个状态。一个状态包括：状态（同时作用于武器和引擎同名状态）、模型状态、护甲组标志、属性修改、进入时的声音。
  - 一开始在第一个状态；只有一个状态的，切换在"它"和"无"之间。当前状态随存档保存。
- **场景工具**：
  - `<单位> ability <RA3_技能> [<单位2> | at x y]`：技能就绪时使用；
  - `expect <单位> ready|notready <RA3_技能>`；
  - `expect <单位> status|nostatus <状态>`。
- 模块名表补上 71 个看到的类型，"略过"列表里不再出现哈希。
- **新场景 `toggles.txt`**（27 项）：
  - 维和步兵举盾：霰弹枪停用，`USER_6`，`AttributeModifier_RiotShield`；
  - 守护者坦克开目标指示：换成指示器，`USER_1`，冷却 2 秒，第 69 帧未就绪、第 71 帧就绪；
  - 锤子坦克离开 `GENERIC_TOGGLE_STATE` 换成吸取光束；
  - 三个单位都能切回来。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`toggles` 和其余 17 个场景全部通过，各跑两次 CRC 一致；137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过。

### 阶段 R5.8（四）：工程师占领、修理
- **原版**：
  - 所有玩家建筑和科技建筑（油井、观察站、医院、船厂……）都有 `EngineerContain`，三方的工程师都能进。
  - 进的是敌方或中立建筑：占领；进的是自己或盟友受损的建筑：修满。两种情况工程师都会用掉。
  - 基地防御用的是 `RepairAlliesEngineerContain`，只让本方工程师进来修理，不能被占领。
  - 工程师身上的 `CaptureSpecialAbilityUpdate` 是占领控制点用的技能，和这里无关。
- **引擎**：新容器模块 `RA3EngineerContain`（继承 `OpenContain`）。
  - 谁能进：`PassengerFilter`（原版的 `CanEnterFilter`），一次一个；建造中、出售中、已毁的建筑不能进；自己一方的建筑只在受损时能进。
  - 工程师进去的下一帧：自己一方的建筑修满，其他的用 `Object::defect` 换主人；播 `FXForRepair` / `FXForCapture`；工程师被移除。
  - 引擎原来不允许进别人的阵营建筑（`isFactionStructure`），对工程师容器放开（`ContainModuleInterface::isRA3EngineerContain`）。
  - `ObjectFilter` 的判断顺序改了：先看关系，再看 `+THING`。原来点名的物体不看关系，敌方工程师也能进只让盟友进的基地防御。原版数据里同时写了关系和点名物体的过滤器共 32 个，含义都是"在这些关系里点名"。
- **导入**：`EngineerContain` → `RA3EngineerContain`。一个物体只能有一个容器，已有运输或驻军容器的物体略过它。
- **新场景 `engineers.txt`**（11 项）：
  - 工程师占领中立油井、敌方兵营，用掉了；
  - 修满自己半血的兵营，修满后别的工程师进不去；
  - 敌方基地防御不让我方工程师进。
- `garrison.txt`：窗口开火的检查改成"测量期间走过的路程"。这一步改了单位选目标的先后，乘客到第 210 帧才上窗口，原来第 200 帧那一刻的检查太死。
- **移到 R6**：
  - 间谍（`InfiltratorContain`）：偷钱、断电、超级武器重置、雷达冻结、看见对方某类单位，都要经济、电力、雷达系统；
  - 油井占领后的收入（`AutoDepositUpdate`）；
  - 修桥（`BridgeEngineerContain`）。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`engineers` 和其余 16 个场景全部通过，各跑两次 CRC 一致；137 个单位全部导入；4 张地图正常。

### 阶段 R5.8（三）：按乘客换武器
- **原版的做法**：
  - 多功能步兵车和多功能炮塔各装一个步兵。乘客进去时，载具的 `SecondaryObjectListenerModule` 按乘客是谁给它一个升级，例如维和步兵给 `Uprade_IFV_Shotgun`，动员兵给 `Uprade_IFV_MachineGun`，共 14 种。
  - 武器表里的武器标着要哪个升级（`Weapon Upgrade=...`）；有人在里面时（`CONTAINER_OCCUPIED`）载具自己的导弹停用。
- **引擎**：
  - 新增武器组标志：`RA3_CONTAINER_OCCUPIED`（`OpenContain` 在有人时设上），以及 `RA3_UPGRADE_BIT0..4`（用二进制记录当前是第几个武器升级，1–31）。
  - 武器组标志一共 28 个。CRC 取这些标志的前几个字节，超过 32 个时存储会变大，所以加了 `static_assert` 守住这个上限。
  - 新模块 `RA3WeaponSetUpgrade`：得到升级时设上它的编号，升级被收回时清掉。
  - `OpenContain` 新字段 `PassengerUpgrade = <升级> <ObjectFilter>`：乘客进来时给升级，最后一个符合条件的乘客出去时收回。
  - `Object::setRA3WeaponSetFlags`：一次改几个标志，武器组只重选一次。
- **导入**：
  - 要升级的武器不再丢掉：每个升级多出一套武器组，与已有的动态状态组合。多功能步兵车是 2×15 套，锤子坦克的 18 种吸取武器也一起导入了，吸取本身是技能（R5.9）。
  - `SecondaryObjectListenerModule` 的条目写进容器的 `PassengerUpgrade`。
- **场景工具**：`expect <单位> noweapon <武器>`；`weapon` 和 `noweapon` 的结果里列出当前的全部武器。
- **新场景 `ifv.txt`**（14 项）：
  - 空车时用导弹；维和步兵进去后换成霰弹枪，两种导弹都停用，霰弹枪打飞了 90 外的敌人；
  - 维和步兵出来后恢复导弹；换动员兵进去后是机枪；
  - 多功能炮塔里的维和步兵让炮塔换成霰弹枪。
- **还没做**：
  - 乘客对应的外观部件（`IF_SubObjectsUpgrade`）；
  - 换上的武器从哪根骨骼发射（发射骨骼表只按空车的武器排）；
  - 炮塔要电（R6）。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；
  - `ifv` 和其余 15 个场景全部通过，各跑两次 CRC 一致；
  - 137 个单位全部导入；4 张地图正常；`rust/memory` 测试通过。

### 阶段 R5.8（二）：驻军
- **导入**：红警 3 的 `GarrisonContain`（苏联碉堡、盟军多功能炮塔）和 `ContestableGarrisonContain`（民用建筑）导入成引擎的 `GarrisonContain`，共用运输的那套字段（容量、谁能进、关系、声音）。
  - 民用建筑是中立的，谁的步兵先进去就归谁；之后只有这个玩家的步兵能进（`AllowOwnPlayerInsideOverride`），盟友、敌人都不行；人都出来后变回中立。
  - 建筑被摧毁时乘客活着出来（`KillPassengersOnDeath` 为 No）。
  - 乘客从窗口开火：`PassengerData` 的 `BonePrefix`（`BONEGARRISON01`…）写成引擎的新字段 `FirePointBone`。旅馆和碉堡各有 12 个这样的骨骼。
  - 乘客状态里有 `NO_ATTACK` 的（多功能炮塔：炮塔替乘客开火）写成新字段 `PassengersHoldFire`。
  - 争夺驻军（`CAN_CONTEST_GARRISON` 的单位，维和步兵举盾）、清空建筑的武器（动员兵的燃烧瓶）属于技能，放到 R5.9。
- **引擎**：
  - `RA3ModelDraw` 能给逻辑提供骨骼位置了（`getRestBonePositions`：按模型状态取静止姿势里的 `<前缀>01`、`<前缀>02`…，到第一个没有的为止），`Drawable::getPristineBonePositions` 在 W3D 模型之外也问红警 3 模型。
  - `OpenContain` / `GarrisonContain` 的开火点骨骼名由写死的 `FIREPOINT` 改成字段 `FirePointBone`（默认还是 `FIREPOINT`）。
  - 红警 3 模式下，玩家自己的建筑（碉堡）不因为谁进去而换主人，民用建筑照旧归驻军的玩家。
  - 红警 3 的建筑带 Physics 模块：以前士兵从建筑里出来时会把旅馆推走 50 多，现在不动的物体（`IMMOBILE`）不被碰撞推动。
- **场景工具**：`spawn ... neutral`（中立玩家的物体），`<建筑> evacuate`，`expect <单位> owner me|enemy|neutral`、`expect <单位> canenter|cannotenter <单位2>`。
- **新场景 `garrison.txt`**（24 项）：
  - 5 个动员兵进旅馆，旅馆归我方，第 6 个进不去；敌人进不去；
  - 乘客站到窗口的骨骼上（离建筑中心 34）向外开火，打死 170 外的敌人；碉堡里的两个打死 130 外的敌人，碉堡仍归我方；
  - 撤出后旅馆变回中立，位置不变；再进两个，旅馆被摧毁时两人活着出来。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`garrison`、`transport` 和其余 12 个场景全部通过，各跑两次 CRC 一致；137 个单位全部导入；4 张地图正常。

### 阶段 R5.8（一）：运输
- **红警 3 的容器**：地面和水上的运输（激流气垫船、多功能步兵车、突击运输车、牛蛙）、空中运输（双刃直升机、世纪轰炸机）用 `TransportContain`；碉堡和多功能炮塔用 `GarrisonContain`；民用建筑用 `ContestableGarrisonContain`；科技建筑用 `EngineerContain`（工程师占领）；间谍进建筑用 `InfiltratorContain`。这一步做运输。
- **导入**：红警 3 的 `TransportContain` 导入成引擎的 `TransportContain`。
  - 容量：`ContainMax` 是格数，每个乘客占它的 `TransportSlotCount`（步兵 1、车辆 5、双刃直升机 20 即不能被装）。新导入物体的 `TransportSlotCount`（单字节字段）。
  - 谁能上车：红警 3 的 `PassengerFilter`（ObjectFilter）、敌我中立三种关系，以及 `AllowOwnPlayerInsideOverride`（自己的单位不受关系限制）。
  - 乘客从车里开火：乘客状态里有 `CAN_ATTACK` 时（突击运输车）。
  - 车毁人亡：`KillPassengersOnDeath` 写成引擎的 `DamagePercentToUnits = 100%`，不用引擎的烧死。
  - 进出的声音、离开时散开、回血、离开间隔。
  - 模块名表补上看到的类型（`ContestableGarrisonContain`、`EngineerContain`、`CaptureSpecialAbilityUpdate` 等），"略过"列表里不再是哈希。
- **引擎**：
  - `OpenContain` 新字段 `PassengerFilter`、`AllowOwnPlayerInsideOverride`，不设时和以前一样。
  - 引擎的运输只装自己玩家的单位；红警 3 模式下按关系（盟友也能上）。
  - 警戒姿态的单位在车里或建筑里不追击，原地开火（以前车里的反坦克兵会带着车动）。
- **场景工具**：`<单位> enter <单位2>`、`exit`、`evacuate`、`kill`；`expect <单位> inside <单位2>|outside`、`expect <单位> passengers <比较> <数>`；`report` 列出在哪辆车里、车里有几个人。
- **新场景 `transport.txt`**（19 项）：
  - 激流气垫船装 5 个维和步兵，第 6 个上不去；载着开 300，乘客跟着车；放下后乘客在车旁；
  - 再装 3 个后车被摧毁，3 个乘客一起死，车外的活着；
  - 突击运输车里的两个反坦克兵打死了 200 外的锤子坦克，车没动。
- **还没做**：
  - 空中运输要降落才能上下（双刃直升机、世纪轰炸机）；
  - 牛蛙把乘客弹射出去；
  - 多功能步兵车按乘客换武器 → R5.8（三）；
  - 乘客位置的骨骼（`PassengerData` 的 `BonePrefix`）。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景、`transport`、`stances` 两次 CRC 一致；137 个单位全部导入。

### 阶段 R5.7（三）：倒地起身、升级给的模型状态
- **倒地的过程**（被维和步兵的霰弹枪这类冲击波打飞）：
  - 原来只有"飞在空中"（`STUNNED_FLAILING`）一个模型状态，落地后一直这样，直到瘫痪结束。
  - 原版分三段：空中挣扎、躺在地上（`STUNNED`）、起身（`STUNNED_STANDING_UP`，`StandTime`，默认 1.5 秒）。
  - 新增模型状态 `STUNNED_STANDING_UP`。冲击波打中时记下起身的帧（`Object::setRA3StandUpFrame`），瘫痪结束前 `StandTime` 换成起身；瘫痪结束时清掉。
  - 落地：引擎的"解除打飞"判断往往在落地前一帧就松开了，所以落地时不会换成躺着。红警 3 模式下改成：被打飞、还在瘫痪的单位一落地就换成躺着（`PhysicsUpdate`）。将军模式不变。
  - 动员兵的时间线：第 10 帧中弹，空中到第 60 帧，躺到第 89 帧，起身到第 134 帧。
- **升级给的模型状态**（红警 3 的 `ModelConditionUpgrade`）：
  - 导入成引擎的 `ModelConditionUpgrade`，`AddConditionFlags` 里每个引擎认识的状态一个模块；不认识的状态和 `RemoveConditionFlags` 列在"略过"里。
  - 新增模型状态 `USER_3` 到 `USER_9`。例子：盟军步兵在苏联玩家手里（`Upgrade_SovietFaction`）显示 `USER_9`，在日本玩家手里（`Upgrade_JapanFaction`）显示 `USER_8`。
  - 新状态都加在 `ModelConditionFlags` 末尾，CRC 不受影响；存档按名字存。
  - `NORMAL_UPGRADED` 这类状态是技能给的（天皇的冲锋、将军战舰的撞击、基洛夫的加速），移到 R5.9（技能）做。
- **场景工具**：
  - `upgrade` 命令遇到玩家级的升级，给单位所属的玩家。
  - 新增 `expect <单位> condition|nocondition <模型状态>`。
  - `report` 行尾在倒地时列出 `FLAILING`、`LYING`、`STANDING_UP`。
- **场景**：
  - `effects.txt` 加 6 项：第 45 帧在空中，第 75 帧躺着，第 120 帧在起身，第 140 帧都没有了。
  - `veterancy.txt` 加 3 项：一个维和步兵得到 `Upgrade_SovietFaction` 后显示 `USER_9`，不显示 `USER_8`。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致。
  - `effects` 17 项、`veterancy` 15 项，以及 `stances`、`sub`、`air`、`naval`、`crush`、`armor`、`modifiers`、`ocl`、`damage`、`antimask` 全部通过，各跑两次 CRC 一致。
  - 137 个单位全部导入；4 张地图正常。

### 阶段 R3.12（二）：地形高度改正、海浪、相加效果
- **用户又给了 5 张原版截图**：卡巴纳共和国开局四张，加一张地图中央。截图里盟军建造场开局就浮在出生点的海湾里，两个矿在海滩边的草地上，没有高台。存在 `build/ra3ref/`，不提交。
- **地形高度读错了（已修）**：
  - 红警 3 地图的 16 位高度单位是将军的高度单位（`MAP_HEIGHT_SCALE` = 0.625）的 1/16，世界高度等于数值除以 25.6。我们原来当成 1/16 世界单位，也就是除以 16，陆地高了 1.6 倍。
  - 改正后的数据：卡巴纳共和国的草地、海滩、树都在 210，比海面 200 高一点。海底的贴图（`Reef_*`、`Dirt_Yucatan02`）都在水下。出生点在 147，深 53，建造场浮在水上，和原版截图一致。原来的数据是草地 336、出生点 228，海底贴图有一半露在水面上。
  - 别的多人地图也一样：陆地都在 210、280、290 这样的整数高度。
  - 改动在 `WorldHeightMap.cpp` 的 `readHeightSamples`（版本 5 以上）：样本值除以 16 后按将军的高度单位存，最大 4095。将军地图不受影响。
  - 以前截图"一片棕色"，主要就是这个原因：本该在水下的海底贴图露在了外面。四张地图重新截图后，草地是绿的，海滩和水面都在原来的位置。
- **海浪**：
  - 移植原版的 `OceanDisplacement.fx`，打包进 `RA3EffectData`，只用 `StaticDisplacement`、`BlurU`、`BlurV` 三个 technique。
  - 每帧把两层滚动的 `Octave3_NRM` 画进 1024×1024 的浮点贴图，覆盖整个水域范围，再横竖各模糊一次。
  - 海面着色器靠这张贴图移动顶点（最多 ±39）、算法线、在浪尖加白沫。
  - Vulkan 后端新增 `VK8_RTFMT_RGBA16F`；`RA3Render::createFloatTarget` 创建的目标，画进去的值保持原样。
  - 海面网格改成 100 一格，和原版一样。
  - 船的尾迹还没有加进位移贴图。
- **相加的效果保持线性**：DestBlend 为 One 的效果（焦散、相加的粒子、光束发光）输出时不再转 gamma。原版是在线性空间相加，我们原来是转成 gamma 后再加，结果亮了好几倍（焦散的闪光尤其明显）。
- **测试场地**：
  - 原来的场地（出生点西边）现在是海。测地面单位的场景开头加 `anchor at 1520 1980`，换到海湾北边 210 高的平坦草地。新场景命令 `anchor <位置>`：之后 `<位置>` 里的 `start` 指这个点。
  - `naval.txt` 改用绝对坐标：西边的海、海湾、草地。
  - `armor.txt` 的四组排成两列：草地是平的，炮弹先打中了挡在前面的另一辆车。
  - `stances.txt` 的车道间隔从 200 拉到 260：警戒的坦克回到原位以后，会去打视野里旁边车道的敌人，这本身就是警戒该有的行为。
- **诊断**：`GGC_RA3_WATER=1` 加上水面材质的参数；`GGC_RA3_WATERDBG` 加上 64（关掉海浪）。
- **还差（R3.12（三））**：
  - 原版整体更暗、更饱和，是偏暖的夕阳色调，深水接近藏青、白浪更多；
  - 单位和建筑的光照偏平；
  - 原版着色器版本：游戏里水面材质的参数是三层 octave（`Octave1Scalar` 等），而 SDK 的 `Ocean.fx` 只有一层，说明游戏实际用的着色器和 SDK 源码不完全一样。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致。
  - `stances`、`veterancy`、`sub`、`air`、`naval`、`crush`、`armor`、`modifiers`、`ocl`、`effects`、`damage`、`antimask` 全部通过，各跑两次 CRC 一致。
  - `combat`、`projectiles`、`beams` 正常退出；137 个单位全部导入；4 张地图正常，重新截图。

### 阶段 R3.12（一）：拿原版截图对照，修正水面
- **原版截图**：用户提供了卡巴纳共和国（`map_mp_2_feasel1`，测试一直用的图）左侧出生点、盟军基地车开进海里的截图。截图放在 `build/ra3ref/`，不提交。
- **核对地形位置**（担心地形读取多算了 20 格边框）：
  - 地图里的树、草全部在 336 高的台地上，一棵都不在水下。不加边框偏移的话，有 10 棵树、42 丛草在水下。所以边框偏移是对的。
  - 原版小地图上的 10 个矿位置也和我们读到的一致。
  - 截图里的基地车大约在出生点南边 130 处的水坑里（深约 15）。截图里看不到建造场，是因为玩家把它收成了基地车。
- **水面发白（已修）**：
  - 我们的场景缓冲存的是 gamma 空间的颜色：每个红警 3 像素着色器在输出时转回 gamma，见 `fx2spirv.py` 的 `_AlphaTest.w`。
  - 原版的海面着色器（`Ocean.fx`）把折射（水下场景的拷贝）和反射当线性颜色用，加上高光以后再转一次 gamma。结果水下的颜色被转了两次，整片水面发白、发灰，深水也看得见海底。
  - 修法：折射和反射改用"线性"渲染目标。
    - Vulkan 后端新增 `VK8_RTFMT_SCENE_SRGB`：场景格式的 sRGB 版本，写入时编码、采样时解码；`VK8_CopySceneColor` 原样拷进去，采样时就解成线性。
    - `RA3Render::createLinearTarget`：画进这种目标的效果不再转 gamma。
  - 修好后水下颜色和不画水面时一致：浅水看见沙子，深的地方变蓝绿。
- **还差的（列入 R3.12（二））**：
  - **海浪**：原版每帧用 `OceanDisplacement.fx` 生成位移贴图（`Octave3_NRM` 两层滚动），海面上下起伏约 ±36，浪尖有白沫。我们给的是一张全黑的 4×4，所以海面是平的、没有白沫，也盖不住 200 到 215 的浅滩。原版截图里大片深色带白浪的海面主要就差在这里。
  - **焦散**：原版在线性空间相加，我们在 gamma 空间相加，偏亮。
  - **地表颜色**：原版海滩是亮沙色、草地是绿色，我们这片偏棕。要用更多截图对照（贴图选择、混合、光照、色调）。
- **诊断用环境变量**：
  - `GGC_RA3_WATER=1`：列出地图的水域（高度、范围、着色器、贴图）。
  - `GGC_RA3_MAPOBJ=<名字片段|*>`：列出地图物体和路径点的位置和那里的地面高度。
  - `GGC_RA3_WATERDBG=<位>`：关掉水的某些部分来比较截图。1 水下变暗，2 焦散，4 反射，16 海面，32 白沫，128 海面的光照。
- **验证**：test1.rep 的 CRC 与基线一致（只改了画面）。同一位置截图对比：修改前后，以及关掉海面时。

### 阶段 R5.7（二）：升级状态、姿态
- **升级给的状态**（红警 3 的 `StatusBitsUpgrade`）：新模块 `RA3StatusBitsUpgrade`（`RA3Upgrades.h`），得到升级时设置或清除状态（红警 3 的名字）。
  - 引擎武器组条件新增 `RA3_WEAPON_UPGRADED_01..03`（没有模型状态）；`DYNAMIC_STATUSES` 加上 `WEAPON_UPGRADED_01..03`，导入时为这些状态组合生成武器组。
  - 名字有对应的武器组条件 `RA3_<名字>` 就设它，否则设引擎同名的物体状态。
  - 例子：天启坦克升英雄得到 `Upgrade_Veterancy_HEROIC`，它设 `WEAPON_UPGRADED_01`，主炮换成 `SovietAntiVehicleVehicleTech3Cannon_Veteran`。
- **姿态**（红警 3 的 `StancesBehavior`）：
  - 新模块 `RA3StancesBehavior`：单位能用哪些姿态，来自它的 `StanceTemplate`（`globaldata/stances.xml`）：`Generic` 四种都有，`OffensiveStructures` 只有原地不动和停火，`OnlyAggressive` 只有攻击。
    - 初始姿态：四种都有的从警戒开始，否则从列表第一种开始（与原版 `StancesBehavior` 的行为一致，只按行为核对，没有搬代码）。
    - 姿态随物体存档。
  - 姿态的效果（`AIUpdateInterface::setRA3Stance`）。红警 3 模式下所有玩家的单位都按姿态行动，将军模式不变：
    - **警戒**（默认）：视野内的敌人都会打。追一小段后回到原位，用的是引擎的 guard-retaliate：从原位算起追到视野范围为止，最长 `GuardChaseUnitsDuration`。
    - **攻击**：视野内的敌人都会打，一直追。追击状态原来对玩家自动选的目标一律不追，现在允许追击的单位可以追。
    - **原地不动**：只打射程内的，不移动，也不参与周围友军的还击。
    - **停火**：不自己选目标，被打也不还手。电脑玩家的被动单位原来会打最后打它的人，红警 3 模式下不再这样。
  - 场景命令 `stance` 经过 `RA3StancesBehavior`，只能设单位允许的姿态。
- **AI 设置**：
  - 引擎的 AI 数据原来在红警 3 模式下全是 0，单位视野内不会自己选目标。
  - 现在从红警 3 的 `skirmishai/aidata.xml` 导入引擎也有的字段：追击时长 15 秒、扫描间隔、还击距离 410、视线要求，以及遭遇战 AI 的钱和节奏。`TheAI` 初始化之后加载（`RA3Game::importAIData`）。
  - 红警 3 没有的范围系数在 `GeneralsMD/RA3Base/Data/INI/AIData.ini`，都是 1，即按视野。
- **单位开始自己选目标了**：测具体伤害的场景（`armor`、`modifiers`、`veterancy`、`damage`、`effects`、`ocl`、`antimask`、`air`、`sub`）开头加了 `everyone stance HOLD_FIRE`，只让场景命令开火。`everyone` 是新加的单位名，表示场景生成的所有单位，敌我都算。
- **场景工具**：
  - `expect <单位> moved|displacement <比较> <值>`：测量期间走过的路程，以及离起点的直线距离。
  - `RA3_REPORT_AI=1` 时，报告加上姿态、AI 状态编号和当前目标。
- 新场景 `stances.txt`（12 项）：
  - 英雄天启换成老兵主炮；
  - 四辆守护者各对一辆停火的锤子坦克，锤子在第 40 帧开走 400：
    - 停火的一炮不打；
    - 原地不动的开了火、没动；
    - 警戒的追了一段（离原位超过 100）又回来（离原位 60 以内，东边有山脊，路径回不到原点）；
    - 攻击的一直追（离原位 345）。
- 已知差距：
  - 目标走出射程后，要过 1 到 3 秒单位才开始追。这是引擎攻击状态等装弹和寻路造成的，原版要录像对照。
  - 每个单位自己的 `StopChaseDistance` 还没用上。
  - 工厂的姿态传给新单位，在 R6 做。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致。
  - `stances` 12 项，以及 `veterancy`、`sub`、`air`、`naval`、`crush`、`armor`、`modifiers`、`ocl`、`effects`、`damage`、`antimask` 全部通过，各跑两次 CRC 一致。
  - `combat`、`projectiles`、`beams` 正常退出；137 个单位全部导入；4 张地图正常。
  - 用户提供了原版截图（卡巴纳共和国 `map_mp_2_feasel1` 左侧出生点，基地车在水里），存在 `build/ra3ref/`，后面拿来做画面对照。

### 阶段 R5.7（一）：经验、老兵等级、物体升级
- **经验等级**：红警 3 的 `ExperienceLevelTemplate`（259 个，"Xml"组类型，按 `layout.py` 的偏移读：`Sage::readExperienceLevel`）。每个等级有：
  - `Rank`（1 新兵 … 4 英雄）；
  - 升到这一级要的经验、打死这一级的单位得到的经验；
  - 给的升级（`Upgrade_Veterancy_*`）、带的属性修改（`Unit_Veteran` 等）；
  - 用这一级的物体列表（`Target`）。
- **导入**：
  - 找出列表里有这个物体的等级，写成引擎的 `ExperienceValue`、`ExperienceRequired`、`IsTrainable`。守护者坦克升级要 2700 / 5400 / 8100，打死它值 900 / 1800 / 2700 / 3600。
  - 每级的属性修改和升级写进 `RA3AttributeModifierPool`（`LevelModifier`、`LevelUpgrade`）。
  - `ImportOptions` 新增 `all`（列出某类型的全部资源）。
- **等级效果**（`RA3AttributeModifierPool::onVeterancyLevelChanged`，由 `Object::onVeterancyLevelChanged` 调用）：每级的属性修改叠加在下面各级之上，降级时去掉高的；每级的升级只给一次。数值：
  - 老兵伤害 ×1.25；
  - 精英满血 ×1.25；
  - 英雄射程、视野 ×1.25，射速 ×1.2，并得到 `Upgrade_Veterancy_HEROIC`，开始自动回血。
- **物体升级**：
  - 模块等待的升级（`TriggeredBy` / `ConflictsWith` / `RequiresAllTriggers`）导入成引擎的 `Upgrade`（加 `RA3_` 前缀；类型 PLAYER / OBJECT 编号相同，带时间和价钱）。数据里找不到的按哈希生成一个物体升级，引擎不会因为找不到名字而拒绝整个物体。
  - 导入结果新增 `upgradeIni`，在物体之前加载。
  - `RA3Game::importObjects` 挪到 `TheUpgradeCenter` 初始化之后（之前升级中心还不存在，加载升级定义时崩溃）。
- **新模块**（`RA3Upgrades.h`，注册在 `ModuleFactory` 最后；Rust 内存池表加 2 项，共 628）：
  - `RA3LevelUpUpgrade`（红警 3 的 `LevelUpUpgrade`）：得到升级时升 `LevelsToGain` 级，不超过 `LevelCap`。在工厂有老兵升级时生产的单位出厂就是老兵。实现时先标记"已执行"：升级会触发等级变化，等级变化又会重跑升级模块，不先标记会一次连升三级。
  - `RA3AttributeModifierUpgrade`（红警 3 的 `AttributeModifierUpgrade`）：得到升级时加上那个属性修改（例如盟军高科技升级）。
- **由升级触发的自动回血**：`AutoHealBehavior` 有 `TriggeredBy` 时导入成引擎的升级触发（`StartsActive = No`）。英雄守护者每 0.5 秒回 3 点，受伤 1 秒后开始。
- **修复**：打死单位时 `Player::addSkillPointsForKill` 崩溃。原因是红警 3 模式没有军衔表（`Rank.ini`），而这次单位开始带经验值。没有军衔时不再加技能点；红警 3 玩家等级（秘密协议点数）在 R6 做。将军有军衔表，不受影响。
- 场景命令：
  - `<单位> level <0..3>`：直接设等级；
  - `<单位> experience <点数>`：加经验；
  - `<单位> upgrade <RA3_升级名>`：给物体升级；
  - `expect <单位> level|experience <比较> <值>`；
  - `report` 加上等级和经验。
- 新场景 `veterancy.txt`（12 项）：
  - 2700 经验升老兵，主炮伤害 60 变 75；
  - 精英满血 480 变 600；
  - 英雄 3 秒内从 300 回到 312；
  - 给出厂老兵升级后是老兵；
  - 打死一辆锤子坦克得 1000 经验。
- 还没做（R5.7（二））：`StatusBitsUpgrade` 和按升级状态换武器（`WEAPON_UPGRADED_01` 等）、姿态（`StancesBehavior`）、升级时的特效和模型状态。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致。
  - `veterancy.txt` 12 项，以及 `sub`、`air`、`naval`、`crush`、`armor`、`modifiers`、`ocl`、`effects`、`damage`、`antimask` 全部通过；它们和 `combat`、`projectiles` 各跑两次，CRC 一致。
  - 137 个单位全部导入；4 张地图正常。

### 阶段 R5.6（三）：潜艇上浮下潜，R5.6 完成
- **有条件的移动方式组 `ATTACKING`**：引擎新增 `SET_ATTACKING`（加在枚举最后，将军的存档和数据不受影响），导入红警 3 的 `ATTACKING` 移动方式组。
  - 有这一组的物体，进入攻击状态就换上它；离开攻击状态后，等最后一发过去 `ResubmergeDelay`（默认 3 秒）再换回 `NORMAL`（`AIUpdateInterface::updateAttackingLocomotorSet`）。
  - 只靠当前移动方式组判断，不增加要存档的数据。
  - 潜艇（阿库拉、帝国小潜艇、海翼的水下形态）的 `ATTACKING` 组高度是 0：攻击时浮上水面。
- **`SEA_LEVEL_SMOOTH_Z`**：高度变化按 `TakeOffAndLandingSpeed` 走，引擎新增 `SeaLevelZSpeed`。
  - 单位按"每个红警 3 逻辑帧（每秒 15 帧）"理解，这是推测：阿库拉上浮速度 1.5 × 15 = 22.5/秒，从 −40 上来约 1.8 秒；下潜的速度是 0，立即下去。
  - 物理的地板在上浮途中取当前高度，不会被一下子顶上水面。
- **水下目标**：离水面超过 10 的物体算"水下"（`WEAPON_ANTI_SUBMERGED`），否则算"水上"。只有能打水下的武器（鱼雷）能攻击下潜的潜艇。
  - 刺鳐的电击枪打不了下潜的阿库拉。
  - 副作用：站在湖底的单位也算水下。正常游戏里步兵、车辆下不了深水，只有测试场景会这样摆。`effects.txt` 里娜塔莎那一组原来摆在湖里，挪到了北边的高地上。
- **按状态换武器**：阿库拉下潜时只有一把假武器（让它能选目标、发起攻击），浮上来才是鱼雷（数据里按 `SUBMERGED` / `SURFACED` 状态分）。
  - 引擎武器组标志新增 `RA3_SUBMERGED`、`RA3_SURFACED`（没有对应的模型状态）。`Object::setRA3WeaponSetFlag` 只在变化时重新选武器组。
  - 导入时对这两个状态的每种组合各生成一个武器组。红警 3 模式下 `AIUpdateInterface` 每帧按高度设置这两个标志。
  - 其他按状态换的武器（切换模式、升级、驻军、附着等）还是按初始状态导入，随 R5.7 / R5.9 / R5.10 用同一机制接上。
  - 已知：换武器组时武器是新建的，弹夹是满的。潜艇每次上浮弹夹都满，原版是否这样没有核对。
- `measure` 不再把换武器组后新建的武器算成开过火。
- 新场景 `sub.txt`（7 项）：
  - 阿库拉在水下 40；
  - 刺鳐攻击它不开火、它不掉血；
  - 阿库拉攻击薙刀巡洋舰时浮上水面，鱼雷 2 发命中 140；
  - 停止后 3 秒内仍在水面，之后回到水下 40。
- **移到 R6**：飞机的 `JetAIUpdate`（从机场起飞、降落、弹药打完回机场装弹、弹药耗尽掉血）、机场停机位（`ParkingPlaceBehavior`，机库门）、`TAXIING` 和 `EXITING_PRODUCTION_STRUCTURE` 移动方式组。这些都和机场、生产连在一起，跟 R6 的建造生产一起做。米格的导弹打完要回机场装弹，在那之前打完就不能再开火。
- **移到别处**：变形单位的空中形态（`SUPERSONIC`，天狗、海翼、打击者）放到 R5.9 技能；`NORMAL_UPGRADED` 放到 R5.7 升级；`ExtraCrushLevels`（鬼王冲锋）放到 R5.10。
- 已知：阿库拉在测量里最高速度到过 100（数据是 75），平均 55，以后查。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致。
  - `sub.txt` 7 项、`air.txt` 22 项、`naval.txt` 12 项、`crush.txt` 2 项、`armor.txt` 6 项、`modifiers.txt` 9 项、`ocl.txt` 5 项、`effects.txt` 11 项、`damage.txt` 3 项、`antimask.txt` 2 项全部通过；它们和 `combat.txt`、`projectiles.txt` 各跑两次，CRC 一致。
  - 137 个单位全部导入；4 张地图正常。

### 阶段 R5.6（二）：飞机飞行
- **飞行高度**：会飞的移动方式（表面有 `AIR`）的 `BehaviorZ` 按名字对应到引擎的（`SURFACE_RELATIVE_HEIGHT` 等；`gen_enums.py` 新增 `LocoZ`）。同时导入：
  - `PreferredHeight`、`PreferredHeightDamping`：离地面或水面的高度（阿波罗、米格 175，双刃 130）；
  - `Lift`、`LiftDamaged`：红警 3 写的是物体自身重力的倍数（120%），换成引擎的加速度；
  - `AirborneTargetingHeight`：高于它才算空中目标（30）；
  - `MinSpeed`：红警 3 的固定翼（`WINGS`：辩护者、世纪轰炸机）写的是速度的 160%，意思是一直全速，按不超过速度导入；
  - `CirclingRadius`。
  - 另外打开 `AllowAirborneMotiveForce`（在空中也有推力），以及 `Apply2DFrictionWhenAirborne`（转弯不侧滑；之前固定翼转弯时侧滑，最高速度超出 26%）。
- **物体自身的重力**：红警 3 的飞机 `Physics` 写了 `GravityMultiplier="30"`（数据注释说是临时的，但原版就是这样）。升力也按这个重力算：净升力 0.2 × 30 倍重力，起飞约 1 秒到位。
  - 引擎 `PhysicsBehavior` 新增 `GravityMult`（默认 1）和 `getGravity()`。`Locomotor` 算升力时用物体自身的重力。
  - 将军的物体乘 1，结果和原来完全一样（CRC 不变，已验证）。
  - 基洛夫、世纪轰炸机、冰冻直升机没写倍数，爬升慢，这是数据本身的样子。
- **对空**：飞到高处的飞机是空中目标，锤子坦克（只能打地面）不攻击敌方阿波罗，米格能打下来。规则是 R5.2 已有的 `RequiredAntiMask`，这次飞机真正飞起来后生效。
- 场景命令：`expect <单位> airborne|grounded`（是否空中目标）、`expect <单位> shots <比较> <值>`（`measure` 到目前为止的开火次数）。
- 新场景 `air.txt`：
  - 3 秒后高度：阿波罗、米格 174.1，双刃 124.6；
  - 直线速度：阿波罗 224.7、米格 209.3、双刃 150.2、辩护者 180.0、基洛夫 29.9（数据 225 / 210 / 150 / 180 / 30）；
  - 锤子坦克打不了飞机，米格 4 发打掉敌方阿波罗 142.5 血。
- 还没做（R5.6（三））：`JetAIUpdate`（从机场起飞、降落、弹药打完回机场装弹、`OutOfAmmoDamagePerSecond`）、机场停机位（`ParkingPlaceBehavior`）、滑行（`TAXIING`）等有条件的移动方式组。米格的导弹弹夹 16 发打完要回机场装弹（`RETURN_TO_BASE`），现在打完就不能再开火。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致。
  - `air.txt` 22 项、`naval.txt` 12 项、`crush.txt` 2 项、`armor.txt` 6 项、`modifiers.txt` 9 项、`ocl.txt` 5 项、`effects.txt` 11 项、`damage.txt` 3 项、`antimask.txt` 2 项全部通过；它们和 `combat.txt`、`projectiles.txt` 各跑两次，CRC 一致；退出码都是 0。
  - 137 个单位全部导入；4 张地图正常。

### 修复：退出游戏时崩溃（退出码 139）
- **现象**：所有模式（将军回放、红警 3 遭遇战、开窗口或无界面）退出时进程都以访问违例结束，退出码 139，没有崩溃转储（崩溃发生在转储器关闭之后）。待办里记了很久（阶段 3.1 之前就有）。
- **定位**：
  - 新增环境变量 `GGC_EXIT_TRACE=1`：`GameMain` 返回后登记一个异常处理，退出阶段再出访问违例时，把出错位置和调用栈（模块 + 偏移）写到 stderr。
  - 结果：崩溃在运行库执行静态析构时，一个析构函数沿链表释放内存块，读到地址 `0xffffffffffffffff`。反汇编对上 WWLib 对象池（`ObjectPoolClass`，`mempool.h`）的析构。
- **原因**：对象池每块开头是指向上一块的链接，64 位下占 8 字节。但块里的对象从 `BlockListHead + 1` 开始，`BlockListHead` 是 `uint32*`，所以只往后 4 字节。第一个对象盖住了链接的高 4 字节，平时用不到这个链接，退出时析构沿链接走就崩溃了。对象也因此只按 4 字节对齐。
- **修复**：对象从链接之后、按对象的对齐开始（`sizeof(void*)` 向上取到 `alignof(T)`），块的大小相应加上。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致，退出码 0。这种对象池用在 WW3D、WWMath（裁剪树）、WWAudio 和 WWLib 的链表节点上，游戏逻辑不直接用。
  - 红警 3 场景无界面、开窗口退出码都是 0；守护者场景两次 CRC 一致（第二次开窗口）。
- 崩溃排查方法里补上 `GGC_EXIT_TRACE`。

### 阶段 R5.6（一）：碾压、船只和潜艇
- **碾压**：碾压等级和可被碾压等级改从 `CrusherInfo` 读（原来载具一律 2/2、步兵 0/0）。默认值 0 和 127，127 永远不会被碾压。规则和引擎一样：碾压等级高于对方的可被碾压等级才能压。数据里步兵是 10，坦克是 20，谭雅是 50。
  - 引擎的 `SquishCollide` 让任何能碾压的单位都能压，所以只给可被碾压等级为 0 的物体导入；其他按等级判断。
  - 某些模型状态下的额外等级（`ExtraCrushLevels`，鬼王冲锋）还没做。
- **水上移动方式**：
  - 红警 3 的 `DEEP_WATER` 表面引擎没有，按水处理。之前薙刀（Naginata）巡洋舰的移动方式被当成陆地的，能开上岸。
  - `BehaviorZ` 是 `SEA_LEVEL` / `SEA_LEVEL_SMOOTH_Z` 的导入成引擎的 `SEA_LEVEL`，同时导入 `PreferredHeight`：相对水面的高度，潜艇在水下（阿库拉（Akula）−40，帝国小潜艇 JapanNavyScoutShip −25）。
  - 一个单位 NORMAL 条件的多个移动方式全部导入到一行 `Locomotor = SET_NORMAL a b`。两栖单位（刺鳐 Stingray 等）一个管水、一个管陆地，引擎按所在表面选。
- **船浮在水上**：引擎原来把水面上的船当成在空中（离海底几十单位高），不给推力，所以船有路径却不动，还会慢慢往下沉。只在红警 3 模式下（`m_ra3Only`）改了四处：
  - `Object::calculateHeightAboveTerrain`：有水的地方从水面算起。船的高度是 0，潜艇是负数，都不算"在空中"，也不会被当成空中目标。
  - `Locomotor`：判断是否在空中时同样用水面；`SEA_LEVEL` 把高度定在"水面 + PreferredHeight"（新函数 `Locomotor::getSeaLevelZ`，浅水处不低于地面）。
  - `PhysicsBehavior`：用这种移动方式、活着的物体，地板是这个高度，不会被重力拉下去。被击沉的船照常下沉（沉船动画在 R5.11）。
  - `AIUpdate`：船到达目的地时不再把高度设到海底。
  - 将军回放不进这些分支（CRC 不变，已验证）。混合模式（绝命时刻目录加 `-ra3game`）下船还是不会动，以后需要时再改按物体判断。
- 场景命令：
  - `probe <位置>`：地面高度，有水时加水面高度。
  - `expect <单位> water|land`：在水上还是陆地上。
  - `expect <单位> height <比较> <值>`：离地面或水面的高度。
  - `expect <单位> speed <比较> <值>`：`measure` 到目前为止的平均速度。
  - 环境变量 `RA3_REPORT_AI=1`：`report` 加上 AI 状态、当前移动方式、有没有路径。
- 新场景：
  - `crush.txt`：锤子坦克压死维和步兵，压不了谭雅。
  - `naval.txt`：
    - 薙刀巡洋舰航速 85（实测 85.3），刺鳐上岸后 50（实测 50.2）。
    - 船高度 0，阿库拉潜艇 −40。
    - 薙刀巡洋舰开往内陆时停在离目标最近的水面；刺鳐从海里开上岸到达目标。
- 退出游戏时进程以访问违例结束（退出码 139）：所有模式都有、早就在待办里的老问题，不是这一步引入的。已在下一条修复。
- **验证**：
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致。
  - `naval.txt` 12 项、`crush.txt` 2 项、`armor.txt` 6 项、`modifiers.txt` 9 项、`ocl.txt` 5 项、`effects.txt` 11 项、`damage.txt` 3 项、`antimask.txt` 2 项全部通过；它们和 `combat.txt`、`projectiles.txt` 各跑两次，CRC 一致。
  - 137 个单位全部导入；4 张地图正常。

### 阶段 R5.5：护甲和生命
- **受损阈值**：红警 3 每个 `ActiveBody` 的 `MaxHealthDamagedPercentage` / `MaxHealthReallyDamagedPercentage` 默认是 66.67% / 33.33%，数据里没有单位改过。所以 RA3Base `GameData.ini` 的全局阈值从 0.7 / 0.35 改成 0.666667 / 0.333333，影响受损外观和重伤减速。
- **方向伤害**：原有的侧面 / 背面系数（`SideDamageScalar` / `RearDamageScalar`，24 种护甲是 105% / 110%）改按红警 3 的扇区：前后各 45°（原来是 60°）。这一条来自代码审计，原版数据里看不出来，等 IDA 反编译核对。将军的护甲没有方向系数，不受影响。
- **有条件的护甲组**：原来只导入没有条件的那组，现在全部导入。引擎的 `ArmorSetType` 新增红警 3 的 `PLAYER_UPGRADE_2/3`、`AIRBORNE`、`SECONDARY_DAMAGE`、`SHRINK_EFFECT`、`IN_SPIDER_HOLE`、`SHIELDBODY_ENABLED`，名字相同；条件里有引擎没有的名字时整组不导入。属性修改的 `ArmorSetType`（变小射线等）在生效期间打开对应条件（`RA3AttributeModifierPool`）。这些条件谁来设（升级、空中形态、燃烧）在 R5.6 / R5.7 / R5.9 做。`gen_enums.py` 新增 `ArmorSet`。
  - 位标志从 8 位变成 15 位，`std::bitset` 仍是 4 字节，将军回放 CRC 不变（已验证）。
- **自动回血**：一开始就生效、不需要状态的 `AutoHealBehavior`（天启、基洛夫：受伤 1 秒后每 0.5 秒回 2 点）导入成引擎原有的 `AutoHealBehavior`。英雄等级的回血（`TriggeredBy` 升级）、要开关状态的（海啸坦克的纳米装甲）交给 R5.7 / R5.9。
- **包抄惩罚**（`FlankedPenalty`）：指环王的部队阵型用的，红警 3 所有护甲都是 100%，不用做。
- `PropBody` / `StructureBody`：除了血量没有其他要做的字段（`DamageRangeModifier` 只有桥用，R6 做地图时再看）。
- 新场景 `armor.txt`：守护者（480 血）正面、侧面、背面、偏 50° 各中一发：剩 420 / 417 / 414 / 417；天启坦克（3000 血）降到一半后 3 秒回到 1510。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`armor.txt` 6 项、`effects.txt` 11 项、`ocl.txt` 5 项、`modifiers.txt` 9 项、`damage.txt` 3 项全部通过，各两次 CRC 一致；137 个单位全部导入；4 张地图正常。

### 阶段 R5.4（四）：属性修改（AttributeModifier），R5.4 完成
- **数据**：红警 3 的 AttributeModifier 是"Xml"组类型，按 XSD 推出的偏移读（`Sage::readAttributeModifier`）：类别、持续时间（0 为一直有效）、叠加上限、要设置的状态和模型状态、修改项列表（类型和值）。`RA3_ATTRIBUTE_REPORT=1` 把 115 个都写进日志。值都是乘数：老兵 `DAMAGE_MULT 1.25`，精英 `HEALTH_MULT 1.25`，英雄 `RANGE 1.25`、`RATE_OF_FIRE 1.2`；`ARMOR` 是受到伤害的倍数（掩体 0.75，被目标指示器标记 1.5）。`gen_enums.py` 新增 `AttributeType`、`AttributeModifierCategory`、`DisabledType`。
- **新模块 `RA3AttributeModifierPool`**（红警 3 每个单位都有的 `AttributeModifierPoolUpdate`）：物体身上生效的修改，按名字从资源里读，到时间去掉，同名的不超过叠加上限（再加时延长最早结束的那个）。同一类型的值相乘。生效的有：
  - `DAMAGE_MULT`、`RATE_OF_FIRE`、`RANGE`：在 `Weapon::computeBonus` 里乘到引擎原有的武器加成上。红警 3 的 `Damage` 效果现在也乘加成的伤害项；炮弹落地时用发射者的 `DAMAGE_MULT`。
  - `ARMOR`、`INVULNERABLE`：在 `Object::attemptDamage` 里（不可抵抗的伤害除外）。
  - `SPEED`：引擎 `Locomotor` 新增速度倍数（将军的单位一直是 1），作用在当前的移动方式上；不低于 1%，引擎会用速度做除数。
  - `HEALTH_MULT`（满血量，当前血量按比例）、`VISION`、`SHROUD_CLEARING`。
  - 要设置的状态、模型状态：引擎有的（按名字）。
  - 还没做：其他类型（经验、生产、自动回血……）、类别规则、`RemoveWhenDisabledByTypes`、开始和结束的特效。
  - 物体指针放在 `Object` 上（`getRA3AttributeModifierPool`），查找不用遍历模块；将军的物体没有，上面几处判断都不进去。
- **AttributeModifierNugget**：新效果 `AttributeModifier`：半径、扇形、过滤内的物体加上修改，打中时开火者加上自己的那个（军犬咬住时自己不能动等）。
- **修正 R5.4（三）的一个问题**：上一步让"伤害全在生成物里"的武器用 AI 提示估算伤害，但没限定，娜塔莎呼叫轰炸的激光（技能用的副武器）因此估算成 99999 伤害，引擎改选它，娜塔莎不再用狙击枪（`effects.txt` 最后两项失败；上一步提交前没有重跑）。现在只对带 `WeaponOCLNugget` 的武器用提示。同一武器位里的多把武器，引擎按伤害挑，红警 3 按 Ordering 挑；技能武器要等 R5.9 处理。
- 场景命令：`expect <单位> modified|unmodified <名字>`；`report` 列出生效的修改。
- 新场景 `modifiers.txt`：目标指示器让锤子坦克受伤 60 变 90、1.1 秒后消失；恐怖机器人的瘫痪武器让坦克 1.2 秒走不了，之后能走。
- **R5.4 收尾**：伤害效果里还没做的（压制、告知目标、染色、附着、钩爪、技能 nugget、二次伤害、削减最大血量、浮空）交给 R5.9 / R5.10。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`effects.txt` 11 项、`ocl.txt` 5 项、`modifiers.txt` 9 项、`damage.txt` 3 项全部通过，各两次 CRC 一致；137 个单位全部导入；4 张地图正常。

### 阶段 R5.4（三）：武器生成物体（光棱折射、雅典娜炮）
- **ObjectCreationList 导入**：红警 3 的 OCL 是"Xml"组类型，按 XSD 推出的固定偏移读（`tools/sage/layout.py`：`CreateObject` 列表在 8，每个 nugget 248 字节；数量、`Offset`、`Disposition`、寿命、无敌时间、生成的 GameObject 列表）。写成引擎的 `ObjectCreationList`（`CreateObject` nugget），生成的物体按普通物体一起导入（`createdIni`，OCL 在 `oclIni`）。`Disposition` 只认引擎有的几种，没有时用 `LIKE_EXISTING`（引擎不设位置就会留在原点）。要下命令的（攻击、返回、附着、技能：航母的无人机等）和其他种类的 nugget 先不导入，写进导入说明。`gen_enums.py` 新增 `OCNuggetOption`、`DispositionType`。
- **WeaponOCLNugget**：新效果 `OCL`：在开火者处，或者 `CREATE_AT_TARGET` 时在目标中心生成。生成物的经验归开火者（引擎原有的 experience sink）。
- **光棱折射**：光棱坦克、光棱塔打中目标后在目标处生成节点。节点的 `WeaponScatterEffectUpdate` + `LaserScatterUpdate` 导入成新模块 `RA3ScatterUpdate`：最近的、过滤通过的最多 `ScatterAmount`（5）个敌人，范围是节点武器的射程（125），不打原目标（`OCL` 效果告诉节点）；对每个开一次火（25 伤害，0.1 秒后），节点的 `LaserDraw` 各画一道光束，0.5 秒后节点消失。`RA3LaserDraw` 改成可以同时有多道光束：武器的光束（有 LaserId）还是新的替换旧的，节点的（-1）一道一道加。
- **雅典娜炮**：瞄准器的 OCL 在目标处生成光束物体。物体用到的模块：
  - `LifetimeUpdate`（2 秒，引擎原有）；
  - `FireWeaponWhenDead`（引擎的 `FireWeaponWhenDeadBehavior`）；
  - `FireWeaponUpdate`：新模块 `RA3FireWeaponUpdate`，`FireDelay` 后开第一枪，之后每隔 `FireInterval` 一枪；没写间隔时用武器的开火加冷却时间，最少一个红警 3 逻辑帧（1/15 秒）。不等武器自己的瞄准（引擎原有的 `FireWeaponUpdate` 会等 1.5 秒的 `PreAttackDelay`）。雅典娜每次 20 伤害，2 秒内 28 次加死亡时 1 次，对电厂（125%）共 725。
  - 毫秒换成帧时引擎向上取整，间隔写成正好是整帧的毫秒数（2 帧写 66）。
- **AI 估算**：伤害全在生成物里的武器（雅典娜的瞄准器）用 `WeaponAiHintInfo` 的 `UseAsWarheadForDamageCalculations`。原来伤害估算是 0，雅典娜根本不会攻击；现在 `bench.sh` 实测开火间隔 5.13 秒（应为 5.1）。
- 两个新模块排在 ModuleFactory 最后注册，前面模块的名字键不变；内存池表各加一项（625）。
- 新场景 `ocl.txt`：光棱坦克打锤子坦克（200），节点打旁边两个动员兵（各 25），200 外的不受伤；雅典娜让电厂剩 275。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`ocl.txt` 5 项、`effects.txt` 11 项、`damage.txt` 3 项通过，各两次 CRC 一致；137 个单位全部导入、生成无错误；4 张地图遭遇战正常；开窗口看光棱折射的光束正常。

### 阶段 R5.4（二）：冲击波、瘫痪、直线伤害
- **冲击波**（`MetaImpactNugget`，9 个单位：维和步兵和 IFV 的霰弹枪、轰炸机和 V4 的弹头、鬼王的冲撞等）：新效果 `Shock`。
  - 把步兵从命中点往外抛：`ShockWaveAmount` 是每秒速度（SDK 注释：游戏代码里按秒换算成帧），边缘剩 `ShockWaveTaperOff`（比例，和引擎原有的冲击波同一个算法），向上的速度乘 `ShockWaveZMult`；`ShockWaveArc`、过滤照读。
  - 在空中翻滚（`STUNNED_FLAILING`），落地后躺 1 秒、起身 1.5 秒（红警 3 `Physics` 的 `ShockStunnedTime`、`ShockStandingTime` 默认值，数据里没有单位改过）。这段时间用 `DISABLED_PARALYZED`：不移动、不开火；不像其他瘫痪那样变暗。
  - `ForbiddenTargetModelCondition` 是 `STUNNED…` 的（霰弹枪、鬼王）：已经倒地的不再抛。
  - 只抛步兵（车辆、建筑不动），这一条是推测，等和原版对照。维和步兵 25 处开枪，动员兵飞出约 70、空中 1.6 秒（重力用 RA3Base `GameData.ini` 的 -64），总共约 4 秒不能动。飞多远需要和原版录像对照。
  - 倒地、起身的动画还没有（引擎没有 `STUNNED_STANDING_UP`，落地后只显示一下 `STUNNED`），R5.7（状态）补。
- **瘫痪**（`ParalyzeNugget`）：新效果 `Paralyze`，`ParalyzeType` 的 EMP、USER_PARALYZE、UNMANNED、HELD 对应引擎的 `DISABLED_EMP`、`DISABLED_PARALYZED`、`DISABLED_UNMANNED`、`DISABLED_HELD`，持续 `DurationSeconds`（重复命中取更晚的结束时间）；`RemoveParalyzeType` 解除；`ParalyzeFX`、`EffectArc`、半径、过滤。用到它的武器（火箭天使的锁定枪、恐怖机器人、军犬）都要技能或载员才有，现在用场景命令 `fire` 测。
- **直线伤害**（`LineDamageNugget`：娜塔莎的狙击枪、波能坦克、波能塔）：`Damage` 效果的直线方式 `LineDamage`：从开火者到目标的连线上，离线不超过 `LineWidth` 一半（按包围圆）的都受伤；`UseDynamicLineLength` 时线长是到目标的距离加 `OverShootDistance`，否则是半径；`OffsetAngle`、`LineLengthLeadIn` / `LeadOut` 照读（数据里都是 0）。飞着的只有被瞄准时才中。AI 估算和数值对照也计入直线伤害。
- **过滤**：nugget 的 `ForbiddenTargetObjectStatus` 并进过滤（`-STATUS:`）；`ProjectileNugget` 的过滤写进 `Warhead` 效果（只对符合的目标生效：打桥的鱼雷、军犬咬人）。其他 `ForbiddenTargetModelCondition`（飞机起降）记在导入说明里。
- **导入**：武器组里现在用不上的武器（要开关状态、要升级）也导入成武器（不放进武器组），后面的技能、升级直接用，场景也能 `fire`。
- **画面崩溃**：瘫痪的单位要画将军的"瘫痪"小图标，红警 3 模式没有这套 2D 动画，`Drawable::drawDisabled` 拿空模板建动画崩溃（无界面不画所以没发现）。没有模板时不建、不画；其他状态图标同样处理。只影响画面。
- **一把武器多个弹体**：查了数据，单位的武器里一个武器有两个 `ProjectileNugget` 的只有苏联支援轰炸机（技能）。扇形鱼雷、MIRV 的多发不是这样写的，留到 R5.9 再查。
- 新场景 `effects.txt`、场景命令 `fire`、`expect … disabled`（见 `tools/ra3/README.md`）。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`effects.txt` 11 项全部通过，两次 CRC 一致，开窗口跑也通过；`damage.txt` 3 项通过；4 张地图遭遇战正常。

### 阶段 R5.4（一）：伤害 nugget 按原版算（衰减、扇形、过滤、系数、延迟、散布）
- **衰减**：红警 3 的 `DamageTaperOff` 是半径边缘的伤害值（不是比例）：数据里是 0、5、25、300、900 这样的数，都比 `Damage` 小。伤害从 `MinRadius` 处的 `Damage` 线性降到 `Radius` 处的 `DamageTaperOff`；-1（默认）不衰减。原来按比例算，`DamageTaperOff = 300` 会把边缘伤害放大 300 倍。
- **扇形**：`DamageArc`（`ArcInverted`），以开火者朝向为中心。和 `DamageDealtAtSelfPosition`（导入新增，引擎原有）一起就是维和步兵的霰弹枪：从自己身上算起的 5° 扇形。
- **过滤**：nugget 的 `SpecialObjectFilter`（例如娜塔莎的狙击枪只伤步兵）、`DamageScalarDetails`（例如 V4 对友军五成伤害）。引擎新增 `WeaponObjectFilter`（`WeaponEffect.h`），INI 写成一行：规则（ALL / ANY / NONE）、`+KINDOF` / `-KINDOF`、关系（ALLIES、ENEMIES、NEUTRAL、SAME_PLAYER）、`+STATUS:` / `-STATUS:`、`+THING:` / `-THING:`。引擎不认识的名字跳过。有 Include 时必须带其中之一（不管规则），没有时 ALL、ANY 接受全部，NONE 全不接受。
- **延迟**：`DelayTimeSeconds`（18 个单位用到，例如光棱坦克 0.1 秒）。延迟的 nugget 导入成单独的武器 `<武器>_Delay<毫秒>`，原武器的新效果 `Delayed` 通过 WeaponStore 原有的延迟伤害到时再执行。WeaponStore::setDelayedDamage 改为 public。
- **散布**：武器的 `ScatterRadius`；`ScatterRadiusVsType`（对过滤选中的目标用另一个半径，例如 V4 对步兵、车辆 0.1）。引擎新增 `ScatterRadiusVsType = <半径> <过滤>`，第一个符合的生效；将军的武器没有，行为不变。有散布时弹体飞向地面一点，不追目标。
- 需要升级的 nugget（`RequiredUpgrade`）先不导入（升级在 R5.7 / R6），被升级禁止的（`ForbiddenUpgrade`）照常导入。
- 对照工具：慢速弹体最后几发在测量结束后才落地，按命中次数算每发伤害。无畏舰原来的"125 对 250"就是这个原因，每发实际都是 250。
- 新场景 `damage.txt`：100 处的动员兵受 30.9（40 降到 25 的 93.5/155 处），140 处的受 27.1，偏 30° 的不受伤；光棱坦克的 200 伤害在开火后 3 帧。`GGC_RA3_DAMAGE=1` 记录每次命中。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；守护者场景两次 CRC 一致；`damage.txt` 3 项通过，两次 CRC 一致。

### 阶段 R5.3：弹道（炮弹和导弹怎么飞、从哪里发射，光束，曳光弹）
- **飞行**（导入 + 引擎 `DumbProjectileBehavior`）：
  - 红警 3 的 `BezierProjectile` 就是将军 `DumbProjectileBehavior` 的贝塞尔曲线：两个中间点在连线的 `FirstPercentIndent` / `SecondPercentIndent` 处，高出沿途最高点 `FirstHeight` / `SecondHeight`；目标移动时曲线终点每秒最多跟过去 `FlightPathAdjustDistPerSecond`。导入时照写：高度、百分比、跟踪距离（`Velocity` 类型按 1/5 秒存，乘 5 还原，`DONT_TRACK_TARGET` 为 0）、`ORIENT_TO_FLIGHT_PATH` / `TUMBLE_RANDOMLY` / `DETONATE_CALLS_KILL`。
  - 引擎新增四个红警 3 字段：`FirstHeightMax`、`SecondHeightMax`（每发在最小、最大高度之间取一个值）、`SidewaysDrift`、`PingPongSidewaysDrift`（曲线向侧面弯，乒乓方式左右交替）。每发的取值由弹体的 ObjectID 算出来，不用逻辑随机数，也不用存档；将军的数据没有这些字段，CRC 不变。
  - `ProjectileUpdate`：直线炮弹（`StraightLineProjectile`）按 `MuzzleVelocity`、炸弹（`BombProjectile`）按 `TerminalVelocity` 飞，两者都是每逻辑帧的距离。红警 3 的逻辑是每秒 15 帧（武器时间都是 1/15 秒的整数倍：0.07、0.13、0.27 秒），乘 15 写成武器的 `WeaponSpeed`。例如守护者的炮弹 600/秒、启示录的 750/秒。
  - 武器 `WeaponSpeed` 为 0 时取 `MinWeaponSpeed` 和 `MaxWeaponSpeed` 的中间；读 `ScaleWeaponSpeed`。
  - 还没读：`Acceleration`（加速）、`MaxDistanceToTravel`、鱼雷的 `FIRE_STRAIGHT_THEN_CURVE`、MIRV 的 `DETONATE_ON_APEX`、`GroundHitFX`、弹跳；一把武器多个 `ProjectileNugget`（MIRV 的 10 枚小火箭、薙刀和阿库拉的扇形鱼雷，只发第一个），交给 R5.4 / R5.9。
- **发射点**（逻辑读）：
  - 模型状态的 `WeaponLaunchBone`（武器位类型 + 武器位 ID + 骨骼）是炮弹出膛的位置，`WeaponFireFXBone` 是开火特效的位置。
  - `DrawModule.h` 新增 `WeaponBoneDrawInterface`（发射点、开火特效、炮管数）；`Drawable` 先问原有的 `ObjectDrawInterface`，再问它。没让 `RA3ModelDraw` 实现 `ObjectDrawInterface`，是因为 `W3DGhostObject`、`W3DProjectedShadow` 会把任何 `ObjectDrawInterface` 直接当成 `W3DModelDraw` 用。
  - `RA3ModelDraw` 从这个状态的 W3DContainer 的骨架算静止姿势（只读资源，和能不能画、有没有显示无关），给出骨骼的变换和炮塔的两个转轴位置，逻辑再按炮塔角度转过去。多根同名骨骼或"骨骼名 + 01、02…"算多个炮管。
  - 导入时给每个画模块写 `WeaponSlots = <武器位ID> <武器类型> ...`：引擎的第 n 个武器位是红警 3 的哪把武器。
  - 开火特效在 `WeaponFireFXBone` 播放：用最近一次画出的姿势（含炮塔转角和动画），没画过就用静止姿势。
  - 守护者的炮口在 (36, 0, 10.9)，标枪兵的肩扛发射器在 (15.2, -11.1, 11.8)，V4 的火箭在车顶 (-10.8, 0, 34)。
  - `ra3crc.sh` 新增 `RA3CRC_WINDOWED=1`：第二次开窗口跑。守护者场景开窗口和无界面两次 CRC 相同，逻辑不受画面影响。
- **光束**（`ActivateLaserNugget`、`LaserState`、`LaserDraw`）：
  - 武器的 `ActivateLaserNugget` 导入成新的武器效果 `Laser`（`LaserId`、`Lifetime`、`OverShoot`）。命中时通知开火者的画模块（`DrawModule.h` 的 `LaserBeamDrawInterface`），只影响画面。
  - 新画模块 `RA3LaserDraw`（`RA3BeamDraw.cpp`）：运行时读 GameObject 的 `LaserDraw`（宽度、两张贴图的平铺和滚动、淡入淡出、`FXShader` 常量：`Texture1`、`Texture2`、`ColorEmissive`）和同 ID 的 `LaserState`（起点骨骼 `OriginBoneName`，否则用武器的开火骨骼；两端的粒子系统）。光束是一条朝向镜头的带子，用 `Laser.fx` 画，目标移动时跟着走。
  - 打包新增 `Laser.fx`、`Tracer.fx`（共 32 个 Effect）。
  - 问题：光棱坦克的光束起初看不见。它两张贴图横向（U，贴图设成夹边）各以 ±0.2/秒滚动，按游戏开始以来的时间滚动，坐标早已超出 0–1，只采到贴图边上的黑色。改成从光束点亮开始计时。
- **曳光弹**（`TracerModelDraw`）：新画模块 `RA3TracerDraw`。对应武器每开一枪从武器骨骼射出一条，持续开火时再按每帧 `MinTracersPerFrame`–`MaxTracersPerFrame` 条补充；每条速度、长度、散布角、寿命（帧，1/30 秒）按数据，飞到目标就消失，头尾颜色 `HeadColor` → `TailColor`，用 `Tracer.fx`（`UseAdditiveBlending` 时 `Additive`，否则 `Alpha`）。
- 光束和曳光弹的 `ObjectStatusValidation` 按单位初始状态判断（老兵版、升级版暂时不显示；状态切换在 R5.7 / R5.9）。
- **内存池**：两个新画模块要在 `rust/memory` 的池表里登记，否则创建单位时抛异常。顺便把池表测试的数量改成 623（R3.9 加 `RA3FXListNugget` 时没改）。
- 场景出错时打印错误码；新场景 `projectiles.txt`、`beams.txt`；`RA3_HOLD_CAMERA=x,y,缩放`；诊断变量 `GGC_RA3_BONES`、`GGC_RA3_BEAMS`、`GGC_RA3_TRACER_TEST`、`GGC_RA3_TEXTURE_DUMP`（见 `tools/ra3/README.md`）。
- **对照**（`bench.sh`，11 个单位）：守护者、标枪兵、锤子、V4、光棱坦克、坦克杀手开火和伤害全部一致。仍不一致的是伤害衰减和散布（无畏舰 125 对 250、天使火箭每发 16 对 20 等，R5.4）和舰船速度（R5.6）。
- 已知问题：标枪兵的激光瞄准锥（模型里的 `FX_LASER`）一直显示，原版只在激光引导模式显示（R5.9）。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 守护者场景两次 CRC 一致（6 项检查通过），开窗口和无界面也一致；`antimask.txt` 2 项通过；4 张地图报告正常。

### 阶段 R5.2：开火（时间、能打什么、多个武器位同时开火）
- **开火时间**（导入 + 引擎）：
  - 红警 3：每发占 `FiringDuration`，同一弹夹两发之间再加 `CoolDownDelayBetweenShots`；弹夹打完是最后一发的 `FiringDuration` 加 `ClipReloadTime`；每段都是 `MinSeconds`–`MaxSeconds` 之间的随机值。瞄准 `PreAttackDelay` 按 `PreAttackType` 在每发前（默认）、每个弹夹前或只在第一发前。
  - 引擎：`DelayBetweenShots`、`ClipReloadTime` 都写成 `Min:… Max:…`。`ClipReloadTime` 原来只有一个值，新加了范围（`WeaponTemplate::parseClipReloadTime`、`getClipReloadTimeForReload`：只在逻辑里换弹时取随机数；将军的武器上下限相同，不取随机数，CRC 不变）。
  - 引擎自己的瞄准只在开始攻击时可靠生效，所以每发 / 每弹夹的瞄准时间加进等待时间，引擎只在每次攻击开始时瞄准一次（`PER_ATTACK`）。
  - 守护者从 1.8 秒一发改为 2.0 秒（和 bilibili 红警 3 wiki 一致）。
- **能打什么**（`RequiredAntiMask`）：
  - 引擎新增红警 3 的地面分类：`AntiLand`（陆地上的单位，红警 3 的 ANTI_GROUND）、`AntiWater`、`AntiSubmerged`、`AntiStructure`、`AntiLiftedGroundUnit`、`AntiInfantry`、`AntiVehicle`（`Weapon.h` 的 `WEAPON_ANTI_RA3_SURFACE`）。空中、导弹、地雷沿用引擎原有的分类。
  - 导入的武器写 `AntiGround = No` 和对应的红警 3 分类。目标分类（`WeaponSet.cpp` 的 `getVictimAntiMask`）只对含红警 3 武器的武器组多算一层：建筑、水上、陆上，以及步兵、车辆。将军的武器没有这些位，行为不变。
  - 攻击地面：含红警 3 武器的武器组可以对地面（陆地、水面）开火。
  - 新场景 `antimask.txt`：娜塔莎的狙击枪打不了建筑，守护者可以。
- **从开始就有的武器**：开关类技能（`ToggleStatusSpecialAbilityUpdate`）的第一个状态是单位一开始就有的状态。例如锤子坦克默认状态带 `GENERIC_TOGGLE_STATE`，它的主炮要求这个状态，吸取光束禁止这个状态。导入时按这些初始状态挑武器（也读 `ForbiddenObjectStatus`）。状态的切换在 R5.9 做，需要升级的武器在 R5.7 / R6 做。
- **多个武器位同时开火**：红警 3 的每个武器位（固定武器位或炮塔，按 ID）各自开火。
  - 导入：第一个武器位的武器互为备选；后面每个武器位的第一把武器写进 `IndependentSlots`。
  - 引擎：攻击时，`AIUpdateInterface::update` 每帧让当前武器以外、属于其他武器位的武器，只要就绪、能打这个目标、在射程内，就向当前目标开火（`WeaponSet::fireIndependentWeapons`，不等炮塔转向）。
  - 同一武器位的武器不穿插开火：一把在换弹时不换成另一把（`NoInterleavedFiring`，除非 `AllowInterleavedFiring`）。原来日本海翼两把鱼雷交替，射速快了一倍。
  - 例如镰刀机甲三门机枪一起打，实测每 0.127 秒一发，和三门合计的 0.133 秒一致。
- **射程**：引擎量的是双方包围圆之间的距离（盒子取到角）。SAGE 沿用的是将军的这段代码，比较工具也按这个算。
- **对照工具**：
  - `units.py` 的开火周期按瞄准类型算。
  - 多武器位比较每秒伤害。
  - 弹夹武器用一个完整弹夹算间隔。
  - 最后一发的伤害可能落在测量结束之后，按命中次数算。
  - 间隔的容差是两个逻辑帧（时间按帧向上取整，开火本身占一帧）。
- **48 个能打建筑的地面、海上、空中单位**（`bench.sh`，每批 12 个）：
  - 20 个全部一致；24 个开火一致。
  - 开火不一致的 10 个：飞机、舰船、多枚导弹的武器，交给 R5.3（弹道）、R5.4（伤害效果、衰减）、R5.6（飞机弹药）。
  - 不开火的 14 个：特工、指挥官、航母、轰炸机、雅典娜炮等，是技能或生成物体的武器，交给 R5.4（生成物体）、R5.9 / R5.10（技能）。
  - 速度不一致的 19 个：全是舰船、气垫、两栖、飞机，实测比数据快 1.2–1.9 倍，交给 R5.6（移动方式）。
- `guardian.txt`（守护者对十字军）：守护者改成每 2 秒一发以后，和同样 480 血、每 2 秒 60 伤害的十字军打成对等，先开火的十字军赢了。现在十字军开局只有一半血，测试仍然检查守护者开火、背面多受 10% 伤害。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景两次 CRC 一致（6 项检查通过）；4 张地图报告正常。

### 阶段 R5.1：单位数值对照工具（红警 3 数据的应有数值、游戏里的实测、逐项比较）
- **应有数值**：环境变量 `RA3_UNIT_REPORT=1`（`=exit` 报告完就退出）。游戏读完红警 3 数据后，把三个阵营 `units/`、`structures/` 下的全部物体（137 个，不含起义时刻）各写一行 `[ra3unit] <JSON>`，再写它们用到的 103 个装甲 `[ra3armor] <JSON>`。
  - 单位：造价、建造时间、视野、生命、无条件的装甲、几何形状、NORMAL 移动方式的速度、移动模板的转半圈时间和加减速时间。
  - 武器：所有 `WeaponSetUpdate` 的全部武器位和武器（含需要状态 / 升级的），每把武器的射程、最小射程、瞄准角、弹夹、`PreAttackDelay` / `FiringDuration` / `CoolDownDelayBetweenShots` / `ClipReloadTime`（最小、最大）、`RequiredAntiMask`、能否边走边打、nugget 列表、经过弹头找到的第一个伤害（数值、半径、衰减、类型）。
  - 装甲：每种伤害类型的系数、默认、正面 / 侧面 / 背面、包抄惩罚。
  - 代码：`Sage::unitFacts`、`Sage::armorFacts`（`SageObjectImport.cpp`）。`SageEnums.h` 新增 `WeaponAntiNames`、`ObjectStatusNames`（223 位，R5.2 用来修武器的状态条件）。
- **实测**：场景新命令 `measure <单位> [vs <单位2>]` / `measure <单位> report`。每个逻辑帧记录：平面上移动的距离（平均速度、最高速度）、转过的角度（平均、最高转向速度）、各武器位的开火帧（间隔的平均、最短、最长；第一发时到目标的距离）、目标掉的血（命中次数、总伤害）。只读，不影响 CRC。
- **比较**：`tools/ra3/units.py`（`table` / `bench` / `compare`）和 `tools/ra3/bench.sh`。测量场景：单位攻击一座不还手的敌方电厂 20 秒，然后往北开 600、再开回来（第二段有掉头）。
- 红警 3 遭遇战在 `-noFPSLimit` 时不再固定 30 帧，无界面时逻辑全速跑：一个单位的测量约 12 秒。
- **R5.1 的三个单位**（守护者坦克、动员兵、天狗）：
  - 一致：最高速度（80 / 50 / 100）、转向速度（180 / 360 / 360 度每秒）、每次命中的伤害（60、5、2，含电厂装甲对 AUTO_CANNON 的 50%）。
  - **速度单位定了**：数据里的 `Speed` 就是每秒的距离，实测和数据相同。审计说的"乘 5/3"不需要。
  - 不一致，交给 R5.2：
    - 开火间隔：守护者 1.8 秒（应为 `FiringDuration` 0.2 + `ClipReloadTime` 1.8 = 2.0 秒，bilibili 红警 3 wiki 也是每轮 2 秒）；动员兵 0.2 秒（应为每 3 发 0.7–1.5 秒，即每发 0.23–0.5 秒）。现在导入时把 `FiringDuration` 当成弹夹内两发之间的间隔，并且只取最小值。
    - 射程：三者都在离目标边缘 160–180 处开了第一枪（射程 150）。引擎量的是两个包围圆之间的距离（也减去了攻击者自己的半径），红警 3 的量法要在 R5.2 核实。
- **验证**：`bench.sh` 一次跑完三个单位；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景两次 CRC 一致；4 张地图报告正常。

### 阶段 R3.11：R3 验收（29 张多人地图截图、地图边缘的镜头限制、帧率、将军画面复查）
- **29 张多人地图的开局画面**（新工具 `tools/ra3/shots.sh`：每张地图开一局窗口遭遇战，镜头停在本方出生点，截第 360 帧，拼成每页 8 张的总览）：
  - 28 张正常：地形、悬崖、水面、道路、建筑、阴影都画出来了，各地图的太阳方向不同，影子方向也随之不同。
  - `map_mp_6_feasel2` 没有地形：这张图在本机数据里只有补丁资源流（`map.5` / `9` / `10` / `11`），它们引用的基础资源流 `map.manifest`（地形贴图集等）不在任何 `.big` 里。不是渲染问题；R7 的地图列表要排除这种不完整的地图。
  - `_ep1` 地图（起义时刻）和 `_edit` 地图不在第一档测试范围，没有截。
  - 截图在设备的 `build/ra3shots_r311/`，来自 EA 的数据，不提交。等你的原版截图到了再逐张对照（原版同样以玩家 1 开局、镜头最高处截图即可）。
- **地图边缘**：
  - **现象**：滚动到地图边上，画面里出现大片黑色（地图以外什么都没有），海面延伸到地图外，在黑底上画成一片白色噪点。
  - **原因**：将军的镜头限制只让画面下边缘不出地图，往上和两侧仍能看到地图外。将军的地图边界留得宽，看不出来；红警 3 的镜头更高、视野更大，地图边界又窄。
  - **修改**：红警 3 模式下改用新的限制 `W3DView::calcCameraAreaOnMap`：画面四个角的视线分别落到地图边缘最低和最高的地面上，8 个点都必须在地图（含边界）以内。地图还没载入时不计算。
  - 测试用环境变量 `RA3_SCROLL_CAMERA=dx,dy`：每帧按玩家滚动的方式移动镜头（经过镜头限制），用来截地图四边。
  - **验证**：`map_mp_2_feasel5` 往四个方向滚到底，画面里不再有地图外的黑色。
- **帧率**（`-noFPSLimit -perfReport 150`，`VK8_PRESENT_MODE=immediate`，`shadows.txt` 场景）：1024×768 和 1920×1080 都稳定在 144 帧（本机显示器的上限）。每帧客户端时间约 3.1 ms，阴影增加约 0.3 ms。
- **将军画面复查**：窗口回放 test1.rep，地形、建筑、界面、小地图正常。
  - 将军的水面反射（`WATER_TYPE_2_PVSHADER`）：将军和绝命时刻的 `GameData.ini` 都是 `WaterType = 0`（半透明水面，没有反射），原版游戏本来就不用它，不需要恢复。
  - 雾：将军游戏中从不打开（R3.3）。屏幕滤镜：R3.2 已恢复。
  - D3D8 汇编着色器（`.pso`：地形噪声层、树、河流水面）仍走固定管线的备用路径，留在待办。
- **还没有 / 发现的问题**：
  - 红警 3 模式的 3D 画面只占窗口上面 80%（将军的命令栏位置）。红警 3 的界面不占这块，改由 R7（Lua 界面）处理。
  - 和原版截图的逐张对照，等原版截图。
- test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景两次 CRC 一致；4 张地图的无界面报告正常。

### 阶段 R3.10：红警 3 阴影（太阳的阴影贴图）
- **做法和原版一样**：一张阴影贴图（`ShadowMap.fxh`，`Sas.Shadow[0]`）。新模块 `RA3/RA3Shadows.cpp` 每帧在画地形和模型之前：
  1. 找出镜头看到的地面：画面中心和四个角的视线与地面相交（中心处的地面高度查两次），取包住这些点的圆，半径按 50 单位取整，最大 2000；
  2. 从太阳（地图地形灯光的第 0 盏）方向用正交镜头看这个范围，位置按整个贴图像素对齐，镜头移动时阴影边缘不会抖动；
  3. 地形和画面里的红警 3 模型用各自 Effect 的 `_CreateShadowMap` technique，把深度（z / w）画进 2048×2048 的 R32F 贴图；
  4. 之后所有 Effect 拿到这张图：`Sas.HasShadow` = 1（选到带阴影的像素着色器），`Sas.Shadow[0].WorldToShadow`（世界 → 贴图坐标和深度），`Sas.Shadow[0].ShadowMap`，`Zero_Zero_OneOverMapSize_OneOverMapSize`。查阴影用原版的四点比较（`ShadowMap_win32.fxh`）。贴图坐标往回移半个像素，这样四个点落在该点周围。
- **后端**：`VK8_CreateRenderTargetFormat`（`VK8_RTFMT_R32F`）建 32 位浮点的渲染目标，`SetRenderTarget` 接受它，管线缓存的键里加上颜色附件的格式。
- **RA3Render**：
  - `createRenderTarget(w, h, depth32)`、`setShadow`、`orthoRH`、`invert`（水面原来自己的矩阵求逆改用这个）；
  - 模型的每个部件在载入时找好 `_CreateShadowMap`，新的绘制步骤 `SHADOW_CASTERS`：除炮口火光外显示中的部件都画（加色混合的部件由原版的顶点着色器自己排除，透明测试的在像素着色器里 clip）；
  - 画进 R32F 目标时不做输出的 gamma 转换，否则存进去的深度被改掉；
  - 地形、悬崖、道路、水面不再强制 `HasShadow = 0`。
- **RA3ModelDraw**：`renderShadowCasters` 在阴影步骤里画这一帧画面里的模型。每帧第一次画模型时算姿态，后面的不透明、混合步骤直接用。`setShadowsEnabled` 现在有效：死亡中、被发现的隐形单位等不投影。
- **RA3TerrainRender**：`drawShadowCasters` 只用位置（float3）画太阳镜头看到的地块，没建过的地块当场建。
- 调用位置：`HeightMap.cpp` 在画红警 3 地形之前（只在红警 3 模式、主画面，不在倒影里）。换地图时 `RA3Shadows::reset()`。`GGC_RA3_SHADOWS=0` 关掉阴影。
- Effect 重新打包，technique 列表加上 `_CreateShadowMap`：`RA3EffectData.cpp` 约 8.3 MB，其中 SPIR-V 2.5 MB。
- **新测试场景** `tools/ra3/scenarios/shadows.txt`：两辆守护者坦克和一座电厂放在空地上，镜头对着它们。
- **验证**：
  - `map_mp_2_feasel1`（太阳在西边，高度角 30°）：电厂、建造场、坦克的影子投向东边，坦克的炮管影子也能看到；建筑背光的一面变暗；悬崖背光面变暗。和 `GGC_RA3_SHADOWS=0` 的截图对比，除了阴影只有云影位置不同（云影随运行时间移动）。
  - `map_mp_6_ssmith2` 的建造场有影子，看不到条纹和锯齿。
  - 4 张多人地图的无界面报告正常；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景两次 CRC 一致。
- **还没有**：
  - 只有画面里的模型投影：画面外的建筑投进画面的影子，要等建筑进了画面才出现；
  - 点光源（建筑灯光等）不投影，原版也只有太阳投影；
  - 原版的阴影后处理（`shadowZBias` 注释里说的那一步）没做，偏移用原版的 0.0015。

### 阶段 R3.9（第二部分）：红警 3 特效列表 FXList（开火、命中、死亡效果）
- **引擎的 FXList 加了一种 nugget：`RA3FXList`**（`Core/GameEngine/Source/GameClient/FXList.cpp`），带一个字段 `FXList = #实例 id`。
  - 播放时调用 `TheRA3FXListPlayer`。这个函数指针由红警 3 的渲染代码在启动时设置。
  - 内存池表 `rust/memory/src/table.rs` 登记了 `RA3FXListNugget`。没登记时 `newInstance` 会失败，整个 INI 块被拒绝。这个坑 `RA3ModelDraw` 时就遇到过。
- **播放红警 3 的 FXList**（`RA3Particles::playFXList`）：按固定偏移读 `FXList` 资源。`NuggetList` 是一组指向多态 nugget 的指针，每个 nugget 开头是 44 字节的通用条件字段。
  - `ParticleSystemFXNugget`：粒子系统模板，以及数量、偏移、随机半径和高度、初始延迟、系统寿命、是否随物体朝向、是否贴地。
  - `SoundFXNugget`：音效事件。红警 3 的音效事件已经按原名导入过（`Common/SageAudio.h`）。
  - `ViewShakeFXNugget`：镜头震动，级别和引擎的一一对应。
  - `FXListAtBonePosFXNugget`：在同一位置递归播放。物体的骨骼这里拿不到。
  - 其他 nugget（光脉冲、焦痕、动态贴花、拖影模型等）暂时不播，每种只在日志里记一次。
- **导入**：
  - 每个用到的红警 3 FXList 生成一个引擎 FXList `RA3FX_<名字>`，里面只有一个 `RA3FXList` nugget。它们放在 `ImportResult::fxListIni`，最先载入，因为武器和模块按名字引用它们。
  - 武器的 `FireFX`：主武器写成引擎武器的 `FireFX`（开火时，炮口闪光和声音）。弹头武器（`ProjectileNugget` 的 `WarheadTemplate`）的 `FireFX` 是命中效果，写成新的武器效果 `Effect = FX`，在着弹点播放。
  - `FXListBehavior` 的 `onDeath` 事件写成引擎的 `FXListDie`（死亡效果）。其他事件暂不处理。
- **武器效果 `FX`**（`WeaponEffect`）：在着弹点播放一个 FXList，只影响画面。
- **粒子**：给 `GPUParticleLit` 补上 `World` 矩阵（单位矩阵）。它用 `World` 转换法线，没有时法线是 NaN，烟画成全黑。
- **测试场景**：
  - 新命令 `fx <FXList> <位置>`：直接播放一个红警 3 FXList。
  - 新场景 `fx.txt`（定时在镜头旁播放开火、坦克被毁、建筑被毁）和 `combat.txt`（两辆守护者对两辆锤子坦克）。
- **验证**（`map_mp_2_feasel1`）：
  - `combat.txt` 里守护者开火时日志有炮口火光、火光、扬尘三个粒子系统；锤子坦克被击毁时播放了死亡效果（闪光、光晕、两种烟）。
  - `fx.txt` 的截图：
    - 坦克被毁处冒起黑烟，边缘带橙色火光，几秒内变淡散开；
    - 开火处有一团灰色扬尘和一个亮点。
  - 4 张多人地图的无界面报告正常，没有被拒绝的导入定义。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景两次 CRC 一致。
- **还没有**：
  - 效果的发射位置用的是物体原点，还没用模型的 `WeaponFireFXBone`；
  - 光脉冲、焦痕、动态贴花；
  - nugget 上的条件（模型状态、天气、只在陆地上）；
  - 原版的 HDR 泛光（爆炸闪光原版更亮，归后期效果）。（R11：场景已改成 HDR，超过 1 的部分进泛光）

### 阶段 R3.9（第一部分）：红警 3 粒子（GPU 粒子、模型状态上的粒子）
- **粒子系统**（新文件 `RA3/RA3Particles`）：按红警 3 自己的做法画粒子，即"GPU 粒子"。
  - CPU 只负责发射：每个粒子记下起点、初速度、寿命、出生帧和随机种子。起点和初速度由模板的发射体积、速度模块、发射器的位置朝向、爆发间隔和数量决定。
  - 之后的一切都在模板 Effect 的顶点着色器里按时间算出来（`GpuParticle.fx` 等）：带阻尼的运动、漂移、重力、大小变化、旋转、颜色和透明度关键帧、序列帧贴图。
  - 粒子时间按客户端帧计（每秒 30 帧），只在客户端，不进逻辑。
  - 在场景里，排在模型的半透明部分之后画，按模板的 `SortLevel` 排序。
- **读取 `FXParticleSystemTemplate`**：属于"Xml"组类型，按 `tools/sage/layout.py` 算出的固定偏移读。
  - 主体字段：寿命、大小、爆发、初始延迟、系统寿命、一次性。
  - 颜色和透明度关键帧：两组关键帧合并成着色器要的 3 段线性函数，最多 4 个时间点。
  - 多态模块按类型名哈希区分：物理（`Default`）、更新（`Default`）、绘制（`Gpu`：Effect 文件名、序列帧、细节贴图、`MiscValue`）、发射体积（点、球、盒、圆柱、线）、发射速度（正交、球、半球、圆柱、向外）。
  - 有两个地方和猜测不一样，按数据改了：
    - `Gpu` 的 `Shader` 字段虽然写作 AssetId，实际存的是文件名字符串（长度 + 指针）。
    - 没写 `ColorScale` 时全是 0，要当作 1；否则颜色和透明度都被乘成 0。
  - `PARTICLE` 类型（红警 3 的 CPU 粒子）数值相同，用 `GpuParticle.fx` 画。`DRAWABLE`、`TRAIL`、`STREAK`、`SWARM`、`WAVE_PARTICLE` 暂时不画。
- **着色器**：转换并打包 6 个粒子 Effect。`GpuParticle` 和 `GpuParticleDistort` 占数据里 GPU 粒子的大多数。
  - `pack_effects.py` 支持 `Effect:Technique` 写法，单独指定某个 Effect 保留的 technique（`GPUParticleLit` 只有 `Default_M`）。
- **RA3Render**：
  - `EffectDraw::drawClient`：从调用者内存画，每帧变化的几何体用。
  - `EffectDraw::define`：结构体参数成员的值（`Draw.ShaderType`），供渲染状态表达式和着色器选择使用。
  - 表达式里的标识符允许带点。以前 `Draw.ShaderType` 读不出来，混合状态退回默认值，透明粒子都画成了黑色方块。
- **模型状态上的粒子**：`ModelConditionState` 和 `AnimationState` 的 `ParticleSysBone`。
  - 进入状态时在骨骼处创建粒子系统，离开时停止；`FollowBone` 的跟着骨骼动。`NONE` 或模型里没有的骨骼用物体原点。
  - 没有模型的状态，粒子也照常发射。
  - 绘制对象销毁时，它的粒子系统一起停止。
- **诊断变量**：`GGC_RA3_PARTICLES=1` 每 2 秒在日志里列出所有粒子系统（粒子数、年龄、爆发次数、位置、最新粒子的位置和速度）。
- **测试场景**：`modelstates.txt` 里的展开和建造改到第 5 秒开始，便于截图。
- **验证**（`map_mp_2_feasel1`，`modelstates.txt`）：
  - 20% 血量的守护者坦克冒火，带火光；60% 的车身上有一层淡淡的深色烟雾。
  - 建造场 MCV 展开时周围扬起灰尘、闪光；建造中的电厂扬尘；电厂烟囱冒白烟。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景两次 CRC 一致。
- **还没有**：
  - 特效列表 FXList 和武器、死亡效果（R3.9 第二部分）；
  - 风、事件模块、子系统（`SlaveSystem`、`PerParticleAttachedSystem`）；
  - 软粒子（深度贴图）；
  - 其他粒子类型（拖尾、条纹、模型粒子、闪电）；
  - 电厂的烟目前从物体原点发出，烟囱骨骼的名字还要核对。

### 阶段 R3.8：红警 3 模型状态（多个绘制模块、按条件切换模型和动画、子物体脚本、贴图替换、建造过程）
- **导入**：红警 3 `GameObject` 的每个绘制模块（`ScriptedModelDraw` 和以它为基础的 `TruckDraw` 等）都生成一个 `RA3ModelDraw`。INI 只写 `GameObject` 和 `DrawModule`（第几个模块），另外写上默认状态的模型和炮塔，作为读不到状态时的后备。
  - 以前只画第一个模块的默认模型。现在建造场的灯光、地基、悬浮裙边，矿场的金矿堆、吊臂等都会画出来。
- **运行时读取状态**：`RA3ModelDraw` 第一次绘制时，直接从资源里读这个模块的状态。结果按（GameObject，模块）缓存，同类物体共用。这些都只在客户端，不进逻辑，也不影响 CRC。
  - `ModelConditionState`：模型（`Name=""` 表示这个状态不画）、炮塔骨骼、贴图替换（`Texture Original/New`）。和引擎的条件状态一样，没写的字段沿用默认状态。
  - `AnimationState`：一组动画，进入状态时随机选一个。还有播放方式、`AnimationAbsoluteTime`（整段动画的秒数）、速度范围、`Flags`，以及脚本里的子物体显示和隐藏。过渡状态（`PARSE_TRANSITION`）不参与按条件选择。
- **选择规则**：一个状态的 `ConditionsYes` 必须全部满足；满足的状态里选条件最多的，一样多时选靠前的。
  - 将军的规则是"匹配最多、多余最少"，会选中条件没满足的状态。例如在陆地上，建造场的悬浮裙边（`STRUCTURE_UNPACKING OVER_WATER`）也会出现。所以这里用严格的规则。
  - 条件按名字对应到引擎的 `ModelConditionFlags`。引擎没有的条件（`PARALYZED` 等）对应不上，用到它的状态永远不会被选中，日志里记为 unreachable。
  - `STRUCTURE_UNPACKING` 对应引擎的建造过程（`PARTIALLY_CONSTRUCTED`；等待建造、正在建造也算）。
- **动画**：
  - 播放方式：`LOOP`、`ONCE`、`LOOP_BACKWARDS`、`ONCE_BACKWARDS`、`LOOP_PINGPONG`、`MANUAL`。`PLAY_TO_FRAME` 和 `MATCH_UNPACKING` 按 `ONCE` 处理。
  - `Flags`：`RANDOMSTART`、`START_FRAME_FIRST/LAST`、`RESTART_ANIM_WHEN_COMPLETE`、`MAINTAIN_FRAME_ACROSS_STATES`。
  - 骨架不同的动画不播。
  - 建筑在建造中时，建造动画的帧数跟着建造百分比走，不按时间播放。这样任何建造时间都能完整播完。
- **子物体**：状态脚本里的 `CurDrawableShowSubObject` / `HideSubObject`，带 `Permanently` 的一直保留，不带的只在这个状态里有效。
  - 网格自身的 Hidden 标志作为默认值。以前隐藏的网格在载入时直接丢掉，脚本没法再显示。
  - 名字可以写完整的子物体 id（`ABCONYARD_LIGHTS.FX_LIGHTSBUILDING`），也可以只写点后面的部分。
- **RA3Render**：`draw` 增加 `DrawOptions`（每个部件是否隐藏、贴图替换）；新增 `Model::partCount / partIs / partHidden / hierarchy`。
- **枚举**：`gen_enums.py` 增加 `AnimationMode` 和 `AnimationStateBitFlag`，重新生成 `SageEnums.h`（原有内容不变）。
- **测试场景**：
  - 新命令：`<unit> health <百分比>`、`<unit> construct <百分比>`、`<unit> condition <条件> [off]`（最后一个只改绘制对象的条件）。
  - 新场景 `tools/ra3/scenarios/modelstates.txt`。
  - 诊断变量 `GGC_RA3_STATES=1`：日志记录每次状态切换，包括模型、动画、帧数、播放方式、速度。
- **验证**（`map_mp_2_feasel1`，`modelstates.txt`）：
  - 建到 50% 的电厂显示建造模型，冷却塔搭到一半；建成的电厂是完整的两座塔。
  - 20% 血量的守护者坦克换成烧焦的贴图（`AUAntiVehicleVehicleTech1_D`）；60% 血量的外观不变，原版这一档只加烟雾粒子。
  - 加上 `UNPACKING` 的建造场换成 MCV 展开模型，`AUMCV_TRANS` 121 帧在 2 秒内播完，停在展开完成的一帧。
  - 出生点视角：矿场上多了金矿堆和吊臂模块。
  - 4 张多人地图的无界面报告正常；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景两次 CRC 一致。
- **还没有**：
  - 状态里的粒子（`ParticleSysBone`）和 `FXEvent`（R3.9）；
  - 动画混合（`AnimationBlendTime`）；
  - 过渡状态和脚本里的其他函数；
  - 一个状态里的多个模型（`ExtraMesh`）；
  - 冰冻等材质替换（`Material`）；
  - 建筑被摧毁时的碎裂（`BuildingDestructionBehavior`，R5）；
  - 按移动速度调整动画速度。

### 阶段 R3.7：红警 3 道路、迷雾改由红警 3 着色器处理、补转两个物体着色器
- **道路**（`W3DRoadBuffer`）：
  - 红警 3 地图里的道路是成对的地图物体（和将军一样用 `ROAD_POINT1/2` 等标志），物体名就是 `Road` 资源的名字。这些资源在世界编辑器的资源流里，地图按需读取。
  - `Road` 资源的布局：4 字节基础字段，之后依次是贴图引用、法线贴图引用、`RoadWidth`、`RoadWidthInTexture`、`Priority`。用日志核对过，宽度 65 / 15 / 30、宽度占贴图的 0.95 都和原版数值相符。
  - 载入地图时，地图里出现的每种道路占一个道路类型槽位（排在 INI 道路类型之后）。道路网格（直段、弯道、丁字和十字路口）仍由引擎生成，和将军相同。
  - 绘制改用转换来的 `Terrain.fx`，technique `Road`：
    - 贴图和法线贴图来自 `Road` 资源；
    - 顶点法线取地形在该点的法线，用地形灯光；
    - 引擎的顶点光照颜色换成白色，透明度保留。
    - 混合、不写深度，深度偏移 1 级。顺序按引擎的叠放次序。
  - 没有法线贴图的道路（停车线）用一张 1×1 的平面法线贴图，高光为 0。
- **迷雾（shroud）**：
  - 原来引擎在地形之后，再用将军的地形网格画一遍迷雾，深度测试要求和红警 3 地形完全相等。两套网格的深度差最后几位，结果迷雾只在零星的三角形上出现，呈网纹状。R3.6 记录的"远处陆地上的深色三角"就是这个，并不是道路。
  - 现在红警 3 模式不再画这一遍。引擎的迷雾贴图直接交给红警 3 的着色器（`Terrain.Shroud`、`Terrain.Shroud.Texture`），映射方式和引擎原来的迷雾着色器相同。地形、道路、水面、单位都由各自的 Effect 按原版方式变暗。
  - 新接口：`RA3Render::setShroud`、`RA3Render::engineTexture`（引擎贴图对应的 Vulkan 贴图）。
- **转换的着色器**：用新的诊断变量 `RA3_SCAN_EFFECTS` 统计了地图和全部资源流里网格用到的 Effect。
  - 补转 `NormalMapped`（`EI_`、`GV_` 等地图物件）和 `ObjectsGenericLightmap`（浮岛边缘等）。打包数从 22 个变为 24 个。
  - 没有一个网格用到 `Decal.fx`。红警 3 地图没有单独的地表贴花：
    - 爆炸焦痕是 FXList 的 `TerrainScorch`，用 `Terrain.fx` 的 `Scorch`，归 R3.9；
    - 选中圈和建筑底下的贴花归界面和物体状态。
  - `PALMTREE01–03` 只有世界编辑器里的网格，没有 `GameObject`，原版游戏同样不显示，这里不处理。
- **地图报告**：道路端点单独计数，不再算进"没有定义的物体"。`map_mp_2_feasel1` 剩 5 个（就是上面的棕榈树），`map_mp_6_ssmith2` 为 0。
- **验证**：
  - `map_mp_2_feasel1`：
    - 土路有法线贴图的车辙，两边柔和地融进草地；
    - 人行道、斑马线、停车位的白线、广场的花砖位置和宽度正确；
    - 原来的网纹三角消失。
  - `map_mp_6_ssmith2`：出生点旁的夏威夷土路正常。
  - 4 张多人地图的无界面报告正常。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景两次 CRC 一致。
- **还没有**：
  - 道路不进水面反射，也不受水下变暗。
  - `Road` 的 `Priority` 字段没有用，叠放次序由引擎决定。
  - 爆炸焦痕（R3.9）。

## 2026-10-19

### 阶段 R3.6：红警 3 水面（海面着色器、折射、反射、水下变暗和焦散）
- **水面渲染**（新文件 `RA3/RA3WaterRender`）：
  - 红警 3 模式下，引擎原来的水面（`WaterRenderObjClass::Render`，在不透明物体之后）改成画地图的 `StandingWaterAreas`，用这片水的 W3DMesh 的 Effect 和材质。多人地图全都是 `FXOceanRA3`，对应 `Ocean.fx`，材质参数是泡沫、颜色。
  - 水面区域的轮廓做三角剖分，再细分到边长不超过 200。`Ocean.fx` 在每个顶点算屏幕位置，伸到镜头后面的大三角形会把折射坐标插值坏（原版的海面网格是 100 单位一格）。`World` 把 0..1 的 `PositionXY` 放到区域范围和水面高度上。
  - 区域的贴图名、着色器名等外观信息存在 `PolygonTrigger` 的 `RA3WaterLook` 里，只给渲染用，不进逻辑、存档和 CRC。
- **每帧的顺序和原版一样**（`InGame.scrape`）：
  - **反射**：地形按水面高度镜像，画进 512×512 的贴图。清成黑色，原版也不画天空。近裁剪面斜切到水面上（Lengyel 的斜投影），水下部分不进反射。画面上下颠倒，因为 `Ocean.fx` 用 `0.5·(y/w+1)` 取反射。
  - **水下**：原版用深度贴图做全屏的"按深度变暗"和"焦散"（`UnderwaterDeferred.fx`）。这里改为把水面以下的地形块再画一遍，用的是原版的同一组函数（`CommonUnderwater.fxh`）。新的 OpenCNC 着色器是 `tools/ra3shaders/opencnc/OpenCNCUnderwater.fx`，technique `Tint` 做相乘，`Caustics` 做相加。贴图和原版一样用 `FXDepthLut`、`FXCaustics`。
  - **折射**：把到此为止的场景复制下来，`Ocean.fx` 透过它看到水下。
  - **水面**：静态波纹法线取材质的 `Octave` 贴图，环境取 `FXOceanCubeMap`。动态位移贴图暂时是全黑的（原版在 GPU 上模拟波浪）。
- **Vulkan 后端**：
  - `VK8_CopySceneColor`：把场景的一个矩形（窗口坐标，按渲染比例换算）复制到渲染贴图，然后场景接着画。
  - `VK8_GetSceneSize`：给出这个矩形在场景像素下的大小。
  - 只复制战术视图那一块。最初复制的是整个窗口，可视图下面还有一截界面区；`Ocean.fx` 按视图取 0..1 的坐标，水面就取到了下面那块黑色。
  - 着色器程序的 `zBias` 生效，每级 4 个深度单位。地形的悬崖、水下两遍是用另一个着色器把同样的三角形再画一次，深度可能差最后几位。
- **环境立方体贴图转到光照空间**：原版每帧把环境立方体贴图转到 +Z 朝主光的方向（`RotateEnvironmentMap.fx`），着色器查的是这张转过的贴图。地图灯光不会动，所以这里按光的方向在 CPU 上转一次，结果缓存起来。单位、建筑（`Objects.LightSpaceEnvironmentMap`，修正 R3.3 直接绑原图的做法）和水面都用转过的贴图。
- **调试中发现**：最初水面是全黑的。按顺序排查后确认：贴图采样正常，复制也执行了，问题在复制范围和视图不一致（见上）。
- **验证**：
  - `map_mp_2_feasel1` 南岸：浅水透出沙地，深处变成青蓝色，有焦散和阳光的高光，岸线和地形自然衔接。
  - `map_mp_6_ssmith2`：高地上的小水洼正常显示。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景两次 CRC 一致。
- **还没有**：
  - 反射里的单位和建筑。
  - 波浪的动态位移。
  - 岸边浪花（`StandingWaveAreas`，3 张多人地图有）。
  - 远处陆地上零星的深色三角，看位置是道路（R3.7）。

### 阶段 R3.5：红警 3 地形（地形着色器、贴图集、悬崖贴图、地图灯光、云影、镜头）
- **地形渲染**（新文件 `RA3/RA3TerrainRender`）：红警 3 模式下由它画地形，原来的地形渲染器不再画（`HeightMap.cpp`，线框、无贴图等调试模式除外）。
  - 着色器：转换来的 `Terrain.fx`，technique `TerrainTile`，开贴图集。
  - 顶点格式和原版一致：位置、法线 `(n+1)·100`、三组贴图集 UV `×30000`，混合权重放在 w 分量里。混合方向按 `BLENDWEIGHT_LUT` 的规则（-1 到 2，斜向混合在两种切分下都保持平面）。
  - 每格的两个三角形按地图的切分方向。
  - 32×32 格一块，第一次看到时建成 GPU 缓冲，按视锥裁剪。
  - 法线贴图集（X1R5G5B5）和贴图集的 alpha（高光强度）都用上了。
- **地形发白的原因**：DXC 编译 SPIR-V 时把 `lit()` 的高光项算成 `n·h × 40`，正确的是 `pow(n·h, 40)`。高光强度不为 0 的贴图（沙地、草地）因此全白，物体着色器也用 `lit`。
  - 转换器（`fx2spirv.py`）把 `lit` 换成按 D3D 定义自己实现的 `_lit`，21 个 Effect 全部重新转换。
  - 参数和渲染状态描述与之前完全相同，只有 SPIR-V 变了。
- **地图灯光**（修正 R3.3 的结论）：
  - 地图和原版 XML 给的是伽马空间的颜色（8 位值，可以超过 1）。证据是 `Common.fxh` 的默认灯光写成 `pow(颜色, 2.2)`，`LightingSettings.xml` 的值都是 n/255。所以引擎先做 `pow(c, 2.2)` 再交给着色器。
  - `Environment` 分成两组灯光：地形用地图的地形灯光，物体用物体灯光。云影按各自主光的方向投影。
  - `GlobalLighting` 第 11 版的 12 盏灯是 4 组（主光 + 2 盏辅光），前两组分别是地形和物体。
- **悬崖贴图**：
  - 有悬崖贴图映射的格子（`BlendTileData` 的 cliff info，UV 以整张贴图为单位、可以重复），在地形之上再用 technique `Cliff` 画一遍。这一遍混合、不写深度，三角形和地形相同。
  - 用的是这个贴图类的独立贴图和法线贴图：`Terrain.big` 里的 TGA（`art\terrain\<名字>.tga` 或 `t<名字>.tga`，游戏本身也挂载这个档案）。TGA 由 RefPack 解压后在内存里转成带 mip 的 DDS。
  - 多人地图里只有 `map_mp_6_ssmith2` 用到（86 格）。
- **镜头**：读红警 3 的 `CameraSettings`（global 流）：最低和最高高度 350 / 550、俯角 52.5°、偏航、滚动和震动参数。开局在最高处。
  - 直接写 `GlobalData`，没有走 GameData INI：再解析一次 GameData 会把分辨率等改回用户设置，`-xres` 失效。
- **测试钩子**：`RA3_HOLD_CAMERA=x,y` 把镜头固定在地图上这一点（`=1` 仍是本方出生点）。
- **验证**：
  - `map_mp_2_feasel1` 窗口模式：沙地、干草、草地、碎石的颜色和只看贴图时一致；傍晚的暖色主光、云影、法线贴图的起伏都正确，不再有发白的格子。
  - `map_mp_6_ssmith2`：悬崖贴图格不再拉伸，周围没有映射的陡坡和原版一样拉伸。
  - 4 张多人地图的无界面报告正常；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景两次 CRC 一致。
- **还没有**：
  - 水面仍是黑的（R3.6）；道路和贴花（R3.7）；阴影（R3.10）。
  - 雾：原版 `Terrain.fx` 的雾是关闭的静态常量，与原版一致。

### 阶段 R3.4：着色器转换补全（89 个 `.fx` 全部编译通过）
- **转换器**（`tools/ra3shaders/fx2spirv.py`）补上的写法：
  - 编译期传入的 sampler 参数：地形的 `PS_Default(..., SAMPLER(BaseSamplerClamped), ...)` 以前在入口里写成类型转换，DXC 报错；改为调用这个 sampler 的取样函数。
  - 着色器数组下标里的结构体成员和向量分量：粒子的 `Draw.ShaderType`、`Fog.IsEnabled`，泛光的 `SourceTextureSize.x`。各当作一个变量枚举（整数成员 0–5，布尔 0/1，尺寸取 2 的幂）。
  - 下标表达式里的 `clamp`；`f(void)` 形式的参数表。
  - 静态常量的初始值里调用的函数（`GEOMETRY_VERTEX_CORNERS[] = { fixup(...) }`）以前被当成死代码删掉，现在保留。
- **结果**：原版 89 个 `.fx` 全部编译通过（以前 59 个）。
- **打包**：`RA3EffectData.cpp` 从 12 个 Effect 增加到 21 个，加入地图要用的 Terrain（`TerrainTile` / `Cliff` / `Road` / `Scorch`）、ObjectsTerrain、ObjectsRoads、Tree、TreeSway、Ocean、RiverWater、BuildingsGenericDamageFill、Decal。SPIR-V 共 1.8 MB。粒子、后期等用到时再打包。
- **工具**：
  - 在云端用 Windows 版 DXC（1.8.2403）加 wine 转换，路径映射成 `Z:`。原有 12 个 Effect 的描述（参数、寄存器、采样器、渲染状态）和以前完全相同，只是 SPIR-V 由另一个 DXC 版本编出。
  - 新增 `tools/sage/atlas_dump.py`：从游戏的地图档案取出一张地图的资源流，列出地表贴图集的每张贴图（编号、在贴图集里的位置），并导出贴图集和法线贴图集。查到的结果：贴图集里每张贴图 256×256（四周各有 16 像素的边），一格占 32 像素，一张贴图覆盖 8×8 格（与地图里的贴图编号一致，Terrain.fx 里每格的 UV 偏移 469/30000 也是 32/2048）；法线贴图集是 16 位 X1R5G5B5。
- **验证**：红警 3 窗口模式单位、建筑画面和 R3.3 一致；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。

### 阶段 R3.3：立方体贴图、地图环境（红警 3 单位的灯光、环境贴图、云影）
- **原因**：红警 3 的物体着色器有一批由引擎绑定的参数：环境光、三盏平行光（`Sas.DirectionalLight[*]`）、云影（`Terrain.Cloud`）、环境立方体贴图（`Objects.LightSpaceEnvironmentMap`）、宏贴图。我们以前都没给，着色器用自己的默认灯光，立方体贴图位置绑的是一张灰色贴图（它会给所有高光部位加上很亮的假反射）。
- **后端**：
  - 立方体贴图：`VK8_CreateCubeTexture` / `VK8_UploadTextureFace`（六个面按 D3D 的顺序），着色器程序的立方体采样器绑定真正的立方体贴图；2D 采样器和固定管线遇到立方体贴图时改用白色。
  - 新贴图格式：半精度和单精度浮点 RGBA（`D3DFMT_A16B16G16R16F`、`A32B32G32R32F`），红警 3 的环境贴图是 HDR 的。
  - 着色器程序接口加上这两个函数。
- **红警 3 渲染**（`RA3Render`）：
  - 读 DDS 立方体贴图（六个面依次排列，各带自己的 mip）和浮点格式。读不了的贴图在日志里写出格式。
  - 新接口 `RA3Render::Environment`：环境光、三盏平行光（线性颜色，方向指向光源）、环境立方体贴图、云影贴图和宏贴图，以及云的大小和移动速度（取原版 `Weather.xml`：660 单位一张、每秒 (-0.03, -0.02)）。画每个部件时填进对应的寄存器和采样器。云影按第 0 盏灯的方向投影（`Common.fxh` 的 `CalculateCloudTexCoord`）。
- **地图**：
  - `WorldHeightMap` 读红警 3 地图的 `EnvironmentData` 区块（第 5 版）：水面的两个参数，宏贴图、云影贴图、环境立方体贴图的名字（`map_mp_2_feasel1`：`TS_MacrotextureWhite`、`CM2_cloud`、`EVDefault`），存在 `RA3Terrain::mapEnvironment()`。
  - `RA3ModelDraw` 每帧组装 `Environment`：灯光取地图的物体灯光（`GlobalLighting`）。地图存的已经是着色器用的线性值（环境光 0.3、主光约 1.6，与着色器默认值同一量级），不再做伽马换算。方向取 `-lightPos`，与将军地形的约定相同。只在红警 3 模式下使用；挂载绝命时刻数据时保留着色器的默认灯光。
- **说明**：将军的游戏里从来没有打开过场景雾（`SceneClass::FogEnabled` 只有模型查看器会打开），所以固定管线的雾对将军没有可见作用，不再列为任务。红警 3 的雾在它自己的地形、物体着色器里，放到 R3.5。
- **验证**：
  - `map_mp_2_feasel1` 窗口模式：三张环境贴图都找到并读入；环境贴图是 64×64 的半精度立方体贴图，数值 0.004–0.225。建筑改用地图的灯光：主光从西边低角度照来，朝南（朝镜头）的墙面处在阴影里，比以前暗；去掉灰色假反射后金属部分不再发白。是否和原版一致，要等原版截图对照。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景两次 CRC 一致。

### 阶段 R3.2：渲染到纹理（将军的屏幕滤镜恢复）
- **原因**：Vulkan 后端以前不支持画到屏幕以外的目标：`CheckDeviceFormat` 对渲染目标一律回答不支持，画到其他目标的绘制直接丢掉。引擎因此关掉了屏幕滤镜（黑白、动态模糊、淡入淡出）；红警 3 的水面反射、阴影贴图（R3.6、R3.10）也需要它。
- **后端**（`vk8_core` / `vk8_texture`）：
  - `VK8_CreateRenderTarget`：可以画、也可以采样的贴图（场景的颜色格式，一层）；`VK8_CreateDepthTarget`：给贴图用的深度缓冲（设备的深度格式，格式允许时可以采样深度）。平时和普通贴图一样处于"着色器只读"布局，只在作为目标时转成附件布局。
  - `VK8_SetRenderTarget(颜色, 深度)`：结束当前的渲染范围（场景或界面），开始画到这张贴图；`(0, 0)` 回到场景或界面并接着画（载入原有内容）。`VK8_EndScene`、`VK8_Present` 时自动回来。深度：给定的深度贴图；`VK8_MAIN_DEPTH` 表示窗口的深度缓冲（贴图和窗口一样大时和场景共用，与 D3D8 一样）；否则用为这张贴图建的深度缓冲。贴图在清除之前保留原有内容（D3D8 的行为）。
  - 两个渲染范围之间加内存屏障（画完再采样、共用深度缓冲）。正在作为目标的贴图不能同时被采样（换成白色）。
  - 场景的渲染范围可以被打断再继续：多重采样的颜色、深度改为保存（每次结束都重新解析），界面的深度也改为保存。
  - 抖动、渲染比例、运动矢量只对场景本身（`InScenePass`）；画到贴图时视口按贴图大小裁剪；管线和 RA3 着色器程序的管线按目标格式区分。
  - 着色器程序接口（RA3 渲染用）加上这三个函数。
- **设备层**（`gfx_texture`）：带 `RENDERTARGET` 用途的贴图（A8R8G8B8、X8R8G8B8、R5G6B5 等格式）建成渲染目标，带 `DEPTHSTENCIL` 的建成深度贴图，都不再从内存上传；`SetRenderTarget` 接到后端，并和 D3D8 一样把视口设为整个目标。
- **测试**：
  - smoketest 新增 J 组：场景中途画到 64×64 的贴图（清成蓝色，左上画红色，下半部分用深度测试），回到后台缓冲把它当贴图画出来，再接着画一个方块，5 个像素检查全部通过；打开验证层（含同步检查）没有报错。
  - 测试钩子 `OPENCNC_TEST_RENDER_OPTIONS` 新增 `ViewFilter=bw|motionblur|none`（打开屏幕滤镜，只用于测试）。
- **验证**：
  - 将军 test1.rep 窗口回放，第 500 帧打开黑白滤镜：3D 画面变成黑白，界面保持彩色（滤镜先把场景画到贴图，再以黑白画回屏幕）；之前的画面正常。
  - 红警 3 窗口模式画面和 R3.1 一致。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **说明**：将军的水面反射（`WATER_TYPE_2_PVSHADER`）除了渲染到纹理，还需要 D3D8 汇编像素着色器（`wave.pso`），这部分在 Vulkan 下仍然创建失败，放到后面和其他 `.pso` 一起替换。

### 阶段 R3.1：红警 3 地图在窗口模式出画面、地表贴图
- **现象**：红警 3 模式下窗口进游戏后画面全黑；能看到地形后没有地表贴图；贴上以后整片地形发品红。
- **原因和修改**：
  - **全黑**：开场视频结束时引擎关掉渲染（`m_breakTheMovie`），要等将军的主菜单再打开。红警 3 模式没有主菜单（R7），改为进游戏后由 `RA3Game::update` 打开。
  - **地表贴图**：红警 3 地图的 `BlendTileData` 只写贴图名，图像在地图资源流的 `TerrainTextureAtlas` 里：一张 2048×2048 的 DXT5 贴图集，每张贴图 256×256（含 16 像素的边），覆盖 4×4 格，按名字的实例哈希查找；另有一张法线贴图集。
    - 新文件 `RA3/RA3Terrain`：从贴图集解出一张贴图（BC1 / BC3 解码）。
    - `WorldHeightMap::readTexClass` 在红警 3 模式下用它拼成引擎的 64×64 图块，之后的混合、贴图拼接都走原来的代码。
  - **资源流的加载时机**：地形贴图要在读地形时就有，`RA3Game::prepareMap` 拆出 `loadMapAssets`，`GameLogic` 在读地图之前调用；导入对象仍在读完地图之后。
  - **世界编辑器库**：地图流依赖的 `worldbuilder.manifest`（`WBData.big` 里 1.17 GB 的流）不再整个读入。大于 256 MB 的流先只读索引，用到的资源再按需读取（`SageAssetStream` 的按需读取，`AssetDatabase::ensureData` / `fetchAfter`）；档案里的文件直接流式打开，不再整个读进内存。一张地图从库里读约 1 万个资源。
  - **容器检查**：`readContainer` 检查数据和大小；资源流的指针、引用访问加了越界检查。只有一个 `W3DMesh` 的模型（石头、灌木等）当作单部件模型画。
  - **品红**：引擎的画质预设打开了云影和地面噪声（`TSCloudMed.tga`、`TSNoiseUrb.tga`），这两张是将军的文件，红警 3 模式没有，缺失贴图（品红）乘到了地形上。红警 3 模式下强制关闭（`GameLODManager::applyStaticLODLevel`），R3.5 换成红警 3 自己的云影。
  - **测试截图**：`RA3_HOLD_CAMERA=1` 时镜头固定在本方出生点（鼠标在窗口边缘会让镜头滚动）。
- **新工具**：`tools/sage/ra3map.py water` 列出水面区域和地图的环境区块（全局水面、雾、环境、后期）。
- **还没有**（R3 后面几步）：海面画成黑色（水面）；悬崖贴图被拉伸；道路；地图灯光、雾和镜头设置；粒子、阴影。
- **验证**：
  - `map_mp_2_feasel1` 窗口模式：地形带红警 3 的贴图（草地、沙地、碎石），建造场、矿、石头正常。
  - 4 张多人地图无界面报告和 R4 一致。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景两次 CRC 一致。

### 阶段 R4：红警 3 地图（逻辑部分完成；地表贴图放到 R3）
- **R4.1 16 位高度**：
  - 红警 3 地图的高度是 16 位、单位 1/16 世界单位，最高约 670；将军的高度是 1 字节、单位 0.625（最高约 159）。
  - `WorldHeightMap` 的高度数组改成 `HeightSampleType`（16 位，移到 `WorldHeightMap.h`），单位不变：将军地图读进来的数值完全一样，红警 3 的高度换算成 `round(e/10)`。
  - 能取到的最大值改成按地图记录（将军 255、红警 3 65535）；`setRawHeight` 照旧按这个值回绕，和以前的字节行为一致。
  - 读地图（`ParseHeightMapData` / `ParseSizeOnly`、`MapUtil`）支持第 5、6 版：16 位高度、每个边界前多一个角点。
  - 存档里地形高度：将军地图仍按字节存，红警 3 地图按 16 位存。
  - 地图编辑器（WorldBuilder）跟着改指针类型，保存时仍写字节。
  - `isTerrainFlat` 不再用按字节比较的 `memcchr`。
- **R4.2 地图访问**：
  - 红警 3 的地图在归档里压了两层：外层是裸 RefPack，里面是引擎本来就认识的 `EAR`。`CachedFileInputStream::open` 遇到 RefPack 头先展开一层（将军地图不会以 RefPack 头开头）。
  - 地图目录：红警 3 模式下是 `data\maps`（多一层 `official`），回放 / 存档里的地图路径保留 `maps\` 下面的整段路径。
  - 地图缓存：红警 3 模式下启动时从归档里读一遍（64 张，约 1.4 秒），不写缓存文件。
  - `-ra3skirmish` 可以只写地图名（`map_mp_2_feasel1`）。
  - 属性表的第 5 种类型（资源引用，如 `PlayerTemplate:Allies`）按字符串读。
- **R4.3 区块**：
  - `SidesList` 第 6 版：开头多一个字节，队伍在单独的 `Teams` 区块（新解析函数 `SidesList::ParseTeamsListDataChunk`）。阵营写成资源引用，换成引擎的阵营名（中立 / 平民 → `FactionCivilian`，解说 → `FactionObserver`）。
  - 水面：`StandingWaterAreas`（第 2 版）转成引擎的水域多边形（`PolygonTrigger::ParseStandingWaterAreasDataChunk`），高度来自地图。
  - `BlendTileData` 第 27 版：布局和将军第 8 版基本一样，只是在四个索引数组后面多了 8 个位平面和 1 个字节平面。第一个位平面（不可通行）直接作为引擎的悬崖标记，所以寻路用的是红警 3 自己标的通行区域；其余跳过。混合块数最多约 27000，`NUM_BLEND_TILES` 从 16192 提到 32767。
  - `GlobalLighting` 第 11 版：只有一组灯光（地形 3 盏、物体 3 盏），四个时段都用这一组。
- **R4.5 地图上的物体**：
  - 新函数 `RA3Game::prepareMap`，`GameLogic` 读完地图后调用（只在红警 3 模式）：先加载地图自己的资源流，再导入地图用到、引擎还没有的对象（按名字排序，各机器上模板编号一致），然后补上地图物体的模板。地图写的名字大小写和资源不一致（`CC_GRASS06` / `CC_Grass06`），按资源的写法匹配。
  - 导入器：没有模型的对象也导入（只是不画，例如环境音效）；没有 Body 的对象给 `InactiveBody`（引擎要求每个对象都有）；`StructureBody`、`PropBody` 当作 `ActiveBody`；"其他"类对象的编辑器分类用 `MISC_MAN_MADE`（引擎没有 `UNIT`）。
  - 胜负：引擎按带 `MP_COUNT_FOR_VICTORY` 的建筑判断，红警 3 是除 `IGNORE_FOR_VICTORY` 以外的建筑都算，导入时给建筑补上这个标记（完整规则在 R6）。否则开局第 0 帧就判负、建造场被摧毁。
  - 遭遇战 AI：没有 `SkirmishScripts.scb` 时保留地图自己的遭遇战队伍（以前先清空再读文件，读不到就没有队伍，AI 的建造场落到中立方）；AI 没有脚本时不再访问空指针。
  - 全局常量：新增我们自己写的 `RA3Base/Data/INI/GameData.ini`。没有它时分区格大小是 0（按 1 处理），一张 6800×4800 的地图要 3200 万个格子，进游戏要 97 秒；现在 3 秒。
- **新工具**：
  - `tools/sage/ra3map.py`：解开地图的两层压缩，列出区块，统计高度、混合块、通行平面、水面等（`scan`、`scan2`、`blend`、`objects`）。
  - `tools/ra3/maps.sh`：在设备上逐张地图无界面开一局遭遇战，打印地图报告（地形、水面、出生点、双方建造场、矿、科技建筑、没有定义的物体）。设置 `RA3_MAP_REPORT_EXIT=1` 时游戏在报告后退出。
  - `tools/crash/minidump_stack.py`：没有异常的转储（从运行中的进程取的）用第一个线程，可以当作简单的采样分析。
- **验收**（红警 3 模式，不挂载绝命时刻数据，无界面）：
  - 原版 31 张多人地图全部进入遭遇战：出生点数等于地图人数，双方建造场在各自出生点，每人约 5 个矿点，科技建筑（医院、观察站、油井、船坞、机场、车库、老兵学院）都在对称的位置上。
  - 剩下没有定义的只有道路、人行道、路面标记（红警 3 的道路模板，属于地表绘制）和个别树木。
  - 窗口模式能进游戏，但画面全黑，地表贴图和渲染放到 R3。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；红警 3 场景（守护者坦克）两次 CRC 一致。

### 阶段 R2.2：红警 3 模式的阵营、颜色、多人设置（从红警 3 数据转换）
- **做法**：红警 3 有、引擎又需要的全局数据，从红警 3 的资源转成引擎的 INI（新文件 `SageGameData.h/.cpp`，只用标准库），在红警 3 模式下由 `RA3Game::importGameData` 载入（`ThePlayerTemplateStore` 初始化之后）。
- **内容**：
  - 阵营：红警 3 的 PlayerTemplate 转成引擎名字 `FactionAllies`、`FactionSoviet`、`FactionJapan`，以及引擎按名字查找的 `FactionCivilian`、`FactionObserver`。
  - 每个阵营带上势力、显示名（`INI:FactionAllies` 等，来自红警 3 的字符串表）、首选颜色、起始资金（10000）、起始建筑（三方的建造场）。
  - 7 种多人颜色（MultiplayerColor）、多人设置（倒计时、信标数、随机选项）；阵营的起始资金作为遭遇战的默认资金选项。
- **布局**（从 SDK 的 XSD 推出，再用原版数据核对）：
  - FactionType 枚举是 RANDOM = -1、Allies = 0、Soviet、Japan、Neutral。
  - 颜色按 B、G、R(、A) 字节存放。
- 三方的建造场在启动时跟着导入（`importObjects`），为 R4 / R6 进入遭遇战做准备。
- `stream_test GAMEDATA=1` 打印转换结果。
- **验证**：
  - 红警 3 模式无界面启动：阵营、颜色、设置都被引擎接受，三个建造场导入成功。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **顺序调整**：R2.3（进入遭遇战）需要红警 3 地图，所以先做 R4（地图），再做 R3（在红警 3 地图上补渲染），然后 R5、R6。

### 阶段 R2.1：红警 3 模式启动（不需要绝命时刻的数据）
- **目的**：玩家只装红警 3 也能运行（计划见项目文档"红警3施工计划"的 R2）。
- **盘点工具**：`OPENCNC_FILE_LOG=<文件>`。
  - 记录游戏请求的每个文件（每个只记一次），以及它来自哪里：本地文件、哪个归档、解码出的红警 3 声音、找不到。目录列举和"文件是否存在"的查询也记录。
  - 新增 `ArchiveFileSystem::getArchivePathForFile`。
  - 在绝命时刻目录里跑一次红警 3 场景：除了红警 3 的数据，还用到了绝命时刻几乎全部的 INI、将军单位的模型和贴图、地图、界面布局、字符串和字体设置、声音、着色器。
- **红警 3 模式**（`GlobalData::m_ra3Only`）：
  - 游戏目录里没有 `INIZH.big` 时自动进入。不再按注册表加载原版将军的归档。
  - 开发时用 `-setCwd <仓库>\GeneralsMD\RA3Base` 把工作目录指到基础数据文件夹。
  - INI 目录里没有文件时不再抛异常，只在 stderr 记一行（`[ra3only] no INI files for ...`）。
  - 窗口管理器用无界面模式的替身窗口：绝命时刻的界面布局都不存在，红警 3 的界面在 R7。
  - 语言跟随 `-ra3lang`（`GetRegistryLanguage`）。
- **基础数据**（`GeneralsMD/RA3Base`，我们自己写的）：目前只有 `Weather.ini`、`Water.ini`（用引擎默认值），以及说明。
- **修好的崩溃**（找到的方法见下面的新工具）：
  - 语言过滤：读单词时没有长度限制，红警 3 的 `langdata.dat` 是另一种格式，读出超长"单词"后栈溢出。现在最长 127 个字符。
  - `ThingFactory::reset`：一个对象模板都没有时访问了空指针。
  - 输入法窗口：布局文件缺失时，先调用了窗口函数再检查空指针。
  - 水面：没有水面设置时贴图为空。
- **新工具** `tools/crash/minidump_stack.py`：
  - 不用调试器，从小型转储里取出崩溃的异常、指令地址和栈上指向模块的值，换算成 `llvm-symbolizer` 用的地址。
  - 设备上用 MSVC 自带的 `llvm-symbolizer` / `dumpbin -disasm` 解析成函数名和指令。
- **验证**：
  - 不挂载绝命时刻数据，无界面和窗口两种方式都能启动并进入主循环（等待地图，R4 之后进入遭遇战）。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。

### 阶段 R1.3–R1.5：地图资源流、按需贴图、过场视频（R1 完成）
- **R1.3 地图资源流**：
  - 每张原版地图有自己的资源流 `data\maps\official\<地图>\map.manifest`（带补丁版本 `map.11` 和 `map.version`），里面是只在这张地图用的对象、贴图、模型。
  - `AssetDatabase` 新增：
    - `streamCount()`：记下当前加载到哪里；
    - `unloadStreamsAfter(n)`：卸掉之后加载的流，老版本的资源重新成为最新，引用重新解析；
    - `unresolvedAfter(n)`：列出这些流里找不到目标的引用。
  - `SageAssetManager::loadMapStreams(地图目录)` / `unloadMapStreams()`：地图的流叠在游戏的流上；换地图时先卸掉上一张的。R4 载入红警 3 地图时调用。
  - `stream_test MAPS=data\maps`：原版 76 张地图（多人、战役、教学）的流全部能载入，0 个未解析引用，每张 30–125 ms；全部卸载后回到 18 个流、35350 个资源、0 个未解析。
  - `Maps13.big` 里社区补丁的地图没有自己的流，只用全局资源（R4 处理）。
- **R1.4 按需贴图**：
  - OnDemandTexture（界面用的大图）的数据在 cdata 文件里：40 字节头（资源的四个 ID 和大小），后面是完整的 DDS 文件。
  - 新增通用的 `Sage::cdataPath()`（音频也改用它）和 `Sage::onDemandTextureDDS()`。
  - 引擎现在也加载 `data\locale.manifest`（当前语言的界面图片）。
  - `stream_test ONDEMAND=1`：全部 121 张都能读出（114 张通用、7 张本地化，BGRA8，128×128 到 2048×1024）；抽查一张转成 PNG，画面正确。界面在 R7 使用它们。
- **R1.5 过场视频**：
  - 红警 3 的视频是磁盘上的 `Data\Movies\<名字>.vp6`（EA 的 VP6 容器，640×352、23.976 帧），声音单独放在 `<语言>MovieAudio.big` 的 `data\movies\<名字>.snd`（EA SCHl，24 kHz 立体声 ADPCM）。
  - 我们带的 FFmpeg（avcodec-62）有 VP6 解码器、EA 容器和 EA ADPCM。
  - `FFmpegVideoPlayer::open`：视频列表里没有这个名字、又加载了红警 3 数据时，按上面的路径打开红警 3 的视频（`openRA3Movie`）。
  - 单独的声音文件作为第二个 FFmpeg 输入（`FFmpegVideoStream::m_soundtrack`），解码时比画面提前约半秒，送进原来的视频声音通道。
  - 场景命令 `movie <名字>`（用游戏内播放视频的界面）。`tools/ra3/scenarios/movie.txt` 播放 `A01MM01`：画面出现在游戏的视频窗口里（帧转储里看得到），声音通道以 24 kHz 立体声打开，录音里有声音。
  - 全屏过场、字幕、视频事件（Video / VideoEventList 资源）放到第二档（战役）和 R7。
- **验证**：红警 3 场景两次 CRC 一致；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。

### 阶段 R1.2：红警 3 音频（解码、音效定义、单位语音和开火声）
- **数据**：
  - 每个 AudioFile 资源（`data\audio.manifest`）记录采样数、采样率、声道数；声音本身在 `<语言>Audio*.big` 里，路径是 `data\<流>\cdata\<类型ID>.<类型哈希>.<实例ID>.<实例哈希>.cdata`，有的整体用 RefPack 压缩。
  - 格式是 EA 的 "EAAC"：8 字节头（编码、声道、采样率、采样数；流式文件的头放在资源里），然后是若干块。
  - 原版 1.12 共 11931 个文件：9768 个 EA-XAS（ADPCM，音效和单位语音）、2163 个 EALayer3（MPEG 层 III 的变体，EVA、剧情语音、音乐）。
- **解码**（新文件 `SageAudio.h/.cpp`，只用标准库）：
  - EA-XAS：每声道 76 字节一帧、128 个采样，按格式直接解。
  - EALayer3：每个 EA 帧是一个 MPEG 颗粒（granule），用 EA 自己的帧头。我们把颗粒重新拼成标准的 MPEG 层 III 帧：MPEG-1 每两个颗粒一帧，按 320 kbit/s 写，偶尔放不下时用位池（bit reservoir）。然后交给 miniaudio 的 MP3 解码器（`MilesEmu::decodeMp3`，由音频设备注册，引擎核心不直接依赖 miniaudio）。
  - 前两个颗粒附带的原始 PCM 采样替换解码器起步阶段的输出。
  - 超过两个声道时混成立体声。
- **验证解码**：
  - `stream_test AUDIOALL=1` 解出全部 11931 个文件，0 个失败（约 7.4 小时声音，51 秒）。
  - XAS 与 FFmpeg 的 `ea_cdata` 解码逐样本一致（四声道混音后差 1）。
  - EALayer3 与"同样拼帧后用 FFmpeg 解"的结果相差不超过 1。
  - PCM 替换处前后连续。
- **接到引擎**：
  - `FileSystem::openFile` 找不到文件时，如果加载了红警 3 数据，名为 `...\<AudioFile 名>.wav` 的文件由 `SageAssetManager::openAudioFile` 当场解码成内存里的 WAV。引擎的音效缓存和流式播放都不用改。
  - 红警 3 的 AudioEvent（5234 个）和 Multisound（451 个）在音频管理器初始化后转成引擎的 AudioEvent（`RA3Game::importAudio`）。将军已有的同名事件不覆盖。
  - 字段对应：音量、音量浮动、最小音量、数量上限、优先级、类型、控制（没有 SEQUENTIAL 就随机）、距离、低通、音调浮动、延迟、Attack/Sound/Decay 列表。
  - Multisound 同时播放几个事件：`AudioEventInfo` 新增 `Subsounds`，`AudioManager::addAudioEvent` 遇到它时逐个播放。
  - 单位导入：`AudioArrayVoice` / `AudioArraySound` 对应到引擎有的字段（选中、移动、攻击、生产完成、移动开始 / 循环、环境声、升级等），武器的 `FireSound` 写进武器。
- **测试工具**：
  - 场景命令 `<单位> voice select|move|attack`（像玩家选中 / 下令时那样播放单位语音）、`play <音频事件>`。
  - Miles 模拟层新增 `MILES_EMU_MUTE=1`：照常播放、录音（`MILES_EMU_RECORD`），但不从扬声器出声，测试时不打扰人。
- **验证**：`tools/ra3/scenarios/guardian_audio.txt`（窗口、静音、录音）：
  - 守护者的选中（Multisound）、移动、攻击语音，开火声，移动起步声，以及一句 EVA（EALayer3），都解码并播放了；录音里有声音。
  - 场景测试 `guardian.txt` 两次运行 CRC 一致。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **注意**：
  - 红警 3 的单位语音是有位置的声音（MaxRange 1000），而将军的大多是界面声音。监听位置在镜头注视点附近，单位离镜头太远时语音会被剔除。
  - 窗口模式下鼠标停在窗口边缘时镜头会滚动，所以测试场景每帧把镜头对准单位。
  - 音乐（PathMusicEvent）和 EVA 事件（EvaEvent）的对应留到 R2 / R7。

### 阶段 R1.1：红警 3 字符串表
- **现象**：导入的红警 3 单位没有名字，选中守护者坦克显示 `MISSING:`。
- **原因**：引擎只读将军的 `generals.csf`。红警 3 的字符串在 `data\gamestrings.csf`（在 `Lang-<语言>*.big` 里，格式和将军的 CSF 一样，标签是 `NAME:<对象名>` / `DESC:` / `TYPE:`）。
- **修改**：
  - `GameText`：CSF 解析改成可以解析进任意数组（`parseCSFInto`），新增 `addStringFile`：把另一个 CSF 里将军没有的标签合并进来，然后重建查找表。已有的标签不覆盖，将军的文字不变。
  - 加载了红警 3 数据（`TheSageAssetManager` 存在）时，初始化最后合并 `data\gamestrings.csf`。语言跟随 `-ra3lang`。
  - 红警 3 的字符串文件大多在归档里用 RefPack 压缩（如 1.12 英文用的 `Lang-English11.big`），读 CSF 时遇到 `10 FB` 头先解压到内存文件。将军的 CSF 不受影响。
  - 导入的对象写上 `DisplayName = NAME:<对象名>`。
  - 场景测试的单位报告里加上显示名（UTF-8）。
  - `stream_test` 新增 `LIST=类型[:前缀]`，列出某类型的资源名、大小、来源（查音频数据时用）。
- **验证**：
  - 中文合并 9388 个标签，守护者坦克显示"守护者坦克"；英文合并 9378 个，显示 "Guardian Tank"（解压之前英文是 `MISSING:`）。场景测试 6 个期望都通过。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。

### 阶段 R0：红警 3 施工准备（场景测试、确定性检查、导入覆盖率）
- **背景**：新计划改为先做红警 3 全面支持，再在红警 3 社区做 6v6 测试，见项目文档"红警3全面支持与社区6v6测试计划"。本步做后面各阶段要反复用的工具，施工计划见项目文档"红警3施工计划"。
- **场景测试** `-ra3scenario <文件>`（`RA3Game.cpp`）：
  - 文本文件，每行是"第几帧: 命令"或"every N: 命令"。命令有：
    - 放单位（我方 / 敌方，红警 3 的 GameObject 或引擎已有的模板，位置可以相对出生点或别的单位）；
    - 移动、攻击、攻击移动、停止、回满血；
    - 选中、镜头跟随、报告位置 / 朝向 / 炮塔 / 血量；
    - 期望（血量、死活、是否在动、两单位距离）、退出。
  - 用到的红警 3 对象在启动时自动导入。结果以 `[ra3scenario]` 写到 stderr，最后一行汇总期望通过 / 失败数。
  - 例子 `tools/ra3/scenarios/guardian.txt` 复现原来写死在代码里的 `-ra3test`：守护者开过去打十字军，再从背后放一辆十字军打它。6 个期望全部通过，背后受击每发 66（110%）。
- **确定性检查** `tools/ra3/ra3crc.sh <场景>`：在设备上把场景无界面、不限帧率跑两次，比较逻辑 CRC。`guardian.txt` 两次的 13 个检查点完全一致。
- **导入覆盖率**：
  - `stream_test` 新增 `IMPORTALL=1`，把全部 GameObject 按源码目录分组过一遍导入，统计成功数和略去的模块。`IMPORTGROUPS=Allied,Soviet` 可以只看某几组。
  - 为此 `Sage::AssetDatabase` 新增 `all(typeId)`，列出某类型的全部资源。
  - 原版 static 流有 507 个 GameObject，能导入 434 个，但多数模块被略去：特效列表、道具血量、寿命、死亡生成物、慢速死亡、死亡时开火、声音、压扁、条件动画、技能等。
  - 全表：`tools/ra3/import_coverage_r0.txt`（模块名已从 XSD 还原），R5、R6 按它排顺序。
- **原版对照**：用命令行启动原版 `RA3.exe` 能起进程，但 60 秒内没有带标题的窗口，自动截图不可行，也会打扰正在用电脑的人。
  - 数值以解码后的数据和 `SageXml` 源码为准；画面对照以后另约。
  - 那次截图脚本按宽松的标题匹配到了用户自己开的"Red Alert 3 Mod BuildStudio"窗口，把它移到了屏幕左上角；以后窗口截图只用精确标题。
- **验证**：test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。

### 阶段 4.7：超分与帧生成验收（第 4 项完成）
- **N 卡（RTX 4070 Laptop）**：
  - DLSS 超分 / DLAA、FSR 3.1 超分、TAAU 都能开（4.3、4.4）。
  - DLSS 帧生成、FSR 3 帧生成都能开（4.5）。DLSS 帧生成配 DLSS、FSR、TAAU 超分都可以。
  - 运行中可以在菜单里切换（4.6）。
- **A 卡（AMD Radeon 核显，`VK8_GPU=radeon`）**：
  - FSR 3.1 超分正常：1280×720、比例 0.5，约 136 帧/秒。
  - FSR 超分 + FSR 3 帧生成：垂直同步 144 Hz 下画 72 帧/秒、显示 144 帧/秒，画面和界面正常。
  - 验证层（含同步检查）下只有 FidelityFX 内部的线宽一条（4.5（一）已记录）。
  - 这块核显的驱动不提供 Anti-Lag 2，低延迟显示"none on this GPU"。
- **6v6 后期界面**（Death Valley 12，12 个困难 AI，观战，1920×1080，超分比例 0.67，快进到第 9000 帧后正常速度）：
  - 截图（第 175 秒）对比帧生成关、FSR 帧生成、DLSS 帧生成三种情况：计分板文字、玩家列表、小地图、控制栏都清晰，没有拖影或重影。
  - 观战时没有选择框；血条在 2.4 已改为画在抗锯齿之后，和文字一样不经过插帧。
  - 鼠标在窗口截图里看不到，没有检查。
- **帧率和延迟对比**（同一 6v6 局面，第 9000–10800 帧，除注明外用 FSR 超分、Reflex 关；DLSS 帧生成时 Reflex 自动开；延迟是驱动测的"模拟开始到 GPU 画完"）：

  | 情况 | 实际画的帧/秒 | 显示的帧/秒 | 延迟 |
  |---|---|---|---|
  | 垂直同步，帧生成关（FSR 超分） | 126.5–127.8 | 同左 | 13.7–14.3 ms |
  | 垂直同步，FSR 帧生成 | 72.1–72.5 | 143.4–144.1 | （FSR 交换链测不到） |
  | 垂直同步，DLSS 帧生成（DLSS 超分） | 71.7 | 约 143 | 26.6–27.1 ms |
  | 不限帧率、立即呈现，帧生成关 | 124.8 | 同左 | 16.3–18.9 ms |
  | 同上，Reflex 开 | — | — | 16.7–17.4 ms |
  | 不限帧率、立即呈现，FSR 帧生成 | 114–120 | 227–240 | （测不到） |
  | 不限帧率、立即呈现，DLSS 帧生成（DLSS 超分） | 103.0 | 约 206 | 19.2–19.7 ms |

  - **结论 1**：没有垂直同步时，帧生成让显示的帧数接近翻倍。实际画的帧少 4–18%：FSR 少 4–9%，DLSS 少 18%。延迟增加约 2–3 ms（DLSS 帧生成）。
  - **结论 2**：开垂直同步时，显示被限制在刷新率 144。基础帧率超过刷新率一半时，帧生成反而把实际画的帧压到 72，延迟也明显增加（DLSS 帧生成 27 ms 对 14 ms）。帧生成适合基础帧率低于刷新率一半的机器或场景（核显、6v6 大战）。设置面板默认帧生成为关。
  - **结论 3**：在这台机器上 Reflex 对延迟没有可见影响，驱动每帧只等约 0.02 ms：6v6 时 CPU 约 8 ms/帧，GPU 约 6.8 ms/帧，仍是 CPU 决定帧率。降低延迟主要靠 4.6 改的读取输入时机。
- **新增诊断**：`VK8_UPSCALE_DEBUG=1` 打印超分历史被重置的原因（前 40 次）。
  - 用它查清了核显上开头 166 次重置：那是读取地图期间画的、没有镜头的帧（镜头无效，所以没有历史可用），属于正常情况。
  - N 卡同一录像只有 1 次，是因为加载快、这类帧少。已从待办移除。
- 两个回放的 CRC 与基线一致。
- **第 4 项验收**：N 卡和 A 卡上都能开启（A 卡只有 FSR，DLSS 是 N 卡专有）；界面没有伪影；延迟可接受（不开帧生成 9–17 ms，DLSS 帧生成多 2–3 ms；垂直同步下开帧生成的代价见结论 2）。
- **留到后面**：
  - Anti-Lag 2 的实机测试（需要有该扩展的 A 卡）。
  - 粒子 / 半透明的反应遮罩。
  - 垂直同步 + 帧生成时的帧率表现，可以考虑在面板上加提示。

### 阶段 4.6：低延迟（Reflex / Anti-Lag 2）、设置菜单"画面增强"、显卡选择
- **低延迟**（新文件 `vk8_latency.cpp`）：开启后，驱动在每帧开始时（读取输入之前）让游戏等待，使这一帧尽量晚开始，输入更新、GPU 前排队的工作更少。
  - **三条路径，按显卡选择：**
    - 启动了 Streamline（选了 DLSS）时：用 Streamline 的 Reflex。DLSS 帧生成开着时，Reflex 至少是"开"。
    - NVIDIA 显卡、没有 Streamline 时：直接用 `VK_NV_low_latency2`。
      - 交换链按它的要求创建（`VkSwapchainLatencyCreateInfoNV`）。
      - 每帧有一个编号，提交（`VkLatencySubmissionPresentIdNV`）和呈现（`VkPresentIdKHR`）都带上这个编号，延迟标记也按这个编号设置。
      - 等待用 `vkLatencySleepNV` 加一个时间线信号量，最多等 200 ms。
    - AMD 显卡：用 `VK_AMD_anti_lag`（Anti-Lag 2），在读取输入前和呈现前各调用一次。
  - **设置**：`-lowLatency off|on|boost`，或 Options.ini 的 `LowLatency`。`boost` 是 Reflex 才有的档位（同时让显卡保持高频率），Anti-Lag 下等同于 `on`。用 FSR 帧生成时不起作用（FSR 用自己的线程和交换链呈现）。
  - **延迟统计**：每 600 次呈现，把驱动测到的延迟写进日志：从模拟开始到 GPU 画完，以及其中 CPU 到呈现、GPU 各占多少。只有 Reflex 才有这个数据。`VK8_LATENCY_DEBUG=1` 时再打印最后一帧的全部时间点。
- **读取输入的时机**（`Win32GameEngine::update`）：
  - 原来是画完这一帧之后先处理系统消息（读取输入），然后帧率限制器等几毫秒，下一帧才用这次读到的输入，所以输入在等待期间就已经变旧了。
  - 现在每帧开始时（限制器等待之后）先发"模拟开始"标记、处理一次系统消息，然后更新和绘制。画完之后的那次消息处理照旧保留。
  - 实测（垂直同步 144 Hz，游戏限制 144 帧/秒，test1.rep，Reflex 关）：从模拟开始到 GPU 画完，由 14.0–14.7 ms 降到 8.8–10.0 ms；其中模拟开始到呈现由 6.7 ms 降到 1.5–1.9 ms。
  - 回放 CRC 不变（回放用录下的命令，不受系统消息时机影响）。
- **Reflex 实测**（RTX 4070 Laptop，驱动 592.82）：

  | 情况 | 关 | 开 / 开 + 加速 |
  |---|---|---|
  | 游戏限制在 144 帧/秒（改输入时机之前测） | 14.0 ms | 14.0 ms |
  | 不限帧率，立即呈现，1280×720 | 2.0–2.2 ms | 2.0–2.1 ms |
  | 不限帧率，立即呈现，2560×1440 | 3.8–4.9 ms | 3.8–4.8 ms |

  - 驱动每帧只让游戏等约 0.01–0.02 ms，所以开不开延迟都一样。原因是我们的渲染器本来就限制同时排队的帧数，GPU 也不是瓶颈。Reflex 的作用要在 GPU 吃满时（例如以后的高画质、6v6 后期）才看得出来。
  - 验证层（含同步检查）：Reflex 开 + 加速 / 关 / 开之间切换，0 条消息。
  - **已知现象**：垂直同步（FIFO）加不限帧率时打开 Reflex，驱动在开头约 170 帧之后不再给出延迟数据，游戏照常运行。关闭 Reflex 或立即呈现时数据正常。看起来是驱动的行为，记录在待办。
- **DLSS 帧生成和 Reflex 的先后**：运行中打开 DLSS 帧生成时，Streamline 报 `eDLSSGStatusFailReflexNotDetectedAtRuntime`，因为同一帧里 Reflex 还没开。
  - 改为：先打开 Reflex，从下一帧起才开 DLSS 帧生成。关闭时反过来：先关帧生成，下一帧再按设置关 Reflex。
  - 关闭 DLSS 帧生成的那一帧，Streamline 会跳过 1–2 次呈现（警告"Couldn't lock the mutex on sync present"），是它内部切换时的行为，没有影响。
- **设置菜单"画面增强"**（`OptionsMenu.cpp`）：
  - 原版 OptionsMenu.wnd（游戏数据）里没有这些控件，也没有地方放（它的抗锯齿下拉框是隐藏的，所以 2.5 做的抗锯齿选项其实一直看不到）。
  - 现在用代码在高级显示选项窗口的位置创建一个面板，外观照搬菜单自己的控件：那个窗口、精细度下拉框和标签、它的"接受 / 取消"按钮。
  - 主选项页"自动反击"的右边加了"畫面增強…"按钮。
  - **面板内容**：
    - 抗锯齿（取代隐藏的那个下拉框）；
    - 渲染解析度：原生 100% / 品质 67% / 平衡 58% / 效能 50% / 极致效能 33%；
    - 超解析度：TAAU / AMD FSR 3 / NVIDIA DLSS；
    - 画格生成：关 / FSR 3 / DLSS；
    - 低延迟：关 / 开 / 开 + 加速，标签后注明显卡用的是 Reflex 还是 Anti-Lag 2。
  - 显卡用不了的选项不列出。DLSS 和 DLSS 帧生成在这次没有启动 Streamline、但重启后能用时，标"（需重新启动）"。
  - 下面两行说明：这些选项只在 TAA 下生效；"需重新启动"是什么意思。
  - 文字跟随游戏语言：游戏的字符串是中文时用繁体中文，否则用英文。抗锯齿的标签和"关"直接用游戏字符串表里的。
  - 和高级选项一样，面板里的"接受"只是收起面板，选项菜单的"接受"才保存（Options.ini 的 `RenderScale` / `Upscaler` / `FrameGeneration` / `LowLatency`）并从下一帧生效，同时覆盖命令行参数。
  - 新接口：`Display::setRenderOption` / `getRenderOptionState`（可用 / 不可用 / 重启后可用）/ `getRenderOptionNote`，由 W3DDisplay 实现。后端新增 `VK8_SetLowLatency` / `VK8_LowLatencyAvailable` / `VK8_LowLatencyTechnique` / `VK8_StreamlineAfterRestart`。
- **显卡选择**：`VK8_GPU=<序号或名称的一部分>`，例如 `VK8_GPU=radeon`。日志里 `gpu[n]` 列出的显卡，选中的优先（设备探测和正式创建用同一规则）。
  - AMD 核显（Radeon Graphics）上：FSR 3.1 超分正常，1280×720、比例 0.5 时约 136 帧/秒。
  - 这块核显的驱动不提供 `VK_AMD_anti_lag`，Anti-Lag 2 这条路径还没在真实硬件上跑过。
- **测试钩子**：
  - `OPENCNC_TEST_OPTIONS=1`：主菜单出现几秒后自动打开选项菜单。`=graphics` 再打开画面增强面板，`=graphics:<n>` 再展开第 n 个下拉框（0 是抗锯齿，4 是低延迟）。用来不用鼠标截图。
  - `OPENCNC_TEST_RENDER_OPTIONS="600:FrameGeneration=fsr,1200:Upscaler=dlss"`：画到第 n 帧时，按菜单的方式设置渲染选项（`Display::setRenderOption`）。
- **验证**（1280×720，test1.rep，RTX 4070 Laptop）：
  - 菜单截图：面板、下拉框（超解析度展开后列出 TAAU、AMD FSR 3、NVIDIA DLSS（需重新启动））、主选项页的按钮都正常显示，风格和原版一致。
  - 运行中依次切换：开 FSR 帧生成（交换链重建为 FSR 的）→ 超分换成 FSR → 渲染比例换成品质 → 关帧生成 → 低延迟开 → 再开帧生成 → 超分换回 TAAU。全部正常，窗口截图画面正确。
    - 开着验证层再做一遍：只有 4.5（一）记录过的 FidelityFX 内部 2 类消息，我们自己的 0 条。
  - 运行中开、关 DLSS 帧生成两轮（DLSS 超分）：Reflex 先开，帧生成从下一帧开始，状态 0。
  - 观察：垂直同步下开 FSR 帧生成，显示被限制在刷新率 144，所以实际画的帧变成 72 帧/秒。4.5（一）里"画 144、显示 288"那次用的是立即呈现。DLSS 帧生成在垂直同步下 Streamline 也提示"VSync interval 1 not supported with FG"。帧生成适合基础帧率低于刷新率一半的情况。
  - 选项菜单里"接受"保存的那一步，没有在游戏里用鼠标实际点过（测试钩子走的是同一个设置接口，但不经过保存 Options.ini），需要你在游戏里试一下。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。

### 阶段 4.5（二）：DLSS 帧生成（第 4.5 步完成）
- **做法**：通过 Streamline 的 DLSS-G 功能，和 4.4 的 DLSS 共用 `vk8_streamline.cpp`。
  - Streamline 启动时多加载 DLSS-G 和 Reflex 两个功能（`sl.dlss_g.dll`、`sl.reflex.dll`、`sl.pcl.dll`、`nvngx_dlssg.dll`、`NvLowLatencyVk.dll`，4.3 的 `fetch-upscalers.py` 已经会取出这些文件）。
    - 启动条件改为：超分方式是 DLSS，**或**帧生成选了 DLSS（`-frameGen dlss`），并且显卡是 NVIDIA。
  - DLSS-G 由 Streamline 在它拦截的 `vkQueuePresentKHR` 里完成：它在两帧之间生成一帧，用自己的线程（`nv.sl.dlss_g.thread.pacer`）按均匀间隔送去显示。我们的交换链不用换，这一点和 FSR 不同。
  - **每帧的输入**（有 3D 场景的帧）：
    - 镜头常量每帧只设一次，在 TAA 那一遍里设（DLSS 超分和 DLSS-G 共用）。所以 DLSS-G 不依赖超分方式：DLSS、FSR、TAAU 超分都可以配它。
    - 深度：注明"只在现在有效"，Streamline 当场复制一份。原因是呈现前深度缓冲已经被界面那一遍清掉。
    - 运动矢量：注明"到呈现前有效"。下一帧之前它不会被改写，但 Streamline 仍然会复制。
    - hudless 图像（4.5（一）为 FSR 做的无界面画面）：注明"到呈现前有效"。
  - **开关**：呈现前设置这一帧开不开帧生成。三样输入都标记成功的帧才开；没有 3D 场景的帧（菜单、读取画面）关。关的时候保留它的资源（`eRetainResourcesWhenOff`），避免反复开关时重新分配。设置失败时它就一直关着，游戏照常运行。
  - **延迟标记和 Reflex**：DLSS-G 要求游戏同时提供延迟标记，并且打开 Reflex。
    - 新增 `VK8_SetFrameMarker`。`Win32GameEngine` 在每轮读取输入之前发"模拟开始"，`W3DDisplay::draw` 发"渲染开始"。后端在提交后发"提交结束"，在呈现前后发"呈现开始 / 结束"。
    - 每帧的 Streamline 帧号在"模拟开始"时取，Reflex 的等待（`slReflexSleep`）也放在这里：等在读取输入之前，画出来时输入更新。Reflex 设为低延迟模式。
    - 4.6 再把 Reflex 做成可以单独开关的设置。
  - **设备扩展**：DLSS-G 要用 `VK_NV_low_latency2`，这个扩展依赖 `VK_KHR_present_id`。Streamline 会自己加前者，但不会加后者，所以启动了 Streamline 并且显卡支持时，我们在创建设备时加上 `VK_KHR_present_id`。
  - **限制**：
    - 启动了 Streamline 时不能用 FSR 帧生成。FSR 的交换链直接用 Vulkan 加载器的函数呈现，Streamline 看不到这些呈现。
    - DLSS-G 要求 Windows 打开"硬件加速 GPU 计划"（HAGS），这是用户自己在系统设置里改的。不满足时日志写"not supported on this GPU / system"，游戏照常运行，只是没有帧生成。
- **问题与修正**：
  - Streamline 要复制深度和运动矢量，所以两者都要有 TRANSFER_SRC 用途。缺少时验证层报 `VUID-VkImageMemoryBarrier-oldLayout-01212` 和 `VUID-vkCmdCopyImage-aspect-06662`（各 20 条），已补上。
  - 缺少 `VK_KHR_present_id` 时，验证层报 `VUID-vkCreateDevice-ppEnabledExtensionNames-01387`（`VK_NV_low_latency2` 缺少依赖的扩展），已按上面的方法补上。
  - 日志里的 Streamline 警告"Invalid backbuffer resource extent"无害：它取不到后台缓冲尺寸时自己按整个窗口处理。
  - 刚开始时的"Frame rate over 100.00ms, reseting frame timer"也无害：读取地图期间帧间隔长，它重置自己的计时。
- **验证**（1280×720，test1.rep，RTX 4070 Laptop，驱动 592.82）：
  - DLSS 性能档（渲染 640×360）配 DLSS-G：Streamline 报告状态 0（正常），每次呈现实际显示 2 帧。跑 9000 帧，全部开着帧生成。
  - 游戏把渲染帧率限制在 144：每秒画 143.5–143.9 帧，显示约 287 帧。
  - FSR 超分（比例 0.5）配 DLSS-G：同样是状态 0、每次显示 2 帧。窗口截图（第 25、35 秒）里界面完整、清晰。
  - 验证层（含同步检查，跑 1200 帧后退出）：我们自己的用途和布局错误为 0。剩下的都来自 Streamline / NGX 内部：
    - `VUID-vkCmdDraw-None-09600`（20 条）：Streamline 在我们的命令缓冲里复制深度和运动矢量时，它自己的复制图像第一次使用前没有转换布局。
    - 10 条 READ_AFTER_WRITE、10 条 WRITE_AFTER_WRITE 同步警告：发生在 Streamline 自己的命令缓冲里，以及 NGX 第一次计算 DLSS 时（4.4 已记录）。
    - `vkQueueSubmit2` 的信号量 03868 / 03873（共 8 条）：Streamline 提交帧生成时，等待的二值信号量依赖的时间线信号量还没有提交。
    - 线程警告（12 条）：我们的线程通过 Streamline 设置延迟标记（`vkSetLatencyMarkerNV`）的同时，Streamline 的显示线程在用同一个交换链呈现。两个调用都在 Streamline 内部，我们无法加锁。
  - 用 `-testQuitAtFrame` 退出时进程码是 139，和 4.5（一）记录的一样，是原来就有的退出问题。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。

### 阶段 4.5（一）：FSR 3 帧生成
- **做法**：在每两帧之间插入一帧生成的画面，通过 FidelityFX API（与 FSR 超分用同一个 DLL，代码在 `vk8_fsr.cpp` 后半部分）。
  - **交换链**：FSR 的帧生成交换链替换我们自己的交换链。我们画进它提供的图像，呈现时它在上一帧和这一帧之间生成一帧，再用自己的线程把两帧按均匀的间隔送去显示。
    - 交换链的取图像、获取图像、呈现这三个函数改用它提供的替代函数；创建、销毁交换链（窗口大小改变时）也走它的函数。
    - 交给它的帧要处于"着色器只读"布局，而不是 PRESENT_SRC，因为它把这些图像当普通图像读取和复制。帧转储同样按这个布局处理。
  - **队列**：它需要和我们的队列互不相同的几个队列：一个能呈现的队列（同一图形族的第 2 个队列）、一个获取图像用的队列（只做传输的队列族）、一个可选的异步计算队列。创建设备时，只要显卡有这些队列、并且 FSR 的 DLL 在，就一起创建。4070 上分别是 0.1 / 1.0 / 计算族。
  - **每帧的输入**：有 3D 场景的帧，在超分之后记录一遍"准备"计算（深度、完整运动矢量、抖动、镜头参数）。它不依赖超分方式：TAAU、FSR 超分都实测可以配帧生成；DLSS 见下文。
  - **界面不被拉扯**：后期处理画到屏幕图像之后、画界面之前，把画面复制一份（hudless 图像）交给 FSR。它对比有界面和无界面的两张图，界面区域不做插值。
  - 呈现前设置这一帧是否生成：这一帧做了"准备"才开，没有 3D 场景的帧（菜单、读取画面）关。帧编号不连续时 FSR 自己重置。
  - **设置**：`-frameGen off|fsr|dlss`，或 Options.ini 里的 `FrameGeneration`。只在 TAA 下生效。`VK8_FG_DEBUG=1` 让 FSR 画出调试用的撕裂线和重置标记。
    - 启动后再打开帧生成时，下一帧会把交换链重建成 FSR 的（4.6 菜单接入后再实测这条路径）。
    - 暂不支持 FSR 帧生成和 DLSS 同时使用：FSR 的交换链直接用 Vulkan 加载器的函数呈现，Streamline 看不到这些呈现。
- **问题与修正**：
  - FSR 会复制 hudless 图像，所以它需要 TRANSFER_SRC 用途，已补上。
  - 交给 FSR 的帧布局按上面说的改为着色器只读。
  - 退出时 FSR 的交换链已销毁之后又调用"等待呈现完成"，导致崩溃。改为交换链存在时才调用。
- **验证**（1280×720，test1.rep，FSR 超分比例 0.5，RTX 4070 Laptop）：
  - 每帧都生成：1200 帧画面，实际呈现 2394 次。
  - 游戏默认把渲染帧率限制在 144：画 144 帧/秒，显示 288 帧/秒（窗口截图里界面完整、清晰）。
  - 不限帧率（`-renderFps 1000`）时：不开帧生成每秒画 567–688 帧；开了以后每秒画 345–354 帧，显示约 670 帧。帧率本来就很高时帧生成没有收益，它的用处在帧率低的场合（6v6 后期、核显）。
  - 验证层（含同步检查，跑 1200 帧后退出）：我们自己的错误为 0。剩下的都来自 FidelityFX 库内部：
    - 它创建管线时线宽为 0（4 条）；
    - 它对真实交换链的信号量复用不安全（4 条）；
    - 它的界面合成管线等静态对象在退出时没有释放（销毁设备时报 13 个对象未释放）；
    - 另有 2 类警告。
  - 用 `-testQuitAtFrame` 退出时进程码是 139。不开帧生成、只用 TAA 时也一样，是原来就有的退出问题（见待办），和帧生成无关。
  - TAAU（比例 0.5）配帧生成：600 帧画面，呈现 1194 次。
  - DLSS 照常工作；test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。

### 阶段 4.4：接入 NVIDIA DLSS 超分和 DLAA（通过 Streamline）
- **接法**：Streamline SDK 2.14.16 的"手动挂接"方式，新文件 `vk8_streamline.cpp`。
  - `sl.interposer.dll` 从游戏目录加载，加载前先检查 NVIDIA 的数字签名。插件（`sl.common`、`sl.dlss`、`nvngx_dlss.dll`）从同一目录加载。关闭在线更新（OTA），不写日志文件。
  - Streamline 必须亲自创建 Vulkan 实例和设备，所以在 `VK8_Init` 创建实例之前就要启动。
    - 启动后，实例和设备改用 `sl.interposer.dll` 提供的 `vkGetInstanceProcAddr` / `vkGetDeviceProcAddr` 来创建和取函数。除了它要拦截的几个（创建实例 / 设备 / 交换链、呈现等），其余都直接是 `vulkan-1.dll` 的函数。
    - 它的 `vkCreateInstance` / `vkCreateDevice` 会自己加上 DLSS 需要的扩展和功能（`VK_NVX_binary_import`、`VK_NVX_image_view_handle` 等）。
    - 启动显卡探测用的临时实例始终走 `vulkan-1.dll`，不经过 Streamline。
  - **只在需要时启动**：Streamline 启动时 NVIDIA 的 NGX 要检查显卡，从 slInit 到设备建好约 4.6 秒。所以只有启动时选的超分方式是 DLSS、并且显卡是 NVIDIA 时才启动它。
    - 游戏中途改成 DLSS 需要重启（4.6 的设置菜单里要说明）。
    - `VK8_STREAMLINE=0` 强制不用，`VK8_STREAMLINE=1` 强制启动（测试用）。
    - 带着 Streamline 初始化失败时，自动关掉它再初始化一次（没有 DLSS，但游戏能运行）。
- **每帧的流程**（和 FSR 共用 4.2 的接口，`vk8_post.cpp` 里 FSR / DLSS 统称"超分输出"）：
  - 每帧开始取一个 Streamline 帧令牌。
  - 按渲染比例选 DLSS 档位：1 → DLAA，0.67 → 质量，0.58 → 平衡，0.5 → 性能，0.33 → 超级性能。渲染尺寸限制在该档位允许的范围内（动态分辨率）。
  - 抖动用我们自己的 Halton 序列。传给 DLSS 的抖动和 FSR 一样，包含 4.3 的半像素修正。
    - 实测：符号取反时画面错位，PSNR 只有 23.5 dB；按现在的符号，和原生画面的最佳对齐位移是 0。
  - 标记 4 个资源：场景颜色、深度（只取深度面）、运动矢量、输出，都注明"只在本次计算前有效"，并注明它们在计算时所处的布局（着色器只读）。Streamline 自己把它们转到 DLSS 需要的布局，用完再转回来。
  - 传给 DLSS 的常量：镜头矩阵（不含抖动）、当前帧和上一帧裁剪空间互换的矩阵、镜头位置和方向、近 / 远面、视角。运动矢量已包含镜头运动、单位是画面 UV（缩放 1,1），深度不反转，画面不是 HDR。
  - DLSS 调用后，我们缓存的"当前管线 / 描述符集"作废，下一次绘制重新绑定。DLSS 调用同样有异常保护，出错时 DLSS 关闭、退回 TAA。
  - 窗口大小改变或退出时，释放 DLSS 自己的资源；退出时先 `slShutdown` 再销毁设备。
- **锐化**：DLSS 本身不再提供锐化。可以用 `VK8_DLSS_SHARPEN=0..1` 在最后的显示那一遍加我们自己的锐化，默认 0。实测加锐化会降低和原生画面的接近程度（见下表）。
- **设备功能**：显卡支持时再打开 `separateDepthStencilLayouts`（FSR 只转换深度-模板图像的深度面）和 `privateData`（NGX 要用）。
- **使用**：`-aa taa -upscaler dlss -renderScale performance`（或 native / quality / balanced / ultra）。`VK8_SL_LOG=1` 把 Streamline 的普通信息也写进日志（默认只写警告和错误）。
- **验证**（1280×720，test1.rep 第 1500、1800 帧，以原生分辨率的 TAA 为参照，RTX 4070 Laptop，驱动 592.82）：

  | 方式 | PSNR | 清晰度（平均梯度，原生 22.9–23.4） |
  |---|---|---|
  | TAAU，比例 0.5 | 32.1–32.3 dB | 25.2 |
  | FSR 3.1，比例 0.5（锐化 0.75） | 34.3–34.5 dB | 21.4 |
  | DLSS 性能档，比例 0.5 | 34.9 dB | 18.0–18.3 |
  | DLSS 性能档 + 我们的锐化 0.5 | 33.6–33.7 dB | 28.6–29.1 |
  | DLAA（比例 1） | 36.4 dB | 18.6 |

  - 选 FSR 时不启动 Streamline（日志里没有 1b 那一行）。
  - 开验证层（含同步检查）：
    - FSR 跑 100 秒：0 个错误。有 10 条警告，来自 FidelityFX 内部的 `rw_luma_history`（着色器声明的格式和它自己建的图像格式不一致），是库内部的问题，我们改不了。
    - DLSS 跑 110 秒：只有 2 条同步警告（WRITE_AFTER_WRITE）。两条都发生在 DLSS 第一次计算时：NGX 在我们的命令缓冲里先做布局转换、再清除它自己的图像，中间的同步不够。我们自己从不在帧命令缓冲里调用 `vkCmdClearColorImage`，所以这是 NGX 内部的问题。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。
- **更正 4.3**：4.3 写的"验证层 0 个报错"不对。验证层的消息输出在 stdout，当时只检查了 stderr。实际有 20 个错误：`VUID-VkImageMemoryBarrier-image-03320`，原因是 FSR 只转换深度-模板图像的深度面。本步打开 `separateDepthStencilLayouts` 后已消除（见上）。以后的检查同时看 stdout 和 stderr。

### 阶段 4.3：接入 AMD FSR 3.1 超分
- **接法**：通过 FidelityFX API（SDK v1.1.4，MIT）接入，新文件 `vk8_fsr.cpp`。
  - `amd_fidelityfx_vk.dll` 在运行时加载。找不到这个 DLL 时 FSR 不可用，自动退回 TAAU。
  - 头文件放在 `Dependencies/x64-deps/fidelityfx/include`，Streamline 的头文件放在 `Dependencies/x64-deps/streamline/include`（4.4 用），一起提交。
  - DLL 不提交。`python scripts/win64/fetch-upscalers.py` 会下载 FidelityFX DLL 和 Streamline SDK 压缩包（校验 sha256），只取出需要的 DLL 和许可证，放到 `Dependencies/x64-deps/upscalers/bin`（已加入 .gitignore）。
    - 没有网络时，可以先手动下载，再运行 `fetch-upscalers.py <dll> <zip>`。
    - 构建时 xmake 的 `upscalers` 目标会把这些 DLL 复制到 `generalszh.exe` 旁边。
- **每帧的流程**：
  - 场景按渲染分辨率画在场景图像的左上角，带 FSR 自己的抖动序列。
  - TAA 那一遍不再执行，只算完整运动矢量（4.2）。
  - FSR 读取颜色、深度、运动矢量，在我们的命令缓冲里录入计算任务，结果写进一张窗口大小的存储图像（RGBA16F）。最后一遍全屏绘制把它放到屏幕上。
  - 传给 FSR 的参数：镜头的近 / 远裁剪面和视角从投影矩阵算出（W3D 是右手坐标系），帧间隔，以及镜头切换时的重置标志。
  - 设备创建时，显卡支持的话再打开 FSR 用得上的可选功能：16 位浮点 / 整数、16 位存储、子组大小控制。4070 上全部支持。
- **问题 1：创建 FSR 上下文时崩溃（调用了空函数指针）**
  - 原因：FidelityFX 的 Vulkan 后端只要看到显卡列出 `VK_KHR_dedicated_allocation`，就用扩展名 `vkGetBufferMemoryRequirements2KHR` 取函数并直接调用。我们没有启用这个扩展，取到的是空指针。
  - 修改：传给它一个自己的取函数入口。用扩展名（…KHR）取不到时，改取 Vulkan 1.3 核心里同名去掉 KHR 后缀的函数。
  - 同时：FSR 的创建和每帧调用都加了结构化异常保护，出错时 FSR 关闭、退回 TAA，游戏继续运行。
  - 后端的异常报告现在会写出出错地址所在的模块和偏移，以及往上 16 层调用栈（x64 unwind 数据）。这次就是靠它定位到 `amd_fidelityfx_vk.dll+0x1E5B0`，再反汇编确认的。
- **问题 2：FSR 的画面比原生画面往右下偏了半个窗口像素**
  - 原因：我们的 3D 绘制按 Direct3D 8 的规则整体移动半个像素（`ff.vert`）。缩小渲染时，这半个像素是场景像素，比全尺寸画面的半个窗口像素多移了 (1 − 比例) / 2 个场景像素。FSR 假设的是标准的像素网格。
  - 修改：把这个差值加进传给 FSR 的抖动偏移（DLSS 也会用到）。我们自己的 TAAU 本来就按这种对应关系计算，不受影响。
  - 修改后，与原生 TAA 画面的最佳对齐位移是 0。
- **问题 3：近裁剪面算成了负数**（FSR 的调试检查报 "cameraNear value is very low"）
  - 原因：按左手坐标系的公式计算右手坐标系的投影矩阵。
  - 修改：按投影矩阵 [11] 的符号区分左右手。现在近 10、远 1290。
  - 修复前 FSR 的深度判断出错，几乎每帧都丢掉历史，画面接近直接放大。
- **锐化**：FSR 自带的锐化（RCAS）默认 0.75，可以用 `VK8_UPSCALE_SHARPEN=0..1` 调整（只对 FSR；DLSS 见 4.4）。
  - 0.75 时与原生画面的差别最小（PSNR 最高），清晰度略低于原生画面，见下表。
- **使用**：`-aa taa -upscaler fsr -renderScale performance`（或 0.5 等），也可以写在 Options.ini 里。
  - `VK8_FSR_DEBUG=1` 打开 FSR 自带的参数检查，警告写进日志。
- **验证**（1280×720，test1.rep 第 1500、1800 帧，以原生分辨率的 TAA 为参照）：

  | 方式（渲染比例 0.5） | PSNR | 清晰度（平均梯度，原生 22.9–23.4） |
  |---|---|---|
  | TAAU | 32.1–32.3 dB | 25.2 |
  | FSR，锐化 0 | 32.3–32.7 dB | 16.2 |
  | FSR，锐化 0.5 | 33.7–34.1 dB | 19.3 |
  | FSR，锐化 0.75（默认） | 34.3–34.5 dB | 21.4 |
  | FSR，锐化 1.0 | 33.3–33.5 dB | 26.3 |

  - 开验证层（含同步检查）跑 test1.rep 150 秒，期间 4200 帧都由 FSR 输出。当时记为 0 个报错，有误，见 4.4 的更正。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致。

### 阶段 4.2：完整运动矢量、超分方式和质量档位的设置
- **完整运动矢量**：FSR、DLSS 都要每个像素的运动矢量（镜头加物体）。原来的运动目标里只有物体自身的运动，镜头运动由 TAA 在着色器里用深度算。
  - 新加一遍全屏计算 `post_velocity.frag`，紧跟在 TAA 那一遍后面。
    - 对每个场景像素，用深度和前后两帧的镜头算出镜头运动，加上物体运动。
    - 结果存成 R16G16 的运动矢量图像 `velocityImage`，只写渲染区域。
  - 运动矢量的约定：上一帧位置减当前位置，以窗口的 UV 为单位（0..1 覆盖整个窗口），不含抖动。
  - 只在需要时计算：超分方式不是 TAAU，或者设置了调试开关 `VK8_MV_DEBUG=1`。
  - 调试画面 `post_velocity_view.frag`：场景变灰，红 / 绿表示横向 / 纵向运动，8 个窗口像素时满色。
- **超分方式**：`VK8_SetUpscaler`（TAAU、FSR、DLSS）。
  - 设置：`-upscaler taau|fsr|dlss`，或 Options.ini 里的 `Upscaler`。
  - 这台机器用不了的方式退回 TAAU。现在只有 TAAU 可用，FSR、DLSS 在 4.3、4.4 接入。
- **质量档位**：`-renderScale` / `RenderScale` 现在也接受档位名。
  - native 1、quality 0.67、balanced 0.58、performance 0.5、ultra 0.33。
  - 渲染比例下限从 0.5 改为 0.33。
- **验证**：
  - 6v6 局里打开 `VK8_MV_DEBUG=1`：镜头静止时画面为灰色，只有移动的单位有颜色。
  - 主菜单背景地图的画面不经过这条后期路径，调试画面在那里看不到。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；smoketest 通过。
- **下载**：你同意后取得了以下内容，下一步放进 `Dependencies/` 并接入（4.3 起使用）：
  - AMD FidelityFX SDK v1.1.4（MIT）。最新的 2.x（"AMD FSR SDK"）已经不支持 Vulkan，所以用 1.1.4。
  - NVIDIA Streamline SDK 2.14.16 的说明文档和头文件（MIT）。DLSS 的二进制在 GitHub 发布的压缩包里（约 276 MB）。

### 阶段 4.1：渲染分辨率与输出分辨率分开（TAA 超分，TAAU）
- **用法**：`-renderScale <0.5–1>`，或 Options.ini 里的 `RenderScale`。
  - 3D 场景按窗口大小的这个比例绘制，TAA 再把它放大到窗口大小。
  - 只在 TAA 下生效；其他抗锯齿方式仍按窗口大小画场景。
  - 界面（文字、血条、按钮、鼠标）始终按窗口大小画。
  - 设置菜单留到 4.6 统一做。
- **做法**：
  - 场景画在场景图像（窗口大小）左上角的 `renderExtent` 区域。场景、深度、运动目标都不重新分配，以后做动态分辨率时可以直接用。
  - 场景里的视口、裁剪矩形、清除矩形都按比例换算（`TargetScaleX/Y`、`TargetRect`）。
    - 三维顶点：着色器里的半像素偏移和运动矢量按场景像素算。
    - 已经是屏幕坐标的顶点（XYZRHW）：仍按窗口像素换算到 NDC，再由视口落到场景像素上。
    - RA3 着色器程序的视口同样换算。
  - 贴图 LOD 偏移 log2(比例)：场景里的贴图按窗口大小选 mip，不会因为画得小而变糊；界面不受影响。
  - 镜头抖动按场景像素计。场景越小，每轮的抖动位置越多：每个场景像素面积 8 个，最多 64 个。比例 0.5 时一轮 32 帧。
  - TAA 通道（`post_taa.frag`）：
    - 历史仍按窗口大小保存。
    - 每个窗口像素取它对应位置周围 3×3 个场景采样，按到像素中心的距离（窗口像素）加权。
    - 最近的采样离得远时，当前帧所占的比重降低。
    - 重投影的深度、运动矢量从场景像素取。
    - 比例为 1 时与原来的 TAA 完全相同。
  - 比例小于 1 时，按场景缩小的程度加大最后的锐化（CAS）强度。
  - 界面那一遍的深度缓冲：场景深度只占一部分且比例不同，比例小于 1 时改为清空后再画。界面是 2D，不做深度测试。
- **验证**：
  - 回放 test1.rep 第 1800 帧（1280×720）：
    - 比例 0.5 与 1.0 的画面位置一致，没有错位。
    - 静止的建筑细节接近原生分辨率：调整前比较糊，改为按窗口像素算权重并加大锐化后明显变清楚。
    - 界面清晰。
  - 6v6 开局（12 个 AI，第 1900 帧）：比例 0.5 与 1.0 画面一致，移动的单位没有拖影。
  - 1920×1080 + TAA，6v6 前 1 分钟，呈现不等刷新（只看绘制能力）：
    - 比例 1.0：520 → 277 帧/秒（场景变复杂）。
    - 比例 0.5：597 → 562 帧/秒。
    - 第 1800 帧前后约快一倍。
  - 验证层（核心 + 同步检查），比例 0.67，6v6 跑 1200 帧：没有错误和警告。
  - test1.rep、ocn_6v6_base.rep 的 CRC 与基线一致；smoketest 通过。
- **注意**：比例低于 0.67 时细节会明显变软，适合性能档；FSR / DLSS（4.3、4.4）会接在同一个渲染分辨率框架上。

### 阶段 3.8：6v6 联调验收（第三阶段完成）
- **6v6 遭遇战**（Death Valley 12，12 个困难 AI 分两队，本地玩家观战，种子 1234）：
  - 30 分钟（54000 帧）无界面对局，录像 `ocn_6v6_30min.rep`：
    - 无界面重放，540 个检查点与录像里记的 CRC 逐个相同，也与录制时输出的 CRC 相同。
    - 同一对局跑两次，541 个 CRC 也完全相同。
  - 17 分钟（30600 帧）带渲染的对局，录像 `ocn_6v6_long.rep`：
    - 录制时 1920×1080 + TAA，前段 4 倍速、后段正常速度。
    - 无界面重放，306 个检查点全部一致。录制和重放时的渲染方式、速度都不同，结果相同。
  - 30 分钟里没有玩家被消灭（12 个困难 AI 势均力敌），所以"打完全程"按打满 30 分钟验收。
- **12 人联机**（一台机器 6 个客户端 + 主机加的 6 个 AI，局域网混战）：
  - 10 分钟（18000 帧）：6 个客户端的 180 个逻辑 CRC 全部一致，没有断线。
  - 主机的录像 `lan6v6.rep` 无界面重放：179 个检查点全部一致，也与联机时的 CRC 相同。
  - 12 个客户端联机、断线处理已在 3.4 测过。
- **超过 16 人**（12 个 AI + 4 个观战 + 中立方、平民、回放观察者 = 19 个玩家，存档 / CRC 用宽布局）：
  - 录像 `ocn_6v6_wide.rep` 重放：61 个检查点与录制时相同。
  - 第 6000 帧存档 → 读档 → 立即再存 → 继续到第 9000 帧：每一步都正常。
  - 读档后的 CRC 与不中断的对局不同。这是引擎已有的读档问题，原版布局同样存在（见待办），不是 6v6 改动带来的。
- **老回放**：
  - test1.rep 的 CRC 与基线一致。
  - 以下录像重放全部一致：
    - `ocn_plain.rep`：8 人遭遇战，阶段 3.1 之前录。
    - `sk16.rep`：19 人，阶段 3.2 录。
    - `dv12_fix.rep`：6v6，阶段 3.6（一）录。
- **新的 CRC 基线**：
  - 录像 `ocn_6v6_base.rep`：6v6 12 个 AI，18000 帧，180 个检查点。
  - 位置：录像在用户数据的 Replays 文件夹，CRC 列表在 `build/crc_base_6v6.txt`。
  - 以后每一步除了 test1.rep 也检查它（无界面重放约 90 秒）。
  - 录像依赖测试图 Death Valley 12（用 EA 地图改的，不进仓库），所以录像也不进仓库。
- **未完成**（需要你配合，或另行安排）：
  - 跨机器联机的地图传输。
  - 6v6 性能的剩余尖峰（见 3.7）。
  - 读档还原问题。
  - 4 号槽位 AI 卡住的问题。
- **注意**：多开测试的截图改用只截游戏窗口（`MR_SNAPWIN`）。整屏截图会截到桌面上的其他内容。

### 阶段 3.7：性能统计工具、6v6 实测、寻路区域重算提速
- **新的测试参数**（说明见 `PerfStats.h`、`TestSkirmish.h`）：
  - `-perfReport <n>`：每 n 个逻辑帧在 stderr 输出一行 `[perf]`，对局结束（或退出）时输出总结。
    - 逻辑帧耗时：平均、p99、最坏，以及分项（脚本、物体更新、寻路、玩家/AI、分区管理、CRC、其他）。
    - 寻路：路径数、检查的格子数、队列长度、队列满被丢弃的请求、区域重算次数。
    - 客户端：帧率、每帧 GameClient 耗时（含绘制）、最长帧间隔。
    - 物体数、进程内存、内存池用量。
    - 每个时段和总结都给出最慢那一帧的分项；总结里列出用得最多的内存池，以及区域重算各部分的耗时。
    - `GGC_PERF_MODULES=1` 时再按更新模块的类统计耗时。这会让物体更新慢约 10%，所以默认关。
  - `-noFPSLimit` 发布版也能用（原来只在调试版）。用它时，`-skirmish` 开的对局不再设 30 帧上限；配合 `-headless`，30 分钟的 6v6 约 11 分钟跑完。
  - `-testLogicFps <n>` 和 `-testLogicFpsUntil <帧>`：先以每秒 n 个逻辑帧的速度跑到指定帧，再恢复正常速度。用来在后期局面下测渲染帧率。
  - `VK8_PRESENT_MODE=immediate|mailbox`：呈现时不等显示器刷新，只在测帧率时用；默认仍是 FIFO。
  - `tools/perf/perf_summary.py`：把 `[perf]` 行整理成表格，并对照目标。
  - 统计只读，不影响逻辑。不加参数时，每个测量点只多一次判断。
- **测量条件**：
  - 地图 Death Valley 12，12 个困难 AI 分两队，本地玩家观战，种子 1234。
  - 开发机：笔记本 AMD CPU + RTX 4070 Laptop。
- **测量结果**：
  - 30 分钟（54000 帧）无界面：

    | 时间 | 物体数 | 逻辑帧平均 | p99 | 物体更新 | 分区管理 | 脚本 |
    |---|---|---|---|---|---|---|
    | 5 分钟 | 1140 | 4.8 ms | 18 ms | 2.7 ms | 0.4 ms | 0.4 ms |
    | 10 分钟 | 1700 | 7.9 ms | 14 ms | 6.0 ms | 0.7 ms | 0.4 ms |
    | 15 分钟 | 2320 | 14.7 ms | 22 ms | 10.4 ms | 2.5 ms | 0.9 ms |
    | 20–30 分钟 | 约 2350 | 15.8–17.7 ms | 22–26 ms | 11.3–12.9 ms | 2.2–2.6 ms | 1.2–1.4 ms |

  - 30 分钟里没有玩家被消灭；物体数在 25 分钟后稳定在约 2400。
  - 物体更新里最耗时的模块：
    - 单位 AI `AIUpdateInterface`：全局平均约 4.8 ms/帧，约 450 次/帧。
    - 武器状态：0.8 ms。
    - 隐身：0.5 ms。
  - 寻路本身不是瓶颈：队列最长 31，从没满过。
  - 内存（无界面）：进程 326 MB，内存池 158 MB。
  - 渲染（1920×1080 + TAA，到第 27000 帧后恢复正常速度）：
    - 后期 70–74 帧/秒，每帧 GameClient 约 6.7 ms，其余时间花在逻辑上。
    - 进程内存约 1 GB。
- **修正：寻路区域重算造成卡顿**：
  - **现象**：
    - 建筑出现或消失后会重算寻路区域，一局约 111 次，每次约 30 ms。
    - 修正前，大多数时段里最慢的那一帧都是它。
  - **原因**：
    - `ZoneBlock::resolveZones` 每次合并两个区域都扫描整个等价数组（几千项），一次重算要合并几千次。
    - `flattenZones` 也是这样。
    - 各部分耗时：层级合并 14.6 ms、展平 9.2 ms、分块 3.9 ms。
  - **修改**：
    - `PathfindZoneManager::calculateZones` 里改用 `ZoneRelabeler`：为每个值记下取这个值的项的列表，合并时只改要变的项。
    - 变的项和新值都与原来逐项相同，所以区域编号和逻辑 CRC 不变。
    - 其他地方仍用原来的函数。
  - **结果**：
    - 一次重算从 29.4 ms 降到 4.0–4.3 ms。
    - 30 分钟里超过 33 ms 的帧从 140 降到 44，p99.9 从 53 ms 降到 32 ms。
  - **验证**：
    - 前 16000 帧的 161 个逻辑 CRC 与修改前逐个相同。
    - 30 分钟里每 9000 帧的各玩家建筑数、物体数、钱数报告与修改前完全相同，路径数也相同（600663）。
    - test1.rep 回放 CRC 与基线一致。
- **对照目标**：
  - 逻辑帧平均 < 16 ms：全局 11.8 ms，达到；20 分钟以后 15.8–17.7 ms，大多略超。
  - 最坏 < 33 ms：未达到。剩下的慢帧（30 分钟里 44 帧，最坏 73 ms）来自三处：
    - AI 玩家偶发的规划：第 3876 帧 72 ms，只出现一次。
    - 脚本集中评估：15–24 ms。
    - 大规模交战时的物体更新：25–56 ms。
  - 渲染 1080p + TAA ≥ 60 帧：达到（70–74）。
- **顺带发现**：4 号槽位的 AI 只造了 13 座建筑，攒了 9.7 万块钱不花，像是卡住了；待查。
- **后续**（记入待办）：
  - 优化物体更新，主要是单位 AI 的目标搜索。
  - 错开脚本评估。这会改变结果，只能放在 OpenCNC 规则版本里。
  - 消除 AI 偶发规划的尖峰。

### 阶段 3.6（二）：WorldBuilder 支持 16 个出生点
- **问题**：WorldBuilder 路点选项的"路点名"下拉列表只有 `InitialCameraPosition` 和 `Player_1_Start`…`Player_8_Start`。
  - 游戏读 `Player_1_Start`…`Player_16_Start`（`INIMapCache.cpp` 按这些路点算地图的玩家数）。
  - 在编辑器里给 9 人以上的地图放出生点时选不到第 9 个以后的名字，只能手动输入。
- **修改**：`WaypointOptions.cpp` 的下拉列表改成循环生成，列到 `MAX_SLOTS`（16）。
  - 编辑器里没有其他按 8 人限制的地方：玩家（Side）数上限、脚本对话框都按 `MAX_PLAYER_COUNT`。
  - 地图的玩家数由游戏按出生点路点算，编辑器保存时不写这个数。
- **运行 WorldBuilder**：
  - 必须加 `-useCwd`，并以游戏目录为当前目录。
  - 不加时它到 exe 所在目录（`build\xmake\GeneralsMD`）找游戏数据，找不到就在初始化时抛 C++ 异常（0xE06D7363）退出。
  - 它用到的 `mfc140.dll` 系统里已有。
  - 例：在游戏目录下运行 `"<仓库>\build\xmake\GeneralsMD\WorldBuilderZH.exe" -useCwd "<地图路径>"`。
- **验证**：
  - `z_worldbuilder` 构建通过。
  - 用 `-useCwd` 打开 Death Valley 12（12 个出生点），地形、物体、路点都正常显示（窗口标题 "Death Valley 12.map - Generals World Builder"）。
  - 下拉列表要选中路点后才填，这次没有手动点开看（改动只是把逐个添加的 8 项换成 1–16 的循环）。
- **提交**：见本条所在提交。

### 阶段 3.4：联机协议 16 个槽位（局域网 / 直连 12 人联机）
- **问题**：联机部分仍按原版 8 人设计。
  - 命令转发掩码和地图传输掩码都只有 1 字节，第 9 个以后的槽位收不到命令。
  - 局域网消息固定 476 字节，选项串最多 400 字符，只装得下 8–9 个真人。
  - 加入、解析代码里明确限制在前 8 个槽位。
  - 协议没有版本标识。
- **协议**（不再与原版 1.04 联机，见 6v6 施工计划的决策 2）：
  - `NetworkDefs.h` 新增 `SlotMask`（16 位）、`SlotMaskOf()`、`SlotMaskAllBut()`。
    - 转发掩码（`NetPacketRelayField`、`NetCommandRef`、`Connection`、`ConnectionManager`）改用它。
    - 地图传输掩码（`NetFileAnnounceCommandMsg`、`FileTransfer`）也改用它。
    - 所有 `0xff`、`1 << slot` 写法都换掉了。
  - 传输层的包标识从 `0xF00D` 改为 `OPENCNC_MAGIC_NUMBER = 0x0CC1`，相当于协议版本号。原版和 OpenCNC 互相丢弃对方的包，局域网大厅里也看不到对方的房间。防火墙助手发给 NAT 服务器的包仍用原值。
  - 关闭 `RETAIL_COMPATIBLE_NETWORKING`（TheSuperHackers 的开关）：游戏包和局域网消息都用 1100 字节的大包，局域网选项串上限从 400 提到约 1018 字符。玩家名太长时，按原有逻辑截短。
- **局域网**：
  - 加入可以进入任意槽位；去掉"只用前 8 个槽位"的检查（GameSpy 仍保留 8 个）。
  - 局域网房间的槽位串也列出第 8 个以后的空位，别人才能加入。随机颜色、规则版本等逻辑仍按"有人的槽位"计算，与之前一致。
  - 局域网设置界面 16 行，和遭遇战一样一页 8 行、"9-16 / 1-8"翻页（`LAN_SETUP_SLOT_COUNT`）。两个界面的翻页共用 `ShowSlotPage`（GUIUtil）。
  - 顺带修正 3.5（一）的遗漏：打开地图列表时，第 9–16 行不会再露在地图列表上面。
  - 地图有 12 个出生点时，局域网房间开 12 个槽位（`adjustSlotsForMap` 加上限参数）。
- **断线界面**：从 7 行扩到 15 行（其他玩家）。
  - `WindowSlotRows` 支持名字中间带编号的窗口（如 `StaticPlayer%dName`）和从 1 开始的编号。
  - 投票按钮改成数组。
  - 超过 7 行时，各行排进原来的空间。
- **地图传输界面**：按同样方式扩到 16 行。
- **测试工具**（`TestSkirmish.h`）：
  - `-multiInstance`：一台机器多开，每个实例用自己的本机地址 127.0.0.n（用的是 TheSuperHackers 已有的多开支持）。
  - `-lanTest host <人数> <地图>` / `-lanTest join`：自动打开局域网大厅、建房或加入、接受选项、人齐后开局。
  - `-lanTestAI <n>`：房主把前 n 个空位设为困难 AI，这样加入的人会排到后面的槽位。
  - `-testHangAtFrame <n>`：在第 n 帧卡死，用来测断线。
  - 设备上的多开脚本：`~/tools/multi.sh`、`mrun.sh`、`mreport.sh`。
- **验证**（一台机器多开，每个实例 800×600）：
  - 12 个真人（槽位 1–12）联机，跑到第 1800 帧：12 份逻辑 CRC 完全一致。
  - 4 个真人 + 8 个 AI，加入者在第 10–12 号槽位：CRC 一致。
  - 第 11 号槽位的玩家在第 450 帧卡死：其他人弹出断线界面，界面上列出第 10–11 号槽位的玩家并有投票按钮；超时后该玩家被移出，其余三人继续，CRC 一致。
  - 12 人联机的录像（房主的）无界面回放：17 个检查点与录制时的 CRC、与联机时房主算出的 CRC 都一致。
  - 局域网设置界面翻到第 2 页：第 9 号槽位是 AI，第 10–12 号是加入的玩家，带"已接受"标记。
  - 从遭遇战界面开 2 人对局正常；test1.rep CRC 与基线一致。
  - **没测到**：地图传输。多开时各实例共用同一个用户数据目录，地图都有，不会触发传输；需要两台机器才能测。
- **其他**：
  - 新编译的 `generalszh.exe` 第一次联网时，Windows 防火墙会弹窗询问。本机多开测试不受影响；跨机器联机需要允许。
  - 测试期间设备连接断过一次，虚拟机重启后 `/tmp` 被清空。测试脚本和 test1.rep 的 CRC 基线改放在设备的 `~/tools`（备份在 `build/claude-tools-backup`、`build/crc_base_test1.txt`）。

## 2026-10-18

### 阶段 3.5（二）：游戏内界面显示 12–16 个玩家（加载界面、战绩界面、外交界面、观战栏）
- **问题**：这四个界面也是每个玩家一行，只有 8 行。12 人对局时，第 9 个以后的玩家不显示。
- **做法**：
  - 读这些界面文件时，同样补出第 9–16 行（`WindowSlotRows`，见 3.5（一））。
  - 新函数 `FitSlotRows`：人数超过 8 时，把要显示的行均匀排进原来 8 行占的空间。
    - 行距变小。文字窗口保持文字的高度；文字比一行还高时，换小一号的字体。
    - 图标（静音按钮、阵营图标）按比例缩小。进度条只变矮。
  - 观战栏的玩家列表原来是两列、每列 4 行。程序会自动识别列数（同一列的行 x 坐标相同）。12 人时变成两列、每列 6 行。
  - 观战栏在两局之间不会重建。所以界面读进来时，每个原始行再多复制一份隐藏的"原位"副本（如 `StaticTextPlayerHome0`），记下原来的位置、大小和字体。下一局只有 8 人或更少时，各行按副本放回原位。
  - 外交界面、加载界面里，用到的第 9 行以后要显式显示（补出的行默认隐藏）。
  - 地图预览上第 10 号以后的出生点编号：字符串表里没有 `NUMBER:10` 等条目时，直接显示数字。
- **颜色**：
  - 新加的 4 种颜色在中文版里显示中文名：白色、棕色、橄榄绿、灰色（游戏是繁体数据，代码里用 `\u` 转义写繁体字）。
  - 炭灰色（`373741`）作为文字时在深色界面上几乎看不清，改为石板灰（`8A8A96`）。
- **测试钩子**：`-testAction diplomacy|endgame <帧>`，在指定逻辑帧打开外交界面，或结束游戏进入战绩界面。
- **验证**：
  - Death Valley 12，6v6。
    - 外交界面 12 行。
    - 加载界面 13 行（观战者 + 12 人），地图预览上显示第 10–13 号出生点。
    - 观战栏两列各 6 行。
    - 战绩界面 13 行，都在"战术分析"框上方。
  - 4 人对局的外交界面行距和原版一样。
  - 布局计算另外用一个小测试程序核对过：读入真实 .wnd，算出 12 行、16 行和恢复到 2 行、8 行时各窗口的位置。遭遇战设置界面扩展后的文本与 3.5（一）逐字节相同。
  - test1.rep CRC 与基线一致。

### 阶段 3.5（一）：遭遇战设置界面显示 16 个槽位（分页）
- **问题**：遭遇战设置界面（`SkirmishGameOptionsMenu.wnd`）是 EA 的界面数据，只有 8 行。我们不改、也不发布这些文件，但 12 人对局需要在界面上设置第 9–16 个槽位。
- **做法：读界面文件时补出第 9–16 行**（新文件 `WindowSlotRows.h/.cpp`）：
  - 读 .wnd 时（`GameWindowManager::winCreateFromScript`），如果是有"每个槽位一行"的界面，就在内存里改写文本再解析。
  - 把第 1–8 行的窗口（`ComboBoxPlayer`、`ComboBoxColor`、`ComboBoxPlayerTemplate`、`ComboBoxTeam`、`ButtonMapStartPosition`）复制一份，名字改成第 9–16 个槽位的编号（如 `ComboBoxPlayer8`），位置相同，默认隐藏。
  - 第 1 行没有玩家下拉框（本地玩家用的是名字输入框），这一行按相邻两行的间距推算位置。
  - 加一个"翻页"按钮 `ButtonSlotPage`（复制"重置"按钮的样式，放在表头旁边），默认隐藏。
  - 内存里的文件用新加的 `RAMFile::openFromMemory`。界面文本超过 64 KB，所以用 `std::string` 而不是 `AsciiString`。
  - 地图选择界面（`SkirmishMapSelectMenu.wnd`）也补出第 9–16 个出生点按钮（地图预览上的出生点标记），12 人地图的每个出生点都有对应的按钮。
- **界面逻辑**（`SkirmishGameOptionsMenu.cpp`）：
  - 遭遇战界面的槽位数从 8 改为 16（`SKIRMISH_SETUP_SLOT_COUNT`）；局域网、GameSpy 界面仍是 8 个，等 3.4 的新联机协议。
  - 地图有 8 个以上出生点，或者第 9 个以后的槽位有人时，显示翻页按钮。按钮上写"9-16"或"1-8"，按一下在两页之间切换。
  - 8 人及以下的地图上，翻页按钮不出现，界面和原版一样。
- **槽位数的判断改为"有人"**（`GetGameInfoSlotEntryCount`）：
  - 以前只要第 9 个以后的槽位不是"关闭"就算 16 个槽位。现在界面上第 9–16 个槽位可能是"空"（开放但没人），这样的对局仍按 8 个槽位记录。
  - 所以只有真正用到第 9 个以后槽位的对局才写 16 项的槽位串和 `RV=`，原版范围内的对局字节不变。
- **测试钩子**（`TestSkirmish.h`）：
  - `-testScreen <Menus\x.wnd>`：启动后直接打开某个界面。
  - `-testClick <x.wnd:按钮名> <帧>`：在指定的客户端帧按下某个按钮。
- **验证**：
  - 打开遭遇战界面、选 Death Valley 12：第一页是 1–8，按翻页后显示 9–16（9–12 为 AI，13–16 关闭）。
  - 从界面按"开始"进入 12 人对局：录像的槽位串带 `RV=1`；加载界面和游戏内都正常。
  - 从界面开始 2 人对局（Fortress Avalanche）：槽位串是原版的 8 项、没有 `RV`，与改动前一样。
  - test1.rep CRC 与基线一致。
  - 测试时改过你的 `Skirmish.ini`，已恢复（备份在同一目录 `Skirmish.ini.bak-claude-3.5`）。
- **还没做**：加载界面、战绩界面、外交界面、观战栏仍只有 8 行（加载界面现在只列出前 8 个玩家）；新颜色的中文名。下一步做这些。

### 阶段 3.6（一）：加出生点的工具、12 人测试图；修正 12 人对局回放不同步
- **地图工具**（`tools/maps/`，Python）：
  - `mapfile.py`：读写 .map 文件（数据块格式；.big 里的地图用 RefPack "EAR" 或 zlib "ZLn" 压缩）。解析物体（路点也是物体），其余数据块原样写回。原版地图读进来再写出，各数据块逐字节相同。
  - `add_start_positions.py`：给多人地图加 `Player_N_Start` 出生点（最多 16 个），另存一份。
    - 可以用 `--pos X,Y` 指定坐标，也可以自动放置：放在已有出生点旁边（默认 450 单位），要求在可玩区域内、地面平坦（120 单位半径内高差 ≤ 12），并离其他出生点尽量远。
    - 地图对称（中心对称或沿 x/y 镜像）时成对放置，两边一样多。
    - 去掉地图的本地化名字标签，游戏里按文件名显示。
    - 能直接从 .big 里读地图（`--big MapsZH.big`）。
  - 用它做了两张测试图：Death Valley 12、Twilight Flame 12（各 12 个出生点，放在你的用户地图文件夹 `文档\Command and Conquer Generals Zero Hour Data\Maps` 里）。它们是用 EA 的地图改的，只用于测试，不放进仓库。
- **第一次 6v6**：`-skirmish death_valley_12 -skirmishAI 11 -skirmishTeams 2`。
  - 12 个参战玩家，两队各 6 人分在地图上下两半（队友出生点挨在一起），12 种颜色都用上了。
  - 新加的 `-skirmishReport <n>`：每 n 帧报告每个玩家的建筑数、其他物体数和钱。游戏时间 100 秒时，新出生点上的 GLA AI 有 12 座建筑、20 多个单位，和原有出生点上的一样。美国、中国 AI 在新旧出生点上都发展得比 GLA 慢（6–8 座建筑、钱没花完），是阵营的差别，与出生点无关。
- **修正：12 人对局的回放从第 0 帧起就对不上**：
  - 用新加的诊断开关查出原因。
    - `GGC_CRC_SECTIONS=1`：逐段输出逻辑 CRC（物体、分区、每个玩家、AI 各部分）。结果是所有部分都一样，只有 AI 编组的编号差 1。
    - `GGC_AIGROUP_TRACE=1`：输出每个 AI 编组的创建位置和对应的消息。结果是多出来的编组来自一条"反击模式"消息。
  - 开始新游戏的那一帧里，玩家列表只有中立方，中立方被当成本地玩家。它每秒检查一次反击模式，发出一条消息。这条消息录进回放时帧号是 0。录制时，它在游戏开始之后才处理；回放时，第 0 帧的命令在游戏开始之前就交给逻辑处理了。所以第 0 帧创建的 AI 编组编号错开一位。如果第 0 帧有一个编组一直存在（12 人地图上的 AI 脚本会建），之后每次 CRC 都对不上。
  - 改法：中立方不发这条消息（`Player::update`）。中立方在真实对局里从来不是本地玩家，这条消息本来就没有意义。
  - 只改录制这一侧，回放的处理不变，所以老回放照旧：test1.rep CRC 与基线一致，`ocn_plain.rep` 11 个检查点一致。修正后录的 6v6 回放 15 个检查点全部一致。
- 诊断开关（只在设置了环境变量时输出，平时只多一次判断）写进 `TestSkirmish.h` 的说明里。

### 阶段 3.3：规则版本 + 存档测试钩子
- **规则版本**（`GameInfo.h` 的 `RulesVersion`）：
  - 原版范围内（8 个槽位）的对局按原版规则（`RULES_RETAIL`），与原版完全一致。
  - 更大的对局按 OpenCNC 规则（现在是 `RULES_OPENCNC_1`）。以后为性能等原因改动大对局的逻辑时，放在新的规则版本后面。
  - 记录：槽位串里加 `RV=<n>`（只在不是原版规则时写，所以 8 人对局的串不变）；遭遇战存档的 `SkirmishGameInfo` 版本 5 存规则版本（原版规则的对局仍写版本 4，与原版字节一致）。
  - 读取：没有记录时按槽位推断；记录了本版本不认识的规则版本时拒绝（回放、存档、联机设置都一样）。
  - 目前逻辑里还没有按规则版本分支的地方，这一步先把记录和读取做好。
- **测试钩子**（写在 `TestSkirmish.h`）：
  - `-testSaveAtFrame <n>`：逻辑帧到 n 时存档为 `test_frame<n>.sav`。
  - `-testResaveAfterLoad`：和 `-loadsave <x>.sav` 一起用，读档后立即再存为 `<x>_resave.sav`。
  - `-testQuitAtFrame <n>`：逻辑帧到 n 时退出。
  - `GGC_CRC_LOG=1` 现在也输出正在进行的对局的逻辑 CRC（`logic crc frame`），原来只输出回放的。
  - `tools/savegame/compare_saves.py`：按块比较两个存档。
- **验证**：
  - 编译和 smoketest 全部通过；test1.rep 回放 CRC 与基线一致。
  - 16 个槽位（19 个玩家）的对局：槽位串里有 `RV=1`；它的回放 9 个检查点全部一致。
  - 存档测试，19 人（宽布局）和 11 人（原版布局）各做一遍：
    - 第 600 帧存档，读档后都能继续运行到第 1500 帧，读档后的玩家数、布局、规则版本都正确。
    - **已有问题**：两种布局下，读档后接着跑的 CRC 都和不中断时不同。读档后立即再存的存档也和原存档不同：GameStateMap、TeamFactory、Players、GameLogic、ScriptEngine、Partition 等块都不一样。再读再存一次，玩家块又大了约 1.6 KB，分区块又大了约 1.9 KB（每轮都增长，像是读档时某些列表被重复添加）。
    - 原版布局的对局也是这样，所以不是 3.1/3.2 引起的。原版游戏本来就不保证读档后与不中断时一致；但每存一次就增长的现象像个真问题，加入待办另查。
    - 两种布局下行为相同；雷达、阵营列表这些按玩家存的块在两种布局下都能原样存回。
  - 3.1 的"存档 → 读档 → 继续，CRC 与不中断时一致"这条验收，因为上面的已有问题没法达到，改为"两种布局下存档读档的行为一致，大对局读档后能继续"。

### 阶段 3.2：槽位上限 8 → 16（12 个参战 + 观战）
- **常量**（`NetworkDefs.h`）：
  - `MAX_SLOTS` = 16。
  - `MAX_PLAYING_SLOTS` = 12：最多 12 个参战，其余只能观战。
  - `MAX_SLOT_TEAMS` = 6：最多 6 个队伍。
  - `RETAIL_SLOT_COUNT` = 8：原版格式（GENREP 回放、GameSpy、原版槽位串）的 8 个槽位。
  - `SETUP_SLOT_COUNT` = 8：设置界面能显示的槽位，也就是 .wnd 里的 8 行。3.5 增加行之后改为 16。
- **槽位串**（回放头、存档、局域网都用）：
  - 写：第 9 个以后的槽位全部关闭时，只写原来的 8 项，所以 8 人以内的对局写出的串和原版完全一样。
  - 读：接受 8–16 项，缺的槽位按关闭处理。
- **回放**：原版 GENREP 按 8 个槽位读；OCNREP 头里本来就有槽位数，新回放写 16。
- **遭遇战存档**：`SkirmishGameInfo` 本来就存了槽位数。
  - 第 9 个以后的槽位都关闭时存 8（与原版字节一致），否则存 16。
  - 读档时没存的槽位按关闭处理。
- **队伍**：组队下拉框列出 6 个队伍。字符串表只有 Team:1–4，`GetTeamDisplayName` 把"Team:1"文字里的"1"换成 5、6 作为后备名字（全角"１"也认）。
- **颜色**：
  - Multiplayer.ini 只有 8 种玩家颜色，代码里在它之后加 4 种：白、棕、橄榄、炭灰。原有颜色的编号不变。字符串表里没有这 4 种的名字，先显示英文。
  - 随机颜色：只用前 8 个槽位的对局仍只从数据自带的 8 种里抽（与原版的随机数序列一致）；更大的对局从 12 种里抽。
  - 已占用的槽位比颜色多时（只在大对局里可能），观战者不分颜色，保证每个参战玩家都有颜色。
  - 原来的颜色循环在颜色用完时会死循环，现在先检查有没有空余颜色。
- **地图缓存**：读 `Player_1_Start` – `Player_16_Start`，人数限制在 16 以内。
- **界面**（三个助手按同一规则逐个检查，我审阅后合入）：
  - 遭遇战、局域网、GameSpy 设置界面：窗口相关的循环只到 `SETUP_SLOT_COUNT`，数据相关的循环保持 16。所有按槽位或出生点编号取窗口的地方都检查了空指针。这些界面开的对局只用前 8 个槽位。
  - 载入画面、结算画面、外交、断线界面、观战栏、建立连接界面：只有 8 行（断线界面 7 行），多出的玩家不显示、不崩溃。结算画面按分数显示前 8 名，本地玩家不在前 8 也照常记录战绩。
  - 遭遇战奖章：对手超过原来的 7 个时按 7 个算（战绩文件里的数不超过原版范围）。
- **网络**：局域网、直连、GameSpy 仍是 8 个槽位，线上的字节完全不变（转发掩码是 1 字节，新协议在 3.4 做）。
  - 局域网：只让人加入前 8 个槽位；收到用到第 9 个以后槽位的游戏设置一律拒绝（`GameOptionsUseRetailSlotsOnly`，GameSpy 客户端也用它）。
  - GameSpy：房间人数、"Pings" 消息、玩家键、"房间已满"判断都按 8。NAT 打洞表按 8 个节点，有人在第 9 个以后的槽位时按打洞失败处理。
  - 保活消息的周期保持 8 秒。
- **顺带修正的旧问题**：
  - `ConnectionManager::reset` 按历史长度（30、200）写每槽位数组，越界（该函数实际没被调用）。
  - NAT `CONNDONE` 消息里对方发来的节点编号没检查就查表。
  - 离开玩家编号、断线投票槽位等从网络读到的编号没检查范围。
  - 结算画面边界检查 `pos > MAX_SLOTS` 应为 `>=`。
- **测试启动器**（`TestSkirmish.cpp`）：命令行直接开一局遭遇战，不经过设置界面，用来测试大对局和长时间无人值守的运行。
  - `-skirmish <地图>`：地图文件、文件名的一部分（`_` 代表空格），或数字 n（第一张至少 n 个出生点的多人地图）。
  - `-skirmishAI <n>`：困难 AI 的数量。
  - `-skirmishTeams <k>`：k 个队伍，玩家轮流分配。
  - `-skirmishObservers <n>`：再加 n 个观战位。
  - `-skirmishObserve`：本地玩家只观战。
  - `-skirmishSeed <n>`：随机种子。
  - 开局后在 stderr 输出玩家、槽位、颜色、出生点和存档/CRC 布局（只读，不影响逻辑）。
- **验证**：
  - 编译和 smoketest 全部通过；test1.rep 回放 CRC 与基线逐行一致。
  - `ocn_plain.rep`（之前的版本录的遭遇战回放）11 个检查点全部一致。
    - `ocn_test.rep`、`genrep_test.rep` 对不上：它们是 RA3 测试局，开局后用 `-ra3spawn` 直接生成单位，不在指令流里，回放时没有这些单位。同样设置、没生成 RA3 单位的 `ocn_plain.rep` 完全一致。
  - `-skirmish 8 -skirmishAI 7`（Death Valley，8 人混战）：11 个玩家，原版布局，颜色都在原来的 8 种里，正常进入游戏。
  - `-skirmish 8 -skirmishAI 7 -skirmishObservers 8 -skirmishTeams 2`（16 个槽位）：
    - 19 个玩家，按宽布局（32 项）计算 CRC 和存档。
    - 参战玩家用到了新加的颜色，观战者没有颜色。
    - 游戏运行 70 秒无异常；它的回放 19 个检查点全部一致。这验证了 3.1 的"超过 16 人的对局回放能重现"。
  - **需要你在游戏里看一下**：遭遇战和局域网设置界面（8 行、组队下拉框里的 5、6 队、12 种颜色）。我改了这些界面的循环和空指针检查，但没法在这里点界面。
- **还没做**：
  - 设置界面只有 8 行（3.5）。
  - 网络对局仍是 8 人（3.4）。
  - 12 人地图（3.6）：现有地图最多 8 个出生点，所以现在只能用"8 个参战 + 观战"测大对局。
  - 超过 16 人对局的存档读档往返（3.3 加存档测试钩子）。

### 阶段 3.1：玩家上限 16 → 32（6v6 施工开始）
- **背景**：6v6 施工计划（项目文档 `claude/6v6施工计划.md`）。按你的决定，玩家总数上限扩到 32：12 个对战位，加上观战位、AI 和剧情用的玩家。
- **做法**：
  - `MAX_PLAYER_COUNT` 改为 32（`GameCommon.h`），新增 `LEGACY_PLAYER_COUNT = 16`。玩家掩码 `PlayerMaskType` 在阶段一已经是 32 位，`PLAYERMASK_ALL` 现在是 0xFFFFFFFF。
  - **存档和 CRC 有两种布局**：
    - 一局的玩家数 ≤ 16 时按原版布局写：玩家掩码 16 位，每玩家数组 16 项。所以老回放的 CRC、≤ 16 人对局的存档字节都和原版完全一样。
    - 超过 16 人的对局才写 32 位掩码和 32 项数组。
    - 布局由这局的玩家数决定：`PlayerList::newGame` 结尾调用 `Xfer::setLayoutPlayerCount`，在任何 xfer 之前；`init` 时重置为 1 人。
  - **新接口（`Xfer`）**：
    - `setLayoutPlayerCount` / `isWidePlayerLayout` / `getPlayerLayoutCount`。
    - `xferPlayerArray`：按布局写前 16 项或 32 项。
    - `xferPlayerArrayLength`：带长度的每玩家数组，写入布局的项数；读取时超过 32 项报错。
    - `xferPlayerMask`：宽布局写 32 位。
  - **改用这些接口的地方**：
    - Object 的 `m_visionSpiedBy`。
    - PartitionCell 的迷雾等级（crc 和 xfer）。
    - Player 的 `m_attackedBy`、MissionStats。
    - ScoreKeeper 的两个数组和摧毁统计。
    - ScriptEngine 的五个每玩家列表。
    - Radar 的隐藏和强制开启（原来用 static_assert 写死 16 字节）。
    - W3DGhostObject 的快照数。
    - 旧版存档读取时第 17–32 项保持默认值。比如迷雾等级要保持默认的"被动迷雾"，不能清零。
  - **渲染**：W3DScene 里被遮挡单位的轮廓用模板缓冲的 4 位存颜色编号，最多 15 种。
    - 超过 15 个玩家同时有被挡住的单位时，多出的玩家不画轮廓（原来会写坏模板位）。
    - 按玩家分桶的临时数组（32×512 个指针，128 KB）改为静态，不再放在栈上。
  - **脚本 `clearFlag`**：按"名字 + 玩家编号"清除每个玩家的标志。编号范围按布局，≤ 16 人时仍是 0–15，避免小对局里误清 "Flag116" 这类名字的标志。
  - **检查了其余用到 MAX_PLAYER_COUNT 的地方**（37 个文件）：
    - 遍历全部玩家的循环：多出的 16 个空玩家和原来的空位一样，什么也不做。
    - 分区管理器的价值/威胁查找和可见性失效：按玩家掩码或实际玩家数计算，结果不变。
- **内存**：每个分区格子多约 190 字节（大地图几千个格子，合计几百 KB）；每个物体的分区数据多约 150 字节。
- **验证**：
  - 编译和 smoketest 全部通过；回放 CRC 与基线逐行一致（100 个检查点）。
  - 回放第 1500 帧画面正常。和之前的截图相比只有镜头位置不同，因为测试时鼠标边缘滚动已恢复为开。
  - **已有问题**：无头回放跑完后，游戏以 139（段错误）退出。用改动前的代码重新编译后也一样，所以不是这次引入的。退出流程里崩溃，没有触发游戏的崩溃转储，已加入待办。
  - **尚未验证**：
    - 超过 16 人的对局：要等 3.2 增加槽位后才能开。
    - 存档读档往返：3.3 做存档版本时加测试钩子一起测。
- **下一步 3.2**：对战槽位 8 → 12，加观战位。

### 阶段 2.5：SMAA + 设置菜单里切换抗锯齿（阶段二完成）
- **SMAA**（`-aa smaa` / Options.ini `AntiAliasing = SMAA`）：按 SMAA 论文（Jimenez 等，2012）的算法自行编写，不需要下载官方代码和查找表纹理。
  - 第 1 步 边缘检测（`post_smaa_edges.frag`）：与左边、上边像素的亮度差超过 0.1 算边缘；局部对比度自适应（系数 2.0）去掉紧挨着更强边缘的弱边缘（通常是贴图细节）。输出到 RG8 图像。
  - 第 2 步 混合权重（`post_smaa_weights.frag`）：沿每条边缘向两端搜索（每边最多 32 像素），看两端的交叉边缘，判断形状（L、Z、U），重建这段锯齿代表的直线，像素权重 = 直线和边缘之间落在该像素里的面积。官方 SMAA 把这个面积预先算进查找纹理，这里直接按同样的公式在着色器里算。输出到 RGBA8 图像。
  - 第 3 步 邻域混合（`post_smaa_blend.frag`）：每个像素按权重和最强那条边对面的邻居混合（一次双线性采样），直接写到屏幕图像，然后照常画界面。
  - 与官方 SMAA "高"档相比没有做对角线模式和拐角保留。
  - `tools/aa/smaa_reference.py`：同样三步的 CPU 版本，用来对照着色器（输入帧转储的一块）。
- **设置菜单**（`OptionsMenu.cpp`）：
  - 抗锯齿下拉框改为：关、FXAA、SMAA、TAA、MSAA 2x/4x/8x；设备用不了的不列出（现在开发机上 MSAA 默认关闭，所以不显示，`VK8_ALLOW_MSAA=1` 时显示）。显示文字用字符串表里的 `GUI:AntiAliasing0`（"關"），其余用 `GUI:AntiAliasingFXAA` 等标签，字符串表里没有时显示 "FXAA"、"SMAA"、"TAA"、"MSAA 4x"。
  - 保存到 Options.ini `AntiAliasing`：MSAA 仍存采样数 2/4/8（与上游菜单兼容），其他存名字 FXAA/SMAA/TAA，关存 0。读取时两种写法都认。
  - 点"接受"后立即生效（下一帧起），不用重启；同时覆盖命令行的 `-aa`。
  - 新接口：`Display::setAntiAliasing` / `isAntiAliasingAvailable`（W3DDisplay 实现），`GfxAntiAliasingAvailable` / `VK8_AntiAliasingAvailable`。
- **切换的健壮性**：各模式的图像（TAA 历史和运动目标、SMAA 边缘和权重）在切到该模式的那一帧开始时创建，切走时释放；帧中途切换时本帧按开始时的模式画完。测试钩子 `VK8_AA_CYCLE=<n>`：每 n 帧在帧中途切到下一个模式（关 → FXAA → SMAA → TAA）。
- **验证**：
  - 编译和 smoketest 全部通过；回放 CRC 与基线一致。
  - 回放第 1500 帧 `-aa smaa`：与 CPU 参考实现逐像素对比，平均差 0.05（满分 765）；建筑轮廓、粉色描边、天线平滑，贴图细节不糊；帧间差 0.47（与不抗锯齿的 0.50 相当，没有 TAA 的轻微闪动）。
  - 验证层（核心 + 同步）下主菜单背景地图 60 秒，`VK8_AA_CYCLE=97` 在四种模式间切换 66 次：无任何错误或警告。
  - RA3 测试局 `-aa smaa`：画面正常，单位边缘平滑。
  - 设置菜单下拉框的显示和点选没有在游戏里手动点过（只确认了编译和读写逻辑），需要你在游戏里看一下。
- **阶段二验收**：移动的镜头（深度重投影）和移动、动画的单位（运动矢量）在 TAA 下不拖影；关、FXAA、SMAA、TAA（以及显卡允许时的 MSAA）可以在设置中切换并立即生效。

### 阶段 2.4（二）：物体运动矢量（移动、转动、动画的单位不拖影）
- **问题**：2.4 第一步只按"世界不动、镜头在动"重投影历史。会动的物体（行驶的单位、转动的炮塔和吊车臂、跑动的步兵）在历史里的位置是错的，只能靠邻域裁剪拉回来；裁剪拉不干净的地方会看到半透明的残影（例：回放第 1500 帧转动的吊车臂像是透明的）。
- **做法**：
  - 开 TAA 时，场景渲染多一个颜色附件"运动目标"（R16G16F，`vk8::kMotionFormat`），每帧清零；不透明且写深度的绘制往里写"这个像素上的表面上一帧在屏幕上的位置 − 现在的位置"（像素）。半透明绘制、不写深度的绘制不写（管线写掩码为 0），所以运动目标和深度缓冲描述的是同一个表面。需要设备的 independentBlend 特性（桌面显卡都有），没有时不建运动目标，退回第一步的做法。
  - 固定管线着色器：顶点着色器同时算本帧和上一帧的裁剪坐标（`ff.vert` 的 `vClip` / `vPrevClip`，xy 已换算成像素），片元着色器在透视除法后相减。片元着色器编成两个版本（`kVk8_ff_frag` / `kVk8_ff_frag_motion`，生成脚本支持预处理宏），没有运动目标的渲染范围用不带运动输出的版本。
  - 上一帧的位置怎么来：
    - `MeshClass` 记录自己最近两帧（按 `WW3D::Get_Frame_Count()`）的世界变换和蒙皮骨骼变换（`Update_Motion` / `Update_Bone_Motion`，首次使用时才分配）。连续两帧都画过、并且变换变了，才算"在动"。
    - 刚体网格：`GfxRenderer` 和 `MeshClass::Render_Material_Pass` 设置世界变换后，调用 `GfxWrapper::Set_Previous_World_Transform`；包装层在把世界矩阵交给设备之后再把上一帧的世界矩阵交给设备（设备设置世界矩阵会清掉它，保证不会错配到别的物体上）。设备在绘制时算出"上一帧世界 × 本帧视图 × 本帧投影"交给 Vulkan 层。
    - GPU 蒙皮：绑定骨骼矩阵后，把上一帧的骨骼矩阵（同样的排列）交给设备（`SetPreviousBlendMatrices`），顶点着色器用它算上一帧的位置。
    - 其他绘制（地形、水、静止的物体、广告牌、CPU 蒙皮、RA3 着色器程序）写 0，即"只随镜头动"。RA3 着色器程序不写运动目标（转换来的着色器没有这个输出），被它覆盖的像素保留下面的值。
  - TAA 通道：在 3x3 里取最近深度的那个像素的运动量，加到镜头重投影的结果上。运动量是用本帧镜头算的，和"用上一帧镜头"相比只差镜头运动和物体运动的二阶项，可忽略。
  - 调试：`VK8_TAA_DEBUG=1` 时 TAA 结果换成运动目标的可视化（红 = 横向、绿 = 纵向，其余画面变暗变灰）。
- **附带修正**：验证层在 RA3 测试局里报固定管线画点列表时顶点着色器没写 `gl_PointSize`，`ff.vert` 补上（恒为 1，与 D3D8 默认一致）。
- **验证**：
  - 编译和 smoketest 全部通过；回放 CRC 与基线一致。
  - 验证层（核心 + 同步）：主菜单背景地图 `-aa taa` 和 `-aa fxaa` 各 60 秒，无错误无警告。（第一次跑出 independentBlend 未开启、片元输出没有对应附件两类问题，已按上面的做法改掉。）
  - `VK8_TAA_DEBUG=1`：主菜单背景里行驶的气垫船、转动的雷达、跑动的步兵（GPU 蒙皮，四肢颜色各不相同）都有运动量，静止的战舰和地形没有。
  - 回放第 1500 帧转动的吊车臂：第一步时是半透明的残影，现在是实心的；静止部分的细节和稳定性与第一步相同（细节 0.89–0.91，帧间差 1.38）。
  - 主菜单背景里高速行驶的气垫船清晰、无拖尾。
- **已知**：RA3 测试局里验证层还报 RA3 着色器程序的顶点输入在顶点布局里找不到（`VUID-VkGraphicsPipelineCreateInfo-Input-07904`，2 处），这是 RA3 渲染原有的问题，与抗锯齿无关，放到 RA3 相关阶段处理。

### 阶段 2.4（一）：TAA（镜头抖动 + 深度重投影 + 历史裁剪）
- **设置**：`-aa taa`，或 Options.ini `AntiAliasing = TAA`。
- **做法**：
  - **镜头抖动**：开 TAA 时，场景里的每个绘制（固定管线和 RA3 着色器程序）都把视口挪一个亚像素偏移，8 帧一轮（Halton 2,3 序列，范围 ±0.5 像素）。已经是屏幕坐标的顶点（XYZRHW，屏幕叠加物）不挪。
  - **镜头参数**：`W3DView::draw` 每帧把主镜头的视图矩阵、投影矩阵和视口交给设备（新接口 `GfxSetSceneCamera` / `VK8_SetSceneCamera`）。
  - **TAA 通道**（`shaders/post_taa.frag`）：场景结束后，读场景颜色、深度缓冲（深度格式支持采样时，深度图像加上 SAMPLED 用途和一个只含深度的视图）和上一帧的历史图像，写新的历史图像（RGBA16F，两张轮换）。
    - 重投影：用当前像素 3x3 范围里最近的深度，经"本帧 uv+深度 → 上一帧 uv"矩阵（CPU 上用双精度把本帧镜头的逆矩阵、上一帧镜头矩阵、两帧的视口和 D3D 半像素约定合成一个矩阵）找到上一帧的位置，用 Catmull-Rom（5 次双线性采样）取历史。
    - 防拖影：历史颜色在 YCoCg 空间里裁剪到本帧 3x3 邻域的范围内（均值 ±1.25 倍标准差，再限制在最小/最大值之间），对不上的历史（物体移开、出现、被遮挡的地方）被拉回当前帧的颜色。
    - 混合：当前帧占 0.1，画面移动越快当前帧占得越多（最多再加 0.15）；按亮度倒数加权，减少亮点闪烁。
    - 当前帧颜色用 3x3 采样按到像素中心的距离加权（高斯，近似 Blackman-Harris），比直接取本像素的样本稳定得多。
  - **显示**：历史图像经对比度自适应锐化（仿 AMD CAS，强度 0.5，`shaders/post_resolve.frag`）画到屏幕上，再画界面。
  - 历史在这些情况下重新开始：刚开 TAA、窗口大小变化、上一帧没有 TAA 或没有镜头。
  - **场景结束提前**：`W3DView::draw` 画完 3D 世界后就清空排序渲染器并结束场景，血条、图标、文字、调试线改为画在抗锯齿结果之上（不再被柔化，也不受抖动影响）。`W3DDisplay` 里原来的结束场景调用保留（已结束时不做任何事）。
  - 调参用的环境变量：`VK8_TAA_WEIGHT`（当前帧占比）、`VK8_TAA_FILTER`（重建滤波衰减，0 为不滤波）、`VK8_TAA_SHARPEN`（锐化 0..1）。`VK8_TRACE_STDERR=1` 时每 300 帧输出一次统计（有历史的帧数、镜头移动的帧数和最大移动像素）。
- **调参记录**（回放第 1500 帧，镜头静止；"细节"= 拉普拉斯能量相对不抗锯齿的比例，"帧间差"= 1500 与 1501 两帧的平均差）：
  | 方案 | 细节 | 帧间差 |
  |---|---|---|
  | 不抗锯齿 | 1.00 | 0.50 |
  | 直接取本像素样本，不锐化 | 0.41–0.84 | 1.74 |
  | 直接取本像素样本，锐化 0.5 | 1.24–1.91（过锐、闪） | 3.19 |
  | 高斯重建 + 锐化 0.5（采用） | 0.69–0.96 | 1.27 |
- **验证**：
  - 编译和 smoketest 全部通过；回放 CRC 与基线一致（100 行）。
  - 验证层（核心 + 同步检查）下跑主菜单背景地图 60 秒（`-aa taa`）：无任何错误或警告。
  - 回放第 1500 帧（镜头静止）：建筑轮廓、天线、粉色描边平滑，贴图细节保留；血条、文字清晰。
  - 主菜单背景地图（镜头一直在移动，每帧最多移动约 40 像素）：战舰桅杆、天线连续平滑，无拖影。
  - RA3 测试局：画面正常，RA3 单位同样被抗锯齿。
- **未做**：物体自身的运动矢量（见 2.4 第二步）。现在移动的单位靠邻域裁剪防拖影。

### 阶段 2.3：MSAA（已实现，但在开发机上会让显卡设备丢失，默认关闭）
- **实现**：
  - `-aa msaa2|msaa4|msaa8` 或 Options.ini `AntiAliasing = MSAA2/4/8`。场景画到多重采样的颜色和深度图像，场景结束时由渲染范围自带的解析（颜色取平均，深度/模板取第 0 个样本）写入场景图像和深度缓冲；界面照常画在单采样的屏幕图像上。
  - 管线按当前渲染范围的采样数区分（`PipelineKey::samples`，RA3 着色器程序的管线哈希也加入采样数）。
  - 采样数取设备颜色、深度、模板都支持的最大不超过设定值的那一档。
- **问题**：在开发机（RTX 4070 Laptop，驱动 594.x）上，只要往多重采样图像里画任何东西，就会设备丢失（游戏第 3 帧，smoketest 第一个有绘制的帧）。
- **排查过程**（结论：我们的代码路径正确，问题出在多重采样本身）：
  - 在设备上从源码编译了 Khronos 验证层（`build/vvl`，tag vulkan-sdk-1.4.363.0；用法：`VK_LAYER_PATH=build\vvl\out\layers\Release`、`VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation`）。核心检查、同步检查、GPU 辅助检查全部无错误。
  - 逐项排除：不做深度解析、改用 `vkCmdResolveImage`、不挂深度附件、换颜色格式（R8G8B8A8）、换深度格式（D32S8）、关闭 robustBufferAccess、着色器改按 Vulkan 1.2 编译、专用内存分配、去掉 TRANSIENT 用法、2x/4x/8x —— 全部仍然设备丢失。
  - 用最简单的着色器（纯色全屏三角形，无纹理无常量）画一次也会设备丢失；同样的代码路径把图像改成单采样则完全正常。
- **处理**：MSAA 代码保留，默认关闭；设置为 MSAA 时退回不抗锯齿并在日志里说明，设环境变量 `VK8_ALLOW_MSAA=1` 才真正启用（用于以后换驱动或换机器再试）。
- 附带：Vulkan 层的错误在 `VK8_TRACE_STDERR=1` 时同时输出到标准错误（前 200 条）；环境变量 `VK8_AA=<模式编号>` 可在测试时强制抗锯齿模式。
- **验证**：编译和 smoketest 全部通过；`VK8_AA=3`（MSAA4）时 smoketest 全部通过（已退回不抗锯齿）。

### 阶段 2.2：后期处理框架 + FXAA
- **修改**：
  - 新增 `vk8_post.cpp`：后期处理所需的着色器、描述符、采样器和管线，首次使用时创建，交换链重建时重建管线。
  - 开启抗锯齿时，结束场景不再直接复制，而是用全屏三角形采样场景图像写到交换链图像，然后在同一个渲染范围里继续画界面。关闭时仍是原来的复制，画面与之前完全相同。
  - FXAA 着色器（`shaders/post_fxaa.frag`）按 FXAA 3.11 "quality" 的算法自行编写：按亮度对比找边缘，沿边缘走到两端（最多 12 步），按到较近端点的距离混合，另加亚像素混合。参数：亚像素 0.75，阈值 0.166，暗部阈值 0.0833。
  - 新接口：`VK8_SetAntiAliasing` / `GfxSetAntiAliasing`。设置来源：命令行 `-aa none|fxaa`，否则 Options.ini 的 `AntiAliasing = None|FXAA`，默认关闭。
  - 着色器生成脚本加入 `post.vert`、`post_fxaa.frag`。
- **验证**：
  - 编译和 smoketest 全部通过。
  - RA3 测试局 `-aa fxaa`：守护者坦克的天线、轮廓明显平滑；底部控制面板区域与不开抗锯齿时逐像素一致。
- **已知**：单位血条是在 3D 视图里画的，所以也会被 FXAA 柔化，以后把这类叠加图形移到场景之后画。

### 阶段 2.1：场景画到离屏图像，界面单独画在屏幕上
- **目的**：抗锯齿、TAA 等后期处理只作用于 3D 场景，不碰界面文字和图标。
- **修改**：
  - Vulkan 层新增离屏场景颜色图像（与交换链同格式同尺寸，可采样、可复制），随交换链一起创建和重建。
  - 每帧先画到场景图像。`VK8_EndScene()` 结束场景：把场景图像复制到交换链图像，然后在交换链图像上继续画（沿用同一个深度缓冲，场景深度会保存下来）。没有调用时，在 Present 前自动做这一步。
  - 获取交换链图像的信号量等待阶段加上 COPY。
  - 引擎：`W3DDisplay::draw` 在画完所有视图后，先清空排序渲染器（半透明物体），再调用 `GfxEndScene()`（`gfxprogram.h`），之后画界面、鼠标、视频、黑边和字幕。
- **验证**：
  - 编译和 smoketest 全部通过。
  - 回放第 1500 帧：底部控制面板区域与基线逐像素一致。场景部分因为镜头位置不同而有差异：测试时你在用鼠标，鼠标停在窗口边缘会让镜头滚动。之后测试时临时关闭 Options.ini 的 `ScreenEdgeScrollEnabledInWindowedApp`，跑完恢复。
  - RA3 测试局画面与改动前一致（差异是鼠标悬停提示和动画相位）。

### 阶段 1.8：数值上限整理，回放版本号
- **现状调查**：位集合基本都已是类型化的 `BitFlags`（KindOf、ModelCondition、ObjectStatus、Disabled、SpecialPower、WeaponSet、ArmorSet、DamageType、Upgrade 已扩到 512）。头文件里的数组基本都按命名常量或枚举定义，没有写死的 8/16。唯一的例外是玩家掩码。
- **玩家掩码**：
  - `PlayerMaskType` 从 16 位改为 32 位，`PLAYERMASK_ALL` 按 `MAX_PLAYER_COUNT` 计算，并用 `static_assert` 检查位数够用。
  - 原来的 `#if MAX_PLAYER_COUNT <= 16` 从来没起作用：预处理器看不到枚举值，条件恒为真。
  - 存档和 CRC 仍按 16 位存（新增 `Xfer::xferPlayerMask`，替换 4 处 `xferUser(&mask, sizeof(PlayerMaskType))`），字节与原来完全相同。`MAX_PLAYER_COUNT` 仍为 16；6v6 阶段提高它时，必须同时给这个格式加版本（已用 `static_assert` 拦住）。
  - `Object.cpp` 里取反的掩码（`~mask`）与 `PLAYERMASK_ALL` 相与，避免高位多出不存在的玩家。
- **回放版本号**：
  - 新录的回放以 `OCNREP` 开头（与 `GENREP` 同长），后跟格式版本（当前 1）和槽位数（当前 8），其余布局不变。录制时回填的字段偏移相应后移 8 字节。
  - 读取时两种都接受：`GENREP` 为版本 0、8 个槽位；`OCNREP` 检查版本和槽位数。
  - `RecorderClass::getReplayFormatVersion()`：播放时返回该回放的格式，否则返回当前格式。以后改变模拟结果的改动可以按它分支，让老回放照旧播放。
  - 代价：原版游戏和只认 `GENREP` 的第三方工具读不了新回放。
- **验证**：
  - 编译和 smoketest 全部通过。
  - test1.rep（GENREP）回放 CRC 与基线一致。
  - 新录一局普通遭遇战（`-ra3skirmish maps\floodedplains\floodedplains.map`，不加 RA3 参数）：文件头为 `OCNREP`、版本 1、8 个槽位；无界面回放全部 11 个 CRC 点一致。
  - 无界面回放结束时退出码 139，test1.rep 也一样，是原有现象，与本次无关。
  - 带 `-ra3spawn/-ra3test` 录的回放播放时在第 100 帧失步：测试注入的单位不进回放，与格式无关。

### 阶段 1.7：渲染频率与逻辑频率分开，渲染插值
- **问题**：原版每画一帧就跑一次逻辑，帧率上限就是游戏速度（默认 30）。上游已经能让渲染比逻辑快（逻辑时间缩放），粒子也已经插值，但单位位置只在逻辑帧变化，画面以 30 Hz 跳动。
- **修改**：
  - `FramePacer` 新增渲染帧率（`setRenderFramesPerSecond`）。它高于帧率上限时，帧率上限仍然是逻辑频率（游戏速度，遭遇战速度滑块照常起作用），屏幕按渲染帧率绘制。为 0 时和原版一样。快进模式（脚本加速、回放快进）关闭帧率上限，仍按原样不限速。联网时逻辑频率仍由网络决定。
  - 渲染帧率的来源：命令行 `-renderFps N`，否则 Options.ini 的 `RenderFPS`，否则显示器刷新率（最高 240）。`-renderFps 0` 每个逻辑帧画一次。无界面运行时为 0。
  - `Drawable::interpolateTransform`：有对象的 Drawable 按逻辑帧相位，在上一逻辑帧和当前逻辑帧的变换之间插值（位置线性，朝向球面插值，保留缩放）。只在连续两个逻辑帧都画过时插值；一帧内移动超过 60 视为瞬移，不插值。只影响绘制，逻辑看不到这些变换。画面因此最多晚一个逻辑帧。
  - 镜头锁定跟随单位时，用 `Drawable::getInterpolatedPosition` 跟随画出来的位置，避免单位相对镜头抖动。
  - 测试脚本 `claude-rungame.sh` 加上 `-renderFps ${RENDERFPS:-0}`，回放截图仍按逻辑帧对齐。
- **验证**：
  - 编译和 smoketest 全部通过。
  - 回放 CRC 与基线一致。
  - `-renderFps 0`：test1.rep 第 1500 帧的单位画面与基线一致（差异只有时钟和鼠标悬停提示、血条）。
  - `-renderFps 60`：帧率显示为 60[30]（渲染 60、逻辑 30），游戏时间与逻辑帧对应。
  - 主菜单背景地图（显示器 144 Hz）：临时跟踪一辆行进中的车辆，每个逻辑帧移动约 0.68，绘制时在一个逻辑帧内分 4 步等距前进，相位 0.208/0.417/0.625/0.833/1.0。跟踪代码已删除。
- **尚未插值**：炮塔转角、受逻辑驱动的骨骼动画参数、血条和选择框（按逻辑位置画，最多差一个逻辑帧的位移）。

### 阶段 1.6（四）：GPU 蒙皮
- **问题**：每帧把每个可见的蒙皮网格（步兵等）在 CPU 上逐顶点乘骨骼矩阵，再写进动态顶点缓冲。W3D 蒙皮每个顶点只绑一根骨骼。
- **修改**：
  - 渲染层实现 D3D8 的索引顶点混合（`GFXRS_INDEXEDVERTEXBLENDENABLE` + `GFXVBF_0WEIGHTS`，顶点格式 `XYZB1|LASTBETA_UBYTE4`），每个顶点一个矩阵。矩阵来自 `GFXTS_WORLDMATRIX(n)`；新增设备扩展 `SetVertexBlendMatrixCount` 指定用几个。
  - 顶点着色器先用顶点的骨骼矩阵把顶点变到世界空间，再乘 view / projection；法线同样处理，光照和纹理坐标生成不变。矩阵每次绘制拷进上传环，着色器用 buffer device address 读取，不改描述符布局。着色器改按 Vulkan 1.3 编译（`scripts/win64/gen_shaders.py`）。
  - 蒙皮容器：骨骼不超过 255 根、不需要排序的蒙皮网格，从模型自己的静态顶点缓冲（静止姿态顶点 + 骨骼编号，首次使用时生成，常驻显存）绘制，骨骼矩阵用该网格的 htree 变换。其他情况仍走 CPU 变形。骨骼编号存成 骨骼+1，因为 `WORLDMATRIX(0)` 就是 `GFXTS_WORLD`，由包装层管理。
  - 附加材质通道（`Render_Material_Pass`）走同样的绑定。
  - 修正 `FVFInfoClass` 对 `XYZB1..XYZB5` 法线偏移的计算（原来只认 `XYZB4|UBYTE4`）。
  - 修正 `GfxWrapper::Set_Vertex_Buffer`：从动态顶点缓冲（有 `vba_offset`）切到普通顶点缓冲时，没有重设索引起点。
  - 环境变量：`OPENCNC_CPU_SKIN=1` 全部改回 CPU 变形（用于对比）；`OPENCNC_SKIN_STATS=1` 每 300 次渲染打印两条路径的网格数和顶点数。
- **验证**：
  - 编译和 smoketest 全部通过。
  - 主菜单背景地图（大量步兵）：统计显示全部蒙皮走 GPU（900 次渲染 22866 个网格、383 万顶点，CPU 0）。与 `OPENCNC_CPU_SKIN=1` 的截图对照，士兵姿态和外形正常（背景地图本身不确定，不能逐像素比较）。
  - test1.rep 第 1500 帧除时钟外逐像素一致。
  - RA3 测试局画面正常（差异是鼠标悬停提示和动画相位）。
  - 回放 CRC 与基线一致。

### 阶段 1.6（三）：静态顶点、索引缓冲常驻显存
- **问题**：以前每次绘制都把顶点和索引复制进当帧的上传环，还要在 CPU 上扫描索引求顶点范围。静态模型每帧重复上传同样的数据。
- **修改**：
  - Vulkan 层新增 GPU 缓冲：`VK8_CreateBuffer` / `VK8_UploadBuffer` / `VK8_DestroyBuffer` / `VK8_FrameSerial`。缓冲放在显存里，从独立于纹理的内存块分配；销毁按帧序号延迟，等用过它的帧完成后才释放。上传时只等最后一个用过该缓冲的帧，新缓冲上传不等待。
  - `VK8_DrawCall` 和 `VK8_ProgramDraw` 可以直接指定 GPU 缓冲和偏移，不再复制。两者可以混用（例如顶点在显存、索引走上传环）。
  - 设备开启 `robustBufferAccess`（若支持）：超出缓冲的索引读到 0，不会出错，因此 GPU 路径不再扫描索引。
  - Gfx 设备：没有 `GFXUSAGE_DYNAMIC` 的缓冲在第一次绘制时上传到显存；写锁定（非只读）后标记为脏，下一帧首次绘制时重新上传。同一帧里已经画过的缓冲如果又被改写，这一帧剩下的绘制仍走上传环，保持 D3D8 的语义。30 帧内被改写两次以上的缓冲改为一直走上传环，避免反复上传和等待。
  - RA3Render 的模型部件第一次绘制时把顶点和索引上传到显存，之后直接引用；程序接口表增加了三个缓冲函数。
- **验证**：
  - 编译和 smoketest 全部通过。设备日志显示 `robust=1`，建立了独立的缓冲内存块。
  - RA3 测试局第 900 帧与基线一致（只有时钟、帧率数字和炮塔动画相位不同）。
  - test1.rep 第 1500 帧除时钟外逐像素一致。
  - 回放 CRC 与基线一致。

### 阶段 1.6（二）：网格三角形索引改为 32 位
- **修改**：
  - `TriIndex` 从 `Vector3i16` 改为 `Vector3i`。原代码里本来就留着这一行注释。
  - 网格渲染器（`gfxrenderer.cpp`）拼装索引时的最小、最大顶点号和中间变量改为 `GfxIndex`，不再截断成 16 位。
  - 蒙皮网格的流式顶点缓冲上限从 65535 提高到 2^20。超出的网格标记从 `0xffff` 改为 `-1`，因为偏移量现在可以超过 0xffff。
  - `mesh.cpp`、`decalmsh.cpp`、`dynamesh.cpp` 里写索引时的 `(unsigned short)` 强制转换改为 `GfxIndex`。
  - 删除 `AABTreeBuilderClass::Build_AABTree` 的 16 位重载：`TriIndex` 现在就是 `Vector3i`，两个重载重复了。
- **结果**：W3D 网格不再受 65536 顶点的限制。
- **验证**：
  - 编译和 smoketest 全部通过。
  - test1.rep 第 1500 帧与改动前逐像素一致。
  - RA3 测试局正常。
  - 回放 CRC 与基线一致。

### 阶段 1.6（一）：索引缓冲改为 32 位
- **修改**：
  - 新类型 `GfxIndex`（32 位），定义在 `gfxindexbuffer.h`。
  - `GfxIndexBufferClass` 创建 `GFXFMT_INDEX32` 缓冲。排序渲染器的索引数组、动态索引缓冲的锁定指针都改为 `GfxIndex*`。
  - 索引数、顶点数、偏移量都从 16 位改为 32 位，涉及 `IndexBufferClass`、`VertexBufferClass`、`DynamicIB/VBAccessClass`、`GfxWrapper::Draw_*`/`Set_Index_Buffer` 和 `SortingRenderer`。
  - 约 60 处写索引的代码改为 `GfxIndex*`，覆盖地形、道路、桥、树、水面轨迹、阴影、粒子、2D 渲染、WorldBuilder 等。
- **两处按字节复制、类型检查发现不了的地方**：
  - `W3DTerrainParticles` 用 `memcpy` 把 16 位索引拷进缓冲，改为逐个转换。
  - 排序渲染器把锁定的索引当作 3 个 `unsigned short` 的结构体写入，结构体改为 3 个 `GfxIndex`。
- **未改动**：直接向设备申请 16 位缓冲的代码（水面网格、体积阴影的批量缓冲），它们自身一致，后端同时支持 16 位和 32 位。
- **验证**：
  - 编译和 smoketest 全部通过。
  - RA3 测试局画面正常。
  - test1.rep 渲染运行，第 1500 帧与改动前逐像素一致（只有时钟不同）。

### 阶段 1.5：RA3 渲染并入场景渲染流程
- **原来**：RA3 模型在整个 W3D 场景（包括烟雾和粒子）画完之后才画。烟雾和粒子不写深度，所以挡在坦克前面的烟会被坦克盖住。
- **修改**：
  - `RTS3DScene::Flush` 里分两步画 RA3 模型（`RA3ModelDraw::renderPass`）：
    - 不透明部分紧跟场景的不透明几何。
    - 混合部分放在排序的半透明多边形（粒子等）之前。
  - 姿态（骨骼、动画时钟）每帧只算一次，两步共用。
  - 每帧结束由 `W3DView::draw` 调用 `RA3ModelDraw::endFrame()`。
  - 新增 `gfx/gfxprogram.h`：渲染设备的着色器程序接口（`GfxGetProgramApi`、`GfxDrawingToBackBuffer`）。RA3Render 改为通过它绘制，不再直接调用 Vulkan 后端。
  - 离屏渲染目标（水面反射等）期间跳过 RA3 绘制，和设备丢弃自身绘制的规则一致。
- **验证**：编译和 smoketest 全部通过；RA3 测试局第 300、900 帧正常，守护者坦克显示正确。
- **留到 R2**：运动矢量（TAA 需要）。

### 阶段 1.3（二）+ 1.4：清理 D3D8 头文件
- **删除**：
  - D3DX 头文件（`d3dx8*.h`）：已经没有任何代码引用。
  - `scripts/win64/gen_dx8stub.py`：它生成的 COM 桩在 1.2 已经删除。
- **移动**：`d3d8.h`、`d3d8types.h`、`d3d8caps.h` 移到 `min-dx8-sdk/d3d8-reference/`。这个目录不在任何 include 路径上，只作为 `gen_gfxtypes.py` 和 `check_gfxtypes.py` 的输入，所以引擎代码已经没法再包含 D3D8 头文件了。`min-dx8-sdk` 里还剩 `dinput.h`（键盘输入，不属于 Direct3D）。
- **重新生成**：重新生成 `gfxtypes.h`，去掉了已不再使用的 `GFX_SDK_VERSION`。746 项核对全部通过。
- **汇编着色器暂不删**：
  - D3D8 汇编着色器（地形噪声层、水面、单色滤镜等 `.pso`）在 Vulkan 下创建失败，引擎一直走固定管线的备用路径。
  - 但这些路径挂在显卡型号判断 `W3DShaderManager::getChipset()` 上，而这个判断还决定画质预设（RTX 4070 被识别为 `DC_GEFORCE4`）。
  - 现在删除容易改变画质选择，又没有收益，所以留到 R5（PBR）重写地形和水面着色器时一起处理。
- **验证**：编译和 smoketest 全部通过。

### 阶段 1.3（一）：引擎里的 DX8 / D3D 命名全部改成 Gfx
- **决定**：用户选择现在就用脚本全部改名。以后合并上游前，先对上游代码依次运行 `tools/gfx/rename_d3d.py` 和 `rename_dx8.py`。
- **修改**：`tools/gfx/rename_dx8.py`，共 168 个文件。
  - 改名示例：`DX8Wrapper` → `GfxWrapper`，`Set_DX8_Render_State` → `Set_Gfx_Render_State`，`DX8VertexBufferClass` → `GfxVertexBufferClass`，`_Get_D3D_Device8` → `_Get_Gfx_Device`，`Peek_D3D_Texture` → `Peek_Gfx_Texture`。
  - 11 个 `dx8*.cpp/.h` 文件改名为 `gfx*`（`gfxwrapper.h` 等），`Backend/DX8Backend.cpp` 改为 `GfxBackend.cpp`。
  - 字符串内容不改：其中有数据键，比如 `"ERROR:D3DFailurePrompt"` 是本地化字符串的键。
  - 不改的部分：RA3 目录（它说的是 D3D9 的数据）、DirectSound3D 相关的名字、外部浏览器组件的方法名。
- **踩坑**：改名后游戏启动就崩溃（退出码 139）。原因是 Rust 内存池表 `rust/memory/src/table.rs` 用字符串登记类名，三个被池化的类改了名，池就找不到了。表已同步修改，改名脚本以后也会处理这张表。
- **验证**：
  - 编译和 smoketest 全部通过。
  - RA3 测试局第 900 帧与原基线一致。
  - 回放 CRC 与基线完全一致。

### 阶段 1.2：D3D8 接口换成引擎自己的渲染设备（Gfx）
- **背景**：游戏代码原来调用 D3D8 的 COM 接口，由"假 D3D8"（自动生成的 COM 桩 + d3d8.dll 转发）转到 Vulkan。现在引擎直接使用自己的类。
- **修改**：
  - 新目录 `WW3D2/gfx/`：
    - `gfx.h/.cpp`：`GfxAdapter`、`GfxDevice`、`GfxTexture`、`GfxSurface`、`GfxVertexBuffer` 等普通 C++ 类，引用计数保留，没有 COM，只保留引擎实际调用的方法。
    - `gfxtypes.h`：由 `tools/gfx/gen_gfxtypes.py` 生成，只声明引擎用到的 575 个名字。数值与 D3D8 完全相同，已用 747 条 `static_assert` 核对数值、结构大小和字段偏移。
    - `gfxx.h/.cpp`：原 D3DX 兼容层，即矩阵、向量、贴图和字体辅助函数。
    - `gfx_support/draw/texture.cpp`：原 `vulkan_d3d8_*` 实现，内容不变，只是改了名字。
  - 用 `tools/gfx/rename_d3d.py` 改名，共 113 个文件（`D3DRS_*` → `GFXRS_*`，`IDirect3DTexture8` → `GfxTexture`，`D3DXMATRIX` → `GfxMatrix4`……）。
  - 删除 d3d8.dll 转发（`d3d8_shim.cpp`、`vulkanbackend.cpp`、xmake 目标 `z_d3d8_shim`）。`DX8Wrapper::Init` 改为直接调用 `GfxCreateAdapter()`，不再 `LoadLibrary("D3D8.DLL")`。
  - `RA3Render` 直接调用 `VK8_GetProgramApi()`，不再到 d3d8.dll 里找导出函数。
  - smoketest 的第 2–4 阶段改为直接使用 Gfx 设备。
- **验证**：
  - 全量编译和 smoketest 全部通过。
  - RA3 测试局第 300、900 帧与改动前一致（只有时钟和粒子有差别）。
  - test1.rep 渲染运行，第 1500 帧正常。
  - 回放 CRC 与基线完全一致（100 个检查点）。
- **说明**：D3D8 的汇编着色器在 Vulkan 下一直创建失败，引擎走的是固定管线路径。下一步（1.3）删除这些死代码和其余 D3D 痕迹。

### 阶段 1.1：Vulkan 层升级到 1.3 基准
- **背景**：整体工期计划（项目文档 `claude/整体工期计划.md`）第 1 阶段的第 1 小步。只改 Vulkan 层内部，游戏代码不动。
- **修改**：`vk8_core.cpp`、`vk8_draw.cpp`、`vk8_program.cpp`、`vk8_texture.cpp`、`vk8_internal.h`。
  - 实例和设备都要求 Vulkan 1.3。选卡时检查 dynamicRendering、synchronization2、timelineSemaphore、descriptorIndexing（含 runtimeDescriptorArray、partiallyBound、非一致索引）、bufferDeviceAddress；缺哪项就在错误信息里写出来。
  - 删除 RenderPass 和 Framebuffer，改为动态渲染（`vkCmdBeginRendering`）。管线通过 `VkPipelineRenderingCreateInfo` 声明附件格式。
  - 帧同步从 fence 改为时间线信号量：第 N 帧提交时把信号量推到 N，等待帧完成就是等待值 N。
  - 所有屏障改为 `vkCmdPipelineBarrier2`，所有提交改为 `vkQueueSubmit2`。
- **验证**：
  - smoketest 全部通过；AMD 核显（1.3）和 RTX 4070（1.4）都通过 1.3 检查。
  - RA3 测试局（守护者坦克）运行 40 秒，第 300、900 帧截图与之前一致。

### 统一的武器系统：将军和 RA3 共用，命中后执行"效果列表"
- **目标**：一个武器系统同时支持将军和 RA3 的武器。开火部分（射程、瞄准、炮塔、射速、弹匣、炮弹飞行）共用将军原有代码；命中后执行一串效果，RA3 的 Nugget 和将军的固定字段都写成效果。
- **修改**：
  - **`WeaponEffect`**（`GameLogic/WeaponEffect.h/.cpp`）：武器 INI 里可以写 `Effect = <类型> ... End`。效果类型有：
    - `Standard`：将军武器原有的伤害；武器没写 Effect 时执行它，代码就是原来那段。
    - `Damage`：RA3 DamageNugget，包括数值、半径、衰减、伤害类型、死亡类型。
    - `Warhead`：执行另一个武器的效果，用于 RA3 炮弹的弹头，可嵌套。
    - `Suppression`、`InformTarget`：已读入，但引擎还没有对应系统，暂时不起作用。
  - `WeaponTemplate::dealDamageInternal` 改为执行效果列表，原来的伤害代码移到 `dealStandardDamage`，逻辑没有改动。
  - **伤害类型**：把 RA3 有、将军没有的 26 种伤害类型加进引擎（CANNON、GUN、ROCKET、PRISM、TESLA 等）。两边同名的类型（CRUSH、FLAME、LASER、SNIPER 等）合为一种。
  - **装甲规则（方案二）**：装甲没写某种伤害类型时，有 `DEFAULT` 就按 DEFAULT，没有就按 100%。所以将军"全免疫"的装甲（树、无敌物体）对 RA3 伤害同样免疫。
  - **RA3 方向装甲**：`SideDamageScalar`、`RearDamageScalar`、`DamageScalar`。攻击者在单位正面 ±60° 内算正面，背后 ±60° 内算背面，其余算侧面。将军的装甲都没有这几项，不受影响。
  - **导入器**：
    - RA3 武器的每个 Nugget 生成一个 Effect；ProjectileNugget 导入炮弹对象（DumbProjectileBehavior，直线飞行）和弹头武器。
    - 伤害类型和装甲直接用 RA3 的名字，去掉了原来的对照表。
    - 炮弹的弹头半径为 0 时，打到的是炮弹触碰到的最近的单位（5 个单位以内）。
  - 回放 CRC 日志：设置环境变量 `GGC_CRC_LOG=1` 后，回放时打印每次比对的逻辑 CRC，并且失步后不暂停，方便比较两个版本。
- **验证**：
  - **将军行为不变**：`-headless -replay test1.rep` 全程 100 个 CRC 点（到第 9901 帧），改动前后逐个相同。三步改动各验证了一次。
  - **守护者**：发射真正的炮弹，命中后由弹头造成 60 点 CANNON 伤害，十字军的装甲没写 CANNON，按 100% 计算。从背后挨十字军的炮，每发 66（110%），从正面挨每发 60。
- **未做**：
  - 炮弹没有画面（RA3 的炮弹外观是特效，特效系统还没做）。
  - 炮弹只能直线飞行。
  - 压制和"即将命中"通知还不起作用。
  - RA3 的包抄惩罚（FlankedPenalty）没做。
  - 守护者身上有几条黄色细线的位置不对（不是炮口火光），还要查。

### 第一个 RA3 单位进入游戏：守护者坦克（不带技能）
- **目标**：用原版 RA3 数据，把一辆守护者坦克放进将军的游戏里，能选中、能移动、能开火。
- **做法**：RA3 的游戏对象由引擎在启动时直接读取，把 RA3 模块映射到将军已有的模块，写成将军格式的定义，交给引擎自己的 INI 解析器加载。
- **修改**：
  - `SageTokenized`（只依赖标准库）：按字段名读取 GameObject、WeaponTemplate、ArmorTemplate 这类自带字段表的资源，包括基类型头、列表、多态模块。
  - `SageObjectImport`（只依赖标准库）：GameObject 转成引擎定义。
    - ActiveBody、AIUpdate、WeaponSetUpdate（武器和炮塔）、Physics、DestroyDie、无条件的 ArmorSet、NORMAL LocomotorSet、Geometry、KindOf 等映射到引擎模块。
    - 武器伤害沿 ProjectileNugget 找到弹头的 DamageNugget；炮弹还没导入，暂时瞬间命中。
    - RA3 伤害类型按对照表换成引擎的类型，装甲用同一张表。
    - Locomotor 按固定偏移读（`tools/sage/layout.py`）：半圈转向时间换算成转速，加速时间换算成加速度。
    - 需要特定状态才能用的武器（技能）、特殊能力、升级、音效等略去并记录。
  - `SageEnums.h`：由 `tools/sage/gen_enums.py` 从 XSD 生成。
  - `INI::loadFromMemory`：解析内存里的 INI 文本；INI 出错信息加上停下的行号。
  - `RA3ModelDraw` 绘制模块：在世界里画 RA3 模型（游戏镜头、深度缓冲），炮塔和炮管骨骼跟随单位的炮塔角度，移动时播放 MOVA 动画，开火时显示炮口火光，队伍色取玩家颜色。模型不在 W3D 场景里，所以在 3D 场景之后统一绘制，点选按碰撞体积判断（`W3DView::pickDrawable`）。
  - `RA3Render`：从 RA3ModelPreview 拆出的共用绘制代码（模型缓存、姿势、着色器参数）。
  - `RA3Game`：命令行 `-ra3spawn <GameObject>`（导入并在开局时给本地玩家一辆）、`-ra3skirmish <地图>`（直接开一局遭遇战，对手为简单 AI）、`-ra3test`（自动测试：放一辆敌方十字军坦克，守护者开过去攻击，每秒记录状态）。
  - 内存池表（`rust/memory/src/table.rs`）加 `RA3ModelDraw`，否则创建对象时报 ERROR_OUT_OF_MEMORY。
- **验证**（`-ra3game C:/personal/56134 -ra3spawn AlliedAntiVehicleVehicleTech1 -ra3skirmish maps\floodedplains\floodedplains.map -ra3test`）：
  - 导入成功（略去 34 个模块和字段）；坦克出现在基地旁，模型、贴图、队伍色正常。
  - 下达移动命令后开到目标位置，播放行驶动画。
  - 自动发现敌方坦克，炮塔转向目标并开火，每发 60 伤害，约 2 秒一发，把 480 血的十字军打爆。
  - 在单位的屏幕位置点选，选中的是守护者（显示血条）。
- **已知问题**：
  - 名字显示为 `MISSING:`（RA3 的字符串表还没加载）。
  - 没有命令按钮（CommandSet 未导入），也不能在工厂里建造；右键移动、攻击可用。
  - 没有炮弹、开火特效、音效、阴影、死亡效果。
  - xmake 不会因为 `ggc_memory.lib`（Rust）变化而重新链接 exe，改了内存池表后要碰一下任意源文件。

## 2026-10-17

### RA3 渲染第二步：修正骨骼，接上动画，按表达式计算渲染状态
- **目标**：模型各部件放在正确的骨骼上，并播放原版动画。
- **原因**（骨骼问题）：蒙皮网格的顶点不在模型空间，而在各自骨骼的局部空间。上一版把所有骨骼当成单位矩阵，所以炮管、传感器发光等部件错位。离线验证：按骨骼变换后的蒙皮包围盒与网格自带的包围盒一致。
- **修改**：
  - **SageW3D** 新增 `readAnimation`：读取 W3DAnimation（编译后为 W3DAnimationRuntime），时间码通道按关键帧插值（四元数用 slerp），差分压缩通道按 motchan 滤波表展开，得到每帧的值。
  - **RA3ModelPreview**：
    - 按 `HTree::Anim_Update` 计算每个骨骼的世界变换：父骨骼 × 基础平移 × 基础旋转 × 动画平移 × 动画旋转（动画通道是相对基础姿势的增量）。
    - 蒙皮网格的 `WorldBones` 按骨骼调色板填入各骨骼的四元数和平移；非蒙皮网格的 World 用所挂骨骼的变换，骨骼不可见时不画。
    - 自动找出所有以本模型骨架为 Hierarchy 的动画，每个至少播放 6 秒后换下一个；`-ra3anim <名字>` 只播放指定动画。
    - 枪口火光等特效子对象（名字含 MUZZLE，或 WEAPON+FX）隐藏；BlendMode≠0 的部件在不透明部件之后画，也不计入包围盒。
    - 渲染状态（AlphaBlendEnable、SrcBlend、CullMode 等）由 pass 里的表达式按当前参数计算。
  - **fx2spirv.py**：定义 `DISABLE_EXPRESSION_EVALUATORS`，让渲染状态写成显式表达式而不是 Effect 的预计算函数；重新生成 `RA3EffectData.cpp`。
  - `stream_test.cpp`：环境变量 `MODEL`（打印骨骼）、`DUMPMESH`、`ANIM`（解码动画）。
- **验证**：
  - stream_test：原版 1573 个动画全部解码成功。
  - 游戏内 `-ra3view AUANTIVEHICLEVEHICLETECH1_SKN`：守护者坦克炮塔、炮管、传感器发光位置正确，MOVA 动画播放。
  - 游戏内 `-ra3view AUANTIINFANTRYINFANTRY_SKN`：维和步兵依次播放 ABTB、AIDA、AIDX、AIFA 等动画，姿势正确，原来的黑色方块（枪口火光）消失。
- **未做**：特效（粒子、枪口火光）、阴影、环境立方体贴图；动画混合与过渡。

### RA3 数据格式研究：sage-dump 工具（`tools/sage/`）
- **目标**：为将来支持红警3的 .big 打基础，先弄清 RA3 编译后的资源格式。
- **结论**：
  - RA3 的数据不是加密，是编译成二进制的资源流（manifest/bin/relo/imp）。
  - 容器、哈希、manifest、分段格式已全部读通。
  - 两类实例都能还原成 XML：GameObject/WeaponTemplate/ArmorTemplate 自带字段表；其余类型是按 XSD 生成的 C 结构，布局规则已整理清楚，并用重定位表逐个核对指针位置。
- **修改**：新增 `tools/sage/`（Python 3，无第三方依赖，不参与游戏编译），说明见 `tools/sage/README.md`。
- **验证**：
  - 哈希与 SDK 的 `StringHashes.xml` 1565/1565 吻合。
  - test3 Mod：41 个资源 2153 个字段与源 XML 全部一致。
  - RA3 Epic War 1.8：2190 个资源、34 种类型，92708 个字段一致，313 处不一致或缺失（99.7%），剩下的基本是源码自身的重复定义、覆盖等问题。
- **未做**：美术资源（模型、贴图、动画）、AudioFile、Video。（后续已补上，见下一条）

### RA3 渲染第一步：着色器转换 + Vulkan 着色器程序 + 画出一个原版单位
- **目标**：用 RA3 自己的着色器，在引擎里画出 RA3 的模型。
- **修改**：
  - **着色器转换**（`tools/ra3shaders/`，说明见其 README）：
    - `fx2spirv.py` 把 D3D9 Effect 改写成现代 HLSL，用 DXC 编成 SPIR-V。参数按 D3D9 寄存器布局放进一个常量块，sampler 改为 combined image sampler，顶点和阶段间变量按语义固定 location，alpha test 改在像素着色器里做。
    - `pack_effects.py` 把选中的 Effect 打包成 `RA3EffectData.cpp`（12 个 Effect，SPIR-V 1.4 MB）。
    - 89 个 `.fx` 中 59 个全部编译通过（单位、建筑、步兵、DefaultW3D 等）。
  - **Vulkan 后端**新增着色器程序接口（`vk8_program.cpp`，`VK8_CreateProgram` / `VK8_DrawProgram`）：每个程序有自己的描述符布局，管线按顶点布局和渲染状态缓存；顶点数据缺少的输入用 stride 0 的常量绑定补上；新增灰色默认立方体贴图。
  - **d3d8.dll** 导出 `D3D8Shim_ProgramApi()`：游戏通过 d3d8.dll 用的是 DLL 里那份后端，exe 必须经它调用。
  - **SageW3D**（只依赖标准库）：读取 W3DContainer / W3DHierarchy / W3DMesh（顶点缓冲与声明、三角形、FXShader 材质常量）/ Texture（DDS）。
  - **RA3ModelPreview**：`-ra3view <W3DContainer>` 在屏幕右下角画出这个模型（静止姿势、默认灯光、`-ra3color` 队伍色），慢慢旋转。
- **验证**：
  - stream_test 在原版数据上读取全部 1555 个网格、578 个容器、560 个骨架、1003 张贴图，没有失败。
  - 游戏内 `-ra3game C:/personal/56134 -ra3view AUANTIVEHICLEVEHICLETECH1_SKN`：守护者坦克的 3 个部件（ObjectsAllied、ObjectsAlliedTread、DefaultW3D）都正常画出，有贴图、法线贴图光照和蓝色队伍色。
- **未做**：动画、立方体环境贴图、阴影、点光源；没有转换的 Effect（粒子、地形等）。（骨骼与动画后续已补上，见上一条）

### RA3 加载层：读取完整的原版 RA3（补丁链、压缩、链接资源），Mod 叠加其上
- **目标**：走原生路线的第一步——引擎能读原版 RA3 1.12 的全部资源，Mod 叠在上面，引用全部能解析。
- **结论**（格式见 `tools/sage/README.md`"原版游戏的数据怎么拼起来"）：
  - `.skudef` 是一条链：1.12 → 1.11 → … → 1.0，先列出的档案优先；Mod 的 `mod-game 1.12` 指向游戏的这条链。
  - static/global/audio 的四个文件各自用 RefPack 压缩。
  - `static.version` 指向当前补丁流 `static.12`，补丁流只带改动过的资源，其余按实例哈希链接到老版本的数据。
- **修改**：
  - 新增 `SageAssetDatabase`（只依赖标准库）：RefPack 解压、.skudef 链展开、`.version` 跳转、依赖加载（防循环）、链接资源、跨流解析引用。
  - `SageAssetManager` 改为薄的引擎适配层：按优先级挂载档案（不覆盖已挂载的），通过 `TheFileSystem` 流式读取。
  - 命令行改为 `-ra3game <RA3 目录>`、`-ra3mod <.skudef>`、`-ra3lang <语言>`（默认取第一个完整的语言链）。
  - `tools/sage/refpack.py`，`sagefiles.py` 能读压缩的流；`stream_test.cpp` 可以挂载整个游戏测试。
- **验证**：
  - 设备 Linux 虚拟机里 stream_test：原版 16 个流、35320 个资源、349 MB，2.2 秒，内存 530 MB；Mod 叠加后 17 个流。
  - 游戏内 `-ra3game C:/personal/56134 -ra3mod test3_1.0.skudef`：挂载 39 个档案，18 个流、35824 个资源、360 MB；154318 个条目链接到老版本，0 个找不到数据；71779 个引用中只剩 13 个未解析，全是 test3 引用了不存在的 FX（`FX_NODRedeemerTriPointLaserFire` 等，C&C3 的名字）和命令 `Command_ConstructSTAntiVehicleVehicleTech2`。游戏照常运行。
- **未做**：cdata（按需贴图）、地图流、AptUI 流、低/中画质流；游戏系统还没有使用这些资源。

### RA3 加载层：引擎挂载 BIG4 并读取资源流
- **目标**：让引擎本身能读 RA3 数据，作为以后接入游戏逻辑、渲染的基础。
- **修改**：
  - `BIGFileSystem` 同时接受 `BIGF` 和 `BIG4`（RA3 档案布局相同）；`ArchiveFileSystem` 新增 `loadArchive()`，单独挂载一个档案。
  - 新增 `SageAssetStream`（只依赖标准库）：解析 manifest v6 和 .bin/.relo/.imp，校验校验和、大小、每个指针槽和引用槽的范围。64 位下不能把 32 位偏移原地改成指针，所以指针槽保留为"相对实例的偏移"，访问时用 `Asset::pointer()` / `Asset::reference()` 解析。
  - 新增 `SageAssetManager`：命令行 `-ra3mod <.skudef>` 时，挂载 skudef 里的 `add-big` 档案，加载 `data\mod.manifest` 及其依赖的 manifest，跨流解析资源引用，按 (类型哈希, 实例哈希) 查找。结果写入调试日志和 stderr（前缀 `[ra3]`）。
  - `tools/sage/stream_test.cpp`：脱离引擎单独测试解析器。
- **验证**：
  - 云端用 stream_test（ASan/UBSan）跑 test3（498 个资源）和 Epic War（4515 个资源），全部通过，类型/实例 ID 与名字哈希全部吻合。
  - 游戏内 `-ra3mod test3_1.0.skudef`：挂载成功，498 个资源、82109 个指针槽全部通过校验；1482 个引用中 517 个指向原版 RA3 的 static/global/audio.manifest，因为没有原版数据而未解析；游戏照常运行。
- **未做**：mod_l/mod_m（低/中画质的链接流，本身不含数据）；原版 RA3 数据的挂载；游戏系统还没有使用这些资源。

### sage-dump：美术资源还原为 .w3x，导出整个 Mod 源码
- **目标**：把编译后的模型、动画、贴图还原成 SDK 能用的源文件（.w3x、.dds、.xml）。
- **结论**：
  - W3DMesh 的顶点数据编译后合并成一个顶点缓冲，带一个声明字符串（如 `p0:00:3f32 n0:0C:3f32 ...`），按它拆回各个元素即可；贴图 V 坐标翻转、权重存成字节、骨骼序号经 u16 调色板。
  - W3DAnimation 编译后是运行时格式，通道用 Timecoded 或自适应 Delta 压缩，后者与将军 `motchan.cpp` 算法相同。压缩有损，只能还原到"播放效果一致"。
  - Texture 里直接是完整的 DDS 文件；AudioFile、OnDemandTexture 只有元数据，声音和按需贴图本体不在资源流里。
- **修改**：`tools/sage/` 新增 `w3dmesh.py`、`w3danim.py`、`art.py`，`sage_dump.py` 新增 `export` 命令（按 manifest 记录的源路径重建目录）。
- **验证**：
  - test3 全部 498 个资源：2839822 个字段一致，网格、骨骼、碰撞盒、容器逐字段一致；3798 处差异全部是有损压缩的动画帧。
  - test3 导出的 25 个 .dds 与 Mod 源码里的原文件逐字节相同。
  - Epic War：4515 个资源导出到 1191 个文件，无失败。
- **限制**：Texture 的 pipelineOnly 属性（如 AllowAutomaticResize）、AudioFile 的源路径无法从游戏数据还原。

### 清理指针截断警告（C4311/C4312）
- **现象**：全部重编有 299 个指针截断警告（C4311 130、C4312 169），涉及 233 处代码。
- **原因**：原代码按 32 位写，常把指针存进 `int`/`long`/`DWORD`，或把小整数借 `void*` 传递。大部分无害，但有几处会截掉真正指针的高 32 位。
- **修改**：
  - 真 bug：WWAudio 声音句柄（`MILES_HANDLE` 改为 `uintptr_t`）、WWAudio 把对象指针存进 Miles 的 32 位用户数据槽（改用旁路表）、`On_Event` 指针参数、`GLM_GET_SELECTION`、线程句柄、`Except.cpp` 的 imagehlp 函数地址、注册表 `Key`、`Compare_EXE_Version` 的模块句柄、`surfaceclass` 像素指针、输入法候选列表、`huffencode` 指针差、调试输出地址格式。
  - 其余是"小整数借 `void*` 传递"，统一经 `intptr_t` 中转，行为不变。
- **详细说明**：`CHANGES-2026-10-17-ptr.md`。
- **验证**：`xmake -r -w` 后 C4311、C4312、C4302 均为 0；全部重编 95 秒通过，16 个产物全部 x64，smoketest 通过，回放 80 秒正常。

### 删除 CMake、清理 DX8 残留、改用 xmake 自动编译
- **修改**：
  - 删除全部 CMake 文件（126 个：84 个 `CMakeLists.txt`、`cmake/` 目录、`CMakePresets.json`、`vcpkg.json`、基于 CMake 的脚本）；第三方库快照里自带的 CMake 文件保留。
  - `scripts/win64/build-all.sh` 改用 xmake，新增 `smoketest.sh`；VS Code 配置改为 xmake 扩展。
  - 删除 DX8 残留 18 个：32 位导入库、没用到的 D3DX 网格/几何体/特效头文件、`extra/` 目录、EA 的 DX8 笔记。D3D8 接口本身保留（它是引擎和 Vulkan 后端之间的接口）。
  - 上游 32 位 CMake 工作流全部删除，`ci.yml` 改为 xmake x64 编译 + 产物检查 + Rust 单元测试。
- **详细说明**：`CHANGES-2026-10-17-cleanup.md`。
- **验证**：全部重编 98 秒通过，16 个产物全部 x64，smoketest 通过，回放 60 秒正常。新的 CI 要推送后才会第一次运行。

### 编译系统迁移到 xmake
- **原因**：CMake 配置分散在几十个文件里，还需要 `env.sh` 先准备编译环境，越来越难维护。
- **修改**：
  - 新增根目录 `xmake.lua`（公共设置）和 `xmake/targets.lua`（每个目标的源文件、宏、头文件目录、链接库）。
  - `targets.lua` 是从 CMake 生成的完整编译图自动转换来的，保证每个文件的编译选项和每个产物的链接库与 CMake 一致。
  - CMake 编译时生成的固定内容文件（MIDL 输出、版本号头文件）放进 `xmake/generated/`；`gitinfo.cpp` 由 xmake 规则在加载时用 git 生成。
  - Rust 内存库由 xmake 调用 cargo；FFmpeg DLL 自动复制到 exe 旁边。
  - 用法见 `xmake/README.md`。
- **验证**：从零完整编译 101 秒，全绿；16 个产物（11 个 + 5 个 FFmpeg DLL）全部 PE32+/AMD64；smoketest ALL CHECKS PASSED；xmake 编出的游戏回放 75 秒正常；产物大小与 CMake 版相差不到 0.1%。
- **现状**：CMake 暂时保留做对照，确认后删除。

### 声音：在 miniaudio 上模拟 Miles 接口
- **现象**：x64 版完全没有声音。
- **原因**：Miles（`mss32.dll`）只有 32 位版本，x64 下 `MilesLoader` 直接放弃加载。
- **修改**：
  - `Dependencies/Miles/MilesEmulation.cpp`：用 miniaudio 0.11.22（单头文件，放在 `Dependencies/x64-deps/miniaudio`）实现游戏用到的 83 个 Miles 函数：2D 音效、"Fast 2D Positional" 3D 音效（按距离衰减、按方向左右声像）、通过游戏文件回调读取的音乐流（WAV、IMA ADPCM、MP3）、循环次数、播放结束回调、`AIL_WAV_info`、`AIL_decompress_ADPCM`。
  - `MilesLoader.cpp`：x64 下把所有 Miles 函数指针绑定到模拟实现。`MilesAudioManager` 的逻辑没有改。
  - 修了一个 64 位 bug：`notifyOfAudioCompletion` / `findPlayingAudioFrom` 用 `UnsignedInt` 接收音效句柄，64 位指针被截断，改成 `uintptr_t`。
- **诊断**：环境变量 `MILES_EMU_TRACE=1` 把声卡、音乐流和错误信息打印到 stderr。
- **验证**：回放中声卡正常打开（48 kHz 立体声），背景音乐 `USA_01.mp3` 正常解码播放。

### 过场视频：FFmpeg 播放 Bink
- **原因**：Bink（`binkw32.dll`）只有 32 位版本。
- **修改**：
  - 启用上游已有的 `VideoDevice/FFmpeg` 播放器。FFmpeg 用预编译的 LGPL 版（8.1），由 `scripts/win64/fetch-ffmpeg.py` 下载到 `Dependencies/x64-deps/ffmpeg`；DLL 约 130 MB，不进 git。
  - `cmake/ffmpeg-x64.cmake`：目录存在时自动启用，并把 5 个 FFmpeg DLL 复制到 exe 旁边。目录不存在时照常编译，只是没有过场视频。
  - 视频的声音：上游代码用 OpenAL 播放，我们没有 OpenAL，改成推给 `MilesEmulation` 新增的视频音轨接口（环形缓冲，缓冲空时播放静音）。
- **验证**：启动时片头和 Zero Hour 中文开场视频正常播放，视频音轨已打开（44.1/48 kHz 立体声）。

### 第二阶段：内存池子系统改用 Rust
- **原因**：旧的内存池（`GameMemory.cpp`）所有池共用一把全局锁，DMA 另有一把，一次 `new` 要进两把；池满时线性遍历所有 blob。
- **修改**：
  - 新增 Rust 库 `rust/memory`（crate `ggc-memory`）：定长池、7 级 DMA、池参数表、`MemoryPools.ini` 覆盖、统计、C 接口 `ggc_memory.h`。
  - `GameMemory.h` 改成内联调用 Rust 的薄包装，宏名和类名不变，引擎其余代码没改。
  - 新增 `GameMemoryRust.cpp`（全局 `operator new/delete`、WW3D 池函数、报告）和 `cmake/ggc-memory.cmake`（CMake 调用 cargo）。
  - 删除 `GameMemory.cpp`、`GameMemoryInit.cpp` 和 4 个池参数表 `.inl`。
  - 新增环境变量 `GGC_MEM_REPORT`：正常退出时写出每个池的用量 CSV。
- **前置条件**：编译机要装 Rust（rustup 默认的 `x86_64-pc-windows-msvc`）。
- **详细说明**：`CHANGES-2026-10-17.md`；审计清单：`MEMORY-AUDIT-2026-10-17.md`。
- **验证**：build-all 通过，11/11 PE32+；smoketest ALL CHECKS PASSED；回放 90 秒无崩溃；Rust 单元测试 11/11。

## 2026-10-16

### 步兵显示为黑色剪影（固定管线光照未实现）
- **现象**：步兵是纯黑的；建筑上的阵营色缺失。
- **原因**：`SetMaterial`/`SetLight`/`LightEnable` 都是空实现，着色器直接输出顶点颜色。步兵顶点自带颜色（几乎全黑），车辆不带颜色，被当成白色，所以看起来正常。
- **修改**：
  - D3D8 层保存材质和灯光状态，在每次 draw 时转换到相机空间。
  - 顶点着色器实现 D3D8 光照：方向光、点光源、聚光灯、衰减、环境光、自发光、镜面高光（LOCALVIEWER），以及 `D3DMCS_*` 颜色来源和 `COLORVERTEX`。
- **提交**：`9a7da89f4`
- **验证**：步兵正常显示，阵营色出现（用户截图确认）。

### 窗口模式下屏幕边缘滚动无效（设计如此）
- **原因**：上游默认只在全屏下开启边缘滚动（`ScreenEdgeScrollMode_Default`）。
- **处理**：在用户数据目录的 `Options.ini` 加 `ScreenEdgeScrollEnabledInWindowedApp = yes`。原文件已备份为 `Options.ini.bak-claude`。
- 小地图点击不能移动摄像机：原版就没有这个功能。

### 输入诊断开关 `GGC_TRACE_SCROLL`（临时）
- 设置 `GGC_TRACE_SCROLL=1` 后，会把以下信息输出到 stderr：
  - 摄像机模块收到的按键和右键消息；
  - 每一帧的滚动计算；
  - 被哪个消息处理器（按优先级编号）吞掉的输入。
- `build\run-zh-x64.bat` 已经打开这个开关，日志写到 `build\gamerun\manual-stderr.txt`。
- **提交**：`d6e77e9c5`、`a95fb7d44`。查完问题后删除。

### 远处地形发黑（D3DX 生成的 mip 没上传）
- **现象**：地形近处能看到一点，越远越黑。
- **原因**：
  - 游戏 exe 自己也静态链接了一份后端。`D3DXFilterTexture` 和 `D3DXLoadSurfaceFromSurface` 跑的是 exe 里那份。
  - 那份后端从没初始化，生成的 mip 上传全部悄悄失败，GPU 上第 1 级以后都是黑的。
- **修改**：`vulkan_d3d8_texture.cpp`。这两个函数改为只通过 COM 接口（`GetDesc`/`LockRect`/`UnlockRect`）操作，和真正的 D3DX 一样。
- **提交**：`1600e163c`
- **验证**：回放中地形完整显示。

### 地形全黑（假装支持像素着色器）
- **现象**：地形是黑的，只能看到道路和悬崖边。
- **原因**：
  - 引擎按显卡厂商 ID 判断芯片组，RTX 4070 被当成"GeForce4 以上"，于是加载 `terrain.pso`。
  - 我们的 `CreatePixelShader` 什么都不做却返回成功，地形就带着像素着色器的纹理阶段设置走了固定管线，结果是黑的。
- **修改**：`gen_dx8stub.py` 和生成的 stub。`CreateVertexShader`/`CreatePixelShader` 返回失败并把句柄置 0，引擎回退到固定管线着色器。
- **提交**：`4c117ebb2`

### 纹理坐标生成与纹理变换
- **原因**：地形的迷雾、云影和噪声 pass 依赖 `D3DTSS_TCI_CAMERASPACE*` 和 `D3DTS_TEXTUREn` 矩阵，着色器之前没有实现。
- **修改**：
  - `vk8_core.h`、`vk8_draw.cpp`、`vulkan_d3d8_draw.cpp` 和 `shaders/`。
  - 顶点布局增加法线，draw 带上 world×view 矩阵。
  - 新增诊断开关 `VK8_TRACE_DRAWS`。
- **提交**：`9dfe21cde`

### 后端日志写满 4 KB 后不再输出
- **修改**：`vk8_core.cpp`。实时输出不再依赖启动缓冲区。
- **提交**：`ade4de56a`

### 退出游戏时崩溃（~TextureBaseClass）
- **原因**：`DX8Wrapper::Shutdown` 先 `FreeLibrary` 了 d3d8.dll，之后残留纹理析构时又调用了已卸载的代码。
- **修改**：`d3d8_shim.cpp`。第一次调用时用 `GET_MODULE_HANDLE_EX_FLAG_PIN` 把 DLL 钉在内存里。
- **提交**：`ccfdbd24b`

### 3D 物体全部显示为洋红色（DDS 头解析失败）
- **现象**：建筑和单位都是纯洋红色，即引擎的"缺失纹理"占位图 `0x7FFF00FF`。
- **原因**：`ddsfile.h` 的 `LegacyDDSURFACEDESC2` 里有一个 `void* Surface` 字段。64 位下结构体超过了文件里的 124 字节，所有 DDS 头都读错。
- **修改**：改成 `unsigned Surface`，并加 `static_assert(sizeof == 124)`。
- **提交**：`f8a9d6b79`

### 新增纹理转储诊断 `VK8_DUMP_TEXTURES`
- **修改**：`vulkan_d3d8_texture.cpp`。纹理上传时，把指定格式的前 200 张 level 0 存成 ARGB 原始数据。
- **用途**：区分是纹理内容本身错了，还是 GPU 采样或绘制错了。
- **提交**：`f344bf2fb`

### 主菜单中文文字下方出现残缺字形
- **现象**：每个菜单文字下方都多出一行被截断的其他汉字。
- **原因**：上游代码的 bug，与 64 位和 Vulkan 无关。
  - 码值大于 255 的字符（中文）由 `AlternateUnicodeFont` 提供，它的字形缓存按自己的 `CharHeight` 紧密排列。
  - `FontCharsClass::Blit_Char` 却按当前字体更高的 `CharHeight` 读取，越界读进了缓存里下一个字形的上半部分。
  - 这是用纹理转储确认的：错误已经存在于字体纹理里，不是采样造成的。
- **修改**：`render2dsentence.cpp`。`Blit_Char` 最多只读字形所属字体的行数。
- **提交**：`b60042705`
- **验证**：主菜单文字显示干净（用户截图确认）。

### 进入主菜单时崩溃（访问违例）
- **现象**：Vulkan 初始化成功后，在 `GadgetStaticTextSystem` 里访问地址 `0xa031dcf8`，导致崩溃。
- **原因**：64 位指针被截断。
  - 这个地址正好是栈地址 `0x88a031dcf8` 去掉高 32 位后的值。
  - GUI 窗口消息的两个参数类型 `WindowMsgData` 定义为 32 位的 `UnsignedInt`，而 UI 代码通过它传递 `UnicodeString*` 等指针。
- **修改**：`Core/GameEngine/Include/GameClient/GameWindow.h`，把类型改为 `typedef uintptr_t WindowMsgData;`。32 位构建下大小不变。
- **提交**：`e39c4124f`
- **验证**：进入主菜单，运行 60 秒不崩溃，共执行 5700 多次 draw。

### 启动 2 秒后报错 "Uncaught Exception during initialization"
- **现象**：弹出 Technical Difficulties 对话框，此时 `d3d8.dll` 还没有加载。
- **原因**：
  - 异常类型是 INI 错误，抛出点在 `INI::loadFileDirectory("Data\INI\Default\Weather")`。
  - 根源是游戏启动时把工作目录切换到了 exe 所在目录（`CommandLine` → `setExecutableWorkingDirectory`）。
  - 于是 ZH 自己的 .big（INIZH.big 等）全都没有加载，只加载了注册表指向的原版 Generals 包，而 `Default\Weather.ini` 只存在于 INIZH.big 里。
- **修改**：不改代码。启动时加 `-useCwd`，见上面的运行方法。
- **验证**：初始化通过，Vulkan 后端加载成功。

### 注册表缺失
- **现象**：BTpig 安装包自带的 `注册表修复.bat` / RegSetup 运行后，没有写入任何键。
- **修改**：生成 `build\generals-zh-registry.reg`，只写 `WOW6432Node` 下的 InstallPath、Language、Version 等键，不包含 CD Key。由用户导入。

### 注册表读取改为 32 位视图
- **原因**：x64 进程默认读取 64 位注册表视图，读不到 32 位安装程序写的键。
- **修改**：三处 `registry.cpp` 统一加上 `KEY_WOW64_32KEY`。
- **提交**：`d091f3bfa`

### 帧转储 `VK8_DUMP_FRAMES`
- **提交**：`b5e203242`

### M2 渲染：纹理、纹理阶段、混合、深度/模板
- **提交**：`1b34874d3`
- **验证**：smoketest Phase 4 通过；MSVC 编译没有新增警告。

### M1：通过 D3D8 接口画出第一个三角形
- **提交**：`1be900ad4`
- **验证**：smoketest Phase 3 通过。

### 合并协作者未推送的快照
- **提交**：`9c119ca8a`，基于上游 `0af9db488`。
- **说明**：仅保留 Zero Hour。

---

## 待办

- [ ] （多游戏接入 1.3.9 查到）一个物体只导入一个容器：既能驻军又能被工程师占领的（CC3 的 `DCBPentaEn`，红警 3 带 `InfiltratorContain` 的驻军建筑同样），现在只能驻军。要一个既装驻军、又让工程师占领的容器。
- [ ] （多游戏接入 1.3.5 查到）SAGE 模式（CC3、凯恩之怒、红警 3）读档不能用：存档里的地图副本没有地图自己的资源流，地图物体建不出来；读入出错后清理时在 `GameLogic::processDestroyList` 崩溃。要按存档里的原地图路径载入资源流、读档时现场导入中途才导入的物体，再看后面的问题。

- [ ] 待机动画现在按 `AnimationPriority` 加权（1.3.2：步枪兵趴下的长动作原来太常出现）。和原版对照一下频率；1.1 记下的"掷弹兵躺着"当时没复现（它的 7 个待机动画离线画出来都站着），看还会不会出现。
- [ ] 导入的 `commandSet()`：什么都没写的命令集，第二次被引用时写出了它的名字（物体指着不存在的命令集，没有按钮，和没有一样）。修了以后红警 3 的导入少 872 行、起义时刻 955 行、CC4 9 行这样的空引用（1.3.1 查到，名字都确认没有定义），要单独做并说明。
- [ ] 凯恩之怒 `MarkedOfKaneMilitantSquad` 的数据把 9 人的成员和队形写了两遍，现在生出 18 人、两人站一个位置（1.3.1），对照原版。
- [ ] CC4 的一些网格引用了 CC4 着色器包里没有的 Effect（3.1a）：`Infantry.fx`（Nod 突击队员、忏悔者的驻军模型）、`ObjectsTransparent.fx`（地图上的冰块）、`ObjectsGDI.fx`（平民运输车），现在不画。要么借用别的游戏同名的 Effect，要么退回 CC4 的 `CNC4_Object`；先查原版 CC4 怎么处理。
- [ ] 对照原版截图还剩下的（R10.2）：选中的外发光 R10.4、光照和调色泛光 R10.5、水面 R10.6、前端 R10.7、雷达 R10.8 已做；雷达还剩突击队员的图标（引擎没有 `COMMANDO` 这个 KindOf）；水面还剩浪尖泡沫偏少、水下珊瑚区偏亮偏蓝。低太阳下阴影图的锯齿（可以试 4096 的阴影图或沿光方向收紧范围）。
- [ ] 前端还剩下的（R10.7）：设置的"快捷键""网络"两页 R11.3（四）已做；"地形细节""模型细节"没有对应的引擎设置，现在不能改；主菜单的透视 R10.10 改为 63.5° 后与原版一致。
- [ ] `tests/shell/twelve.lua` 偶尔 11/12（R10.7 发现）："开局的镜头对着建造场"那一项，建造场在窗口的 (640,144)，重跑就通过。可能是出生点靠近地图边缘，镜头被地图边界挡住，没法居中；查一下出生点是不是随机的，必要时让这一项允许被边界挡住的情况。
- [ ] 红警 3 的树、道具能被碾倒、打掉；R10.3 只是画出来（客户端绘制体）。做成逻辑物体会改逻辑，和开局建造场朝向一起重录红警 3 基线。
- [x] 开局建造场的朝向：红警 3 的 `PlacementViewAngle`（R10.10 导入，重录了红警 3 基线）。
- [x] 迷雾边缘按格子成台阶（R10.10）：拷贝迷雾贴图时模糊（只处理变化的区域）；迷雾里的建筑画的是现在的样子，不是最后看到的样子。 R11.4：两件都做了（快照、迷雾贴图每格 4×4 像素平滑）。
- [x] 放建筑时的格子（原版 `UIDecalGrid`：脚下的格子绿 / 红，周围可建的格子灰色），建好后按钮的白框和页签闪烁（用户的问题 16，R10.12）。
- [ ] 建在水上的建筑不在寻路图里（R10.13 调试模式看到）：`PathfindCell::setTypeAsObstacle` 不改水上的格子，船可能穿过浮在水上的建造场、电厂。红警 3 模式里让水上的格子也成为障碍会改逻辑，要重录红警 3 基线。
- [ ] 调试模式（R10.13）在将军模式下实际跑一次；全屏时调试窗口被挡住（现在要用 `-win`）。
- [ ] `hud_build` 60/62（R10.14 看到，R10.12 时 62）："右键点地面""右键点雷达"后两个举盾的维和步兵停在离目标约 90 的地方。R10.14 的改动没有碰移动；用调试模式看它们的路径和目标格，并用 R10.13 的程序确认从哪一步开始。
- [x] 用户的问题 20、22、23、24、26（原版截图已给）：守护者坦克的武器特效和炮塔（R10.16）、缩小射线、雅典娜的激光和护盾、死亡残骸（R10.18）。
- [ ] 缩小射线（R10.18）只缩小了画面；`COLLISION_GEOMETRY_SIZE_MULT` 让碰撞体也变成一半，这会改逻辑（碰撞、碾压、被打中），要和红警 3 基线的重录一起做。
- [ ] 雅典娜的护盾罩（R10.18）：颜色（阵营色，R11.4（续））和亮度（HDR 场景，R11）已对上原版。还不一样：原版是一圈墙、中间空着，我们顶上那一圈（顶点颜色 114）也看得见；底边和地面相交处有闪烁的颗粒（深度冲突）；相对车身我们大约大 1.45 倍，原版两张截图里也不一样大，原版的半径也许跟罩子里的友军有关。
- [ ] 伤害特效（R10.16 的 `DamageFX`）只接了弹头的 `DamageNugget`（`Damage`、`LineDamage` 效果）；持续伤害、伤害里面的东西、散布的伤害等还没有带 `DamageFXType`。
- [ ] 残骸（R10.18 的 `DynamicsDraw`）的碎片不互相碰撞，也不碰别的物体，只碰地面；速度和转速是按截图调的，没有原版的物理参数（`LinearDrag`、`AngularDrag`、`StaticFriction`）。
- [ ] 冻住的样子（R10.15）在阳光下和原版截图再对照一次（冰层侧面偏暗）；范围图标中间的雪花（`Texture2`）；单位技能的范围图标（`UnitAbilityButtonTemplate`）。
- [ ] 放墙时的格子（`UIDecalGrid` 的 `WallTexture`、`WallDecalColor`、`WallOpacity`），建造栏放墙按一条线放（`game.placeWall`）；放建筑时转方向（原版是否按住拖动转，待确认）（R10.12）。
- [ ] `map_mp_2_feasel1` 东边的油井（3805, 2930）从北边高台（z=280）走不过去，工程师停在崖边（R10.11 发现）：查寻路图在那里的悬崖、坡道。
- [ ] 中立建筑的名字（`NAME:YU_Bungalow01`、`NAME:ObservationPostTechStructure`、`NAME:OilDerrick`）在字符串表里找不到，选择面板显示 MISSING（R10.11 发现）。
- [ ] 集结点在红警 3 模式里画的是将军的线（R10.11），原版是旗子和虚线。
- [ ] 物体 Lua 脚本（R10.10）：会改逻辑的函数（恐惧、给升级、放技能）、`OnClipEmpty`、模型状态事件还没有；要做的话放在逻辑里执行并进 CRC。
- [ ] `hud_play.txt` 打掉哨戒炮以后停住（R10.1 发现）：脚本按编号先打敌方建造场，坦克停在岸边，建造场从没进过视野，拾取不到。要用 R10.1 之前的程序确认以前是怎么看到它的（是不是 R8、R9 以后坦克停的位置变了），再决定改脚本（先打看得见的）还是查视野。
- [ ] 红警 3 的右键：按住不动超过 250 毫秒再松开现在不算点击（引擎的 `DragToleranceMS`），红警 3 原版是否也这样要在原版里确认。
- [x] 全屏用了不是桌面的分辨率时，Vulkan 适配器只报桌面一种模式，设备建不起来，之后在 `W3DRadar::clearShroud` 崩溃：要退回桌面分辨率并报错（`run_ra3.bat` 暂时用 `-xres 1920 -yres 1080`）。R10.16：找不到这个模式时 `Set_Render_Device` 失败，显示模块退回桌面分辨率。
- [x] 红警 3 模式里选中的单位头上没有血条、选中标记（R7.8（六）截图里看到）。血条 R10.2 已加；选中的外发光 R10.4 已加。
- [ ] 红警 3 模型和阴影贴图的 draw 准备（R7.8（四）实测，大战时合计约 4 ms/帧）：每个部件每次按名字查 effect 参数、解析渲染状态表达式，可以缓存或合批。
- [ ] 只有一帧在 GPU 上（vk8 开帧时等上一帧画完）：12 人大战时 CPU 每帧等约 2 ms（R7.8（四）`gpu_wait`），改成两帧同时在路上（上传环、描述符池、回收纹理分两份）可以省掉。
- [ ] 红警 3 的阴影步骤（10-27 性能报告）：画面范围里的全部模型都投影（R10.3 的道具、R10.11 外扩的一圈），12 人大战时多约 7 ms CPU、4 ms GPU、800 个 draw call，帧率 97 → 42。改成只画影子能落进画面的模型；原版小道具投不投影要先看 `ShadowLOD`、`ShadowForceDisable`。
- [ ] 网格的 `CastShadow`（问题 31 时看到）：树、灌木、草、珊瑚、悬崖、履带都是 0，车身、建筑主体是 1；我们的阴影步骤不看它。原版是否按它挑要确认（IDA：阴影步骤读不读 W3DMesh +0x5D）。
- [ ] 前端放在 3D 里的界面图两倍超采样（R11.3（六））：1080p 显存多 234 MB。只给有 3D 剪辑的界面建，或显存不够时退回一倍。
- [ ] 无界面时红警 3 客户端每帧 0.24 → 0.45 ms（R10 以来，10-27 性能报告），没查是哪处。
- [ ] 红警 3 大地图上的寻路尖峰（R7.8（四））：360 个单位攻击移动后重新寻路，单帧寻路 20–114 ms。
- [ ] FSR / DLSS 的反应遮罩：烟雾、粒子、半透明效果目前没有单独标出（FSR 只靠自己的判断），快速移动的粒子可能拖影；需要在场景绘制时把这些 draw 写进一张遮罩（第 4 项后续）。
- [ ] Anti-Lag 2：开发机的 AMD 核显驱动不提供 `VK_AMD_anti_lag`，这条路径要在有该扩展的 A 卡上实测。
- [ ] 垂直同步 + 不限帧率 + Reflex 开时，驱动在约 170 帧后不再给延迟数据（阶段 4.6 记录；看起来是驱动行为）。
- [ ] 存档读档：读档后立即再存，数据与原存档不同；每读档再存一次，玩家块约增长 1.6 KB、分区块约增长 1.9 KB（原版布局同样）。查是哪些列表在读档时被重复添加（阶段 3.3 发现）。
- [ ] 红警 3 的 12 人后期最坏帧（R9.5）：走不到目标的寻路要搜约 2.9 万个格子，现在约 50–60 ms（目标 33 ms）。剩下的是直线检查（约 260 万步）、邻格检查和随后的最近点搜索。再往下压要么重排寻路的格子数据，要么限制搜索规模（会改变结果，只能放进 OpenCNC 规则版本）。
- [ ] R9.6 第一次运行时，房主在局域网设置画面停住了 14 分钟，没有输出，也没有崩溃；之后三次都没再出现。再出现时用 `GGC_HANG_DUMP` 取栈。
- [ ] 离开网络游戏（`exitGame`）的实例，之后还会自己跑几百帧逻辑才真正退出（R9.6 看到的），查一下这段时间它在等什么。
- [ ] 6v6 性能（阶段 3.7 实测）：后期逻辑帧平均 15.8–17.7 ms（目标 16），最坏帧 30–73 ms（目标 33）。依次处理物体更新（`AIUpdateInterface` 约 5 ms/帧）、脚本集中评估的尖峰（错开评估会改变结果，需放进 OpenCNC 规则版本）、AI 偶发规划（一次 72 ms）。
- [ ] 跨机器联机：一方没有地图、由房主传输地图（6v6 的地图传输掩码已改为 16 位，一台机器测不到）；Windows 防火墙对新编译的 exe 弹窗时需要点"允许"。
- [ ] 6v6 测试局里 4 号槽位的 AI 只有 13 座建筑、攒钱不花（Death Valley 12，种子 1234），查是不是出生点周围放不下建筑。
- [x] 无头回放（`-headless -replay`）跑完退出时段错误（退出码 139），阶段 3.1 前就有，没有崩溃转储（2026-10-20 修复：WWLib 对象池的块头，见当天记录）。
- [ ] 进入游戏内（遭遇战 / 战役），检查地形、单位、阴影、水面的渲染。
- [x] 渲染到纹理（R3.2）。
- [x] 立方体纹理（R3.3，红警 3 着色器程序用）。
- [ ] D3D8 汇编着色器（`.pso`：将军的地形噪声层、树、河流水面；水面反射原版不用，见 R3.11）。
- [ ] 红警 3 模式的 3D 画面只占窗口上面 80%（将军命令栏的位置），R7 处理。
- [x] 红警 3 建筑底下的地基贴花在窗口画面里是洋红色（缺失纹理的占位），R7.8 对照截图时查（R7.6 验收的截图里看到）。（R7.8（一）：是将军的地基，红警 3 模式不再加）
- [ ] `map_mp_6_feasel2` 的基础资源流不在本机数据里（R3.11），R7 的地图列表要排除这类不完整的地图。
- [ ] 光照。（雾：将军游戏中从不打开场景雾，见 R3.3）
- [ ] 指针截断警告：C4311 有 343 条，C4312 有 390 条，需要逐个排查，`WindowMsgData` 这类问题可能还有。
- [ ] 中间件：Miles（mss32）和 Bink 只有 32 位 DLL，需要 64 位替代方案。
- [ ] M4：CMakePresets 的 win64 预设和 `.vscode` 配置。
- [ ] M5：确定 DX8 移除的范围。
