#!/usr/bin/env python3
"""units.py -- OpenCNC R5: Red Alert 3 units, what the data says against what the game does.

The game writes what Red Alert 3's data says about every multiplayer unit and building
(RA3_UNIT_REPORT=1 or =exit: "[ra3unit] <JSON>" and "[ra3armor] <JSON>" lines on stderr), and
what a unit did in a scenario ("measure" commands: "[ra3measure] ..." lines).

    python units.py table   <facts.txt> [name ...]          the reference values, as a table
    python units.py bench   <facts.txt> <unit> [--target T] [--seconds S] [--out file]
                                                             a scenario that measures the unit
    python units.py compare <facts.txt> <run.txt> [--target T]
                                                             expected against measured, per unit

The bench scenario (map_mp_2_feasel1, open ground west of the first start position):
  1. the unit and a target building of the enemy (default SovietPowerPlant: it does not shoot back)
     a little outside the unit's range; the unit attacks it for S seconds (default 20);
  2. the unit drives 600 units north; then it turns round and drives back.
Measured: the speed (top and average while moving), the turn rate, the interval between shots,
the distance of the first shot, the damage per hit.

Expected values (R5.1; the rules are checked step by step in R5):
  speed       = the NORMAL locomotor set's Speed (units per second)
  turn rate   = 180 / the locomotor's half-turn time (degrees per second)
  interval    = (PreAttackDelay + ClipSize x FiringDuration + (ClipSize - 1) x CoolDownDelayBetweenShots
                 + ClipReloadTime) / ClipSize, from the shortest to the longest times (R5.2 settles the rules)
  range       = AttackRange (the first shot comes from at most this far from the target's edge:
                the centre distance less the target's major radius)
  per hit     = Damage x the target armor's scalar for the damage type
"""
import argparse
import json
import re
import sys


def read_facts(path):
    units, armors = {}, {}
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.strip()
            if line.startswith('[ra3unit] '):
                u = json.loads(line[len('[ra3unit] '):])
                units[u['name']] = u
            elif line.startswith('[ra3armor] '):
                a = json.loads(line[len('[ra3armor] '):])
                armors[a['name']] = a
    return units, armors


def read_measures(path):
    out = {}
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            if not line.startswith('[ra3measure] '):
                continue
            words = line[len('[ra3measure] '):].split()
            m = dict(w.split('=', 1) for w in words[2:] if '=' in w)
            m['unit'], m['template'] = words[0], words[1]
            out.setdefault(words[0], []).append(m)
    return out


def side_of(u):
    s = u.get('source', '').lower()
    for side in ('allied', 'soviet', 'japan'):
        if 'data:%s/' % side in s:
            return side
    return '?'


def main_weapon(u):
    """the first weapon that needs no status and no upgrade"""
    for w in u.get('weapons', []):
        if not w['status'] and not w['upgrade']:
            return w['weapon']
    return None


def cycle(w):
    """seconds per clip, (shortest, longest): the aiming time once, every shot's firing time, the reload
    (R5.1's reading of the data; the exact rules are R5.2's); a clip of 0 is one shot"""
    n = max(w['clip'], 1)
    lo = w['pre_attack'][0] + n * w['firing'][0] + max(n - 1, 0) * w['cooldown'][0] + w['reload'][0]
    hi = w['pre_attack'][1] + n * w['firing'][1] + max(n - 1, 0) * w['cooldown'][1] + w['reload'][1]
    return lo, hi


def scalar(armors, armor, dtype):
    a = armors.get(armor)
    if not a:
        return None
    return a['types'].get(dtype, a['default'])


def cmd_table(args):
    units, armors = read_facts(args.facts)
    names = args.names or sorted(units)
    print('| unit | side | cost | health | armor | speed | turn (deg/s) | weapon | range | damage | clip time (s) / shots |')
    print('|---|---|---|---|---|---|---|---|---|---|---|')
    for n in names:
        u = units.get(n)
        if not u:
            print('| %s | (not in the report) |' % n)
            continue
        w = main_weapon(u)
        turn = 180.0 / u['turn_time'] if u.get('turn_time') else None
        print('| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |' % (
            n, side_of(u), u['cost'], u['health'], u['armor'], u.get('speed', '-'),
            '%.0f' % turn if turn else '-', w['name'] if w else '-', w['range'] if w else '-',
            '%s %s' % (w.get('damage', '?'), w.get('damage_type', '')) if w else '-',
            ('%.2f-%.2f / %d' % (cycle(w) + (max(w['clip'], 1),))) if w else '-'))


def cmd_bench(args):
    units, _ = read_facts(args.facts)
    u = units.get(args.unit)
    if not u:
        sys.exit('%s is not in the report' % args.unit)
    w = main_weapon(u)
    rng = w['range'] if w else 150
    s = args.seconds * 30
    lines = [
        '# bench for %s (tools/ra3/units.py bench): attacks %s for %d s, then drives 600 north and back' % (args.unit, args.target, args.seconds),
        '# map: -ra3skirmish map_mp_2_feasel1 (open ground west of the first start position)',
        '',
        '0: spawn a me %s near start -420 -140 facing 0' % args.unit,
        '0: spawn t enemy %s near a %d 0 facing 180' % (args.target, int(rng + 60)),
        '1: camera a',
        '10: measure a vs t',
        '10: a attack t',
        '%d: measure a report' % (10 + s),
        '%d: a stop' % (10 + s),
        '%d: measure a' % (15 + s),
        '%d: a move near a 0 600' % (15 + s),
        '%d: measure a report' % (15 + s + 600),
        '%d: measure a' % (20 + s + 600),
        '%d: a move near a 0 -600' % (20 + s + 600),
        '%d: measure a report' % (20 + s + 1200),
        '%d: report a t' % (21 + s + 1200),
        '%d: quit' % (25 + s + 1200),
    ]
    text = '\n'.join(lines) + '\n'
    if args.out:
        with open(args.out, 'w') as f:
            f.write(text)
    else:
        sys.stdout.write(text)


def cmd_compare(args):
    units, armors = read_facts(args.facts)
    measures = read_measures(args.run)
    target = units.get(args.target)
    worst = 0
    for name, ms in measures.items():
        if name != 'a' or not ms:
            continue
        tmpl = ms[0]['template'].replace('RA3_', '')
        u = units.get(tmpl)
        if not u:
            print('%s: no reference values' % tmpl)
            continue
        w = main_weapon(u)
        print('== %s (%s)' % (tmpl, side_of(u)))
        rows = []
        fight = ms[0]
        if w:
            lo, hi = cycle(w)
            n = max(w['clip'], 1)
            got = float(fight['interval']) if int(fight['shots']) > 1 else None
            rows.append(('shot interval (s)', (lo / n, hi / n), got))
            # (weapons reach to the target's edge: the centre distance less the target's radius)
            edge = float(fight['first_shot_distance'])
            if target and target.get('geometry') and edge >= 0:
                edge -= target['geometry']['major']
            rows.append(('first shot from edge (<= range)', w['range'], edge if edge >= 0 else None))
            sc = scalar(armors, target['armor'], w.get('damage_type')) if target else None
            exp = w.get('damage', 0) * sc if sc is not None and 'damage' in w else None
            hits = int(fight['hits'])
            rows.append(('damage per hit', exp, float(fight['damage']) / hits if hits else None))
        for drive in ms[1:3]:
            rows.append(('top speed', u.get('speed'), float(drive['top_speed'])))
        if len(ms) > 2:
            turn = 180.0 / u['turn_time'] if u.get('turn_time') else None
            rows.append(('top turn rate (deg/s)', turn, float(ms[2]['top_turn_rate'])))
        for what, exp, got in rows:
            if exp is None or got is None:
                print('  %-28s expected %-10s measured %s' % (what, exp, got))
                continue
            if isinstance(exp, tuple):
                # a range (random times): the average lies within it
                ok = exp[0] - 0.034 <= got <= exp[1] + 0.034
                worst = max(worst, 0 if ok else 1)
                print('  %-28s expected %.3f-%.3f measured %-10.3f %s' % (what, exp[0], exp[1], got, 'ok' if ok else 'DIFFERS'))
                continue
            if what.startswith('first shot'):
                ok = got <= exp + 1
            else:
                ok = abs(got - exp) <= max(0.05 * abs(exp), 0.05)
            worst = max(worst, 0 if ok else 1)
            print('  %-28s expected %-10.3f measured %-10.3f %s' % (what, exp, got, 'ok' if ok else 'DIFFERS'))
    return worst


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    t = sub.add_parser('table')
    t.add_argument('facts')
    t.add_argument('names', nargs='*')
    b = sub.add_parser('bench')
    b.add_argument('facts')
    b.add_argument('unit')
    b.add_argument('--target', default='SovietPowerPlant')
    b.add_argument('--seconds', type=int, default=20)
    b.add_argument('--out')
    c = sub.add_parser('compare')
    c.add_argument('facts')
    c.add_argument('run')
    c.add_argument('--target', default='SovietPowerPlant')
    args = ap.parse_args()
    if args.cmd == 'table':
        cmd_table(args)
    elif args.cmd == 'bench':
        cmd_bench(args)
    else:
        sys.exit(cmd_compare(args))


if __name__ == '__main__':
    main()
