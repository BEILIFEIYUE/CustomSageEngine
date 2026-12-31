#!/bin/bash
# crccheck.sh <name|zh|all> [start|result]: plays the CRC baseline replays back without graphics (Windows, through
# tools/runwin.sh) and checks every CRC:
#   test1   test1.rep (original rules, 100 checkpoints): the CRCs this build computes against build/crc_base_test1.txt
#   6v6     ocn_6v6_base.rep (CustomSageEngine rules 1, 180): against build/crc_base_6v6.txt
#   6v6m2   ocn_6v6_m2.rep (rules 2, CORE-MATH, 181; recorded 2026-10-31): every CRC as the replay has it
#   ra3     ocn_ra3_ai12_m2.rep (Red Alert 3, rules 2, 271 at 15 logic frames a second): as the replay has it
#   ra3m3   ocn_ra3_ai12_m3.rep (Red Alert 3, rules 3: the new pathfinding; recorded 2026-11-01): as the replay has it
#   ra3m4   ocn_ra3_ai12_m4.rep (Red Alert 3, rules 4: its state machines, the new physics; landing L): as the replay has it
# zh: test1, 6v6, 6v6m2; ra3all: ra3, ra3m3, ra3m4; all: the six (about ten minutes): start it, then "crccheck.sh all result"
# until done.
# Output: build/crccheck/<name>.txt (the game's stdout); prints "<name>: N checkpoints, M differ".
# CRCCHECK_ENV="VAR=value ...": more variables for the games (e.g. CSE_FMA3_OFF=1: the rules-2 ones must not change).
R="$HOME/mnt/GeneralsGameCode"; B="$R/build"; D="$B/crccheck"
WHAT="${1:-all}"; ACT="${2:-start}"
want() { [ "$WHAT" = all ] || [ "$WHAT" = "$1" ] || { [ "$WHAT" = zh ] && [ "${1#ra3}" = "$1" ]; } || { [ "$WHAT" = ra3all ] && [ "${1#ra3}" != "$1" ]; }; }
report() {
  for n in test1 6v6 6v6m2 ra3 ra3m3 ra3m4; do
    want $n || continue
    f="$D/$n.txt"; [ -f "$f" ] || { echo "$n: no output"; continue; }
    lines=$(grep -a "^crc frame" "$f" | tr -d '\r'); c=$(echo "$lines" | grep -c .)
    if [ $n = ra3 ] || [ $n = ra3m3 ] || [ $n = ra3m4 ] || [ $n = 6v6m2 ]; then
      # our own recordings: every CRC as the replay has it ("game" = this build's, "replay" = the recorded one)
      bad=$(echo "$lines" | awk '$5 != $7' | grep -c .); what="not as the replay has them"
      first=$(echo "$lines" | awk '$5 != $7 {print $3; exit}')
    else
      # test1 (a retail replay; its own CRCs stopped matching long ago) and the old 6v6: against build/crc_base_<name>.txt.
      # "game" ($5) is the CRC this build computed; before 2026-10-30 the game printed the replay's recorded CRC there
      # during playback, so this comparison could not fail (the base files were swapped to match on that day).
      bad=$(diff <(echo "$lines" | awk '{print $3,$5}') <(tr -d '\r' < "$B/crc_base_$n.txt" | awk '{print $3,$5}') | grep -c '^<'); what="differ from crc_base_$n.txt"
      first=$(diff <(echo "$lines" | awk '{print $3,$5}') <(tr -d '\r' < "$B/crc_base_$n.txt" | awk '{print $3,$5}') | grep -m1 '^[<>]' | awk '{print $2}')
    fi
    [ -n "$first" ] && what="$what (first at frame $first)"
    echo "$n: $c checkpoints, $bad $what$( [ -f "$D/$n.exit" ] && echo ", $(cat $D/$n.exit)")"
  done
}
if [ "$ACT" = result ]; then
  for i in $(seq 1 170); do [ -f "$B/claude-build.done" ] && break; sleep 1; done
  [ -f "$B/claude-build.done" ] || { echo "(still running)"; report; exit 0; }
  report; exit 0
fi
JOB="$B/claude-jobs/crccheck_job.sh"
cat > "$JOB" <<EOS
REPO="\$(pwd)"; EXE="\$REPO/build/xmake/GeneralsMD/customsageengine.exe"; OUT="\$REPO/build/crccheck"; mkdir -p "\$OUT"
ZH="/c/personal/Command & Conquer Generals Gold/Command & Conquer Generals Zero Hour"
run_zh() { rm -f "\$OUT/\$1.txt" "\$OUT/\$1.exit"; ( cd "\$ZH" && $CRCCHECK_ENV MILES_EMU_MUTE=1 CSE_CRC_LOG=1 timeout -k 5 200 "\$EXE" -useCwd -headless -replay "\$2" > "\$OUT/\$1.txt" 2> "\$OUT/\$1.err" ); echo "exit \$?" > "\$OUT/\$1.exit"; }
run_ra3() { rm -f "\$OUT/\$1.txt" "\$OUT/\$1.exit"; $CRCCHECK_ENV MILES_EMU_MUTE=1 CSE_CRC_LOG=1 timeout -k 5 500 "\$EXE" -setCwd 'C:\\personal\\GeneralsGameCode\\GeneralsMD\\RA3Base' -quickstart -nologo -noshellmap -headless -ra3game C:/personal/56134 -ra3lang english -replay "\$2" > "\$OUT/\$1.txt" 2> "\$OUT/\$1.err"; echo "exit \$?" > "\$OUT/\$1.exit"; }
$(want test1 && echo 'run_zh test1 test1.rep')
$(want 6v6 && echo 'run_zh 6v6 ocn_6v6_base.rep')
$(want 6v6m2 && echo 'run_zh 6v6m2 ocn_6v6_m2.rep')
$(want ra3 && echo 'run_ra3 ra3 ocn_ra3_ai12_m2.rep')
$(want ra3m3 && echo 'run_ra3 ra3m3 ocn_ra3_ai12_m3.rep')
$(want ra3m4 && echo 'run_ra3 ra3m4 ocn_ra3_ai12_m4.rep')
EOS
bash "$R/tools/runwin.sh" "$JOB" 0 > /dev/null
echo "started $WHAT"
