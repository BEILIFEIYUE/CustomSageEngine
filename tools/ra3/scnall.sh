#!/bin/bash
# scnall.sh start <label> [name ...] | result <label> | compare <label1> <label2>
# Runs the Red Alert 3 test scenarios without graphics (Windows, through tools/runwin.sh), one after another:
# every tools/ra3/scenarios/*.txt but Command & Conquer 3 / Kane's Wrath / Tiberian Twilight's (cc3_, kw_, cc4_), those
# that need a window (-win / windowed / "with a window" in their first lines) and the long AI games (ai12, ai6v6, ai3v3,
# ai1v1_*, ai_island, battle12, longgame); or only the names given. The map: the "-ra3skirmish <map>" of their first
# lines, else map_mp_2_feasel1. Each with -noFPSLimit, at most SCN_TIMEOUT seconds (default 150).
# Output: build/scenarios/<label>/<name>.out|.err; "result" prints each one's expectations line (passed / failed) and
# its last CRC; "compare" says which differ between two runs (expectations, CRCs).
# SCN_ENV="VAR=value ...": more variables for the game. SCN_BUILD=1: build first (build/claude-jobs/build.sh; its summary
# in build/scenarios/<label>/build.txt; nothing runs if it fails).
R="$HOME/mnt/GeneralsGameCode"; B="$R/build"; S="$R/tools/ra3/scenarios"
ACT="$1"; LABEL="${2:-now}"; shift 2 2>/dev/null
D="$B/scenarios/$LABEL"
summary() {
  for e in "$1"/*.err; do
    [ -f "$e" ] || continue; n=$(basename "$e" .err)
    x=$(grep -a "expectations" "$e" | tail -1 | tr -d '\r' | sed 's/.*\] *//')
    c=$(grep -a "^logic crc frame" "$1/$n.out" 2>/dev/null | tail -1 | tr -d '\r' | awk '{print $4":"$5}')
    k=$(grep -ac "^logic crc frame" "$1/$n.out" 2>/dev/null)
    printf '%-18s %-40s crc %s (%s)\n' "$n" "${x:-NO SUMMARY $(cat $1/$n.exit 2>/dev/null)}" "$c" "$k"
  done
}
case "$ACT" in
start)
  rm -rf "$D"; mkdir -p "$D"
  if [ $# -gt 0 ]; then names="$*"; else
    names=""
    for f in "$S"/*.txt; do
      n=$(basename "$f" .txt)
      case "$n" in cc3_*|kw_*|cc4_*|ai12|ai6v6|ai3v3|ai1v1_*|ai_island|battle12|longgame) continue;; esac
      head -8 "$f" | grep -qE -- "-win\b|windowed|with a window" && continue
      names="$names $n"
    done
  fi
  JOB="$B/claude-jobs/scnall_job.sh"
  {
    echo 'REPO="$(pwd)"; EXE="$REPO/build/xmake/GeneralsMD/customsageengine.exe"'
    [ -n "$SCN_BUILD" ] && echo "bash build/claude-jobs/build.sh > build/scenarios/$LABEL/build.txt 2>&1; grep -q 'xmake exit 0' build/scenarios/$LABEL/build.txt || { echo build failed > build/scenarios/$LABEL/done.txt; exit 1; }"
    for n in $names; do
      map=$(head -8 "$S/$n.txt" | grep -o -- "-ra3skirmish map_[a-z0-9_]*" | head -1 | awk '{print $2}'); map=${map:-map_mp_2_feasel1}
      echo "$SCN_ENV MILES_EMU_MUTE=1 CSE_CRC_LOG=1 timeout -k 5 ${SCN_TIMEOUT:-150} \"\$EXE\" -setCwd 'C:\\\\personal\\\\GeneralsGameCode\\\\GeneralsMD\\\\RA3Base' -quickstart -nologo -noshellmap -headless -noFPSLimit -ra3game C:/personal/56134 -ra3lang english -ra3skirmish '$map' -ra3scenario 'C:\\\\personal\\\\GeneralsGameCode\\\\tools\\\\ra3\\\\scenarios\\\\$n.txt' > build/scenarios/$LABEL/$n.out 2> build/scenarios/$LABEL/$n.err; echo \"exit \$?\" > build/scenarios/$LABEL/$n.exit"
    done
    echo "echo all done > build/scenarios/$LABEL/done.txt"
  } > "$JOB"
  echo "$(echo $names | wc -w) scenarios"
  bash "$R/tools/runwin.sh" "$JOB" 0 ;;
result)
  [ -f "$D/build.txt" ] && head -12 "$D/build.txt"
  [ -f "$D/done.txt" ] || echo "(still running: $(ls $D/*.exit 2>/dev/null | wc -l) done)"
  summary "$D" ;;
compare)
  # (11-03) after "shift 2" the second label is $1 (it compared nothing with nothing before)
  [ -d "$B/scenarios/$LABEL" ] && [ -d "$B/scenarios/$1" ] || { echo "compare: no such run: $LABEL or $1"; exit 2; }
  diff <(summary "$B/scenarios/$LABEL" | awk '{$NF=""; print}') <(summary "$B/scenarios/$1" | awk '{$NF=""; print}') ;;
esac
