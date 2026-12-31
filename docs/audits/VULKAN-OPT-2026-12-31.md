# Vulkan 后端：上传批处理、程序延迟释放、绘制状态去重（2026-12-31 第二批）

承接 [`RA3-DRIVEN-VULKAN-OPTIONS-2026-12-31.md`](RA3-DRIVEN-VULKAN-OPTIONS-2026-12-31.md) §3.2 的清单。
本文件记录这一批**先量后改**的结果、落地项与尚未动的项。改动全部在
`EngineCore/Libraries/Source/WWVegas/WW3D2/vulkan/`。

## 一、测量（RTX 4060 Laptop，驱动 8f14c000，1280x720 窗口，`map_mp_2_feasel1`）

用 `VK8_DRAW_STATS=1` 新增的诊断（每 300 次 present 输出一行）：统计 `DrawImpl` /
`DrawProgramImpl` 入口内的 QPC 时间。测得（改动前）：

| 项 | 数值 |
|---|---|
| 固定功能 draw | 约 119 次/帧，25–26 ms / 300 帧（35.8k 次）→ **0.72 µs/次** |
| 着色器程序 draw | 约 1100 次/帧，254–284 ms / 300 帧（300–341k 次）→ **0.84 µs/次** |
| 后端 draw 入口合计 | ≈ **1 ms/帧** |
| `cpu_draw`（-perfReport） | 17–21 ms/帧 |
| `cpu_views` | 14–18 ms/帧 |
| `cpu_shadows` | 10–13.7 ms/帧（其中主体是可见模型每帧一次的 `poseNow`，不透明路复用姿态只占 ~1 ms） |
| `cpu_ui` | 3.0–3.3 ms/帧（脚本 2.3–2.6 ms） |
| `gpu_frame` / `gpu_wait` | 4.4–6.8 ms / 2.9–5.1 ms |
| 帧率 | 43–50 fps，client_avg ≈ 20 ms |
| 启动到第 5 帧（含载图） | **10.77 s** |

结论：**vk8 每个 draw 的录制本身只占约 1 ms/帧**，清单 7–9（uniforms、viewport/scissor、顶点
缓冲去重）可挤出的总量很小；帧的 CPU 大头在红警 3 模型绘制准备（主要是阴影步骤里的姿态计算）
和界面脚本。GPU 只有 4–5 ms，`gpu_wait` 约等于上一帧的 GPU 时间（单帧在飞，acquire 前等
时间线信号量），所以清单 1（2–3 帧在飞）的收益约 3–5 ms/帧。

## 二、本批落地

### 2.1 纹理/缓冲区上传按批提交（清单 2）

`vk8_texture.cpp`：上传命令缓冲改为跨调用保持打开（`g.uploadOpen`），每个 mip/清屏/缓冲拷贝
记入当前批次，各用暂存缓冲里自己的一段（`StagingFor`）。只在三种情况下提交并等待
（`FlushUploads`）：暂存空间将满、需要读已上传内容之前（`BeginFrame`、`SetRenderTarget`、
`CopySceneColor/Depth`、`DrawImpl/DrawProgramImpl` 入口若仍有挂起批次）、销毁设备。
- `CreateTextureImpl` / `CreateSolidCube` / `CreateTargetImpl` 不再各自提交一次等待。
- `VK8_UploadBuffer` 同样改为记账；`WaitFrame(busy)` 仍保留（覆盖旧内容的帧先读完）。
- 效果：载图阶段几千次「提交 + 等 fence」变成按暂存容量分批（32–64 MB 级）的少数几次；
  实测启动到第 5 帧 **10.77 s → 7.38 s（-3.4 s）**。运行中仍有约 0.4 批/帧（动态纹理），与
  改前同量级的等待，总帧时间不变。
- `VK8_Diagnostics` 的 textures 行加了批次数（`uploads N in M batches`）。

### 2.2 `VK8_DestroyProgram` 不再 `vkDeviceWaitIdle`（清单 3）

`vk8_program.cpp`：销毁的程序进入 `g_retiredPrograms`（记录 `retireSerial = frameSerial +
(frameOpen ? 1 : 0)`，与纹理一致），在下一帧 `BeginFrame` 的 `CollectRetiredPrograms(false)`
里真正释放；`DestroyProgramPipelines` 也清掉已退休程序的管线（交换链重建时），`DeviceWaitIdle`
只在关闭时。地图切换/重载效果时不再整卡等 GPU 空闲。

### 2.3 绘制动态状态去重（清单 8、9 及顺带的视图绑定）

`vk8_draw.cpp` + `vk8_internal.h`：`SetViewportAndScissor`、`BindVertexBuffers`、
`BindIndexBuffer` 与上次记录值相同时跳过；`InvalidateDrawState()` 在每个渲染作用域开始
（`BeginScenePass` / `CompositeScene` / `ResumeWindowPass` / `SetRenderTargetImpl`）以及
各后处理专用 pass（`vk8_post.cpp` 的 RecordPass/outline/grade/copy、`vk8_streamline.cpp`）
结束时调用，同时清掉原有的 `boundPipeline/boundSet/boundStencil*` 复位。
- 实测 draw 入口时间基本不变（程序路径 0.84 → 0.78–0.86 µs/次），符合「总量只有 1 ms/帧」
  的预期；收益可以忽略，保留作为后续干净的基线。

### 2.4 诊断

`VK8_DRAW_STATS=1`（`vk8_core.cpp`/`vk8_draw.cpp`/`vk8_program.cpp`）：打开后每 300 次 present
向 stderr 写一行 `[vk8] draw stats ...`，含固定功能/程序两条路径的调用数、耗时、单次耗时与
上传批次数。默认关闭。

## 三、验证

- `scripts/win64/build-all.sh`：通过，vk8 无新警告。
- `scripts/win64/smoketest.sh`：**ALL CHECKS PASSED**（含 RTT、清屏矩形、深度/模板、纹理上传）。
- `-headless -ra3luatest`：**66 passed, 0 failed**。
- `-headless -quickstart ... -ra3skirmish map_mp_2_feasel1 -testQuitAtFrame 60`：正常退出。
- 窗口遭遇战 1280x720 跑 330 逻辑帧：无报错，`[perf]` 各项与改前同量级（client_avg ≈ 20–21 ms）；
  `VK8_DUMP_FRAMES=150` 抓帧目视正常（地形/水面/建筑/雷达/建造栏）。
- 启动到第 5 帧计时：改前 10.77 s，改后 7.38 s。

## 四、还没动的项（按实测收益）

1. **清单 1：2 帧在飞（当晚已落地，见 §五）**。收益 ≈ 去掉 `gpu_wait` 3–5 ms/帧（最低 16.7 ms 的 60 Hz 下能从 45 帧
   推到 60 帧）。工作量与风险：`sceneImage/depthImage/motion/msaa/msaaDepth`、TAA 历史两张、
   SMAA 两张、outline、velocity、upscale 输出、bloom 6 张 + gradeSource、post 的固定描述符集、
   每帧一个上传环切片（64 MB×2 或分片）、每槽一份固定功能/程序描述符池、命令缓冲、退休列表、
   时间线等待值都要按槽复制；TAA 历史与 FSR/DLSS/Streamline 的帧序假设也要重新核对。
   工程量约等于把 `vk8_post.cpp`（2000 行、约 130 处单实例引用）和 `vk8_core.cpp` 帧路径
   过一遍，建议单独一轮做，并配像素对比验收。
2. **阴影步骤 CPU（10–13 ms/帧）**：实测主要在 `RA3ModelDraw::renderShadowCasters` →
   `render(RENDER_SHADOW)` 里的 `poseNow()`（本帧第一次渲染的模型都在这里摆姿态，不透明路
   直接复用），其次是逐模型 `modelInView`/`RA3Render::draw` 的分件筛选。这和 DEVLOG 待办里
   「阴影步骤只画影子能落进画面的模型 / CastShadow」是同一块，属引擎侧，不是 vk8 后端。
3. **界面脚本 2.3–2.6 ms/帧**（`cpu_ui_scripts`）：独立的一块，未查。
4. 清单 4（PassBarrier 逐资源）、5（MSAA 解析次数）、6（BindSceneView 双缓冲）：
   GPU 目前 4–5 ms、非瓶颈，收益接近 0，且 5 在本机 MSAA 默认关闭（`VK8_ALLOW_MSAA`）。
5. 清单 7（DrawUniforms 1840 B 每 draw 重建）：`DrawImpl` 总共 0.72 µs/次，其中固定功能只占
   1/10 的调用量，优化空间 < 0.1 ms/帧；不值得动。

## 五、补记：2 帧在飞（清单 1，同一天晚些时候）

### 5.1 做法（GPU 侧仍逐帧串行，CPU 不再等 GPU）

不复制任何场景/后处理目标，只把「CPU 录帧要独占的东西」分成两份（slot，`State::slotCount` 默认 2，
`VK8_FRAMES_IN_FLIGHT=1|2` 可强制；upscaler 不是 TAAU、开帧生成或 Streamline 参与时自动退回 1）：

- 每个 slot：命令缓冲（`commandBuffers[slot]`）、acquire 信号量（`acquireSem[slot]`）、上传环的一半
  （64 MB 分两半，`ringBase`/`ringCapacity`）、固定功能与程序路径各自的描述符池
  （`descriptorPools[slot]`、`g_pools[slot]`）；`beginFrame` 用的 slot 是 `nextSlot`，提交时记
  `slotSerial[slot] = serial` 并轮转。
- `BeginFrame` 只等**本 slot 上一帧**（serial S−2）完成，不再等上一帧（S−1）：`WaitFrame` 记
  `completedSerial`；纹理/缓冲/程序回收改为 `retireSerial <= completedSerial`（`CollectRetired*`）。
- `PresentImpl` 的等待信号量换成 `acquireSem[slot]`，时间线信号量（每帧一个值）不变。
- GPU 帧间顺序：每帧命令缓冲开头一条 `ALL_COMMANDS / MEMORY_READ|WRITE` 的全量内存屏障，把本帧
  所有命令排在「同一队列里它之前提交的所有命令」（即上一帧，不管在哪个 submit）之后。Vulkan 的
  pipeline barrier 第一作用域覆盖同队列里 submit 序在它之前的所有命令，因此共享的目标/历史/环
  数据不再需要每张图单独审 barrier；GPU 工作仍是逐帧串行（实测只占 3–5 ms，不是瓶颈），
  CPU 则不再等 GPU。
- 上传：`FlushUploads` 改为**只提交不等待**（`WaitUploads` 在复用暂存/命令缓冲、销毁前才等），
  否则录帧中途的推送上传会把「等上一帧」又带回来（实测日志里的 `fixed-function` 单次耗时
  从 2–3 µs 回落到 0.78 µs，说明原先那部分就是等待被记在了 draw 入口里）。
- GPU 计时器（`-perfReport`）每个 slot 一套查询池与标记，读的是该 slot 上一帧。
- 目标重建（MSAA、TAA/SMAA/outline/velocity/upscale/hudless/bloom/grade）在真正销毁/重建前
  `WaitAllFrames()`（`WaitFrame(g.frameSerial)`），因为别的 slot 可能还在用旧图。

### 5.2 实测（1280x720，`map_mp_2_feasel1`，330 逻辑帧，`-perfReport 120`）

| 项 | 改前（1 帧在飞） | 改后（2 帧在飞） |
|---|---|---|
| client_fps | 45–50 | **61–64**（`summary` 62.5） |
| client_avg | 20–21 ms | **15.1–15.6 ms** |
| gpu_wait（BeginFrame 等的） | 2.9–5.1 ms | **0.02–0.05 ms** |
| gpu_frame | 4.4–6.8 ms | 2.8–4.7 ms |
| VK8_FRAMES_IN_FLIGHT=1 对照 | — | 49.9 fps，client_avg 19.1 ms，gpu_wait 2.6–3.6 ms（与改前一致） |
| 启动到第 5 帧 | 7.3 s | 7.3 s（不变） |

### 5.3 验证

- `build-all.sh` 通过；`smoketest.sh` 两种模式（默认 2 / `VK8_FRAMES_IN_FLIGHT=1`）均
  **ALL CHECKS PASSED**（诊断里 `frames in flight : 2`）。
- `-headless -ra3luatest` 66/0；headless 遭遇战 60 帧正常。
- 窗口 1280x720：`-aa none/fxaa/smaa/taa` 各抓第 150 帧目视正常；TAA 跑 480 逻辑帧（63 fps）
  抓第 450 帧正常；`VK8_AA_CYCLE=30` 跑 300 帧（运行中反复重建/销毁各 AA 目标）无崩溃。
- 抓帧（`VK8_DUMP_FRAMES` 的同步读回）在 2 帧在飞下工作正常。

## 六、阴影步 / poseNow 插桩与 getenv 修复（同一天，清单 2 的后续）

### 6.1 插桩（`CSE_RA3_DRAWSTATS=1`）

`RA3Render.h/.cpp` 新增 `RA3DrawStats`（QPC 记时，默认一次 `enabled()` 判断即返回；每 150 帧向 stderr
打三行 `[ra3ds]`，单位 ms/帧，括号内为每帧调用次数）。打点位置：

- `RA3Shadows::render`：`total` / `terrain`（`drawShadowCasters`）/ `models`（`renderShadowCasters`）；
- `RA3ModelDraw::renderShadowCasters` / `renderPass`：每模型 `render()`、`modelInView`、`RA3Render::draw`、
  以及 `RA3GhostSnapshot::renderShown`（雾中快照）；
- `RA3Render::drawPart`：`part`（整段）、`part_submit`（`DrawProgram`）；分阴影/不透明两套计数；
- `RA3ModelDraw::poseNow`：`init`（运行时初始化、挂件切换、进入状态特效）/ `states`（`updateStates`）/
  `anim`（`animstep` 动画时钟与状态切换、`recoil` 后坐力；`flag`、`loop` 两段细分；`soundfx` 音效与 FX 事件；
  `script`＝`RA3DrawScripts::run` 的 Lua）/ `prep`（世界变换、炮塔/轮子/聚光等控制）/ `compute`（`pose()` 骨骼
  变换）/ `post`（履带、粒子、混合、缩放）。

### 6.2 细分结果（1280x720，`map_mp_2_feasel1`，插桩时）

| 项 | ms/帧 | 说明 |
|---|---|---|
| `shadow.total` | 7.90 | 与 `-perfReport` 的 `cpu_shadows` 一致（7.88–7.92） |
| `shadow.terrain` | 0.14 | 地形阴影投射者 |
| `shadow.models` | 7.66 | 其中 **`ghost` 2.78（470 个快照 piece/帧）**，`modelrender` 4.79（330 个模型/帧） |
| `modelrender` | 4.79 | `pose` 2.86 / `view` 0.01 / `draw` 1.84 / 其它 0.08 |
| `pose.total` | 2.85 | init 0.03 / states 0.13 / **anim 2.37** / prep 0.12 / compute 0.03 / post 0.15 |
| `pose.anim` | 2.37 | animstep 0.06 / **recoil 2.19（flag 2.18 + loop 0.02）** / soundfx 0.04 / script 0.00 |
| `part`（阴影 + 不透明） | 4.33(813) + 1.45(238) | 提交 `part_submit` 只占 0.53 + 0.17；**准备 ≈ 5.1 ms/帧**，每次约 4.8 µs |
| `opaque` | draw 1.44 / ghost 0.06（7 piece） | 不透明 pass 基本不画快照 |

**最大发现**：`poseNow` 里 `modelRecoilFix = ... && !(getenv("CSE_RA3_MODEL_RECOIL_TREAD_FX_OLD") && ...)`
是**每模型每帧一次未缓存的 `getenv`**；Windows UCRT 的 `getenv` 本机实测约 **6.9 µs/次**，330 个模型 × 6.6 µs
≈ **2.2 ms/帧**，占当时阴影步的 28%、总帧时间的 14%。其余 `getenv` 在本文件里大多已是 `static const`，
只有这几处漏了。

### 6.3 修复与复测

把热路径上的环境变量判断缓存为 `static const`（环境变量均为启动期配置，与文件内其他开关写法一致）：
`modelRecoilFix`、`cc3TiberiumRenderOn`、`drawSmoothDecalR3On`、连接线开关、`RA3LaserDraw` 的
`rauStreamSlave`/`laserRangeGate`、`RA3Shadows` 与 `RA3WaterRender` 的 `tibRenderOld`。
默认行为不变（不设这些变量时全为 false）。

| 项 | 修复前 | 修复后 |
|---|---|---|
| `shadow.total` / `cpu_shadows` | 7.90 | **5.40–5.60**（结构：terrain 0.14 + ghost 2.79(470) + modelrender 2.54(330)） |
| `pose.total` | 2.85 | **0.62**（init 0.03 / states 0.12 / anim 0.16 / prep 0.12 / compute 0.03 / post 0.14） |
| `modelrender` | 4.79 | 2.54（pose 0.62 / view 0.01 / draw 1.83） |
| `part` 准备 | ≈5.1 | **≈5.1（未变）**：阴影 4.34(813) 中 prep≈3.83 + submit 0.51；不透明 1.43(238) 中 prep≈1.26 + submit 0.17 |
| `client_avg` / fps | 15.1–15.6 ms / 61–64 | **12.8–13.3 ms / 70–72 fps**（`-perfReport`，`VK8_DRAW_STATS` 关） |

验证：`smoketest.sh` ALL CHECKS PASSED；`-headless -ra3luatest` 66/0；窗口 330 逻辑帧正常；插桩开关的
开销可忽略（开/关时 `cpu_shadows` 5.4–5.6 一致）。

### 6.4 下一步（按 6.2 的数）

1. **`drawPart` 准备 ≈ 5.1 ms/帧、1051 次/帧、4.8 µs/次**（提交只有 0.6 µs）：`findParam` 对
   `e.params[i].name` 的线性 `_stricmp` 扫描（每次 `drawPart` 十几次：team、Tint、环境、点光、骨骼、
   sampler 名…）、`applyEnvironment`/`applyPointLights`、`passStates` 状态表达式、`program(e,vs,ps)` 与
   顶点布局每帧重建。可在解析时段把 name→param 索引、technique/pass、静态寄存器复位值、顶点布局缓存到
   part/effect 上，每帧只写变化量。
2. **雾中快照在阴影步 2.79 ms（470 piece/帧）**：同一帧不透明 pass 只画 7 个 piece——阴影裁剪用
   `modelInView(..., sidesOnly=true)`（不裁近/远平面）且光锥覆盖比屏幕大，绝大多数快照的阴影落在画面外。
   先确认原版是否让雾中快照投影，再按相机视锥预筛（或直接跳过快照的阴影），预计可省 2 ms 以上。
3. 之后阴影步 ≈ 5.6 → 约 1–1.5 ms 量级，CPU 帧 ~13 ms → ~9–10 ms；`ui_scripts` 2.1 ms 再排后面。
## 七、drawPart 预解析缓存（2026-12-31，未推送）

目标：6.4 第 1 项——`drawPart` 准备 ≈5.1 ms/帧（1051 次/帧，4.8 us/次）。全部在
`RA3Render.cpp`，行为不变（同样的参数、同样的绑定，只是不再每帧重新解析）。

### 7.1 改动

1. **findParam 按 effect 索引**（`EffectParams`/`paramsOf`）：效果是进程级静态表，首次访问时把
   name/bind/semantic 建成三个哈希表（insert 保留首个，与线性扫描的"返回第一个匹配"一致；
   bind 是 strcmp 精确匹配，name/semantic 是 _stricmp）。多条件查询（无调用点使用）保留原扫描。
   `Registers::value`、`setConstant`、状态表达式、`EffectDraw` 的查找全部受益。
2. **applyEnvironment 的参数集按 effect 一次解析**（`EnvironmentParams`/`environmentParams`）：
   ~25 个 Sas.*/Terrain.*/WW3D.* 参数指针（含 3 组 DirectionalLight_<n>_Color/_Direction）一次性
   解析，之后每部分只写寄存器。未命中的参数同样缓存（与原来"找不到就不写"一致）。
3. **顶点布局 + 程序按 (effect, vs, ps) 一次构建**（`Part::DrawCache`）：shader 输入到网格元素的
   映射（含 2 骨骼 p1/n1 绑定）与 `program(e,vs,ps)`（原来每次 snprintf + map<string> 查找）只建
   一次，之后拷贝。覆盖 effect 与 part.effect 不同（override）的情况（effect 在键里）。
4. **网格纹理常量到 sampler 的匹配按 effect 索引**（`samplerForTexture`）：原来每个纹理常量对
   sampler 名线性 _stricmp，现在一次哈希查表。
5. **sampler 的引擎绑定与 fallback 按 (effect, sampler) 一次解析**（`bindKind`/`SamplerStatics`/
   `samplerTable`）：bind 地址的 strcmp 链变成枚举 switch（新增 `BIND_DEPTH_TEXTURE`，与原来
   drawPart 里的 `WW3D.DepthTexture` strcmp 等价）；fallback 纹理名（Recolor/HC/Normal/Bump/Spec）
   的子串扫描一次完成。`environmentTexture` 重构为 `bindKind` + `environmentTextureByKind`
   （terrain/EffectDraw 等其余调用点行为不变）。
6. **drawPart 的寄存器缓冲复用**（`reusedRegisters`）：原来每次构造 `std::vector<float>`（每部分
   一次堆分配），渲染单线程、不递归、DrawProgram 返回前已把寄存器拷进上传环，可复用。

### 7.2 实测（crush 场景 1280x720 窗口，CSE_RA3_DRAWSTATS=1，rdtsc 相对占比定位）

准备阶段细分（改动前 -> 后，相对单位，1 单位约 2.6 ns）：env 554 -> 92；kloop 255 -> 180；
samp 387 -> 约 350；states 36 -> 37（passStates 的字面量状态解析不是瓶颈，未动）；pick 202、
team/world/tail 基本不变。

| 项 | 6.3 后 | 本轮 |
|---|---|---|
| `part` 准备（阴影 809 + 不透明 243 次） | ≈5.09（3.83 + 1.26） | **≈2.95（2.13 + 0.82，-42%）** |
| `shadow.total` | 5.40 | **4.13**（terrain 0.14 + ghost 1.70(463) + modelrender 2.12(337)） |
| `modelrender`（pose/view/draw） | 2.54 | 2.12（pose 0.83 / view 0.01 / draw 1.21） |

注：ghost 一项帧间波动较大（1.7-2.8），以 6.4 第 2 项（快照阴影裁剪）单独处理。

### 7.3 验证与备注

- `smoketest.sh` ALL CHECKS PASSED；`-ra3luatest` 66 passed / 0 failed；`VK8_DUMP_FRAMES=200`
  抓帧目视正常（地形/水面/建筑/队伍色/雷达/HUD）。
- `-perfReport` 在窗口模式下卡在进局前（K=1 同样，回退本轮改动后同样）：既有环境问题，与本轮
  无关；fps 对比暂以 `[ra3ds]` 数据为准。
- 剩余的准备开销：texture(asset) 的 map 查找（每部分每 sampler 一次，可缓存但需处理纹理回收
  失效，本轮未做）、`pick`/`regs.value`、`passStates` 表达式、提交本身（0.52 ms）。

### 7.4 下一步

1. **快照阴影裁剪**（6.4 第 2 项，ghost 1.7-2.8 ms）。
2. 之后 `ui_scripts` 2.1 ms；再往后按 6.4 第 3 项。
## 八、快照阴影裁剪（2026-12-31，未推送）

目标：6.4/7.4 第 2 项——雾中快照（RA3GhostSnapshot）的阴影 1.7-2.8 ms/帧（约 463 piece/帧，
而相机里真正可见的只有个位数）。

### 8.1 原因与方案

阴影正交盒由相机视锥的地面投影撑出（RA3Shadows.cpp 的 ground(CORNERS)），覆盖整个相机地面
区域；快照的阴影视锥剔除又只测 4 个侧面（sidesOnly），于是地图上任何被雾记住的快照只要落进
这个大矩形就画阴影——多数从未被看见。普通模型不受此影响：doDrawModule（置 m_visibleFrame）
只对相机视区选出的 drawable 调用（RA3View.cpp 的 drawDrawableCallback/drawInRingCallback），
即普通模型本来就是"相机可见才投影"。

方案：与普通模型对齐——RA3ModelDraw::renderPass 记录场景 pass 的相机 view（静态
s_cameraView/s_cameraViewValid，至多落后一帧），RA3GhostSnapshot::drawPieces 在阴影 pass 对每
个 piece 先做相机视锥完整 6 面剔除（modelInView，radius*1.5+10 的裕量吸收一帧相机移动）。
相机不可见的快照不再投影；首帧无相机 view 时跳过（与旧画面无可感知差异）。

### 8.2 实测（crush 场景 1280x720 窗口，CSE_RA3_DRAWSTATS=1，两次运行）

| 项 | 7.3 后 | 本轮 |
|---|---|---|
| `shadow.ghost` | 1.70(463) | **0.06(0-1)** |
| `shadow.total` | 4.13 | **2.29-2.42**（terrain 0.14 + models 2.07-2.18） |
| 阴影 piece 数 | 463 | 0-1（与不透明 pass 的可见快照一致；不透明计数含反射 pass 重复计数） |

### 8.3 验证与备注

- smoketest ALL CHECKS PASSED；ra3luatest 66/0；VK8_DUMP_FRAMES 抓帧目视正常。
- 已确认 draw->draw()（内部 doDrawModule）只对相机视区的 drawable 调用（RA3View.cpp），故本
  轮剔除与既有普通模型行为一致；边缘情形（视锥外高物的影子探进画面）与普通模型同等受限。
- 剩余阴影步 ≈2.3 ms：models 2.1（其中 part 1.16 + pose 0.8 + submit 0.23）、terrain 0.14。

### 8.4 下一步

1. `ui_scripts` 2.1 ms（6.4 第 3 项）；阴影步剩余部分与 7.3 列出的 texture(asset) 查找等。
## 九、勘误与收尾（2026-12-31，未推送）

### 9.1 七章的回归：sampler 表没建就用了（462c1de8b 修复）

7.1 第 5 条的最后一次微调（`samplerTable` 把 map 查找挪出 sampler 循环）引入回归：新函数只把
vector resize 出来就返回，原来 `samplerStatics` 的惰性构建被挪丢，全表条目停留在默认值
（bind=BIND_NONE、fallback=0）。后果：引擎绑定纹理（阴影图/迷雾/环境/云）全部不绑，mesh 未
提供纹理时的 fallback 全部失效——"Recolor/HC" 队伍色 sampler 拿到白色默认纹理，模型队伍色
异常。当时只跑了统计基准与测试，没有做最终目视检查，漏掉了。

修复：构建循环并回 `samplerTable`（每个 effect 首次绘制时一次建全表），无用的 built 字段删除。
抓帧确认队伍色、地形、水面、迷雾恢复。教训：**纹理/绑定类改动收尾必须抓帧目视**，性能基准
和 66 项 Lua 测试都不覆盖画面。性能无回退（part 1.21/1.06 -> 1.24/1.07，噪声内）。

### 9.2 `ui_scripts` 勘误：不是热点，该项撤销

6.4 第 3 项"ui_scripts 2.1 ms"为陈旧数据。-perfReport 现在窗口遭遇战可正常跑（此前的卡住未再
复现），实测：对局 `cpu_ui_scripts=0.03` ms/帧，主菜单 shell（CSE_PERF_SHELL=1）0.15-0.16 ms。
打点本身正确（RA3AptRender.cpp 1289 的 PartScope 包住 ui->update）。当时的 2.3-2.6 ms 应是把
垂直同步等待计入了（shell 测量里 cpu_ui=16.4 ms 但 gpu_ui=3.66，帧被 60 Hz pacing 限住）。

### 9.3 纹理查找改哈希表（a2fb1117c，无可测收益，保留）

`g_textures`/`g_textureSizes` 由 std::map 改 std::unordered_map（指针键无序，失效路径
forgetMapAssets 的边走边删与关机清空对哈希表同样成立）。实测 part 段无变化：这些 map 查找
实际开销比预计小。保留（等价代码 + O(1) 查找）。

### 9.4 当前画像与剩余项（perfReport 600，crush 1280x720 窗口）

对局 client_avg=7.27-7.59 ms（fps 117-123，未锁 60）；gpu_frame=1.29，gpu_wait=0.06。
CPU: views 5.94-6.13（shadows 2.32 + water 1.09-1.16 + models 0.71-0.85 + terrain 0.24-0.26 +
particles 0.2-0.3）、rest 1.0-1.1、ui_scripts 0.03。

阴影步（[ra3ds]）2.3 ms：part 1.2 + pose 0.8-0.9 + submit 0.23 + terrain 0.14 + ghost 0.07。
后续若再挖：water 1.1 ms（未查过）、阴影 pose 的 post/anim 细项、rest 1 ms。收益都在
0.5 ms 量级以下，属边际优化。
## 十、水面反射剔除（2026-12-31，未推送）

目标：9.4 剩余项里最大的一个——`cpu_water` 1.1 ms（从未查过）。先量后改：临时 rdtsc 分段
（waves / reflTerrain / reflModels / reflParticles / underCopy / areas，crush 不适用——场景
38 帧即 quit，改用纯遭遇战跑 timeout），测得 **reflModels 占水面时间 78%**：512x512 反射目标
把所有相机可见的 drawable 整个镜像重画（阴影步的教训相反：这里没有"相机可见才画"的把关缺失，
缺的是"镜像是否落在可见水面上"的把关），而水的 shader 只在可见水面的像素上采样反射图。

### 10.1 方案与实现

`RA3WaterRender::reflectionHitsVisibleWater(center, radius)`（RA3WaterRender.h/.cpp）：
`draw()` 在开始画反射目标前记录探头状态（相机 eye、主 viewProj、反射平面高度 reflHeight）；
测试时把物体包围球镜像到水面（中心与 4 个水平极端点 + 镜像球最低点共 5 点），从相机 eye 到
各镜像点连线，与水面平面的交点必须同时满足：落在某水面区域的 mask（`Area::inside`，8 单位
方格，本身保守）内，且在主相机视锥内（viewProj 点测试，xy 留 1.1 倍裕量、z 留 0.1）。任一点
通过即画，全部失败则整个 drawable 跳过反射绘制（不透明与混合两个 pass 都过同一测试）。
相机在水下/无反射本帧时一律放行；`CSE_RA3_REFLECTION_CULL=0` 关闭。
`RA3ModelDraw::renderReflection` 在循环里用 `Runtime` 的模型包围球（radius x1.25+10 裕量，
与 modelInView 的裕量一致）做探头。快照的 `drawPieces` 本就有镜像视锥剔除，未动。

### 10.2 实测（feasel1 遭遇战 1280x720 窗口）

rdtsc 相对占比：reflModels 238879 -> 55634-58546（-76%），其余段不变；水面总时间约 -60%。
perfReport（600 帧）：`cpu_water 1.09-1.16 -> 0.41 ms`（-63%，与分段预测一致）；gpu_water
1.11 不变（GPU 侧的反射目标绘制本来就便宜，省的是 CPU 的镜像重画）。

### 10.3 验证与备注

- smoketest ALL CHECKS PASSED；ra3luatest 66/0；`VK8_DUMP_FRAMES=200` 抓帧目视正常；
  开关剔除的沿岸基地（三面环水，必过测试）crop 对比一致——它的反射没有被误删。
- 跨 run 像素对比不可靠（浪的相位随墙钟时间变化，同设置两次 run 的水面差异与剔除效应同量级），
  目视 + 计时是本轮的依据。
- 过程事故（自查自纠）：删临时打点时把 RA3WaterRender.cpp 截断到 `} // namespace`（两轮
  python 行过滤叠加：第一轮删掉了作为第二轮 skip 终点的 `#define` 行，第二轮 skip 到 EOF）。
  从 HEAD 版本重建尾部并重放剔除改动（无打点版），重建后构建 0 错、基准与抓帧复测通过。
  教训：批量删行后必须立即 `git diff` 检查行数与结构，不能只看"关键字没了"。

### 10.4 剩余

- `ui_scripts` 在 600 帧整局跑里又出现 2.15 ms（9.2 勘误时对局只有 0.03）：此局 fps 97 未锁，
  疑似退局后的 shell APT 界面（另一条路径），待下次单独测量确认，不影响本轮结论。
- 水面其余段（waves 5.4%、terrain 反射 5.7%、underwater+copy 6.1%、areas 4.9%）都在
  0.05-0.07 ms 级，不值得再挖。
