# 红警 3 测试工具

- `scenarios/`：`-ra3scenario` 用的测试场景（格式见 `GeneralsMD/Code/GameEngine/Source/Common/RA3Game.cpp`）。
- `ra3crc.sh`：在设备上把一个场景无界面跑两次，比较逻辑 CRC（确定性检查）。

例子（在绝命时刻目录里运行，R2 之前还需要绝命时刻的数据）：

```
generalszh.exe -useCwd -win -ra3game C:/personal/56134 -ra3skirmish maps\floodedplains\floodedplains.map ^
    -ra3scenario C:\personal\GeneralsGameCode\tools\ra3\scenarios\guardian.txt
```
