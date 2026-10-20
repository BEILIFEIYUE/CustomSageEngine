# 红警 3 测试工具

- `scenarios/`：`-ra3scenario` 用的测试场景（格式见 `GeneralsMD/Code/GameEngine/Source/Common/RA3Game.cpp`）。
- `ra3crc.sh`：在设备上把一个场景无界面跑两次，比较逻辑 CRC（确定性检查）。
- `maps.sh`：逐张地图无界面开一局遭遇战，打印地图报告。
- `shots.sh`（R3.11）：逐张地图开一局窗口遭遇战，镜头停在出生点，截图并拼成每页 8 张的总览（`build/ra3shots/`，不提交）。测试用环境变量：`RA3_HOLD_CAMERA=1` 镜头停在出生点，`RA3_HOLD_CAMERA=x,y` 停在某一点（不经过镜头限制），`RA3_SCROLL_CAMERA=dx,dy` 每帧按玩家滚动的方式移动镜头（经过镜头限制，用来截地图边缘）。
- 场景 `shadows.txt`（R3.10）：两辆守护者坦克和一座电厂放在 `map_mp_2_feasel1` 的空地上，截图检查阴影。`GGC_RA3_SHADOWS=0` 关掉阴影，用来对比。
- 场景 `fx.txt`、`combat.txt`（R3.9）：前者每 1.5 秒在镜头旁播放坦克开火、坦克被毁、建筑被毁的 FXList（场景命令 `fx <FXList> <位置>`）；后者是两辆守护者对两辆锤子坦克。设置 `GGC_RA3_PARTICLES=1` 时，日志每 2 秒列出所有粒子系统。
- 场景 `modelstates.txt`（R3.8）：在 `map_mp_2_feasel1` 上摆出建到一半的电厂、不同血量的守护者坦克、正在展开的建造场，配合 `VK8_DUMP_FRAMES` 截图检查模型状态。设置 `GGC_RA3_STATES=1` 时，日志里会记录每次模型状态和动画状态的切换。

例子（在绝命时刻目录里运行，R2 之前还需要绝命时刻的数据）：

```
generalszh.exe -useCwd -win -ra3game C:/personal/56134 -ra3skirmish maps\floodedplains\floodedplains.map ^
    -ra3scenario C:\personal\GeneralsGameCode\tools\ra3\scenarios\guardian.txt
```
