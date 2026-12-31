#!/bin/bash
# ra3crc.sh <scenario.txt> [map]: on the device, runs a -ra3scenario twice without graphics
# (Windows, through ~/runwin.sh) and compares the logic CRCs of the two runs.
#   <scenario.txt>  Windows path, e.g. C:\personal\GeneralsGameCode\tools\ra3\scenarios\guardian.txt
#   [map]           default map_mp_2_feasel1 (R7.8: run in Red Alert 3's own folder of ours, GeneralsMD/RA3Base, as the
#                   game is: the scenarios' Lua scripts are there)
# RA3CRC_WINDOWED=1: the second run with graphics (a window, muted, at the logic's own pace): the logic must
# not depend on what is drawn (e.g. the projectiles' launch bones come from the models' rest poses).
# Output: build/ra3crc/{out,err}{1,2}.txt; prints the expectations and "CRC SAME" / "CRC DIFFERS".
SCN="$1"
MAP="${2:-map_mp_2_feasel1}"
SECOND="-headless -noFPSLimit"
[ -n "$RA3CRC_WINDOWED" ] && SECOND="-win -xres 1024 -yres 576"
JOB=$HOME/tools/ra3crc_job.sh
cat > $JOB <<EOS
REPO="\$(cd "\$(dirname "\$0")/.." && pwd)"
EXE="\$REPO/build/xmake/GeneralsMD/customsageengine.exe"
OUT="\$REPO/build/ra3crc"; rm -rf "\$OUT"; mkdir -p "\$OUT"
for run in 1 2; do
  MODE="-headless -noFPSLimit"; [ \$run = 2 ] && MODE="$SECOND"
  MILES_EMU_MUTE=1 CSE_CRC_LOG=1 timeout -k 5 80 "\$EXE" -setCwd 'C:\\personal\\GeneralsGameCode\\GeneralsMD\\RA3Base' \\
    -quickstart -nologo -noshellmap \$MODE -ra3game C:/personal/56134 -ra3lang english -ra3skirmish '$MAP' -ra3scenario '$SCN' > "\$OUT/out\$run.txt" 2> "\$OUT/err\$run.txt"
  echo "run \$run exit \$?" >> "\$OUT/exit.txt"
done
EOS
$HOME/runwin.sh $JOB 175 > /dev/null
D=$HOME/mnt/GeneralsGameCode/build/ra3crc
cat $D/exit.txt 2>/dev/null
grep -a "expectations\|FAIL" $D/err1.txt | head -20
a=$(grep -a "^logic crc frame" $D/out1.txt | tr -d '\r'); b=$(grep -a "^logic crc frame" $D/out2.txt | tr -d '\r')
n=$(echo "$a" | grep -c crc)
if [ "$n" -gt 0 ] && [ "$a" = "$b" ]; then echo "CRC SAME ($n checkpoints)"; else echo "CRC DIFFERS or none ($n / $(echo "$b" | grep -c crc) checkpoints)"; fi
