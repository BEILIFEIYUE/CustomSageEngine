#!/bin/bash
# maps.sh <map> [<map> ...]: on the device, starts a skirmish on each Red Alert 3 map in Red Alert 3
# mode without graphics (Windows, through ~/runwin.sh) and prints the map report the game writes once
# the game has started (terrain, water, start positions, the players' starting buildings, ore and
# tech buildings, objects without a definition). A map is a short name (map_mp_2_feasel1) or a path
# below data\maps. RA3_MAPS_TIMEOUT: seconds per map (default 60).
# Output: build/ra3maps/<map>.txt (the game's stderr) and a summary line per map.
JOB=$HOME/tools/ra3maps_job.sh
MAPS="$*"
QUOTED=$(for m in "$@"; do printf "'%s' " "$m"; done)   # (names like "x_(y)")
cat > $JOB <<EOS
REPO="\$(cd "\$(dirname "\$0")/.." && pwd)"
EXE="\$REPO/build/xmake/GeneralsMD/customsageengine.exe"
OUT="\$REPO/build/ra3maps"; mkdir -p "\$OUT"
for m in $QUOTED; do
  RA3_MAP_REPORT_EXIT=1 timeout -k 5 ${RA3_MAPS_TIMEOUT:-60} "\$EXE" -setCwd 'C:\\personal\\GeneralsGameCode\\GeneralsMD\\RA3Base' \\
    -ra3game C:/personal/56134 -ra3lang english -quickstart -nologo -noshellmap -headless -ra3skirmish "\$m" \\
    > /dev/null 2> "\$OUT/\$m.txt"
  echo "\$m exit \$?" >> "\$OUT/exit.txt"
done
echo done >> "\$OUT/exit.txt"
EOS
D=$HOME/mnt/GeneralsGameCode/build/ra3maps
rm -rf $D; mkdir -p $D
$HOME/runwin.sh $JOB 175 > /dev/null
for m in "$@"; do
  f="$D/$m.txt"
  [ -f "$f" ] || { echo "$m: not run"; continue; }
  starts=$(grep -a "start positions:" "$f" | sed 's/.*positions: *//' | wc -w)
  cys=$(grep -a "^\[ra3game\]   player [1-9].*: [1-9][0-9]* objects" "$f" | wc -l)
  ore=$(grep -a "OreNode x" "$f" | sed 's/.*OreNode x\([0-9]*\).*/\1/')
  tech=$(grep -a "TechStructure x\|Derrick x" "$f" | sed 's/.*\] *//; s/:.*//' | tr '\n' ' ')
  miss=$(grep -a "map objects: [0-9]* (" "$f" | sed 's/.*, \([0-9]*\) without.*/\1/')
  rep=$(grep -ac "map report" "$f")
  echo "$m: report $rep, starts $starts, players with objects $cys, ore ${ore:-0}, $tech| objects without a definition ${miss:-?}"
done
