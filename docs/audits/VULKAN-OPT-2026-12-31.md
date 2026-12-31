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

1. **清单 1：2 帧在飞**。收益 ≈ 去掉 `gpu_wait` 3–5 ms/帧（最低 16.7 ms 的 60 Hz 下能从 45 帧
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
