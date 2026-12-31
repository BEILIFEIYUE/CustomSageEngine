#!/usr/bin/env python3
"""查看或生成零点行动要用的注册表项（32 位视图，WOW6432Node）。

64 位的 customsageengine.exe 和原版一样，从 32 位注册表视图读安装路径（GeneralsMD/.../System/registry.cpp）：

  HKLM\\SOFTWARE\\Electronic Arts\\EA Games\\Generals
      InstallPath：原版将军的目录。零点行动启动时还要加载这里的 .big（BIGFileSystem），没有就缺数据
  HKLM\\SOFTWARE\\Electronic Arts\\EA Games\\Command and Conquer Generals Zero Hour
      InstallPath、UserDataLeafName（用户数据目录的名字）、Language、Version 等

光盘版、EA App、Steam 的安装程序会写好；直接拷贝来的游戏目录没有，要自己导入。红警 3 模式不读这些。

    python scripts/win64/game-registry.py
        查看现在的值，并检查目录里有没有游戏数据（只能在 Windows 上用）
    python scripts/win64/game-registry.py <将军目录> <零点行动目录> [-o 文件] [--language English]
        生成 .reg 文件（默认 build/generals-zh-registry.reg），双击导入（Windows 会要管理员确认）
"""
from __future__ import annotations

import argparse
import glob
import os
import sys

BASE = r"SOFTWARE\Electronic Arts\EA Games"
GENERALS = "Generals"
ZERO_HOUR = "Command and Conquer Generals Zero Hour"
LEAF = "Command and Conquer Generals Zero Hour Data"


def has_big(path: str, name: str | None = None) -> bool:
    if name:
        return os.path.isfile(os.path.join(path, name))
    return bool(glob.glob(os.path.join(path, "*.big")))


def check_dirs(generals: str, zero_hour: str) -> list[str]:
    problems = []
    if not os.path.isdir(generals) or not has_big(generals):
        problems.append(f"将军目录里没有 .big 文件：{generals}")
    elif has_big(generals, "INIZH.big"):
        problems.append(f"将军目录里有 INIZH.big，像是零点行动的目录：{generals}")
    if not has_big(zero_hour, "INIZH.big"):
        problems.append(f"零点行动目录里没有 INIZH.big：{zero_hour}")
    return problems


def show() -> int:
    try:
        import winreg
    except ImportError:
        print("查看注册表只能在 Windows 上用；要生成 .reg 文件，给出两个目录。", file=sys.stderr)
        return 2
    values = {}
    for game in (GENERALS, ZERO_HOUR):
        key = f"{BASE}\\{game}"
        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, key, 0,
                                winreg.KEY_READ | winreg.KEY_WOW64_32KEY) as k:
                i = 0
                values[game] = {}
                while True:
                    try:
                        name, value, _ = winreg.EnumValue(k, i)
                    except OSError:
                        break
                    values[game][name] = value
                    i += 1
        except OSError:
            values[game] = None
    ok = True
    for game in (GENERALS, ZERO_HOUR):
        print(f"[HKLM\\{BASE}\\{game}]（32 位视图）")
        if values[game] is None:
            print("  没有这个键")
            ok = False
            continue
        for name in ("InstallPath", "UserDataLeafName", "Language", "Version"):
            if name in values[game]:
                v = values[game][name]
                print(f"  {name} = {hex(v) if isinstance(v, int) else v}")
        if not values[game].get("InstallPath"):
            print("  没有 InstallPath")
            ok = False
    if ok:
        problems = check_dirs(values[GENERALS]["InstallPath"], values[ZERO_HOUR]["InstallPath"])
        for p in problems:
            print("问题：" + p)
        ok = not problems
    print("可以用。" if ok else "要补：python scripts/win64/game-registry.py <将军目录> <零点行动目录>，再双击导入生成的 .reg。")
    return 0 if ok else 1


def reg_string(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def write_reg(generals: str, zero_hour: str, language: str, out: str) -> None:
    def install_path(p: str) -> str:
        p = os.path.abspath(p) if os.name == "nt" else p
        return p if p.endswith("\\") else p + "\\"

    lines = [
        "Windows Registry Editor Version 5.00",
        "",
        "; Generals / Zero Hour install paths for CustomSageEngine (scripts/win64/game-registry.py).",
        "; Written into the 32-bit registry view (WOW6432Node), where the game looks.",
        "",
        f"[HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Electronic Arts\\EA Games\\{GENERALS}]",
        f'"Language"={reg_string(language)}',
        f'"InstallPath"={reg_string(install_path(generals))}',
        '"MapPackVersion"=dword:00010000',
        '"Version"=dword:00010008',
        "",
        f"[HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Electronic Arts\\EA Games\\{ZERO_HOUR}]",
        f'"Language"={reg_string(language)}',
        f'"UserDataLeafName"={reg_string(LEAF)}',
        '"Version"=dword:00010004',
        '"MapPackVersion"=dword:00010000',
        f'"InstallPath"={reg_string(install_path(zero_hour))}',
        "",
    ]
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    # regedit reads UTF-16 LE with a byte order mark; that also keeps non-ASCII folder names right
    with open(out, "wb") as f:
        f.write(b"\xff\xfe" + "\r\n".join(lines).encode("utf-16-le"))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("generals", nargs="?", help="原版将军的目录（有 INI.big 等）")
    ap.add_argument("zero_hour", nargs="?", help="零点行动的目录（有 INIZH.big）")
    ap.add_argument("-o", "--out", help="生成的 .reg 文件，默认 build/generals-zh-registry.reg")
    ap.add_argument("--language", default="English", help="Language 的值，默认 English")
    ap.add_argument("--no-check", action="store_true", help="不检查目录里有没有游戏数据")
    a = ap.parse_args()
    if not a.generals:
        return show()
    if not a.zero_hour:
        ap.error("要给出两个目录：将军目录、零点行动目录")
    if not a.no_check:
        problems = check_dirs(a.generals, a.zero_hour)
        if problems:
            for p in problems:
                print("问题：" + p, file=sys.stderr)
            return 1
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    out = a.out or os.path.join(root, "build", "generals-zh-registry.reg")
    write_reg(a.generals, a.zero_hour, a.language, out)
    print(f"已生成 {out}：双击导入（Windows 会要管理员确认），再运行本脚本（不带参数）检查。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
