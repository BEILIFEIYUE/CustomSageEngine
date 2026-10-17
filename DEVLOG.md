# 开发日志：Zero Hour 64 位 + Vulkan 移植

这里按时间记录每次修改，写清问题、原因、改法和对应提交。计划和里程碑见 `64-bit-port-plan.md`，单个提交的完整说明用 `git log` 查看。

新条目追加在最上面。每条的格式：

- **现象**：看到了什么
- **原因**：查出来是什么
- **修改**：改了哪里
- **提交**：提交号
- **验证**：怎么确认修好了

---

## 当前状态（2026-10-16）

- 64 位 `generalszh.exe` 用 Vulkan 后端（我们自己构建的 `d3d8.dll`）可以进入主菜单。背景地图、单位、粒子、UI 和中文文字都正常显示，连续运行 60 秒不崩溃。
- 环境：MSVC + RTX 4070 Laptop。游戏数据是 BTpig 中文版 Generals Gold。
- 已知问题和待办见文末「待办」。

## 运行方法（每次测试都要满足）

1. **注册表**：x64 程序读取的是 32 位视图（`WOW6432Node`），里面必须有 Generals 和 Zero Hour 的 `InstallPath`。如果没有，双击导入 `build\generals-zh-registry.reg`。
2. **工作目录**：游戏默认会切换到 exe 所在的目录，那里没有 ZH 的 .big 文件。所以必须二选一：
   - 在 ZH 游戏目录里启动，并加上 `-useCwd`；
   - 或者用 `-setCwd "C:\personal\Command & Conquer Generals Gold\Command & Conquer Generals Zero Hour"` 直接指定目录。
3. 示例命令：
   `generalszh.exe -useCwd -win -xres 1024 -yres 768`
4. 诊断用的环境变量：

   | 变量 | 作用 |
   |---|---|
   | `VK8_TRACE_STDERR=1` | 把后端日志输出到 stderr |
   | `VK8_DUMP_FRAMES=30,120,300` | 把指定的帧存成 BMP |
   | `VK8_DUMP_TEXTURES=26` | 把指定格式（26 = A4R4G4B4）的纹理上传存成 raw 文件 |
   | `VK8_DUMP_DIR=<目录>` | 上面几种转储文件的输出目录 |

## 崩溃排查方法

- 崩溃信息写在 `文档\Command and Conquer Generals Zero Hour Data\ReleaseCrashInfo.txt`。
- 转储文件在同一目录的 `CrashDumps\` 下：小的是 `CrashMZ-*.dmp`，完整的是 `CrashFZ-*.dmp`。
- 可以用 Visual Studio 打开转储，符号路径设为 `build\verify-win64\GeneralsMD`（里面有 .pdb）。
- 也可以读小转储里的栈内存，用 `llvm-symbolizer` 配合 `generalszh.exe` 和 `.pdb` 解析出函数名。下面 2026-10-16 的两次崩溃都是这样定位的。

---

## 2026-10-16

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

- [ ] 进入游戏内（遭遇战 / 战役），检查地形、单位、阴影、水面的渲染。
- [ ] 渲染到纹理（目前直接丢弃画到非 backbuffer 的 draw）、立方体纹理、可编程着色器。
- [ ] 光照、雾。
- [ ] 指针截断警告：C4311 有 343 条，C4312 有 390 条，需要逐个排查，`WindowMsgData` 这类问题可能还有。
- [ ] 中间件：Miles（mss32）和 Bink 只有 32 位 DLL，需要 64 位替代方案。
- [ ] M4：CMakePresets 的 win64 预设和 `.vscode` 配置。
- [ ] M5：确定 DX8 移除的范围。
