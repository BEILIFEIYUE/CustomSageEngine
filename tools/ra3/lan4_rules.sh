# lan4_rules.sh (run through tools/runwin.sh): a network game of 4 instances on this machine (-multiInstance, -lanTest), 4 players and 4 computers in two teams
# on map_mp_12_feasel1, 6000 frames, by the default rules (4 for Red Alert 3 since landing L): the instances' CRCs.
# LAN_RULES=<n>: the host's CSE_NEW_GAME_RULES (a network game plays by the host's version: RV= in its settings),
# e.g. LAN_RULES=3 bash tools/ra3/lan4_rules.sh; each instance's [rules] line says which version it played
REPO="$(pwd)"; EXE="$REPO/build/xmake/GeneralsMD/customsageengine.exe"
OUT="$REPO/build/multirun"; rm -rf "$OUT"; mkdir -p "$OUT"
export CSE_CRC_LOG=1 MILES_EMU_MUTE=1 CSE_RULES_LOG=1
[ -n "$LAN_RULES" ] && export CSE_NEW_GAME_RULES="$LAN_RULES"
start=$(date +%s)
for i in 1 2 3 4; do
  if [ $i = 1 ]; then ROLE="-lanTest host 4 map_mp_12_feasel1 -lanTestAI 4"; else ROLE="-lanTest join"; fi
  timeout -k 5 420 "$EXE" -setCwd 'C:\personal\GeneralsGameCode\GeneralsMD\RA3Base' -ra3game C:/personal/56134 \
    -ra3lang english -multiInstance -quickstart -nologo -noshellmap -headless $ROLE -skirmishTeams 2 -testQuitAtFrame 6000 > "$OUT/out$i.txt" 2> "$OUT/err$i.txt" &
  sleep 4
done
wait
echo "=== 4 instances done after $(( $(date +%s)-start ))s ==="
for i in 1 2 3 4; do
  n=$(grep -a -c "logic crc frame" $OUT/out$i.txt); same=$(diff <(grep -a "logic crc frame" $OUT/out1.txt | tr -d '\r') <(grep -a "logic crc frame" $OUT/out$i.txt | tr -d '\r') > /dev/null && echo match || echo DIFFER)
  echo "inst $i: $n checkpoints, $same; $(grep -a '^\[rules\]' $OUT/err$i.txt | head -1 | cut -c1-120)"
done
echo ALLDONE
