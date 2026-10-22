# Lua 5.4.7

红警 3 界面（R7）的脚本语言。来源：<https://www.lua.org/ftp/lua-5.4.7.tar.gz>
（SHA-256 `9fbf5e28ef86c69858f6d3d34eccc32e911c1a28b4120ff3e84aaa70cfbf1e30`），MIT 许可证（`LICENSE`，原文在 `src/lua.h` 末尾）。

`src/` 是压缩包里 `src/` 的原样拷贝，没有改动，只去掉了独立程序 `lua.c`、`luac.c` 和 `Makefile`。

## 怎么编

`xmake/targets.lua` 里的 `lua` 目标（静态库）。**整个库按 C++ 编译**（`/TP`）：这样脚本出错时 Lua 用 C++ 异常而不是
`longjmp` 跳回 `lua_pcall`，中间引擎函数里的析构函数照常执行。所以引擎代码直接包含 `lua.h`、`lauxlib.h`、`lualib.h`，
**不要用 `lua.hpp`**（它把声明包在 `extern "C"` 里，和按 C++ 编出来的库链接不上）。

引擎这一侧的封装是 `GeneralsMD/Code/GameEngine/Include/GameClient/RA3Lua.h`（沙盒、`require`、错误日志、重新载入、自测）。
