# CustomSageEngine 红警 3 模式的基础数据

游戏目录里没有绝命时刻的数据（没有 `INIZH.big`）时，引擎进入红警 3 模式（`GlobalData::m_ra3Only`）：
只用红警 3 的数据（`-ra3game <红警 3 目录>`）和这里的基础数据。

这里放的是引擎需要、红警 3 又没有的东西（全局常量、阵营列表、颜色、字体等），全部由 CustomSageEngine 自己编写，
不含 EA 的文件。

开发时这样运行（工作目录指向这个文件夹）：

```
customsageengine.exe -setCwd <仓库>\GeneralsMD\RA3Base -ra3game <红警 3 目录> ...
```

## 现有文件

| 文件 | 内容 |
|---|---|
| `Data/INI/GameData.ini` | 全局常量（分区格大小、重力、损伤阈值、建造与经济参数、镜头、渲染开关）。游戏自己的设置资产（`UnitAISettings`、`AIData`、`CameraSettings` 等，见 `Common/SageSettings`）载入后覆盖这里的值；没有这些资产的游戏（C&C3、凯恩之怒）用这里的 |
| `Data/INI/Weather.ini` | 天气（不下雪） |
| `Data/INI/Water.ini` | 水面透明度（用引擎默认值） |
| `Data/INI/GameLOD.ini` | 静态细节等级低、中、高三档（选项画面的画质预设，R7.7；极高在代码里）。云影和地面噪点在红警 3 模式下不管写什么都关着 |
| `Data/INI/AudioSettings.ini` | 音频引擎的设置（同时发声数、选项默认音量、麦克风位置；声音文件按名字从红警 3 的 `AudioFile` 资源打开，扩展名要是 `wav`）。没有它时设置未初始化，红警 3 模式完全没有声音（R5.12） |
| `Data/Lua/test.lua`、`Data/Lua/tests/` | 界面脚本（R7）的自测：小测试框架和测试用例，`-ra3luatest` 运行（`GameClient/RA3Lua.h`）。界面脚本以后也放在 `Data/Lua/` 下 |

阵营、多人颜色和多人设置不放在这里：启动时从红警 3 的资源转换（`Common/SageGameData.h`）。
