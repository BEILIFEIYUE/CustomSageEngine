#!/bin/bash
# switchmatrix.sh start <label> <switches> [scenario ...] | result <label> | list
# CustomSageEngine (T3, the four-line plan): which switch changes which scenario. Runs the Red Alert 3 scenarios (as
# tools/ra3/scnall.sh: without graphics, one after another, on Windows through tools/runwin.sh) once as they are and once
# more for each switch, and tabulates for each switch the scenarios whose CRCs or expectations changed.
#   <switches>   comma separated: an environment variable set to 1 (CSE_RA3_SUBMERGE_OLD), VAR=value, or rules:<feature>
#                (a rules feature forced off, CSE_RULES_OFF=<feature>) / rules+:<feature> (forced on); "all-old": every
#                CSE_*_OLD switch the logic reads (list: "switchmatrix.sh list")
#   [scenario]   tools/ra3/scenarios/<name>.txt; default: the quick set below
# Output: build/scenarios/sm_<label>/<run>/<name>.out|.err (run "base" and one per switch); "result" prints the table:
#   <switch>  <changed scenarios: crc = the CRCs differ, exp = the expectations line differs>
# SM_TIMEOUT: seconds per game (default 150). SM_BUILD=1: build first.
R="$HOME/mnt/GeneralsGameCode"; B="$R/build"; S="$R/tools/ra3/scenarios"
QUICK="crush stances naval air sub production construction armor veterancy deaths wrecks c4 freeze"
ACT="$1"; LABEL="$2"; SW="$3"; shift 3 2>/dev/null
D="$B/scenarios/sm_$LABEL"
olds() { grep -rhoE "CSE_[A-Z0-9_]+_OLD" --include=*.cpp "$R/GeneralsMD/Code/GameEngine/Source/GameLogic" "$R/GeneralsMD/Code/GameEngine/Source/Common" "$R/Core/GameEngine/Source" 2>/dev/null | sort -u; }
runname() { echo "$1" | tr ':=,+/' '_____'; }
envof() {
  case "$1" in
    rules:*) echo "CSE_RULES_OFF=${1#rules:}" ;;
    rules+:*) echo "CSE_RULES_ON=${1#rules+:}" ;;
    *=*) echo "$1" ;;
    *) echo "$1=1" ;;
  esac
}
sig() {	# a run's result for one scenario: its expectations line and all its CRCs
  local d="$1" n="$2"
  local x=$(grep -a "expectations" "$d/$n.err" 2>/dev/null | tail -1 | tr -d '\r' | sed 's/.*\] *//')
  local c=$(grep -a "^logic crc frame" "$d/$n.out" 2>/dev/null | tr -d '\r' | md5sum | cut -c1-8)
  echo "${x:-none}|$c"
}
case "$ACT" in
list) olds ;;
start)
  [ -n "$SW" ] || { echo "switchmatrix.sh start <label> <switches> [scenario ...]"; exit 2; }
  [ "$SW" = all-old ] && SW=$(olds | paste -sd, -)
  names="${*:-$QUICK}"
  rm -rf "$D"; mkdir -p "$D"
  echo "$names" > "$D/scenarios.txt"; echo "$SW" | tr ',' '\n' > "$D/switches.txt"
  JOB="$B/claude-jobs/switchmatrix_job.sh"
  {
    echo 'REPO="$(pwd)"; EXE="$REPO/build/xmake/GeneralsMD/customsageengine.exe"'
    [ -n "$SM_BUILD" ] && echo "bash build/claude-jobs/build.sh > build/scenarios/sm_$LABEL/build.txt 2>&1; grep -q 'xmake exit 0' build/scenarios/sm_$LABEL/build.txt || { echo build failed > build/scenarios/sm_$LABEL/done.txt; exit 1; }"
    for run in base $(echo "$SW" | tr ',' ' '); do
      rn=$(runname "$run"); e=""; [ "$run" != base ] && e=$(envof "$run")
      echo "mkdir -p build/scenarios/sm_$LABEL/$rn"
      for n in $names; do
        [ -f "$S/$n.txt" ] || continue
        map=$(head -8 "$S/$n.txt" | grep -o -- "-ra3skirmish map_[a-z0-9_]*" | head -1 | awk '{print $2}'); map=${map:-map_mp_2_feasel1}
        echo "$e MILES_EMU_MUTE=1 CSE_CRC_LOG=1 timeout -k 5 ${SM_TIMEOUT:-150} \"\$EXE\" -setCwd 'C:\\\\personal\\\\GeneralsGameCode\\\\GeneralsMD\\\\RA3Base' -quickstart -nologo -noshellmap -headless -noFPSLimit -ra3game C:/personal/56134 -ra3lang english -ra3skirmish '$map' -ra3scenario 'C:\\\\personal\\\\GeneralsGameCode\\\\tools\\\\ra3\\\\scenarios\\\\$n.txt' > build/scenarios/sm_$LABEL/$rn/$n.out 2> build/scenarios/sm_$LABEL/$rn/$n.err"
      done
    done
    echo "echo all done > build/scenarios/sm_$LABEL/done.txt"
  } > "$JOB"
  echo "$(echo $names | wc -w) scenarios x $(( $(echo "$SW" | tr ',' '\n' | grep -c .) + 1 )) runs"
  bash "$R/tools/runwin.sh" "$JOB" 0 ;;
result)
  [ -f "$D/done.txt" ] || echo "(still running)"
  names=$(cat "$D/scenarios.txt")
  printf '%-34s %s\n' "base" "$(for n in $names; do printf '%s:%s ' "$n" "$(sig "$D/base" "$n" | cut -d'|' -f1 | grep -o '[0-9]* passed, [0-9]* failed' | tr -d ' ,')"; done)"
  while read -r run; do
    [ -n "$run" ] || continue
    rn=$(runname "$run"); ch=""
    for n in $names; do
      a=$(sig "$D/base" "$n"); b=$(sig "$D/$rn" "$n")
      [ "$a" = "$b" ] && continue
      k=""; [ "${a#*|}" != "${b#*|}" ] && k="crc"; [ "${a%%|*}" != "${b%%|*}" ] && k="${k:+$k+}exp"
      ch="$ch $n($k)"
    done
    printf '%-34s %s\n' "$run" "${ch:- (no change)}"
  done < "$D/switches.txt" ;;
*) sed -n '2,14p' "$0" ;;
esac
