#!/bin/bash
# runpar.sh [-j N] [-s] [-O] [-n label] [set file ...]: runs game run lines N at a time (Windows, Git Bash, in a job of
# tools/runwin.sh; build/claude-jobs/pf/fullpar.sh uses it for the whole verification cycle).
# A set file holds one run per line: a complete shell command as the full-cycle jobs write them, which starts the game
# once and writes its own .out / .err / .exit, e.g.
#   GGC_CRC_LOG=1 timeout -k 5 150 "$EXE" -setCwd ... -ra3scenario X.txt > D/x.out 2> D/x.err; echo "exit $?" > D/x.exit
# Empty lines and lines starting with # are skipped; "-" (or no file) reads stdin. Each line runs with bash -c in the
# caller's environment, so the variables it uses ($EXE, $ZH, $Q, ...) must be exported, and in the caller's folder.
# All the sets given share one pool of N workers. The runs start longest first (their durations in earlier calls:
# build/q/runpar/durations.tsv, by output name; -O: in file order). Waits for all, prints what a line printed itself
# (if anything), then one summary line per set and a total line.
#
# Isolation (what parallel game processes would otherwise share):
#  - the instance mutex (ClientInstance.cpp): without -multiInstance a second game process stops at once, so it is put
#    after the first "$EXE" of every line but -replay lines (-replay is multi-instance already).
#  - the user data folder (Documents\Command and Conquer Generals Zero Hour Data; nothing moves it per process): a game
#    that is not the first instance uses Options_InstanceNN.ini, Skirmish_InstanceNN.ini, SkirmishStats_InstanceNN.ini
#    and Replays\00000000_InstanceNN.rep. So that every run reads the same settings whatever number it gets, Options.ini
#    and Skirmish.ini are copied to the instance names 02..16 for the time of the runs (files already there are kept
#    aside as *.runpar_bak and put back at the end, also after an interruption; RUNPAR_UDIR=<folder> names the folder).
#  - TEMP / TMP: each worker slot its own (build/q/runpar/w<k>).
#  - time limits: a run is about 1.7 times as slow with 6 at a time (2 times for the longest ones), so the "timeout [-k K] T"
#    of every line is made T * RUNPAR_TIMEOUT_SCALE (default 2.5; 1 = as written). Without it battle5k (80 s alone) and the
#    Generals replay 6v6m2 hit their 150 / 200 s limits in parallel and stopped early (2026-11-05).
#  Nothing else is written by a headless run (RA3Base, the exe folder, the RA3 folder, TEMP, AppData: checked 2026-11-05).
# -j N: workers (default $RUNPAR_JOBS, else NUMBER_OF_PROCESSORS / 2, at most 6). -s: serial and as written (one at a
# time, no -multiInstance, no settings copies, TEMP and time limits untouched): the old way, for comparisons.
# -n label: stdin's set name.
# Exit status: 0 when every run's game exit code (from its .exit file, else the line's own status) is 0, else 1.
J=""; SERIAL=0; ORDER=1; LABEL=stdin
while getopts "j:sOn:" o; do
  case $o in j) J=$OPTARG ;; s) SERIAL=1 ;; O) ORDER=0 ;; n) LABEL=$OPTARG ;; *) sed -n '2,27p' "$0"; exit 2 ;; esac
done; shift $((OPTIND - 1)); [ $# -eq 0 ] && set -- -
[ -z "$J" ] && J=${RUNPAR_JOBS:-}
if [ -z "$J" ]; then c=${NUMBER_OF_PROCESSORS:-$(nproc 2>/dev/null)}; J=$(( ${c:-2} / 2 )); [ "$J" -gt 6 ] && J=6; fi
[ "$SERIAL" = 1 ] && J=1; [ "$J" -ge 1 ] 2>/dev/null || J=1
RT=${RUNPAR_TMP:-$PWD/build/q/runpar}; mkdir -p "$RT/logs" || exit 2; rm -f "$RT"/logs/*.txt; DUR="$RT/durations.tsv"
usnow() { local t=$EPOCHREALTIME; NOW=${t//[.,]/}; }
TSC=${RUNPAR_TIMEOUT_SCALE:-2.5}; [[ "$TSC" =~ ^([0-9]+)(\.([0-9]))?[0-9]*$ ]] || { echo "runpar: RUNPAR_TIMEOUT_SCALE=$TSC?"; exit 2; }
TS10=$(( BASH_REMATCH[1] * 10 + ${BASH_REMATCH[3]:-0} )); [ "$TS10" -ge 10 ] || TS10=10; NSC=0

# the runs: line L, set S, name K (first output file, without folder and extension), exit file X
L=(); S=(); K=(); X=(); SN=()
for f in "$@"; do
  if [ "$f" = - ]; then name=$LABEL; exec 3<&0; else name=${f##*/}; name=${name%.*}; exec 3< "$f" || exit 2; fi
  s=${#SN[@]}; SN[$s]=$name
  while IFS= read -r line <&3 || [ -n "$line" ]; do
    line=${line%$'\r'}
    [[ "$line" =~ ^[[:space:]]*(#|$) ]] && continue
    if [ "$SERIAL" = 0 ] && [[ "$line" == *'"$EXE"'* && "$line" != *" -replay "* && "$line" != *-multiInstance* ]]; then
      line=${line/'"$EXE"'/'"$EXE" -multiInstance'}
    fi
    if [ "$SERIAL" = 0 ] && [ "$TS10" != 10 ]; then # time limits * RUNPAR_TIMEOUT_SCALE
      rest=$line; line=""
      while [[ "$rest" =~ ^(.*[^[:alnum:]_])?(timeout( -k [0-9]+)? )([0-9]+)([[:space:]].*)$ ]]; do
        rest=${BASH_REMATCH[1]}; line="${BASH_REMATCH[2]}$(( (BASH_REMATCH[4] * TS10 + 9) / 10 ))${BASH_REMATCH[5]}$line"
        NSC=$((NSC + 1))
      done; line="$rest$line"
    fi
    k=""; x=""
    [[ "$line" =~ \>[[:space:]]*\"?([^[:space:]\;\&\|\"]+) ]] && { k=${BASH_REMATCH[1]}; k=${k##*/}; k=${k%.*}; }
    [[ "$line" =~ \>[[:space:]]*\"?([^[:space:]\;\&\|\"]+\.exit) ]] && x=${BASH_REMATCH[1]}
    [[ "$x" == *'$'* ]] && x=$(eval "printf '%s' \"$x\"")
    i=${#L[@]}; L[$i]=$line; S[$i]=$s; K[$i]=${k:-run$i}; X[$i]=$x
  done
  exec 3<&-
done
N=${#L[@]}; [ "$N" -gt 0 ] || { echo "runpar: no runs"; exit 2; }

# order: longest first by the durations of earlier calls (unknown ones first), else as given
declare -A D
[ -f "$DUR" ] && while IFS=$'\t' read -r a b; do [ -n "$a" ] && D[$a]=$b; done < "$DUR"
ORD=()
if [ "$ORDER" = 1 ] && [ "$SERIAL" = 0 ]; then
  while read -r _ i; do ORD+=("$i"); done < <(for ((i = 0; i < N; i++)); do d=${D[${K[$i]}]:-100000}; echo "${d%.*} $i"; done | sort -k1,1nr -k2,2n)
else
  for ((i = 0; i < N; i++)); do ORD+=("$i"); done
fi

# the settings copies for instances 02..16
UD=""
prefs_on() {
  UD=${RUNPAR_UDIR:-}
  if [ -z "$UD" ]; then
    local d; d=$(powershell.exe -NoProfile -Command "[Environment]::GetFolderPath('MyDocuments')" 2>/dev/null | tr -d '\r')
    [ -n "$d" ] && d=$(cygpath -u "$d" 2>/dev/null); [ -d "$d" ] || d="$USERPROFILE/Documents"
    UD="$d/Command and Conquer Generals Zero Hour Data"
  fi
  [ -d "$UD" ] || { echo "runpar: no user data folder $UD: settings not copied"; UD=""; return; }
  local b n f kept=0
  for b in Options Skirmish; do for n in $(seq -w 2 16); do f="$UD/${b}_Instance$n.ini"
    if [ ! -e "$f.runpar_bak" ] && [ -e "$f" ]; then mv -f "$f" "$f.runpar_bak"; kept=$((kept + 1)); fi
    if [ -f "$UD/$b.ini" ]; then cp -f "$UD/$b.ini" "$f"; else rm -f "$f"; fi
  done; done
  echo "runpar: Options.ini, Skirmish.ini copied to instances 02-16 in $UD ($kept kept aside)"
}
prefs_off() {
  [ -n "$UD" ] || return; local b n f
  for b in Options Skirmish; do for n in $(seq -w 2 16); do f="$UD/${b}_Instance$n.ini"
    rm -f "$f"; [ -e "$f.runpar_bak" ] && mv -f "$f.runpar_bak" "$f"
  done; done; UD=""
}
PID=(); IX=(); T0=(); WT=()
stopall() { for p in "${PID[@]}"; do [ -n "$p" ] && kill "$p" 2>/dev/null; done; prefs_off; exit 130; }
trap prefs_off EXIT; trap stopall INT TERM
[ "$SERIAL" = 0 ] && prefs_on
for ((k = 0; k < J; k++)); do
  WT[$k]="$RT/w$k"; command -v cygpath > /dev/null && WT[$k]=$(cygpath -w "$RT/w$k")
done

start() { # start <slot> <run>
  local k=$1 i=$2
  usnow; T0[$i]=$NOW; IX[$k]=$i
  if [ "$SERIAL" = 1 ]; then
    bash -c "${L[$i]}" > "$RT/logs/$i.txt" 2>&1 < /dev/null &
  else
    rm -rf "$RT/w$k"; mkdir -p "$RT/w$k"
    TEMP="${WT[$k]}" TMP="${WT[$k]}" bash -c "${L[$i]}" > "$RT/logs/$i.txt" 2>&1 < /dev/null &
  fi
  PID[$k]=$!
}
declare -A CODES
CNT=(); SUM=(); FIRST=(); LAST=(); LONG=(); LONGN=(); BADN=(); BAD=0
finish() { # finish <slot> <status>
  local k=$1 rc=$2 i=${IX[$k]} s c e
  usnow; s=${S[$i]}; e=$(( NOW - T0[$i] ))
  c=$rc; if [ -n "${X[$i]}" ] && [ -r "${X[$i]}" ]; then c=$(tr -d '\r' < "${X[$i]}"); c=${c##* }; fi
  [ -s "$RT/logs/$i.txt" ] && tr -d '\r' < "$RT/logs/$i.txt"
  CNT[$s]=$(( ${CNT[$s]:-0} + 1 )); SUM[$s]=$(( ${SUM[$s]:-0} + e )); CODES[$s:$c]=$(( ${CODES[$s:$c]:-0} + 1 ))
  { [ -z "${FIRST[$s]}" ] || [ "${T0[$i]}" -lt "${FIRST[$s]}" ]; } && FIRST[$s]=${T0[$i]}
  { [ -z "${LAST[$s]}" ] || [ "$NOW" -gt "${LAST[$s]}" ]; } && LAST[$s]=$NOW
  [ "$e" -gt "${LONG[$s]:-0}" ] && { LONG[$s]=$e; LONGN[$s]=${K[$i]}; }
  [ "$c" != 0 ] && { BAD=$((BAD + 1)); BADN[$s]="${BADN[$s]} ${K[$i]}($c)"; }
  D[${K[$i]}]=$(( e / 1000000 )).$(( e / 100000 % 10 ))
}
HAVEP=0; (( BASH_VERSINFO[0] > 5 || (BASH_VERSINFO[0] == 5 && BASH_VERSINFO[1] >= 1) )) && HAVEP=1
[ -n "$RUNPAR_NOWAITP" ] && HAVEP=0
echo "runpar: $N runs in ${#SN[@]} sets, $J workers$([ "$SERIAL" = 1 ] && echo ', serial as written' || echo ", time limits x$(( TS10 / 10 )).$(( TS10 % 10 )) ($NSC)") (NUMBER_OF_PROCESSORS ${NUMBER_OF_PROCESSORS:-?})"
usnow; TSTART=$NOW; next=0; running=0
for ((k = 0; k < J && next < N; k++)); do start $k "${ORD[$next]}"; next=$((next + 1)); running=$((running + 1)); done
while (( running > 0 )); do
  k=-1
  if (( HAVEP )); then
    WP=""; wait -n -p WP; rc=$?
    for ((q = 0; q < J; q++)); do [ -n "$WP" ] && [ "${PID[$q]}" = "$WP" ] && { k=$q; break; }; done
  fi
  if (( k < 0 )); then # no wait -p (or an unknown child): look for a slot whose process has ended
    while (( k < 0 )); do
      for ((q = 0; q < J; q++)); do p=${PID[$q]}
        if [ -n "$p" ] && ! kill -0 "$p" 2>/dev/null; then wait "$p"; rc=$?; k=$q; break; fi
      done
      (( k < 0 )) && sleep 0.2
    done
  fi
  finish $k $rc; PID[$k]=""
  if (( next < N )); then start $k "${ORD[$next]}"; next=$((next + 1)); else running=$((running - 1)); fi
done
usnow; TEND=$NOW
{ for a in "${!D[@]}"; do printf '%s\t%s\n' "$a" "${D[$a]}"; done | sort; } > "$DUR.tmp" && mv -f "$DUR.tmp" "$DUR"
TS=0
for ((s = 0; s < ${#SN[@]}; s++)); do
  [ -n "${CNT[$s]}" ] || { echo "runpar ${SN[$s]}: no runs"; continue; }
  cs=""; for a in "${!CODES[@]}"; do [ "${a%%:*}" = "$s" ] && cs="$cs ${a#*:}:${CODES[$a]}"; done
  TS=$(( TS + SUM[$s] ))
  printf 'runpar %s: %d runs, exit codes%s, %d s (runs %d s, longest %s %d s)%s\n' "${SN[$s]}" "${CNT[$s]}" "$cs" \
    $(( (LAST[$s] - FIRST[$s]) / 1000000 )) $(( SUM[$s] / 1000000 )) "${LONGN[$s]}" $(( LONG[$s] / 1000000 )) \
    "$([ -n "${BADN[$s]}" ] && echo "; not 0:$(echo ${BADN[$s]} | cut -d' ' -f1-12)")"
done
W=$(( TEND - TSTART )); [ "$W" -gt 0 ] || W=1; R=$(( TS * 10 / W ))
printf 'runpar total: %d runs, %d workers, %d s (runs %d s, %d.%d times as fast)\n' "$N" "$J" $(( W / 1000000 )) \
  $(( TS / 1000000 )) $(( R / 10 )) $(( R % 10 ))
[ "$BAD" = 0 ]
