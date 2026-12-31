#!/usr/bin/env python3
r"""sweep.py -- CustomSageEngine R11.3 (2): the player's operations on every unit and building, with the real mouse.

    python sweep.py gen    --facts <facts.txt> --out build/sweep --win-out C:/personal/GeneralsGameCode/build/sweep
                           [--size 1280x720] [--only name,name]
    python sweep.py report --logs build/sweep/logs [--out build/ra3audit/sweep_report.txt]
    python sweep.py sheets --shots build/sweep/shots --out <folder>

gen: one scenario for each of the multiplayer units and buildings of facts.txt (the game's RA3_UNIT_REPORT lines: 137),
sw_NNN_<name>.txt, on map_mp_2_feasel1. The unit ("u", the local player's) stands on the flat grass north of the first
start position's bay (on the sea west of it: what goes only on water, a naval yard); round it its own transport (a
Riptide ACV: tr), its power plant (pw), the enemy's tank (eu, holding its fire) and barracks (eb), a neutral oil derrick
(od), the map's house nearest the start (hs) and ore node (ore), healed every 5 s. Data/Lua/tests/game/sweep.lua does the
operations and logs each; and job.sh (through ~/runwin.sh, on Windows) runs them windowed at that size, the game's
CSE_MSG_LOG and CSE_RA3_GAP on, the pictures in shots/<size>/. When one crashes (an exit code but the timeout's, or a new
ReleaseCrashInfo.txt / crash dump), the crash report and the last action begun go to logs/<scenario>.crash<k>.txt and
it runs again without that action (up to 4 times).

report: for each unit and action, what the game got (the [msg] lines of the local player's commands between its begin
and its end), whether the unit changed, the gaps first seen then ([ra3gap] first), and the crashes; a summary at the
top. The report has Electronic Arts' names in it: write it in build/ (not committed).

sheets: each unit's pictures (shots/<size>/sw_NNN_<name>_<k>_<what>.bmp) side by side in one picture, <out>/<size>/
sw_NNN_<name>.png.
"""
import argparse
import collections
import glob
import json
import os
import re
import sys

ANCHOR = (1520, 1980)
LAND = (1120, 1830)          # (the orders scenario's: tools/ra3/scenarios/orders.txt)
SEA = (975, 2600)            # (the rule matrix's water lane: matrix.py)
WATER_ONLY = {"SovietAntiNavyShipTech2", "AlliedNavalYard", "SovietNavalYard", "JapanNavalYard"}
FACTION = {"Allied": "Allies", "Soviet": "Soviet", "Japan": "Japan"}


def read_facts(path):
    units = []
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            if line.startswith('[ra3unit] '):
                units.append(json.loads(line[len('[ra3unit] '):]))
    return units


def faction_of(name):
    for k, v in FACTION.items():
        if name.startswith(k):
            return v
    return "Allies"


def on_water(u):
    kinds = u.get('kind', '').split()
    loco = u.get('locomotor') or ''
    return 'SHIP' in kinds or 'WaterLocomotor' in loco or u['name'] in WATER_ONLY


def scenario(u, tag):
    me = faction_of(u['name'])
    enemy = "Soviet" if me != "Soviet" else "Allies"
    plant = {"Allies": "AlliedPowerPlant", "Soviet": "SovietPowerPlant", "Japan": "JapanPowerPlant"}[me]
    tank = "SovietAntiVehicleVehicleTech3" if enemy == "Soviet" else "AlliedAntiVehicleVehicleTech3"
    barracks = "SovietBarracks" if enemy == "Soviet" else "AlliedBarracks"
    x, y = SEA if on_water(u) else LAND
    lines = [
        "# sweep.py gen (R11.3 (2)): the player's operations on %s with the real mouse, Data/Lua/tests/game/sweep.lua."
        % u['name'],
        "# Map: -ra3skirmish map_mp_2_feasel1, windowed (-win -xres W -yres H -noFPSLimit).",
        "",
        "faction: %s %s" % (me, enemy),
        "0: anchor at %d %d" % ANCHOR,
        "0: money 100000",
        "0: spawn tr me AlliedAntiInfantryVehicle at 1300 1830 facing 0",
        "0: spawn pw me %s at 1140 1420 facing 315" % plant,
        "0: spawn eb enemy %s at 1420 1460 facing 315" % barracks,
        "0: spawn eu enemy %s at 1120 1580 facing 90" % tank,
        "0: spawn od neutral OilDerrick at 760 1560 facing 0",
        "0: find hs YU_Bungalow01 near start 0 0",
        "0: find ore OreNode near start 0 0",
        "0: spawn u me %s at %d %d facing 0" % (u['name'], x, y),
        "0: eu stance HOLD_FIRE",
    ] + (["0: u health 60"] if 'STRUCTURE' in u.get('kind', '').split() else []) + [
        "0: lua tests.game.sweep u tag=%s @SKIP@" % tag,
        "1: camera near start -400 -150",
        "every 150: eu heal",
        "every 150: eb heal",
        "every 150: pw heal",
        "every 150: tr heal",
        "2400: quit",
        "",
    ]
    return "\n".join(lines)


def cmd_gen(args):
    units = read_facts(args.facts)
    if args.only:
        want = set(args.only.split(','))
        units = [u for u in units if u['name'] in want]
    units.sort(key=lambda u: u['name'])
    os.makedirs(args.out, exist_ok=True)
    os.makedirs(os.path.join(args.out, 'logs'), exist_ok=True)
    w, h = args.size.lower().split('x')
    names = []
    for i, u in enumerate(units):
        tag = "sw_%03d_%s" % (i, u['name'])
        with open(os.path.join(args.out, tag + '.in'), 'w', newline='\n') as f:
            f.write(scenario(u, tag))
        names.append(tag)
    win = args.win_out.rstrip('/')
    size = "%sx%s" % (w, h)
    job = r'''# sweep.py gen: each scenario windowed (%(size)s) on map_mp_2_feasel1 (through runwin.sh); a crash: again without
# the action begun last (up to 4 times)
REPO="$(cd "$(dirname "$0")/.." && pwd)"
EXE="$REPO/build/xmake/GeneralsMD/customsageengine.exe"
OUT="$REPO/build/sweep"
DATA="$USERPROFILE/Documents/Command and Conquer Generals Zero Hour Data"
export MILES_EMU_MUTE=1 CSE_MSG_LOG=1 CSE_RA3_GAP=1 CSE_RA3_LOGIC_CLOCK=1
export VK8_DUMP_DIR='%(win)s/shots/%(size)s'
# (an earlier run's logs and pictures kept aside: <dir>.<when>)
stamp="$(date +%%Y%%m%%d-%%H%%M%%S)"
for d in "$OUT/logs/%(size)s" "$OUT/shots/%(size)s"; do
  [ -d "$d" ] && mv "$d" "$d.$stamp"
done
mkdir -p "$OUT/logs/%(size)s" "$OUT/shots/%(size)s"
: > "$OUT/logs/%(size)s/summary.txt"
for s in %(names)s; do
  skip=""
  for try in 1 2 3 4 5; do
    sed "s/@SKIP@/${skip:+skip=$skip}/" "$OUT/$s.in" > "$OUT/$s.txt"
    before="$(ls -l "$DATA/ReleaseCrashInfo.txt" 2>/dev/null) $(ls "$DATA/CrashDumps" 2>/dev/null | wc -l)"
    timeout -k 5 300 "$EXE" -setCwd 'C:\personal\GeneralsGameCode\GeneralsMD\RA3Base' -ra3game C:/personal/56134 -ra3lang english -quickstart -nologo -noshellmap -win -xres %(w)s -yres %(h)s -noFPSLimit -ra3skirmish map_mp_2_feasel1 -ra3scenario "%(win)s/$s.txt" > /dev/null 2> "$OUT/logs/%(size)s/$s.$try.txt"
    code=$?
    after="$(ls -l "$DATA/ReleaseCrashInfo.txt" 2>/dev/null) $(ls "$DATA/CrashDumps" 2>/dev/null | wc -l)"
    last="$(grep -a '\[sweep\] begin ' "$OUT/logs/%(size)s/$s.$try.txt" | tail -1 | sed 's/.*\[sweep\] begin \([0-9]*\) .*/\1/')"
    done_="$(grep -ac '\[sweep\] all done' "$OUT/logs/%(size)s/$s.$try.txt")"
    if [ "$before" = "$after" ] && [ "$done_" != "0" ]; then
      echo "$s: try $try exit $code all-done" >> "$OUT/logs/%(size)s/summary.txt"
      break
    fi
    what=CRASH; [ "$before" = "$after" ] && [ $code -eq 124 ] && what=HANG
    { echo "$what: exit $code, the action begun last: $last"; [ "$before" != "$after" ] && cat "$DATA/ReleaseCrashInfo.txt" 2>/dev/null; ls -l "$DATA/CrashDumps" 2>/dev/null | tail -3; } > "$OUT/logs/%(size)s/$s.crash$try.txt"
    echo "$s: try $try $what exit $code at action $last" >> "$OUT/logs/%(size)s/summary.txt"
    [ -z "$last" ] && break
    skip="${skip:+$skip,}$last"
  done
done
echo done >> "$OUT/logs/%(size)s/summary.txt"
''' % {"size": size, "win": win, "names": " ".join(names), "w": w, "h": h}
    with open(os.path.join(args.out, 'job_%s.sh' % size), 'w', newline='\n') as f:
        f.write(job)
    print("%d scenarios, job_%s.sh" % (len(names), size))


BEGIN = re.compile(r'\[ra3scenario\] t=(\d+) lua: \[sweep\] begin (\d+) (.*)$')
END = re.compile(r'\[ra3scenario\] t=(\d+) lua: \[sweep\] end (\d+) (.*?): (.*); changed (yes|no)$')
MSG = re.compile(r'\[msg\] frame (\d+) player (\d+) (\S+)')
# (not the player's commands: the replay camera each frame, the game's own)
NOT_COMMANDS = {'MSG_SET_REPLAY_CAMERA', 'MSG_NEW_GAME', 'MSG_ENABLE_RETALIATION_MODE', 'MSG_CREATE_SELECTED_GROUP'}
GAP = re.compile(r'\[ra3gap\] first \(frame (\d+)\): (.*)$')


def parse_log(path):
    actions, msgs, gaps = [], [], []
    unit = None
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.rstrip('\r\n')
            m = BEGIN.search(line)
            if m:
                actions.append({'n': int(m.group(2)), 'what': m.group(3), 'begin': int(m.group(1)), 'end': None})
                continue
            m = END.search(line)
            if m:
                for a in actions:
                    if a['n'] == int(m.group(2)) and a['end'] is None:
                        a.update(end=int(m.group(1)), result=m.group(4), changed=m.group(5))
                continue
            m = MSG.search(line)
            if m:
                if m.group(3) not in NOT_COMMANDS:
                    msgs.append((int(m.group(1)), int(m.group(2)), m.group(3)))
                continue
            m = GAP.search(line)
            if m:
                gaps.append((int(m.group(1)), m.group(2)))
                continue
            if '[sweep] unit ' in line:
                unit = line.split('[sweep] unit ', 1)[1]
    return unit, actions, msgs, gaps


def cmd_report(args):
    out = []
    w = out.append
    totals = collections.Counter()
    body = []
    for size_dir in sorted(glob.glob(os.path.join(args.logs, '*'))):
        if not os.path.isdir(size_dir) or '.' in os.path.basename(size_dir):
            continue
        size = os.path.basename(size_dir)
        tags = sorted({re.match(r'(sw_\d+_[^.]+)\.', os.path.basename(p)).group(1)
                       for p in glob.glob(os.path.join(size_dir, 'sw_*.txt'))})
        for tag in tags:
            runs = sorted(glob.glob(os.path.join(size_dir, tag + '.[0-9].txt')))
            crashes = sorted(glob.glob(os.path.join(size_dir, tag + '.crash*.txt')))
            totals['units'] += 1
            body.append('')
            body.append('== %s %s: %d run(s), %d crash(es)' % (size, tag, len(runs), len(crashes)))
            for c in crashes:
                totals['crashes'] += 1
                first = open(c, encoding='utf-8', errors='replace').readline().strip()
                body.append('  CRASH %s: %s' % (os.path.basename(c), first))
            if not runs:
                continue
            unit, actions, msgs, gaps = parse_log(runs[-1])
            body.append('  %s' % (unit or '?'))
            for a in actions:
                totals['actions'] += 1
                end = a['end'] if a['end'] is not None else 10 ** 9
                sent = [m[2] for m in msgs if a['begin'] <= m[0] <= end]
                kinds = collections.Counter(sent)
                new_gaps = [g[1] for g in gaps if a['begin'] <= g[0] <= end]
                if a['end'] is None:
                    totals['unfinished'] += 1
                if a.get('changed') == 'yes':
                    totals['changed'] += 1
                if new_gaps:
                    totals['gaps'] += 1
                body.append('  %2d %-34s %-38s changed %-3s sent %s%s' % (
                    a['n'], a['what'], (a.get('result') or 'NOT FINISHED')[:38], a.get('changed', '-'),
                    ', '.join('%s x%d' % kv if kv[1] > 1 else kv[0] for kv in sorted(kinds.items())) or '-',
                    ('; gaps: ' + ' | '.join(new_gaps)) if new_gaps else ''))
    w('sweep (R11.3 (2)): %d units, %d actions, %d crashes, %d actions not finished, %d changed the unit, %d with new gaps'
      % (totals['units'], totals['actions'], totals['crashes'], totals['unfinished'], totals['changed'], totals['gaps']))
    text = '\n'.join(out + body) + '\n'
    if args.out:
        os.makedirs(os.path.dirname(args.out) or '.', exist_ok=True)
        with open(args.out, 'w', encoding='utf-8') as f:
            f.write(text)
        print(out[0])
        print('wrote %s' % args.out)
    else:
        sys.stdout.write(text)


def cmd_sheets(args):
    from PIL import Image
    made = 0
    for size_dir in sorted(glob.glob(os.path.join(args.shots, '*'))):
        if not os.path.isdir(size_dir) or '.' in os.path.basename(size_dir):
            continue
        size = os.path.basename(size_dir)
        by_tag = collections.defaultdict(list)
        for p in glob.glob(os.path.join(size_dir, 'sw_*.bmp')):
            m = re.match(r'(sw_\d+_.+?)_(\d+)_[a-z]+\.bmp$', os.path.basename(p))
            if m:
                by_tag[m.group(1)].append((int(m.group(2)), p))
        os.makedirs(os.path.join(args.out, size), exist_ok=True)
        for tag, shots in sorted(by_tag.items()):
            shots.sort()
            images = [Image.open(p).convert('RGB') for _, p in shots]
            scale = 0.5
            tw, th = int(images[0].width * scale), int(images[0].height * scale)
            cols = min(3, len(images))
            rows = (len(images) + cols - 1) // cols
            sheet = Image.new('RGB', (tw * cols, th * rows), (0, 0, 0))
            for k, im in enumerate(images):
                sheet.paste(im.resize((tw, th)), ((k % cols) * tw, (k // cols) * th))
            sheet.save(os.path.join(args.out, size, tag + '.png'))
            made += 1
    print('%d sheets in %s' % (made, args.out))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    g = sub.add_parser('gen')
    g.add_argument('--facts', required=True)
    g.add_argument('--out', default='build/sweep')
    g.add_argument('--win-out', required=True)
    g.add_argument('--size', default='1280x720')
    g.add_argument('--only')
    g.set_defaults(func=cmd_gen)
    r = sub.add_parser('report')
    r.add_argument('--logs', default='build/sweep/logs')
    r.add_argument('--out')
    r.set_defaults(func=cmd_report)
    s = sub.add_parser('sheets')
    s.add_argument('--shots', default='build/sweep/shots')
    s.add_argument('--out', required=True)
    s.set_defaults(func=cmd_sheets)
    args = ap.parse_args()
    args.func(args)


if __name__ == '__main__':
    main()
