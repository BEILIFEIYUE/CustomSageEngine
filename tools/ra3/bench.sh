#!/bin/bash
# bench.sh <unit> [<unit> ...]: on the device, measures Red Alert 3 units against their data (R5).
#   1. the unit report, once (build/ra3bench/facts.txt; BENCH_NEW_FACTS=1 makes it again after a change
#      to the reading): what Red Alert 3's data says about every unit (RA3_UNIT_REPORT);
#   2. for each unit a bench scenario (tools/ra3/units.py bench: attacks BENCH_TARGET, default
#      SovietPowerPlant, then drives north and back), run without graphics as fast as the logic goes
#      (about 12 s a unit) on map_mp_2_feasel1;
#   3. tools/ra3/units.py compare: expected against measured, "DIFFERS" where they part.
# Output: build/ra3bench/<unit>.txt (the run's stderr) and the comparison. Windows through ~/runwin.sh.
# BENCH_SEA=1: ships that go only on water, on the sea (BENCH_TARGET a ship, e.g. SovietAntiNavyShipTech1).
# Example: tools/ra3/bench.sh AlliedAntiVehicleVehicleTech1 SovietAntiInfantryInfantry
REPO=$HOME/mnt/GeneralsGameCode
OUT=$REPO/build/ra3bench
TARGET=${BENCH_TARGET:-SovietPowerPlant}
mkdir -p $OUT
JOB=$HOME/tools/ra3bench_job.sh
ARGS="-ra3game C:/personal/56134 -ra3lang english -quickstart -nologo -noshellmap -headless -noFPSLimit -ra3skirmish map_mp_2_feasel1"
if [ ! -s $OUT/facts.txt ] || [ -n "$BENCH_NEW_FACTS" ]; then
  cat > $JOB <<EOS
REPO="\$(cd "\$(dirname "\$0")/.." && pwd)"
RA3_UNIT_REPORT=exit timeout -k 5 90 "\$REPO/build/xmake/GeneralsMD/customsageengine.exe" -setCwd 'C:\\personal\\GeneralsGameCode\\GeneralsMD\\RA3Base' $ARGS \\
  > /dev/null 2> "\$REPO/build/ra3bench/facts.txt"
EOS
  $HOME/runwin.sh $JOB 120 > /dev/null
  echo "facts: $(grep -ac '^\[ra3unit\]' $OUT/facts.txt) units, $(grep -ac '^\[ra3armor\]' $OUT/facts.txt) armors"
fi
for u in "$@"; do
  python3 $REPO/tools/ra3/units.py bench $OUT/facts.txt "$u" --target $TARGET ${BENCH_SEA:+--sea} --out $OUT/bench_$u.txt || continue
done
QUOTED=$(for m in "$@"; do printf "'%s' " "$m"; done)
cat > $JOB <<EOS
REPO="\$(cd "\$(dirname "\$0")/.." && pwd)"
for u in $QUOTED; do
  [ -f "\$REPO/build/ra3bench/bench_\$u.txt" ] || continue
  timeout -k 5 60 "\$REPO/build/xmake/GeneralsMD/customsageengine.exe" -setCwd 'C:\\personal\\GeneralsGameCode\\GeneralsMD\\RA3Base' $ARGS \\
    -ra3scenario "C:/personal/GeneralsGameCode/build/ra3bench/bench_\$u.txt" > /dev/null 2> "\$REPO/build/ra3bench/\$u.txt"
done
EOS
$HOME/runwin.sh $JOB 175 > /dev/null
for u in "$@"; do
  [ -f $OUT/$u.txt ] && python3 $REPO/tools/ra3/units.py compare $OUT/facts.txt $OUT/$u.txt --target $TARGET ${BENCH_SEA:+--sea}
done
