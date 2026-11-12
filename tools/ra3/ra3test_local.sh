#!/bin/bash
# ra3test_local.sh: 红警 3 模式的测试，在自己的 Windows 机器上用 Git Bash 运行（见 SETUP.md 第五、六节）。
# 同目录的 scnall.sh、ra3crc.sh 和 tools/switchmatrix.sh 是维护者开发机专用的（路径写死，经 tools/runwin.sh 排队），
# 别的机器用这个。
#
# 用法：
#   tools/ra3/ra3test_local.sh quick [标签]              13 个快速场景（无界面），打表：期望通过数、最后的 CRC
#   tools/ra3/ra3test_local.sh run <标签> <场景>...      只跑指定的场景（tools/ra3/scenarios/<场景>.txt）
#   tools/ra3/ra3test_local.sh show <标签>               再打一次某次运行的表
#   tools/ra3/ra3test_local.sh compare <标签1> <标签2>   两次运行哪些场景的期望或 CRC 不同（有不同时返回 1）
#   tools/ra3/ra3test_local.sh twice <场景>              同一个场景跑两次，CRC 要相同（确定性）
#   tools/ra3/ra3test_local.sh lua                       界面 Lua 的自测（-ra3luatest）
#   tools/ra3/ra3test_local.sh record                    重录红警 3 的 CRC 基线录像：ai6v6 无界面跑两次，CRC 相同才
#                                                         换成用户数据 Replays 里的 ocn_ra3_ai12_m4.rep（规则 4，落地 L 起红警 3 默认；
#                                                         旧的改名留着）；RA3TEST_RULES=2 / 3 录规则 2 / 3 的 ocn_ra3_ai12_m2.rep / _m3.rep
#
# 常用的做法：改代码前 "quick before"，改完 "quick after"，再 "compare before after"。
#
# 环境变量：
#   RA3_DIR           红警 3 安装目录（有 RA3_english_1.12.SkuDef 这类文件的那个），必填
#   RA3_LANG          语言（.SkuDef 名字里的那段：english、chinese_t ……），默认 english；维护者的基线是 english 1.12
#   RA3TEST_TIMEOUT   每个场景最多几秒，默认 150；record 每次 600
#   RA3TEST_ENV       给游戏的其他变量，例如 "GGC_RA3_STARTTURN_OLD=1"
#   OPENCNC_USERDATA  用户数据目录，默认 文档\Command and Conquer Generals Zero Hour Data（record 要用）
#   RA3TEST_RECORD_TO record 时把新录像存到这个文件，不动 Replays 里的基线（先试一试用）
# 输出：build/ra3test_local/<标签>/<场景>.out|.err|.exit（游戏的标准输出、标准错误、退出码）

REPO="$(cd "$(dirname "$0")/../.." && pwd)"
EXE="$REPO/build/xmake/GeneralsMD/generalszh.exe"
S="$REPO/tools/ra3/scenarios"
OUT="$REPO/build/ra3test_local"
QUICK="crush stances naval air sub production construction armor veterancy deaths wrecks c4 freeze"
T="${RA3TEST_TIMEOUT:-150}"

die() { echo "ra3test_local: $*" >&2; exit 2; }
unix() { if command -v cygpath > /dev/null; then cygpath -u "$1"; else echo "$1"; fi; }
win()  { if command -v cygpath > /dev/null; then cygpath -w "$1"; else echo "$1"; fi; }
mixed(){ if command -v cygpath > /dev/null; then cygpath -m "$1"; else echo "$1"; fi; }

need_game() {
  [ -f "$EXE" ] || die "没有 $EXE，先编译（./scripts/win64/build-all.sh）"
  command -v timeout > /dev/null || die "找不到 timeout，请在 Git Bash 里运行"
  [ -n "$RA3_DIR" ] || die "要设置 RA3_DIR（红警 3 安装目录）"
  local d; d="$(unix "$RA3_DIR")"
  ( shopt -s nocaseglob; compgen -G "$d/*.skudef" > /dev/null ) || die "$d 里没有 .SkuDef 文件，不是红警 3 的安装目录"
  GAME="$(mixed "$d")"; CWD="$(win "$REPO/GeneralsMD/RA3Base")"; LANGUAGE="${RA3_LANG:-english}"
}

# run_game <输出前缀> <秒> <参数...>：在红警 3 模式里跑一次游戏
run_game() {
  local p="$1" secs="$2"; shift 2
  rm -f "$p.out" "$p.err" "$p.exit"
  env $RA3TEST_ENV MILES_EMU_MUTE=1 GGC_CRC_LOG=1 timeout -k 5 "$secs" "$EXE" -setCwd "$CWD" -quickstart -nologo \
    -noshellmap -ra3game "$GAME" -ra3lang "$LANGUAGE" "$@" > "$p.out" 2> "$p.err"
  echo "exit $?" > "$p.exit"
}

# run_scn <目录> <场景> [秒] [地图]：地图默认取场景前 8 行里的 "-ra3skirmish <地图>"，没有就是 map_mp_2_feasel1；
# 前几行说要开窗口的场景开窗口跑
run_scn() {
  local d="$1" n="$2" secs="${3:-$T}" map="$4" f="$S/$2.txt" mode
  [ -f "$f" ] || die "没有场景 $f"
  [ -n "$map" ] || map=$(head -8 "$f" | grep -o -- "-ra3skirmish map_[a-z0-9_]*" | head -1 | awk '{print $2}')
  map="${map:-map_mp_2_feasel1}"
  mode="-headless -noFPSLimit"
  head -8 "$f" | grep -qE -- "-win\b|windowed|with a window" && mode="-win -xres 1280 -yres 720"
  mkdir -p "$d"
  local note="$map"; [ "${mode#-win}" != "$mode" ] && note="$map，开窗口"
  echo "  $n（$note）..."
  run_game "$d/$n" "$secs" $mode -ra3skirmish "$map" -ra3scenario "$(win "$f")"
}

crcs() { grep -a "^logic crc frame" "$1" 2> /dev/null | tr -d '\r'; }

# 一个场景一行：名字、期望那一行、最后的 CRC（帧:值）和检查点数
summary() {
  local d="$1" e n x c k
  for e in "$d"/*.err; do
    [ -f "$e" ] || continue; n=$(basename "$e" .err)
    x=$(grep -a "expectations" "$e" | tail -1 | tr -d '\r' | sed 's/.*\] *//')
    c=$(crcs "$d/$n.out" | tail -1 | awk '{print $4":"$5}'); k=$(crcs "$d/$n.out" | grep -c .)
    printf '%-14s %-40s crc %s (%s)\n' "$n" "${x:-没有结果，$(cat "$d/$n.exit" 2> /dev/null)}" "${c:--}" "$k"
  done
}

sig() {	# 一个场景的结果：期望那一行和全部 CRC
  local x c
  x=$(grep -a "expectations" "$1/$2.err" 2> /dev/null | tail -1 | tr -d '\r' | sed 's/.*expectations: *//')
  c=$(crcs "$1/$2.out" | md5sum | cut -c1-8)
  echo "${x:-none}|$c"
}

ACT="$1"; shift
case "$ACT" in
quick|run)
  if [ "$ACT" = quick ]; then LABEL="${1:-quick}"; names="$QUICK"
  else LABEL="$1"; shift; [ -n "$LABEL" ] && [ $# -gt 0 ] || die "用法：run <标签> <场景>..."; names="$*"; fi
  need_game; D="$OUT/$LABEL"; mkdir -p "$D"; rm -f "$D"/*.out "$D"/*.err "$D"/*.exit
  echo "跑 $(echo $names | wc -w) 个场景，输出在 $D"
  for n in $names; do run_scn "$D" "$n"; done
  echo; summary "$D"
  bad=0; for n in $names; do grep -aq "expectations" "$D/$n.err" || bad=1; done; exit $bad ;;
show)
  [ -d "$OUT/$1" ] || die "没有 $OUT/$1"; summary "$OUT/$1" ;;
compare)
  A="$OUT/$1"; B="$OUT/$2"; [ -d "$A" ] && [ -d "$B" ] || die "用法：compare <标签1> <标签2>（build/ra3test_local 下要有这两个目录）"
  diffs=0; only=""
  for e in "$A"/*.err; do
    n=$(basename "$e" .err); [ -f "$B/$n.err" ] || { only="$only $n"; continue; }
    a=$(sig "$A" "$n"); b=$(sig "$B" "$n")
    if [ "$a" = "$b" ]; then echo "$n: 相同"; continue; fi
    diffs=1; w=""
    [ "${a%|*}" != "${b%|*}" ] && w="期望（${a%|*} → ${b%|*}）"
    [ "${a#*|}" != "${b#*|}" ] && { first=$(diff <(crcs "$A/$n.out") <(crcs "$B/$n.out") | grep -m1 '^[<>]' | awk '{print $5}'); w="${w:+$w，}CRC（从第 $first 帧起）"; }
    echo "$n: 不同：$w"
  done
  [ -n "$only" ] && echo "只在 $1 里有：$only"
  exit $diffs ;;
twice)
  [ -n "$1" ] || die "用法：twice <场景>"; need_game; D="$OUT/twice_$1"; rm -rf "$D"; mkdir -p "$D/1" "$D/2"
  run_scn "$D/1" "$1"; run_scn "$D/2" "$1"
  grep -a "expectations" "$D/1/$1.err" | tail -1 | tr -d '\r' | sed 's/.*\] */第一次 /'
  a=$(crcs "$D/1/$1.out"); b=$(crcs "$D/2/$1.out"); k=$(echo -n "$a" | grep -c .)
  if [ "$k" -gt 0 ] && [ "$a" = "$b" ]; then echo "CRC 相同（$k 个检查点）"; exit 0; fi
  echo "CRC 不同或没有（$k / $(echo -n "$b" | grep -c .) 个检查点；从第 $(diff <(echo "$a") <(echo "$b") | grep -m1 '^[<>]' | awk '{print $5}') 帧起）"; exit 1 ;;
lua)
  need_game; D="$OUT/lua"; mkdir -p "$D"
  run_game "$D/lua" "$T" -headless -ra3luatest
  r=$(cat "$D/lua.err" "$D/lua.out" | tr -d '\r' | grep -a "self-tests:" | tail -1 | sed 's/.*self-tests: *//')
  [ -n "$r" ] || { echo "没有结果（$(cat "$D/lua.exit")），看 $D/lua.err"; exit 1; }
  echo "Lua 自测：$r"; grep -a "FAIL\|ERROR" "$D/lua.err" | grep -av "the test expects it" | head -10
  echo "$r" | grep -q " 0 failed" ;;
record)
  need_game
  U="${OPENCNC_USERDATA:-${USERPROFILE:+$(unix "$USERPROFILE")/Documents/Command and Conquer Generals Zero Hour Data}}"
  U="$(unix "$U")"; [ -d "$U/Replays" ] || die "找不到 $U/Replays，用 OPENCNC_USERDATA 指定用户数据目录"
  [ -d "$U/data/maps/map_mp_12_feasel1" ] || die "$U/data/maps 里没有 map_mp_12_feasel1（数据包里有）"
  D="$OUT/record"; rm -rf "$D"; mkdir -p "$D"
  RULES="${RA3TEST_RULES:-4}"; export GGC_NEW_GAME_RULES="$RULES"; BASE="ocn_ra3_ai12_m$RULES.rep"
  for i in 1 2; do
    echo "第 $i 次（12 个电脑 30 分钟，无界面）"
    rm -f "$U/Replays/00000000.rep"
    run_scn "$D/$i" ai6v6 "${RA3TEST_TIMEOUT:-600}" map_mp_12_feasel1
    [ -f "$U/Replays/00000000.rep" ] || die "第 $i 次没有留下录像 $U/Replays/00000000.rep（$(cat "$D/$i/ai6v6.exit")）"
    cp "$U/Replays/00000000.rep" "$D/run$i.rep"
  done
  a=$(crcs "$D/1/ai6v6.out"); b=$(crcs "$D/2/ai6v6.out"); k=$(echo -n "$a" | grep -c .)
  [ "$k" -gt 0 ] && [ "$a" = "$b" ] || die "两次的 CRC 不同（$k / $(echo -n "$b" | grep -c .) 个检查点），不换基线；输出在 $D"
  if [ -n "$RA3TEST_RECORD_TO" ]; then
    cp "$D/run2.rep" "$RA3TEST_RECORD_TO"; echo "两次 $k 个检查点完全相同，第二次的录像存到 $RA3TEST_RECORD_TO（基线没动）。"; exit 0
  fi
  t="$U/Replays/$BASE"
  if [ -f "$t" ]; then old="${t%.rep}_$(date +%Y%m%d-%H%M%S).rep"; mv "$t" "$old"; echo "旧基线改名为 $(basename "$old")"; fi
  cp "$D/run2.rep" "$t"
  echo "两次 $k 个检查点完全相同，第二次的录像装成 $BASE。再跑 tools/crccheck_local.sh $( case "$RULES" in 4) echo ra3m4;; 3) echo ra3m3;; *) echo ra3;; esac ) 确认回放一致。" ;;
*)
  sed -n '2,30p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;;
esac
