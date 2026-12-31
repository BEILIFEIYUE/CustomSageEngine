# 审计：RA3 数据驱动切换 + Vulkan 后端 + 游戏内设置（2026-12-31）

本次审计回答三个问题：将军 INI 数据驱动的残留面、RA3 MODSDK Schemas 与引擎实现的字段差距、
Vulkan 后端的可优化点与动态着色器编译/Pipeline Cache 方案；并记录同批落地修复的"游戏内设置不生效"。
代码改动见同日 DEVLOG；本文件是审计结论的存档。

## 一、将军 INI 驱动 → RA3 资产驱动的切换

### 1.1 RA3 模式下的 INI 加载全景

引擎在 RA3 模式（`m_ra3Only`，BIGFileSystem::init 检测不到 INIZH.big 即置位）仍会按将军的
清单尝试加载约 60 个 `Data\INI\*` / `Data\<语言>\*` 目录。审计逐一对照后：

- **已被 RA3 资产完全接管**（引擎侧 importer/Store 从资产转换，INI 文件本来就不存在）：
  Science、Rank、PlayerTemplate、Multiplayer、Terrain、Roads、FXList、Weapon、ObjectCreationList、
  Locomotor、SpecialPower、DamageFX、Armor、Object、Upgrade、CommandButton/CommandSet、
  Eva、Campaign、Mouse（RA3 光标走资产）、CommandMap/热键（RA3HotKeys + MappableKey 资产）、
  Music/SoundEffects/Speech/Voice/MiscAudio（RA3AudioManager + AudioEvent 资产）、
  控制条/UI 全家（ControlBarScheme、InGameUI、ShellMenuScheme、HeaderTemplate、WindowTransitions、
  ChallengeMode、DrawGroupInfo、Animation2D、Video、ParticleSystem 等——RA3 界面是 Lua + Apt 资产驱动）。
- **CustomSageEngine 自有基础数据（保留）**：`EngineCore\RA3Base\Data\INI\` 的 6 个文件
  （GameData、GameLOD、Water、Weather、AIData、AudioSettings）。它们是本引擎自己写的常量，
  只是借用引擎的 INI 解析器；其中相当一部分值在运行期被 RA3 资产再次覆盖
  （UnitAISettings、CameraSettings、AudioSettings/AudioLOD、AIData、MultiplayerSettings/Color、
  GameLOD 预设偏好等）。
- **真正的缺口（INI-only、无资产对应）**：Crate（RA3 没有箱子系统，CrateSystem 一直为空）、
  GlobalLanguage `<语言>\Language`（字体/军事字幕设置，走引擎默认值）、
  GameData.ini 的引擎常量（Gravity、Stiffness、BuildSpeed、镜头滚动速度、渲染开关等——RA3 没有对应资产，属于本引擎的调参）。

### 1.2 落地的改动：INI 白名单门禁

- `EngineExtension::keepsEngineINIDirectory()` 新钩子（EngineExtension.h）；
  SageEngineExtension 实现：路径在 `Data\` 下且不在 RA3Base 白名单
  （gamedata/water/weather/gamelod/aidata/audiosettings 六项）→ 不再尝试加载。
- `INI::loadFileDirectory` 顶部装门（INI.cpp），RA3-only 时跳过并写 DEBUG_LOG。
- `Default\*` 覆盖层是将军惯例，RA3Base 不携带，同样跳过。
- 结果：启动日志的 `[ra3only] no INI files for ...` 从 55 条降到 0 条；
  遭遇战 headless 到第 60/90 帧结果与门禁前逐位一致（纯静音，无行为变化）。

### 1.3 "完全切换"还欠什么（后续路线）

1. RA3Base 的 INI 改写成自定义格式或并入资产流（工程量大、收益低——这些是引擎常量而非将军数据）；
2. GlobalLanguage 字体设置从 RA3 资产（FontDirectory/FontTranslation 已读）补齐军事字幕等残留字段；
3. GameObject 导入器补齐 §2.3 的 UI/编辑器字段（多数对玩法无影响）。

## 二、Schemas 覆盖差距（RA3Base\Schemas\xsd，821 个 xsd）

### 2.1 顶层资产类型（105 个 AssetType*.xsd）

- 完整读取：**74** 个（AIData、Audio 全家、GameObject、WeaponTemplate、ArmorTemplate、
  LocomotorTemplate、ObjectCreationList、SpecialPowerTemplate、UpgradeTemplate、
  MultiplayerSettings/Color、PlayerTemplate、PlayerTech/Rank/Binding、FXList、FXParticleSystem、
  PathMusic、LargeGroupAudio、HotKey 全家、UI/UIMouse/UISettings、TerrainAsset、W3D、Roads、
  CampaignManager、IntelDatabase、Credits、Video/VideoSequence、ShaderOverride、StanceTemplate、
  FormationAssistantTemplate、RedAlert、EmotionTemplate、ProjectilePath 等）。
- 部分读取：**2** 个（FontSettings 只读 FontDefaultSetting；TutorialData 只读 TutorialMapData，LessonData 未读）。
- 从未读取：**28** 个——AchievementData、AssetReport、BootupDisplaySequence、**CommandSet**（作为
  资产类型本身；GameObject 字段里的 CommandSet 引用已读）、CrowdResponse、DLContent、DrawGroupInfo、
  ForceFeedbackEvent、GameMap、GameScriptList、GameplayAchievementTrigger、GameplayCondition、
  HeaderTemplate、ImageSequence、JoypadCommandBar(Button)Template、Language、MapMetaData、
  **MusicScript**（动态音乐脚本；PathMusic 已读）、OnlineChatColors、PipelineTestType、ShadowMap、
  StringHashTable、TheVersion、WaterTextureList、WaterTransparency、Weather + StringHashEnum（无资产类型）。
  子目录另有 3 个未读：TreadScrollingMapping、ConquerMode、SiegeEvaEvents。

### 2.2 玩法类型字段完整性

- **完整**：ArmorTemplate、SpecialPowerTemplate、ObjectCreationList（全部 nugget）、
  AttributeModifier、PlayerTech/Rank/UpgradeBinding、ObjectFilterAsset、LogicCommandSet。
- **UpgradeTemplate**：缺 `SubUpgradeTemplate`、`RequiredObjectFilter` 2 个字段。
- **LogicCommand**：缺 `AISpecialPowerInfo`、`GameDependency`、`Options` 3 个子对象。
- **InvisibilityTemplate**：12 个字段只读 3 个（缺 CamouflageLevel、InvisibilityType、
  Entering/LeavingStealthFX、HintDetectableStates 等 9 个）。
- **WeaponTemplate**：战斗时序/伤害字段全读；缺约 30 个次要字段（ScatterLength、CanBeDodged、
  WeaponRecoil、FireFlankFX、ContinuousFire*、ShowsAmmoPips、HitPassengerPercentage、
  PassengerProportionalAttack、ShareTimers、FXTrigger、ProjectileStreamName、OverrideVoice* 等）。
- **LocomotorTemplate**：运动关键字段全读；缺约 21 个次要字段（FormationPriority、
  EnteringModelConditions、CloseEnoughDist、Wander*、Charge*、Swoop*、RiverModifier 等；
  注：schema 无 MaxSpeed，单位速度来自 GameObject 的 Speed）。
- **GameObject**：88 个顶层属性约 35 个无读取者（多为编辑器/UI/语音元数据：
  EditorName、Browser、*Transformed、VoiceMove*Timeout、FormationDepth/Width、PathfindDiameter、
  SlopeLimitIndex、ExperienceScalarTable、FiringArc、ThreatLevel 等）。

### 2.3 行为模块

381 个 Modules xsd：242 个被导入器分发、13 个按改名等价处理（SlowDeath→SlowDeathBehavior 等）、
约 26 个抽象基类（无需处理）、**约 96-100 个具体模块未处理**（进入 ImportResult::skipped）。
其中 RA3 玩法相关的：EMPUpdate、PoisonedBehavior、HijackerUpdate、StealUnitUpdate、CaveContain、
Radar*SpecialPower 家族、Toggle*SpecialAbilityUpdate 家族、AutoAbilityBehavior、MissileUpdate、
DamageFieldUpdate、FireSpreadUpdate、ReflectDamage、ShareExperienceBehavior 等。

## 三、Vulkan 后端审计

### 3.1 本次落地

1. **持久化 Pipeline Cache（设备级、磁盘-backed）**——此前后端 4 处 `vkCreateGraphicsPipelines`
   全部传 NULL，且交换链重建（alt-tab/改分辨率/切 MSAA）会全量销毁管线造成重建风暴：
   - `vk8::State::pipelineCache`：设备创建即建 `VkPipelineCache`，加载上一次运行的缓存文件；
   - 文件 `%LOCALAPPDATA%\CustomSageEngine\PipelineCache\cache_<vendor>_<device>_<driver>_<api>.bin`
     （`VK8_PIPELINE_CACHE=<目录>` 覆盖；`=off` 仅内存）；驱动自校验数据头，过期/外设数据自动弃用；
   - 三个管线创建点（固定管线 vk8_draw、RA3 效果程序 vk8_program、后处理链 vk8_post）全部经缓存创建；
     关机保存（临时文件+原子替换）。实测：首跑保存 1,436,252 字节，次跑加载成功——
     游戏原有着色器（固定功能模拟 + RA3 .fx 效果，均为内置 SPIR-V）按设备只编译一次。
   - 交换链重建不再丢缓存：管线经缓存重建，代价大幅下降。
2. **RA3 效果程序路径的每帧描述符写入复用**——此前每个 draw 分配新描述符集并写最多 33 项；
   现在同一材质批内（纹理/采样器不变）复用上一 draw 的集合，只改 dynamic offset。
   池每帧重置时缓存一并失效（Program::lastSet）。
3. **program 路径管线绑定去重**（与固定功能路径一致的比较后绑定）。

### 3.2 可优化点清单（按收益排序，未在本批落地）

1. **单帧在飞（最大项）**：`BeginFrame` 等待上一帧提交完才采集图像（时间线信号量等待在 acquire 前），
   CPU/GPU 完全串行。改为 2-3 帧在飞（按交换链图像的 fence 或 N 深时间线等待）是最大的 CPU/GPU 重叠收益。
2. **纹理上传同步粒度**：`UploadImpl` 每个 mip、`VK8_UploadBuffer` 每次调用都提交+等待
   （vk8_texture.cpp SubmitUploadAndWait / WaitFrame(busy, 2s)）。按"装载帧"批量合并提交可省数秒的地图加载。
3. **`VK8_DestroyProgram` 的 `vkDeviceWaitIdle`**（vk8_program.cpp）：改用纹理已有的 retireSerial 延迟释放。
4. **每渲染作用域边界的全局 PassBarrier**（vk8_core.cpp）：改为逐资源 barrier（色目标+深度），
   让驱动重叠无关工作；RA3 每帧跨多个作用域（阴影→场景→RT 特效）。
5. **MSAA 场景解析次数**：RT 打断使场景 scope 多次 end → 多次 4x/8x 解析；延迟最终解析或让 RT 用自己的深度。
6. **`BindSceneView` 场景视图切换等待**：后处理描述符集未双缓冲；双缓冲后去掉 WaitFrame。
7. **DrawUniforms 1840B 每 draw 全量 memset+重建**：状态哈希命中时跳过，或只推 64B 热块。
8. **viewport/scissor 每 draw 重发**：值比较去重（注意 TAA 抖动每帧变化，需按帧重置跟踪）。
9. **顶点缓冲重绑定**：同 GPU buffer 连续 draw 可跳过 `CmdBindVertexBuffers`。
10. **多线程命令录制**：单主命令缓冲；先做 1 和描述符侧，再考虑 per-thread secondary。
11. **`-vsync off` 只在启动生效**（env 选 mailbox）：无热切换；配 present fence 更佳。
12. **渲染分级（device tier）**：PickPhysicalDevice/FillDeviceInfo 已有 vendorID/deviceID/limits，
    可输出 tier 到 VK8_DeviceInfo，接 GameLODManager::init 替换基于 CPU/内存的旧推荐，
    以及按设备选默认 MSAA/可选扩展（VK_EXT_memory_budget、dynamic_rendering_local_read）。

### 3.3 着色器编译管线现状（审计结论）

- 后端自有着色器：GLSL（vulkan/shaders/19 个）→ `scripts/win64/gen_shaders.py`
  （glslangValidator -V --target-env vulkan1.3）→ 生成 `vk8_shaders_spv.h`（检入，构建不依赖 SDK）。
- RA3 游戏着色器：EA 的 D3D9 `.fx`（89 个）→ `tools/ra3shaders/fx2spirv.py`（DXC 编译 SPIR-V，
  参数打包进 `_c[]` 寄存器缓冲、`-fvk-invert-y`、lit()/alpha test 重实现）→
  `pack_effects.py` 打包进 `RA3EffectData.cpp`（检入，SPIR-V 共约 3.5MB）；运行期 `VK8_CreateProgram` 直接吃 SPIR-V。
- 动态编译的落地形态：运行期从磁盘加载 SPIR-V 覆盖内置数据（外部工具按设备编译）+
  本批的设备持久化 Pipeline Cache，构成"按设备编译一次、此后持久复用"。
  运行期直接 HLSL→SPIR-V 需要随游戏发行 DXC（几十 MB），暂不建议。

## 四、游戏内设置不生效：根因与修复

审计结论：Options.ini 的**键名读写一致**，问题全在"应用"半边。

1. **亮度（最高优先，已修）**：`W3DDisplay::setGamma` 窗口模式直接 return；非窗口走
   `GfxWrapper::Set_Gamma` 生成 ramp 后调用 `GfxDevice::SetGammaRamp`——**空桩**（gfx/gfx.h），
   且 caps 恒报支持全屏 gamma，两条路都死。修复：RA3 模式改走场景 grade
   （`RA3Render::setUserGamma`，把 D3D9 ramp 的 out=in^(1/g) 以中灰匹配折算成曝光乘数，
   叠加在地图 PostFX 的 grade 上），窗口/全屏都生效且不碰桌面；滑条即时生效（每帧 setSceneGrade 乘算）。
2. **提示延迟（已修）**：`ToolTipDelay` 只有写入者，无任何读取者。修复：Mouse::init 读回
   Options.ini 并设 `m_tooltipDelay`；RA3Options::save 即时 `TheMouse->setCursorTooltipDelay`。
3. **垂直同步**：设计上要重启（env 选 present mode），但界面无提示。已修：options.lua 在
   `afterRestart` 设置的下拉项上显示"（重启后生效）"。
4. **"鼠标灵敏度"实为滚屏速度**（GAME_MOUSE_SENSITIVITY → m_keyboardScrollFactor）：
   键值往返正确、生效也正确，是语义错位；本轮不改名（涉及 APT 文案），后续把标签改为"滚屏速度"。
5. **默认禁用的控件**（地形/模型细节、VoIP、遥测等）是设计如此（`.enabled=false`），不是故障；
   它们主导了"改了没反应"的观感。
6. 其余全部实测生效：分辨率、AA、画质预设+细节（GameLOD 立即重应用）、音量、经典鼠标、字幕、
   端口、LAN IP。

## 五、验证记录（本机，NVIDIA RTX 3070 / 驱动 8f14c000）

- `-ra3luatest`：66 通过 / 0 失败（INI 门禁、settings、options.lua 改动后）。
- headless 遭遇战 map_mp_2_feasel1 至第 60/90 帧：与改动前逐位一致；`[ra3only] no INI files` 0 条（改前 55 条）。
- 带窗口遭遇战：`pipeline cache: 1436252 bytes loaded`（第二次启动）→ `saved`（退出）；
  描述符复用与管线绑定去重开启后无异常。
