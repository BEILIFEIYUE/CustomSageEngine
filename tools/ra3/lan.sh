#!/bin/bash
# lan.sh N <map> <seconds> ["host args"] ["all args"]: on the device (R9.1), a network game on the local network of N
# instances of the game in Red Alert 3 mode on this machine (-multiInstance: addresses 127.0.0.1..N), set up by
# -lanTest (Common/TestSkirmish.h): the first hosts on <map> (a file, a name, or a number of players) and starts once the
# others have joined and accepted. Without graphics unless LAN_WINDOWED=1; muted; CSE_CRC_LOG=1. Each instance is
# killed after <seconds>. Run on Windows through ~/runwin.sh; LAN_WAIT: how long to wait for it (default 172 s; for
# longer runs ~/tools/longwait.sh, then "lan.sh report N").
# Output: build/multirun/{out,err}<i>.txt (and the pictures scripts take); prints each instance's slot, its logic CRC checkpoints and whether they are
# those of the first instance.
#   e.g. lan.sh 4 map_mp_12_feasel1 330 "-lanTestAI 4" "-skirmishTeams 2 -testQuitAtFrame 6000"
#   (4 players and 4 computers in two teams on the 12 players' map, 6000 frames)
# LAN_UI=1 (R9.2): set up with the interface instead: in windows, the first instance runs -ra3ui tests/shell/lanhost,
# the others -ra3ui tests/shell/lanjoin (the map is the scripts'); e.g. LAN_UI=1 lan.sh 2 - 150 "" "-testQuitAtFrame 900"
# LAN_ENV: more environment for all (e.g. LAN_ENV="CSE_HANG_DUMP=60": a hung instance dumps its threads' stacks).
# LAN_EXTRA_<i>: more arguments for instance i (e.g. LAN_EXTRA_3="-testHangAtFrame 600": it stops answering then).
# LAN_PLAY=1 (R9.3): tests/shell/lanplay.lua, three instances in windows: LAN_PLAY=1 LAN_WAIT=60 lan.sh 3 map_mp_4_feasel2
#   400 "-lanTestAI 1" "" (then ~/tools/longwait.sh and lan.sh report 3)
# LAN_12=1 (R9.6, the acceptance): tests/shell/lan12.lua: the first instance in a window sets up the twelve players' game
#   with the interface, the eleven others without graphics join (-lanTest join); the second team gives up at frame 900
#   (CSE_LAN_TEST_QUIT_TEAM, LAN_QUIT_TEAM to change it), the first wins; e.g. LAN_12=1 LAN_WAIT=60 lan.sh 12 - 900 ""
#   "-skirmishTeams 2" (then ~/tools/longwait.sh and lan.sh report 12)
# (R9.6) an instance that left the network game ("leaving the game at frame F": CSE_LAN_TEST_QUIT_TEAM) is compared up
# to that frame (what it ran after leaving, by itself, is not the game's)
crcs()
{
  leave=$(grep -a -o 'leaving the game at frame [0-9]*' err$1.txt | grep -o '[0-9]*$')
  grep -a "logic crc frame" out$1.txt | awk -v L="${leave:-999999999}" '$4 <= L'
}
report()
{
  cd $HOME/mnt/GeneralsGameCode/build/multirun || exit 1
  for i in $(seq 1 $1); do
    slot=$(grep -a -o 'game started ([a-z]*, slot [0-9]*' err$i.txt | grep -o '[0-9]*$')
    n=$(crcs $i | wc -l)
    first=$(crcs 1 | wc -l)
    common=$(( n < first ? n : first ))
    if diff <(crcs 1 | head -$common) <(crcs $i | head -$common) >/dev/null
    then m=match; else m=DIFFER; fi
    printf "inst %2d slot %-3s crc %3d %s %s\n" $i "$slot" $n $m "$(grep -a 'quitting\|disconnect\|mismatch' err$i.txt | tail -1)"
  done
}
if [ "$1" = report ]; then report $2; exit 0; fi
N=$1; MAP=$2; SECS=$3; HOST="$4"; ALL="$5"
VIEW="-headless"
[ -n "$LAN_WINDOWED$LAN_UI" ] && VIEW="-win -xres 1280 -yres 720"
HOSTROLE="-lanTest host $N $MAP $HOST"; JOINROLE="-lanTest join"
[ -n "$LAN_UI" ] && { HOSTROLE="-ra3ui tests/shell/lanhost $HOST"; JOINROLE="-ra3ui tests/shell/lanjoin"; }
HOSTVIEW=""; QUIT=""
if [ -n "$LAN_12" ]; then
  VIEW="-headless"; HOSTVIEW="-win -xres 1280 -yres 720"
  HOSTROLE="-ra3ui tests/shell/lan12 $HOST"; JOINROLE="-lanTest join -testQuitAtFrame ${LAN_12_LAST:-2700}"
  QUIT="export CSE_LAN_TEST_QUIT_TEAM=${LAN_QUIT_TEAM:-1:900}"
fi
if [ -n "$LAN_PLAY" ]; then
  VIEW="-win -xres 1280 -yres 720"
  LAN_EXTRA_1="-ra3ui tests/shell/lanplayhost $LAN_EXTRA_1"; LAN_EXTRA_2="-ra3ui tests/shell/lanplayjoin $LAN_EXTRA_2"
  LAN_EXTRA_3="-testHangAtFrame 600 $LAN_EXTRA_3"
fi
EXTRAS=""
for i in $(seq 1 $N); do v="LAN_EXTRA_$i"; EXTRAS="$EXTRAS EXTRA_$i='${!v}'"; done
JOB=$HOME/tools/lan_job.sh
cat > $JOB <<EOS
REPO="\$(cd "\$(dirname "\$0")/.." && pwd)"
EXE="\$REPO/build/xmake/GeneralsMD/customsageengine.exe"
OUT="\$REPO/build/multirun"; rm -rf "\$OUT"; mkdir -p "\$OUT"
export CSE_CRC_LOG=1 MILES_EMU_MUTE=1 VK8_DUMP_DIR="\$(cygpath -w "\$OUT")" $LAN_ENV
$QUIT
start=\$(date +%s)
$EXTRAS
for i in \$(seq 1 $N); do
  if [ \$i = 1 ]; then ROLE="$HOSTROLE"; V="${HOSTVIEW:-$VIEW}"; else ROLE="$JOINROLE"; V="$VIEW"; fi
  E="EXTRA_\$i"; ROLE="\$ROLE \${!E}"
  timeout -k 5 $SECS "\$EXE" -setCwd 'C:\\personal\\GeneralsGameCode\\GeneralsMD\\RA3Base' -ra3game C:/personal/56134 \\
    -ra3lang english -multiInstance -quickstart -nologo -noshellmap \$V \$ROLE $ALL > "\$OUT/out\$i.txt" 2> "\$OUT/err\$i.txt" &
  sleep 4
done
wait
echo "=== multirun of $N done after \$(( \$(date +%s)-start ))s ==="
EOS
$HOME/runwin.sh $JOB ${LAN_WAIT:-172} | grep -a "=== multirun\|still running"
report $N
