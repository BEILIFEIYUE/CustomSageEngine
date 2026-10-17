# 变更记录 — 2026-10-17：清理指针截断警告

64 位下指针是 8 字节，而 `int`/`long`/`DWORD` 仍是 4 字节。原代码有很多地方把指针塞进 32 位整数（或反过来），编译器报 C4311/C4312/C4302。大部分只是"把小整数借指针位置存一下"，不出问题；但其中有几处会把真正的指针截掉高 32 位，在 64 位下是实打实的 bug。

| 项目 | 改之前 | 改之后 |
|---|---|---|
| C4311（指针 → 整数截断） | 130 | **0** |
| C4312（整数 → 更大的指针） | 169 | **0** |
| C4302（截断） | — | **0** |
| C5055（枚举和浮点运算，与指针无关） | 96 | 96（不在本次范围） |
| 涉及文件 | | 67 个，+271 / −221 行 |
| 从零完整编译 | | 95 秒，`build ok`，16 个产物全部 x64 |
| 冒烟测试 | | ALL CHECKS PASSED |
| 回放 `test1.rep` | | 80 秒，对局画面、音乐、音效正常 |

---

## 一、真正的 bug（64 位下会出错）

| 位置 | 问题 | 改法 |
|---|---|---|
| **WWAudio 声音句柄**（`AudibleSound.h`、`soundhandle.h`、`sound2dhandle`/`sound3dhandle`/`soundstreamhandle`） | `MILES_HANDLE` 是 `unsigned long`（4 字节），`Set_Miles_Handle(uint32)` 把 `HSAMPLE` 指针截成 32 位再转回去，高位丢失后就是野指针 | `MILES_HANDLE` 改为 `uintptr_t`，各 `Set_Miles_Handle` 参数改为 `MILES_HANDLE` |
| **WWAudio 采样用户数据**（同上 + `WWAudio.cpp`） | 把 `AudibleSoundClass*` 存进 Miles 的用户数据槽，而 Miles 接口规定这个槽是 `S32`（4 字节），读回来的对象指针是错的 | 新增按"Miles 句柄 + 索引"查找的旁路表 `WWAudio_Set/Get_Handle_User_Data`（`soundhandle.cpp`，带互斥锁），不再经过 Miles 的 32 位槽 |
| **WWAudio 事件参数**（`SoundSceneObj.h`、`SoundScene.cpp`） | `On_Event(..., uint32, uint32)` 用来传监听者和声音对象的指针 | 参数改为 `uintptr_t` |
| `GadgetListBox.cpp` `GLM_GET_SELECTION` | 多选列表把 `Int*` 指针写进一个 `Int` | 改为写到调用方传入的 `Int*` 变量里（多选调用方本来就传 `&Int*`），加注释说明 |
| `thread.h/.cpp` | 线程句柄存在 32 位整数里 | 改为 `uintptr_t`；调试输出用 `%p` |
| `Except.cpp` | 按名字取得的 imagehlp 函数地址存进 32 位数组 | 新增 `Load_Imagehelp_Functions()` 逐个按名字给函数指针赋值；地址输出改为 `%016llX` |
| `registry.h/.cpp` | 注册表 `HKEY` 存在 32 位 `Key` 里 | `Key` 改为 `uintptr_t` |
| `verchk.h/.cpp` + `W3DView.cpp` | `Compare_EXE_Version` 把模块句柄当 `int` 传；64 位 exe 的映像基址在 4 GB 以上 | 参数改为 `HINSTANCE`，W3DView 传 `AfxGetInstanceHandle()` |
| `surfaceclass.cpp`（2 处） | 锁定表面后把像素指针转成 `int` 再加偏移 | 改为 `unsigned char*` 指针运算 |
| `IMEManager.cpp` | 输入法候选列表：把指针转 `int` 加偏移再转回指针 | 改为 `Byte*` 指针运算 |
| `huffencode.cpp` | 两个指针的差转成 `long` 时先把指针截断 | 先相减再转 |
| `debug_debug.cpp` | 地址按 32 位格式化，高位丢失 | `_ui64toa` + `%016llx` |

## 二、只是写法问题（行为不变）

这些地方是把**小整数**（玩家编号、索引、枚举值、IP、帧号等）借用 `void*` 的位置传递，取回时再转回整数。数值本来就在 32 位以内，64 位下不会出错，只是编译器无法判断。统一改成经过 `intptr_t` 中转，明确表示"这是整数，不是地址"：

- `(Int)userData` → `(Int)(intptr_t)userData`
- `(void *)index` → `(void *)(intptr_t)index`

涉及：游戏菜单（`GUICallbacks/Menus/` 下 13 个文件）、`GUIUtil.cpp`、`LobbyUtils.cpp`、`MainMenuUtils.cpp`、`Chat.cpp`、`BuddyThread.cpp`、`LANAPICallbacks.cpp`、`ControlBar.cpp`、`GadgetProgressBar.cpp`、`W3DProgressBar.cpp`、`MapUtil.cpp`、`INI.cpp`、`ThingTemplate.cpp`、`W3DModelDraw.cpp`、`AIStates.cpp`、`SabotageInternetCenterCrateCollide.cpp`、`PartitionManager.cpp`、`wdump/chunk_d.cpp`、W3DView 的 `ColorPicker.cpp`。

其他几处：

| 位置 | 改法 |
|---|---|
| `persistfactory.h` | 存档里对象指针只当作 32 位 ID 用，显式 `(uint32)(uintptr_t)`，加注释 |
| `dx8webbrowser.cpp` | 窗口句柄传给浏览器接口时用 `LONG_PTR` 中转，加注释 |
| `W3DAssetManager.cpp`、`assetmgr.cpp` | 字符串指针差值显式转 `int` |
| `WindowVideoManager.h`、GUIEdit `HierarchyView.h` | 以指针为键的哈希改用 `std::hash<uintptr_t>` |
| `Keyboard.cpp` | 键盘布局句柄只取低 16 位语言 ID：`(uintptr_t)kLayout & 0xFFFF` |
| `LocalFile.cpp` `writeChar` | 返回写入的字符值，而不是字符指针 |
| `FirewallHelper.cpp` | 删除一行把指针传给 `ntohl` 的无用代码 |
| `Dependencies/Bink/bink.h` | 宏里的指针转换经 `uintptr_t` |

## 三、没有改的

- **C5055**（96 个）：枚举和浮点数混合运算，C++20 起不推荐，与指针截断无关，也不影响 64 位行为。
- **Miles 接口本身**（`mss.h`、`MilesEmulation`）：用户数据槽保持 `S32`，与 Miles 原版接口一致。游戏本体（`MilesAudioManager.cpp`）只往里存小整数索引，没有问题；WWAudio 现在不再往里存指针。

## 四、验证记录

| 检查 | 结果 |
|---|---|
| `xmake -r -w`（全部重编，输出全部警告） | exit 0；C4311 0、C4312 0、C4302 0 |
| `scripts/win64/build-all.sh -r` | 95 秒，`build ok`；`verify-pe.py`：16 个文件全部 PE32+/AMD64 |
| `scripts/win64/smoketest.sh` | ALL CHECKS PASSED |
| 回放 `test1.rep` | 80 秒，画面、音乐、音效正常，混音器无限幅 |

W3DView（唯一使用 WWAudio 的程序）编译通过，但没有做手动交互测试。
