#!/bin/bash
# crccheck_local.sh: 回放 CRC 检查，在自己的 Windows 机器上用 Git Bash 运行（见 SETUP.md 第六节）。
# tools/crccheck.sh 是维护者开发机专用的（路径写死，经 tools/runwin.sh 排队），别的机器用这个。
#
# 用法：
#   tools/crccheck_local.sh [test1|6v6|6v6m2|ra3|ra3m3|ra3m4|zh|all]...   放录像、比较 CRC（默认 zh = test1 6v6 6v6m2）
#   tools/crccheck_local.sh base test1|6v6                    用当前版本放一遍，记成基线 crc_base_<名>.txt
#
# 四个基准：
#   test1   test1.rep           原版规则，100 个检查点，和 crc_base_test1.txt 比
#   6v6     ocn_6v6_base.rep    CustomSageEngine 规则 1，180 个，和 crc_base_6v6.txt 比
#   6v6m2   ocn_6v6_m2.rep      规则 2（CORE-MATH），181 个，和录像里记的 CRC 比
#   ra3     ocn_ra3_ai12_m2.rep 红警 3，规则 2，271 个（每秒 15 个逻辑帧），和录像里记的 CRC 比
#   ra3m3   ocn_ra3_ai12_m3.rep 红警 3，规则 3（新寻路），271 个，和录像里记的 CRC 比
#   ra3m4   ocn_ra3_ai12_m4.rep 红警 3，规则 4（落地 L 起默认：状态机、新物理），和录像里记的 CRC 比
# 录像放在 文档\Command and Conquer Generals Zero Hour Data\Replays；两个 6v6 录像还要测试图（同一目录的 Maps）。
#
# 环境变量：
#   GENERALS_ZH_DIR   零点行动安装目录（有 INIZH.big 的那个），必填
#   RA3_DIR           红警 3（1.12）安装目录，测 ra3 时必填
#   RA3_LANG          红警 3 的语言（.SkuDef 的语言名），默认 english
#   CRC_BASE_DIR      crc_base_test1.txt、crc_base_6v6.txt 所在目录，默认仓库的 build/
#   CRCCHECK_TIMEOUT  每个录像最多跑几秒，默认 300（红警 3 是它的 2.5 倍）
#   CRCCHECK_ENV      给游戏的其他变量，例如 "CSE_FMA3_OFF=1"
#   CRCCHECK_FORCE=1  base 模式下覆盖已有的基线
# 输出：build/crccheck_local/<名>.txt（游戏的标准输出）；每个基准打一行结果。有不同、没有检查点或游戏
# 异常退出时，返回非零。

REPO="$(cd "$(dirname "$0")/.." && pwd)"
EXE="$REPO/build/xmake/GeneralsMD/customsageengine.exe"
OUT="$REPO/build/crccheck_local"
BASE_DIR="${CRC_BASE_DIR:-$REPO/build}"
T="${CRCCHECK_TIMEOUT:-300}"

die() { echo "crccheck_local: $*" >&2; exit 2; }
unix() { if command -v cygpath > /dev/null; then cygpath -u "$1"; else echo "$1"; fi; }
win()  { if command -v cygpath > /dev/null; then cygpath -w "$1"; else echo "$1"; fi; }
mixed(){ if command -v cygpath > /dev/null; then cygpath -m "$1"; else echo "$1"; fi; }

replay_of() { case $1 in test1) echo test1.rep;; 6v6) echo ocn_6v6_base.rep;; 6v6m2) echo ocn_6v6_m2.rep;; ra3) echo ocn_ra3_ai12_m2.rep;; ra3m3) echo ocn_ra3_ai12_m3.rep;; ra3m4) echo ocn_ra3_ai12_m4.rep;; esac; }

MODE=check
if [ "$1" = base ]; then MODE=base; shift; [ $# -gt 0 ] || die "base 要指定 test1 或 6v6"; fi
NAMES=()
for a in "${@:-zh}"; do
  case $a in
    zh) NAMES+=(test1 6v6 6v6m2);;
    all) NAMES+=(test1 6v6 6v6m2 ra3 ra3m3 ra3m4);;
    test1|6v6|6v6m2|ra3|ra3m3|ra3m4) NAMES+=("$a");;
    *) die "不认识的基准 '$a'（test1、6v6、6v6m2、ra3、ra3m3、ra3m4、zh、all）";;
  esac
done
if [ $MODE = base ]; then
  for n in "${NAMES[@]}"; do case $n in test1|6v6) ;; *) die "$n 和录像里记的 CRC 比，不需要基线";; esac; done
fi

[ -f "$EXE" ] || die "没有 $EXE，先编译（./scripts/win64/build-all.sh）"
command -v timeout > /dev/null || die "找不到 timeout，请在 Git Bash 里运行"
mkdir -p "$OUT"

# 提醒录像不在的情况（找不到也照跑：文档目录可能被 OneDrive 重定向，游戏自己会找对）
REPDIR=""
[ -n "$USERPROFILE" ] && REPDIR="$(unix "$USERPROFILE")/Documents/Command and Conquer Generals Zero Hour Data/Replays"
check_replay() {
  [ -n "$REPDIR" ] && [ -d "$REPDIR" ] && [ ! -f "$REPDIR/$1" ] && echo "（提醒：$REPDIR 里没有 $1）"
}

run_one() {
  local n=$1 rep; rep=$(replay_of "$n")
  check_replay "$rep"
  rm -f "$OUT/$n.txt" "$OUT/$n.err" "$OUT/$n.exit"
  echo "放 $rep ..."
  if [ $n = ra3 ] || [ $n = ra3m3 ] || [ $n = ra3m4 ]; then
    [ -n "$RA3_DIR" ] || die "测 ra3 要设置 RA3_DIR（红警 3 安装目录）"
    env $CRCCHECK_ENV MILES_EMU_MUTE=1 CSE_CRC_LOG=1 timeout -k 5 $((T * 5 / 2)) "$EXE" \
      -setCwd "$(win "$REPO/GeneralsMD/RA3Base")" -quickstart -nologo -noshellmap -headless \
      -ra3game "$(mixed "$(unix "$RA3_DIR")")" -ra3lang "${RA3_LANG:-english}" -replay "$rep" \
      > "$OUT/$n.txt" 2> "$OUT/$n.err"
  else
    [ -n "$GENERALS_ZH_DIR" ] || die "要设置 GENERALS_ZH_DIR（零点行动安装目录）"
    local zh; zh="$(unix "$GENERALS_ZH_DIR")"
    [ -f "$zh/INIZH.big" ] || die "$zh 里没有 INIZH.big，不是零点行动的安装目录"
    ( cd "$zh" && env $CRCCHECK_ENV MILES_EMU_MUTE=1 CSE_CRC_LOG=1 timeout -k 5 "$T" "$EXE" -useCwd -headless -replay "$rep" \
      > "$OUT/$n.txt" 2> "$OUT/$n.err" )
  fi
  echo "exit $?" > "$OUT/$n.exit"
}

# 每个检查点一行：crc frame <帧> game <本版本算的> replay <录像里记的>
lines_of() { grep -a "^crc frame" "$OUT/$1.txt" 2> /dev/null | tr -d '\r'; }

FAIL=0
if [ $MODE = base ]; then
  for n in "${NAMES[@]}"; do
    f="$BASE_DIR/crc_base_$n.txt"
    [ -f "$f" ] && [ "$CRCCHECK_FORCE" != 1 ] && die "$f 已经有了（要覆盖就设 CRCCHECK_FORCE=1）"
    run_one $n
    c=$(lines_of $n | grep -c .)
    [ "$c" -gt 0 ] || { echo "$n: 没有检查点（$(cat "$OUT/$n.exit")），录像或测试图放对了吗？看 $OUT/$n.err"; FAIL=1; continue; }
    mkdir -p "$BASE_DIR"; lines_of $n > "$f"
    echo "$n: $c 个检查点，记成 $f"
  done
  exit $FAIL
fi

for n in "${NAMES[@]}"; do run_one $n; done
echo
for n in "${NAMES[@]}"; do
  lines=$(lines_of $n); c=$(echo -n "$lines" | grep -c .); ex=$(cat "$OUT/$n.exit"); short=0
  if [ "$c" -eq 0 ]; then
    echo "$n: 没有检查点（$ex），录像或测试图放对了吗？看 $OUT/$n.err"; FAIL=1; continue
  fi
  if [ $n = 6v6m2 ] || [ $n = ra3 ] || [ $n = ra3m3 ] || [ $n = ra3m4 ]; then
    bad=$(echo "$lines" | awk '$5 != $7' | grep -c .); what="个和录像里记的不同"
    first=$(echo "$lines" | awk '$5 != $7 {print $3; exit}')
  else
    f="$BASE_DIR/crc_base_$n.txt"
    if [ ! -f "$f" ]; then
      echo "$n: $c 个检查点，没有基线 $f（向维护者要，或用没改过的版本跑 base $n 自己记）"; FAIL=1; continue
    fi
    d=$(diff <(echo "$lines" | awk '{print $3, $5}') <(tr -d '\r' < "$f" | awk '{print $3, $5}'))
    bad=$(echo "$d" | grep -c '^<'); what="个和 $(basename "$f") 不同"
    first=$(echo "$d" | grep -m1 '^[<>]' | awk '{print $2}')
    nb=$(tr -d '\r' < "$f" | grep -c "^crc frame")
    [ "$c" -ne "$nb" ] && { what="$what，但基线有 $nb 个检查点"; short=1; }
  fi
  [ -n "$first" ] && what="$what（从第 $first 帧起）"
  echo "$n: $c 个检查点，$bad $what，$ex"
  { [ "$bad" -eq 0 ] && [ $short = 0 ] && [ "$ex" = "exit 0" ]; } || FAIL=1
done
exit $FAIL
