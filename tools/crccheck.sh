#!/bin/bash
# crccheck.sh <test1|6v6|zh|ra3|all> [start|result]   (zh: test1 and 6v6): plays the CRC baseline replays back without graphics (Windows, through
# tools/runwin.sh) and checks every CRC of the replay against the game's: test1.rep (100 checkpoints) and
# ocn_6v6_base.rep (180) in Zero Hour's folder, ocn_ra3_ai12.rep (271 at 15 logic frames a second) in Red Alert 3 mode.
# "all" runs the three one after another (about four minutes): start it, then "crccheck.sh all result" until done.
# Output: build/crccheck/<name>.txt (the game's stdout); prints "<name>: N checkpoints, M differ".
# CRCCHECK_ENV="VAR=value ...": more variables for the games.
R="$HOME/mnt/GeneralsGameCode"; B="$R/build"; D="$B/crccheck"
WHAT="${1:-all}"; ACT="${2:-start}"
report() {
  for n in test1 6v6 ra3; do
    [ "$WHAT" = all ] || [ "$WHAT" = $n ] || { [ "$WHAT" = zh ] && [ $n != ra3 ]; } || continue
    f="$D/$n.txt"; [ -f "$f" ] || { echo "$n: no output"; continue; }
    lines=$(grep -a "^crc frame" "$f" | tr -d '\r'); c=$(echo "$lines" | grep -c .)
    if [ $n = ra3 ]; then
      # our own recording: every CRC as the replay has it
      bad=$(echo "$lines" | awk '$5 != $7' | grep -c .); what="not as the replay has them"
    else
      # the Generals replays: the game's CRCs as in build/crc_base_<name>.txt (test1.rep's own stopped matching long ago).
      # "game" ($5) is the CRC this build computed; before 2026-10-30 the game printed the replay's recorded CRC there
      # during playback, so this comparison could not fail (the base files were swapped to match on that day).
      bad=$(diff <(echo "$lines" | awk '{print $3,$5}') <(tr -d '\r' < "$B/crc_base_$n.txt" | awk '{print $3,$5}') | grep -c '^<'); what="differ from crc_base_$n.txt"
      first=$(diff <(echo "$lines" | awk '{print $3,$5}') <(tr -d '\r' < "$B/crc_base_$n.txt" | awk '{print $3,$5}') | grep -m1 '^[<>]' | awk '{print $2}')
      [ -n "$first" ] && what="$what (first at frame $first)"
    fi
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
REPO="\$(pwd)"; EXE="\$REPO/build/xmake/GeneralsMD/generalszh.exe"; OUT="\$REPO/build/crccheck"; mkdir -p "\$OUT"
ZH="/c/personal/Command & Conquer Generals Gold/Command & Conquer Generals Zero Hour"
run_zh() { rm -f "\$OUT/\$1.txt" "\$OUT/\$1.exit"; ( cd "\$ZH" && $CRCCHECK_ENV MILES_EMU_MUTE=1 GGC_CRC_LOG=1 timeout -k 5 150 "\$EXE" -useCwd -headless -replay "\$2" > "\$OUT/\$1.txt" 2> "\$OUT/\$1.err" ); echo "exit \$?" > "\$OUT/\$1.exit"; }
run_ra3() { rm -f "\$OUT/ra3.txt" "\$OUT/ra3.exit"; $CRCCHECK_ENV MILES_EMU_MUTE=1 GGC_CRC_LOG=1 timeout -k 5 400 "\$EXE" -setCwd 'C:\\personal\\GeneralsGameCode\\GeneralsMD\\RA3Base' -quickstart -nologo -noshellmap -headless -ra3game C:/personal/56134 -ra3lang english -replay ocn_ra3_ai12.rep > "\$OUT/ra3.txt" 2> "\$OUT/ra3.err"; echo "exit \$?" > "\$OUT/ra3.exit"; }
case "$WHAT" in
  test1) run_zh test1 test1.rep ;;
  6v6) run_zh 6v6 ocn_6v6_base.rep ;;
  ra3) run_ra3 ;;
  zh) run_zh test1 test1.rep; run_zh 6v6 ocn_6v6_base.rep ;;
  all) run_zh test1 test1.rep; run_zh 6v6 ocn_6v6_base.rep; run_ra3 ;;
esac
EOS
bash "$R/tools/runwin.sh" "$JOB" 0 > /dev/null
echo "started $WHAT"
