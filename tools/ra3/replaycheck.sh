#!/bin/bash
# replaycheck.sh <replay> <recorded stdout>: on the device, plays a Red Alert 3 replay back (Windows, through
# ~/runwin.sh) and compares its CRCs with the ones the game printed while it was recorded (R7.8 (3)).
#   <replay>           its file in the user's Replays folder, e.g. ocn_ra3_replay_test.rep (tests/shell/replay.lua
#                      keeps one)
#   <recorded stdout>  the recording game's stdout, run with CSE_CRC_LOG=1 ("logic crc frame N CRC" lines)
# REPLAYCHECK_WINDOWED=1: played back in a window (muted, at the game's own pace) instead of without graphics.
# Output: build/replaycheck/{out,err}.txt; prints "CRC SAME" when every CRC of the replay is the recorded one, in the
# same order, and the replay's own check ("crc frame N game X replay Y") found no difference. (The game's last CRC may
# not be in the replay: left on a checkpoint's frame, the recording stops before it is written.)
# (R9.3) A network game's replay (the players' CRCs, checked at the frames the network chose) has no frame 0: the recorded
# game's first checkpoint is then left out.
# (R8.9) A long replay (the thirty minutes of ocn_ra3_ai12.rep): REPLAYCHECK_TIMEOUT=<seconds> for the game (default 160);
# when it has not finished within the wait (REPLAYCHECK_WAIT, default 175 seconds) the job goes on: "(still running)",
# and the same command with REPLAYCHECK_RESUME=1 waits for it again (it does not start it again) and compares.
# (R10.11) REPLAYCHECK_ENV="VAR=value ...": more variables for the game (a change turned off, to see what changed the CRCs).
REP="$1"
REC="$2"
MODE="-headless"
[ -n "$REPLAYCHECK_WINDOWED" ] && MODE="-win -xres 1024 -yres 576"
JOB=$HOME/tools/replaycheck_job.sh
B=$HOME/mnt/GeneralsGameCode/build
if [ -z "$REPLAYCHECK_RESUME" ]; then
cat > $JOB <<EOS
REPO="\$(cd "\$(dirname "\$0")/.." && pwd)"
EXE="\$REPO/build/xmake/GeneralsMD/customsageengine.exe"
OUT="\$REPO/build/replaycheck"; rm -rf "\$OUT"; mkdir -p "\$OUT"
${REPLAYCHECK_ENV} MILES_EMU_MUTE=1 CSE_CRC_LOG=1 timeout -k 5 ${REPLAYCHECK_TIMEOUT:-160} "\$EXE" -setCwd 'C:\\personal\\GeneralsGameCode\\GeneralsMD\\RA3Base' \\
  -quickstart -nologo -noshellmap $MODE -ra3game C:/personal/56134 -ra3lang english -replay '$REP' > "\$OUT/out.txt" 2> "\$OUT/err.txt"
echo "exit \$?" > "\$OUT/exit.txt"
EOS
$HOME/runwin.sh $JOB ${REPLAYCHECK_WAIT:-175} > /dev/null
else
  # (as runwin.sh does once its job is done)
  for i in $(seq 1 ${REPLAYCHECK_WAIT:-175}); do [ -f $B/claude-build.done ] && break; sleep 1; done
  [ -f $B/claude-build.done ] && { cp $B/claude-cmd.sh.orig $B/claude-cmd.sh; echo rungame > $B/claude-mode.txt; }
fi
if [ ! -f $B/claude-build.done ]; then
  echo "(still running)"
  exit 0
fi
D=$HOME/mnt/GeneralsGameCode/build/replaycheck
cat $D/exit.txt 2>/dev/null
played=$(grep -a "^crc frame" $D/out.txt | tr -d '\r')
recorded=$(grep -a "^logic crc frame" "$REC" | tr -d '\r' | awk '{print $5}')
# (R9.3) a network game's replay has the checkpoints its players compared, from frame 100: not the first one, frame 0
first=$(echo "$played" | head -1 | awk '{print $5}')
if [ -n "$first" ] && [ "$first" != "$(echo "$recorded" | head -1)" ] && [ "$first" = "$(echo "$recorded" | sed -n 2p)" ]; then
  recorded=$(echo "$recorded" | tail -n +2)
fi
n=$(echo "$recorded" | grep -c .)
m=$(echo "$played" | grep -c .)
bad=$(echo "$played" | awk '$5 != $7' | grep -c .)
if [ "$m" -gt 0 ] && [ "$m" -ge $((n - 1)) ] && [ "$(echo "$played" | awk '{print $5}')" = "$(echo "$recorded" | head -$m)" ] && [ "$bad" = 0 ]; then
  echo "CRC SAME ($m checkpoints of $n recorded)"
else
  echo "CRC DIFFERS ($n recorded, $m played, $bad not as the replay has them)"
fi
