#!/bin/bash
# steerbench.sh: P1-S1 baseline / P1-S5 comparison runner for the navigation redesign
# (docs/navigation/NAVIGATION-REDESIGN.md section 4). Runs the three steering benchmark scenarios
# headless with -perfReport so the SteeringBaseline counters are dumped at shutdown:
#   build/steerbench/<name>.txt  ([ra3scenario] lines + [perf] + SteeringBaseline lines)
# Usage:
#   RA3GAME=<RA3 install> tools/ra3/steerbench.sh [open|choke|column] ...
#   STEER_FLAG=1  adds -ra3steering (P1-S2) for the A/B comparison runs.
# Map can be overridden with STEER_MAP (default map_mp_2_feasel1).
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$REPO/build/steerbench"
RA3GAME="${RA3GAME:?set RA3GAME to the Red Alert 3 installation}"
MAP="${STEER_MAP:-map_mp_2_feasel1}"
EXE="$REPO/build/xmake/GeneralsMD/customsageengine.exe"
mkdir -p "$OUT"
for s in "${@:-open choke column}"; do
  echo "== steer_$s =="
  "$EXE" -setCwd "$REPO/GeneralsMD/RA3Base" \
    -ra3game "$RA3GAME" -ra3lang english -quickstart -nologo -noshellmap \
    -headless -noFPSLimit -perfReport 300 ${STEER_FLAG:+-ra3steering} \
    -ra3skirmish "$MAP" \
    -ra3scenario "$REPO/tools/ra3/scenarios/steer_$s.txt" \
    > /dev/null 2> "$OUT/steer_$s.txt"
  grep -E "SteeringBaseline|ra3scenario\]" "$OUT/steer_$s.txt" | tail -15
done
