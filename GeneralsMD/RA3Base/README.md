# OpenCNC 红警 3 模式的基础数据

游戏目录里没有绝命时刻的数据（没有 `INIZH.big`）时，引擎进入红警 3 模式（`GlobalData::m_ra3Only`）：
只用红警 3 的数据（`-ra3game <红警 3 目录>`）和这里的基础数据。

这里放的是引擎需要、红警 3 又没有的东西（全局常量、阵营列表、颜色、字体等），全部由 OpenCNC 自己编写，
不含 EA 的文件。

开发时这样运行（工作目录指向这个文件夹）：

```
generalszh.exe -setCwd <仓库>\GeneralsMD\RA3Base -ra3game <红警 3 目录> ...
```
