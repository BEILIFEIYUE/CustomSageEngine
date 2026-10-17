# 内存子系统审计 — 2026-10-17

第二阶段（用 Rust 重写内存池子系统）的第 1 步产出：旧 C++ 内存子系统的**完整清单**。
内容包括文件、宏、类与 API、调用点、构建开关、运行期语义、线程模型和调试机制。
本文是后续设计（第 3 步）和"语义差异清单"的基准。确认之前不做任何删除或改动。

| 项目 | 状态 |
|---|---|
| 仓库 | `C:\personal\GeneralsGameCode`，分支 `hong` |
| 审计方式 | 静态审计（grep + 通读源码）；运行期计数留到第 4 步插桩实测 |
| 涉及文件 | 9 个实现/表文件（约 6,500 行）+ 2 个 CMake 文件 |
| 引擎调用面 | 约 2,100 处宏/API 使用，分布在 92 个包含 `GameMemory.h` 的文件里 |
| 结论 | 调用面集中在少数几个宏和 3 个全局函数上，可以用"同名宏 + C ABI 薄层"替换，引擎其余代码基本不用改 |

**阅读指引。** A 部分是文件清单，B 部分是宏和 API，C 部分是调用点统计，D 部分是运行期语义（必须保留的行为），
E 部分是线程模型，F 部分是调试机制及裁剪建议，G 部分是与任务书描述不一致的地方，H 部分是待确认事项。

---

## A — 文件清单

### A1. 将被替换并删除的文件

| 文件 | 行数 | 内容 |
|---|---|---|
| `Core/GameEngine/Include/Common/GameMemory.h` | 915 | 全部公开类型、宏、全局 `operator new/delete` 声明 |
| `Core/GameEngine/Include/Common/GameMemoryNull.inl` | 175 | `DISABLE_GAMEMEMORY` 时的空实现（宏退化为普通 `new/delete`） |
| `Core/GameEngine/Source/Common/System/GameMemory.cpp` | 3,626 | 池、DMA、工厂、全局 `operator new/delete`、W3D 池接口、调试与报告 |
| `Core/GameEngine/Source/Common/System/GameMemoryInit.cpp` | 150 | `MemoryPools.ini` 解析、`userMemoryAdjustPoolSize`、`userMemoryManagerGetDmaParms` |
| `Core/GameEngine/Source/Common/System/GameMemoryInitPools_GeneralsMD.inl` | 656 | 池参数表（Zero Hour） |
| `Core/GameEngine/Source/Common/System/GameMemoryInitDMA_GeneralsMD.inl` | 29 | DMA 7 级子池参数表 |
| `Core/GameEngine/Source/Common/System/GameMemoryInitPools_Generals.inl` | 660 | 原版 Generals 的池表；Generals 树已删除，**现为死文件** |
| `Core/GameEngine/Source/Common/System/GameMemoryInitDMA_Generals.inl` | 29 | 同上，**死文件** |
| `Core/GameEngine/Source/Common/System/GameMemoryNull.cpp` | 232 | `DISABLE_GAMEMEMORY` 路径的实现（ASAN 构建强制使用） |

### A2. 会被修改的构建文件

| 文件 | 位置 | 内容 |
|---|---|---|
| `Core/GameEngine/CMakeLists.txt` | 第 52–53、672–678 行 | 列出上述源文件，按 `RTS_GAMEMEMORY_ENABLE` 二选一 |
| `GeneralsMD/Code/GameEngine/CMakeLists.txt` | 第 47、643 行 | 已注释掉的旧引用，可一并清理 |
| `cmake/config-memory.cmake` | 全文 | 内存相关构建开关（见 C3） |

### A3. 相关但**不在删除范围**内的文件

| 文件 | 关系 | 处理 |
|---|---|---|
| `GeneralsMD/Code/GameEngine/Include/Common/CriticalSection.h` / `.cpp` | 定义 `TheDmaCriticalSection`、`TheMemoryPoolCriticalSection` 两个全局指针 | 新实现不再使用这两把锁；指针本身保留（其他代码可能仍会引用），第 6 步再决定是否移除 |
| `GeneralsMD/Code/Main/WinMain.cpp` 第 818–819、924–927、944–945 行 | 设置/清空两把锁；退出时调用 `debugMemoryReport`、`memoryPoolUsageReport` | 不改；靠同名 API 兼容 |
| `Core/Libraries/Source/WWVegas/WWLib/always.h` | WW3D 库自己的一份 `operator new/delete` 声明和 `W3DMPO_CODE` 宏 | 不改；依赖下面 3 个 W3D 池函数 |
| `Core/Libraries/Source/WWVegas/WWStub/wwallocstub.cpp` | 工具程序用的 W3D 池函数桩 | 不改 |
| `Tests/Google/Core/GoogleTestMain.cpp`、`Benchmarks/Google/Core/GoogleBenchmarkMain.cpp` | 测试/基准入口里设置两把锁 | 不改；新的对比基准可以挂在这套已有的 GoogleBenchmark 上 |

---

## B — 宏、类与 API 清单

### B1. 类声明宏（"glue"）

每个池化类在类体里写一个宏。宏展开后，类获得一个绑定到具名池的 `operator new(size_t, MagicEnum)`，
普通的 `new`/`delete` 被设为 protected 并在调用时报错。

| 宏 | 使用次数 | 展开结果 |
|---|---|---|
| `MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(Class, "Name")` | 526 | 第一次 `new` 时调用 `createMemoryPool("Name", sizeof(Class), -1, -1)`，即**从池表查参数后惰性建池** |
| `MEMORY_POOL_GLUE_ABC(Class)` | 30 | 抽象基类版本，不建池，只拦截错误的 `new` |
| `MEMORY_POOL_GLUE_WITHOUT_GCMP(Class)` | 2 | 不带 `getClassMemoryPool()`，由类自己提供 |
| `MEMORY_POOL_GLUE(Class, "Name")` | 0（只出现在注释里） | 用 `findMemoryPool` 查找已存在的池 |
| `MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(Class, "Name", init, ovf)` | 0 | 用代码里的固定参数建池 |
| `GCMP_FIND` / `GCMP_CREATE` | 宏内部使用 | 生成 `static getClassMemoryPool()`，用函数内静态变量缓存池指针 |
| `EMPTY_DTOR(Class)` | 137 | 给 glue 宏声明的 protected 虚析构提供空定义 |
| `W3DMPO_CODE(Class)`（在 `always.h`） | 81 | WW3D 库的池化宏，调用下面 B4 的 3 个函数，池名就是类名 |

glue 宏里的调试断言：池大小必须满足 `sizeof(Class) <= allocationSize <= sizeof(Class) + 16`
（`MEMORY_POOL_OBJECT_ALLOCATION_SLOP = 16`）。

### B2. 分配/释放宏

| 宏 | 使用次数 | 含义 |
|---|---|---|
| `newInstance(Class)` | 686 | `new(Class::Class_GLUE_NOT_IMPLEMENTED[, __FILE__]) Class` |
| `newInstanceDesc(Class, "tag")` | 1 | 同上，带自定义标签 |
| `deleteInstance(p)` | 477 | 内联函数：取出对象所属池 → 调虚析构 → `pool->freeBlock(p)`；`p` 为空时什么也不做 |
| `allocateBlock(tag)` / `allocateBlockDoNotZero(tag)` | 引擎外部 0 | 展开为 `allocateBlock[DoNotZero]Implementation(...)`，调试版带标签 |
| `allocateBytes(n, tag)` / `allocateBytesDoNotZero(n, tag)` | 引擎外部 6（3 个文件） | DMA 按字节分配 |
| `MSGNEW(tag)` | 112 | 调试版 `new(tag, 0)`，发布版就是 `new` |
| `NEW` | 约 630 | 同 `MSGNEW` 的无标签形式 |
| `MemoryPoolObjectHolder` | 70 | RAII 包装，析构时 `deleteInstance` |
| `STLSpecialAlloc` | 7 | STL 分配器接口，转发到 DMA |

### B3. 类和成员函数

**`MemoryPoolObject`**（所有池化类的基类）
- protected 虚析构；protected `operator new/delete`（调用即报错）。
- 纯虚 `getObjectMemoryPool()`，由 glue 宏实现。
- `static deleteInstanceInternal(MemoryPoolObject*)`。

**`MemoryPool`**（固定块大小的池）
- 分配：`allocateBlockImplementation`（清零）、`allocateBlockDoNotZeroImplementation`、`freeBlock`。
- 查询：`getPoolName`、`getAllocationSize`、`getFreeBlockCount`、`getUsedBlockCount`、`getTotalBlockCount`、`getPeakBlockCount`、`getInitialBlockCount`、`countBlobsInPool`。
- 回收：`releaseEmpties()`（释放完全空闲的 blob，返回释放的字节数）、`reset()`（释放全部 blob 后重新按 initial 分配）。
- 内部结构：一个池由若干 **blob**（一次系统分配的大块）组成，每个 blob 切成等长 block，空闲 block 串成单链表。

**`DynamicMemoryAllocator`（DMA）**（按大小分级的通用分配器）
- `allocateBytes[DoNotZero]Implementation(n)`：在 7 个子池里找第一个 `allocationSize >= n` 的；超过 1024 B 的请求走**原始系统分配**（`GlobalAlloc`）。
- `freeBytes(p)`：从块头取出所属池，原始块直接 `GlobalFree`。
- `getActualAllocationSize(n)`：返回实际块大小。字符串和 `Dict` 用它把容量撑满整个块。
- `debugIgnoreLeaksForThisBlock(p)`、`reset()`、`getDmaMemoryPoolCount()`、`getNthDmaMemoryPool(i)`。

**`MemoryPoolFactory`**（池注册表）
- `createMemoryPool(PoolInitRec*)`、`createMemoryPool(name, size, init, ovf)`、`findMemoryPool(name)`、`destroyMemoryPool`。
- `createDynamicMemoryAllocator`、`destroyDynamicMemoryAllocator`、`reset()`。
- `memoryPoolUsageReport(filename, FILE*)`。
- 调试：`debugMemoryVerify`、`debugIsBlockInAnyPool`、`debugGetBlockTagString`、`debugMemoryReport(flags, cpStart, cpEnd, fp)`、`debugSetInitFillerIndex`、`debugSetCheckpoint`、`debugResetCheckpoints`。

**`PoolInitRec`**：`{ poolName, allocationSize, initialAllocationCount, overflowAllocationCount }`。

### B4. 全局函数和变量

| 符号 | 说明 |
|---|---|
| `TheMemoryPoolFactory`、`TheDynamicMemoryAllocator` | 两个全局单例指针 |
| `initMemoryManager()`、`shutdownMemoryManager()`、`isMemoryManagerOfficiallyInited()` | 生命周期 |
| `preMainInitMemoryManager()`（static） | 第一次全局 `operator new` 时调用，在 `main` 之前就建好工厂和 DMA |
| `userMemoryManagerGetDmaParms`、`userMemoryAdjustPoolSize`、`userMemoryManagerInitPools` | 在 `GameMemoryInit.cpp` 里，读池表和 ini |
| 全局 `operator new/new[]/delete/delete[]`（含 sized delete、MFC 的 `(size_t, const char*, int)` 版本） | 全部转发到 `TheDynamicMemoryAllocator` |
| `createW3DMemPool`、`allocateFromW3DMemPool`（2 个重载）、`freeFromW3DMemPool` | 供 WW3D 的 `W3DMPO_CODE` 使用 |

---

## C — 调用点统计

### C1. 宏使用规模

见 B1/B2 表格的"使用次数"列。合计约 2,100 处，分布在 92 个包含 `GameMemory.h` 的文件里。
**这些调用点都不需要改**：新实现保留同名宏和同名类型，只换掉宏背后的实现。

### C2. 直接使用单例的地方（GameMemory 文件之外）

| 文件 | 次数 | 用途 |
|---|---|---|
| `Core/GameEngine/Source/Common/System/AsciiString.cpp` | 5 | `getActualAllocationSize`、`allocateBytesDoNotZero`、`freeBytes`、`debugIgnoreLeaksForThisBlock` |
| `Core/GameEngine/Source/Common/System/UnicodeString.cpp` | 4 | 同上（不含 ignore） |
| `Core/GameEngine/Source/Common/Dict.cpp` | 4 | `getActualAllocationSize`、`allocateBytes`、`freeBytes` |
| `Core/GameEngine/Source/GameNetwork/ConnectionManager.cpp` | 3 | `debugSetInitFillerIndex(m_localSlot)` |
| `Core/GameEngineDevice/Source/W3DDevice/GameClient/W3DDisplay.cpp` | 1 | `debugMemoryReport(REPORT_FACTORYINFO \| REPORT_POOLINFO, ...)` |
| `GeneralsMD/Code/Main/WinMain.cpp` | 2 | 退出时 `debugMemoryReport`、`memoryPoolUsageReport("AAAMemStats")` |
| `GeneralsMD/Code/Tools/WorldBuilder/src/WorldBuilder.cpp` | 4 | 检查点和泄漏报告 |
| `GeneralsMD/Code/GameEngine/Source/GameClient/GUI/.../MainMenu.cpp` | 1（已注释） | `prepareForMinSpecShutDown` |

### C3. 构建开关（`cmake/config-memory.cmake`）

| CMake 选项 | 默认 | 作用 |
|---|---|---|
| `RTS_GAMEMEMORY_ENABLE` | ON | OFF 时定义 `DISABLE_GAMEMEMORY`，改用 `GameMemoryNull.cpp`；ASAN 构建强制 OFF |
| `RTS_MEMORYPOOL_OVERRIDE_MALLOC` | OFF | 让 `malloc` 也走 DMA |
| `RTS_MEMORYPOOL_MPSB_DLINK` | ON | 原始 DMA 块加反向链接，释放更快 |
| `RTS_MEMORYPOOL_DEBUG` | ON | 只在 `RTS_DEBUG` 构建生效 |
| `RTS_MEMORYPOOL_DEBUG_CUSTOM_NEW` | ON | 调试版 `MSGNEW` 带标签 |
| `RTS_MEMORYPOOL_DEBUG_CHECKPOINTING` | OFF | 检查点历史 |
| `RTS_MEMORYPOOL_DEBUG_BOUNDINGWALL` | ON | 块前后的边界墙 |
| `RTS_MEMORYPOOL_DEBUG_STACKTRACE` | OFF | 分配栈回溯 |
| `RTS_MEMORYPOOL_DEBUG_INTENSE_VERIFY` | OFF | 每次操作后全量校验 |
| `RTS_MEMORYPOOL_DEBUG_CHECK_BLOCK_OWNERSHIP` | OFF | 校验块确实属于该池 |
| `RTS_MEMORYPOOL_DEBUG_INTENSE_DMA_BOOKKEEPING` | OFF | DMA 用量统计输出 |

我们的 x64 发布构建（`scripts/win64`）没有定义 `RTS_DEBUG`，所以**发布版里所有调试机制都没有编译进去**。

---

## D — 运行期语义（必须保留）

### D1. 池参数表

- **DMA 子池**（`GameMemoryInitDMA_GeneralsMD.inl`）：

  | 子池 | 块大小 | initial | overflow |
  |---|---|---|---|
  | `dmaPool_16` | 16 | 130,000 | 10,000 |
  | `dmaPool_32` | 32 | 250,000 | 10,000 |
  | `dmaPool_64` | 64 | 100,000 | 10,000 |
  | `dmaPool_128` | 128 | 80,000 | 10,000 |
  | `dmaPool_256` | 256 | 20,000 | 5,000 |
  | `dmaPool_512` | 512 | 16,000 | 5,000 |
  | `dmaPool_1024` | 1024 | 6,000 | 1,024 |

  启动时这 7 个子池就会全部预分配，按块大小乘以数量约 **46 MB**（不含块头开销）。

- **具名池**（`GameMemoryInitPools_GeneralsMD.inl`）：619 行，**617 个不同的池名**。
  - 重名两个：`WeaponBonusUpgrade`、`BoxPrototypeClass`。查找按顺序取第一条，第二条永远不会生效。
  - initial 合计 373,888 块。最大的是 `ShareBufferClass`（32,768 / 1,024）。
  - 表只给数量，**块大小来自 `sizeof(Class)`**，在第一次 `newInstance` 时由 glue 宏传入。
  - **池是惰性创建的**：某个类从没被 `new` 过，它的池就不存在，也不占内存。

### D2. `MemoryPools.ini` 覆盖

- 路径：`GetModuleFileName` 得到的 exe 所在目录 + `\Data\INI\MemoryPools.ini`。与当前工作目录和 `-useCwd` 无关。
- 时机：`main` 之前（在第一次全局 `operator new` 引发的 `preMainInitMemoryManager` 里），用 stdio 读取，不经过引擎的文件系统和 .big。
- 格式：每行 `名字 initial overflow`，用 `sscanf("%s %d %d")` 解析。以 `;` 开头的行跳过。解析不出 3 个字段的行忽略。
- 匹配：名字**不区分大小写**（`stricmp`），按顺序覆盖池表里的条目。
- 只覆盖具名池表，**不覆盖 DMA 表**。
- 文件不存在时静默跳过。

### D3. 建池时的参数处理

- glue 宏传入 initial = overflow = -1，表示"去表里查"。
- `userMemoryAdjustPoolSize` 只在 `initial <= 0` 时查表。表里查不到这个名字时，调试版 `DEBUG_CRASH`，发布版保持 -1。
- 查完后仍然 `initial <= 0 || overflow < 0` 的（即表里没有这个名字），调试版 `DEBUG_CRASH`，发布版**抛 `ERROR_OUT_OF_MEMORY`**。没有默认值：每个池化类都必须在表里有一行。
- 数量向上取整到 4 的倍数（`roundUpMemBound`，最小 4）。

### D4. 增长

- 池用完时，新分配一个含 `overflow` 个块的 blob。**是固定步长增长，没有上限**。
- `overflow == 0` 的池用完后抛 `ERROR_OUT_OF_MEMORY`（"不允许增长"）。
- 当前 blob 用完时，分配路径会**线性遍历全部 blob** 找空闲块；`findMemoryPool` 也是对链表线性查找（glue 宏用静态变量缓存了结果，所以只影响第一次）。
- 系统分配失败时抛 `ERROR_OUT_OF_MEMORY`，从不返回空指针。

### D5. 清零语义

- `allocateBlock` / `allocateBytes` 返回清零的内存。`DoNotZero` 版本不清零。
- **全局 `operator new` 走的是清零版本**（`allocateBytes`）。部分老代码可能依赖"new 出来的对象未初始化成员为 0"。新实现必须保持这一点，否则可能出现难查的 bug。

### D6. 统计

- 每池：used、total、free（= total − used）、peak、initial、blob 数。
- 工厂：已用字节和物理字节总量（`adjustTotals`）。
- `memoryPoolUsageReport(filename)`：把每个池的名字、initial、overflow、peak 等写成文本，用来**调出合适的 `MemoryPools.ini`**。这是 ini 机制的配套工具，必须保留，输出格式保持一致以便对账。

### D7. `reset()` / `releaseEmpties()`

- `MemoryPool::reset()`：释放全部 blob，重新按 initial 分配一个。由 `MemoryPoolFactory::reset()` 和 `DynamicMemoryAllocator::reset()` 调用。
- `MemoryPool::releaseEmpties()`：释放没有任何已用块的 blob。
- **实测：引擎里没有任何地方调用 `releaseEmpties()`，`MemoryPoolFactory::reset()` 在 GameMemory 文件外也没有调用者。** 两者仍按任务书要求保留并加单元测试，但它们不在任何热路径上。

### D8. 生命周期

- `main` 之前：第一次全局 `operator new` 触发 `preMainInitMemoryManager`，创建工厂、DMA，读 ini。
- 此后再调用 `initMemoryManager()` 会被忽略；`shutdownMemoryManager()` 也会被忽略（因为无法保证静态对象析构时不再用到内存）。所以**实际运行中内存管理器从不关闭**，进程退出时直接交还给系统。
- 两把临界区由 `WinMain` 在第 818–819 行设置。在这之前指针为空，`ScopedCriticalSection` 什么都不做，也就是**`main` 早期的分配没有加锁**（那时只有一个线程，所以没出问题）。

---

## E — 线程模型

### E1. 现有加锁方式

- 两把全局 `CriticalSection`：
  - `TheDmaCriticalSection`：包住 `DynamicMemoryAllocator::allocateBytesDoNotZeroImplementation` 和 `freeBytes`。
  - `TheMemoryPoolCriticalSection`：包住 `MemoryPool::allocateBlockDoNotZeroImplementation`、`freeBlock`、`releaseEmpties`、`reset`。
- DMA 分配会再进入子池的分配，所以**一次 `new` 要进出两把锁**。
- 所有池共用同一把锁，不同线程分配不同类型的对象也会互相阻塞。
- 每次分配/释放还会更新工厂级的统计计数，同样在锁内。

### E2. 会分配内存的线程（静态审计）

全局 `operator new` 被替换，所以**任何线程里的任何 `new`、`std::string`、STL 容器都会经过 DMA 和这两把锁**。

| 线程 | 来源文件 | 分配情况 |
|---|---|---|
| 主线程（游戏逻辑 + 渲染提交） | — | 绝大多数分配 |
| 纹理加载线程 `LoaderThreadClass` | `WW3D2/textureloader.cpp` | 后台读文件、解码，用 `new` 分配缓冲区和纹理对象，**与主线程跨线程分配/释放** |
| 鼠标动画线程 | `W3DMouse.cpp` | 动画光标轮询，少量 |
| 截图线程 | `W3DScreenshot.cpp` | 截图时分配图像缓冲区 |
| 音频回调线程 | `WWAudio/Threads.cpp`；x64 下为 `MilesEmulation.cpp` 的服务线程（WIP，未接入） | 播放结束回调里会碰引擎对象 |
| GameSpy 线程 ×5 | `GameNetwork/GameSpy/Thread/*.cpp` | 在线大厅、对战结果、Ping、好友、存储；大量 `std::string` 和消息队列 |
| FTP 下载线程 | `WWDownload/FTP.cpp` | 补丁下载 |
| 崩溃转储线程 | `MiniDumper.cpp` | 崩溃时才运行 |

**说明。** 这里是静态审计的结果，只能说明"哪些线程可能分配"。分配的频率和跨线程释放的比例要在第 4 步插桩后实测：
给每次 alloc/free 记录线程 ID，跑一局回放，统计每个线程的次数和跨线程释放次数。
任务书要求的"实测现有跨线程分配点"以第 4 步的数据为准。

### E3. 对新实现的约束

- 必须允许任意线程分配、任意线程释放（纹理加载线程分配、主线程释放的情况一定存在）。
- 不能依赖"`main` 之前没有锁"这种巧合；新实现从第一次分配起就要是线程安全的。

---

## F — 调试机制与裁剪建议

| 机制 | 开关 | 发布版 | 建议 | 理由 |
|---|---|---|---|---|
| 泄漏报告（`debugMemoryReport` + `REPORT_SIMPLE_LEAKS`） | `MEMORYPOOL_DEBUG` | 无 | **保留** | 任务书要求；WinMain 退出时使用 |
| 块标签（每块记录分配处的字符串） | `MEMORYPOOL_DEBUG` | 无 | **保留** | 泄漏报告靠它定位 |
| 边界墙（块前后写魔数，释放时检查） | `MEMORYPOOL_BOUNDINGWALL` | 无 | **保留** | 能查出越界写，代价可控 |
| 填充值（新块填固定值，释放后填垃圾值） | `MEMORYPOOL_DEBUG` | 无 | **保留** | 帮助发现使用未初始化/已释放内存 |
| `debugSetInitFillerIndex`（按玩家槽位换填充值） | `MEMORYPOOL_DEBUG` | 无 | **保留接口** | ConnectionManager 用来查联机不同步 |
| double-free / invalid-free 检测 | 部分在 `CHECK_BLOCK_OWNERSHIP` | 无 | **新增为调试版默认** | 任务书要求 |
| 检查点（`debugSetCheckpoint`，记录每块的分配/释放历史） | `MEMORYPOOL_CHECKPOINTING`，默认 OFF | 无 | **裁剪为简化版** | 只有 WorldBuilder 用；保留"两个检查点之间新增且未释放的块"这一种报告即可 |
| 栈回溯 | `MEMORYPOOL_STACKTRACE`，默认 OFF | 无 | **裁剪** | 依赖旧的 `StackDump` 32 位实现；需要时可用系统工具（如 ETW、Visual Studio 堆分析）替代 |
| 全量校验 `INTENSE_VERIFY` | 默认 OFF | 无 | **裁剪** | 由 Miri 和单元测试覆盖 |
| `INTENSE_DMA_BOOKKEEPING` | 默认 OFF | 无 | **裁剪** | 统计 API 已经能给出同样的信息 |
| `MPSB_DLINK` | 默认 ON | 有 | **裁剪** | 旧实现内部的数据结构细节，新实现不需要 |
| `MEMORYPOOL_OVERRIDE_MALLOC` | 默认 OFF | 无 | **裁剪** | 新的全局分配器本身就可以选择接管 `malloc`，不再需要这个开关 |
| `prepareForMinSpecShutDown` | 只有一处被注释掉的调用 | — | **裁剪** | 死代码 |
| `GameMemoryInit*_Generals.inl` | — | — | **删除** | Generals 树已移除，没有引用 |

---

## G — 与任务书描述不一致的地方

1. **池的数量**：任务书写"约 390 个池"，实际池表是 **617 个不同的名字**（619 行，2 个重名）。
2. **锁的数量**：任务书写"靠 `TheMemoryPoolCriticalSection` 全局临界区"，实际是**两把**：DMA 一把，池一把，一次全局 `new` 两把都要进。
3. **代表性容量**：任务书举例"ObjectPool 1500+256、Drawable 4096+32、Weapon 4096+32"，第 3 步会与表里的实际数值逐条核对，并以表为准。
4. **`reset()` / `releaseEmpties()`**：引擎里没有调用者（见 D7）。仍按要求保留。
5. **任务书没提到但必须保留的接口**：
   - WW3D 的 3 个池函数（`createW3DMemPool` 等，81 个类在用）；
   - `getActualAllocationSize`（字符串和 `Dict` 依赖它）；
   - `debugSetInitFillerIndex`；
   - `STLSpecialAlloc`；
   - 全局 `operator new` 返回清零内存这一行为。

---

## H — 待确认事项

1. **删除范围**：A1 中 9 个文件全部删除（含 2 个 `_Generals.inl` 死文件和 `GameMemoryNull.*`）？
   - `GameMemoryNull` 是 ASAN 构建的路径。新实现可以提供一个"直通系统分配器"模式来替代它，ASAN 构建照样可用。
2. **调试机制裁剪**：同意 F 表的建议（保留泄漏/标签/边界墙/填充值，新增 double-free 检测，简化检查点，裁剪栈回溯等）？
3. **全局 `operator new` 的清零语义**（D5）：默认保持清零。代价是每次 `new` 多一次 memset，第 5 步会给出开销数据，再决定要不要提供不清零的选项。
4. **重名池**：`WeaponBonusUpgrade`、`BoxPrototypeClass` 保持"第一条生效"，在差异清单里注明。
5. **线程实测**：同意在第 4 步插桩实测（E2 的说明）？
6. **备份位置**（第 2 步）：建议 `C:\personal\GGC-backup\memory-2026-10-17\`，保持原目录结构，另附 SHA-256 清单。
