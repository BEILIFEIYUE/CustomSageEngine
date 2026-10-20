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
  interval    = (aims x PreAttackDelay + ClipSize x FiringDuration + (ClipSize - 1) x CoolDownDelayBetweenShots
                 + ClipReloadTime) / ClipSize, aims = ClipSize (PER_SHOT), 1 (PER_CLIP, PER_BURST) or 0,
                 from the shortest to the longest times
  range       = AttackRange, between the bounding circles of the two (a box's circle reaches its
                corners): the first shot's centre distance less both radii is at most this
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


def available(w):
    """whether a weapon set entry fires from the start: the statuses the unit starts with (its toggle
    abilities' default states) allow it and it needs no upgrade"""
    if 'available' in w:
        return w['available']
    return not w['status'] and not w['upgrade']


def main_weapon(u):
    """the first weapon available from the start"""
    for w in u.get('weapons', []):
        if available(w):
            return w['weapon']
    return None


def slot_weapons(u, anti):
    """per weapon slot (hardpoint / turret and its ID, in order) the weapon that fires at a target of this
    class (e.g. 'ANTI_STRUCTURE'): the first by Ordering that needs no status and no upgrade and may target
    it. Red Alert 3's slots fire at the same time (the engine: IndependentSlots, R5.2)"""
    slots = {}
    order = []
    for w in u.get('weapons', []):
        key = (w['slot'], w['slot_id'])
        if key not in slots:
            slots[key] = []
            order.append(key)
        if available(w) and anti in w['weapon']['anti'].split():
            slots[key].append(w)
    out = []
    for key in order:
        ws = sorted(slots[key], key=lambda w: ORDERING.index(w['ordering']) if w['ordering'] in ORDERING else 9)
        if ws:
            out.append(ws[0]['weapon'])
    return out


ORDERING = ['PRIMARY_WEAPON', 'SECONDARY_WEAPON', 'TERTIARY_WEAPON', 'QUATERNARY_WEAPON', 'QUINARY_WEAPON']


def cycle(w):
    """seconds per clip, (shortest, longest): the aiming (PreAttackType: before every shot, once a clip, or
    only before the first shot at a target), every shot's firing time, the cool-downs between the shots of
    the clip, the reload (R5.2); a clip of 0 is one shot"""
    n = max(w['clip'], 1)
    aims = {'PER_SHOT': n, 'PER_CLIP': 1, 'PER_BURST': 1}.get(w.get('pre_attack_type', 'PER_SHOT'), 0)
    reload = w['reload'] if w['clip'] > 0 else [0, 0]
    lo = aims * w['pre_attack'][0] + n * w['firing'][0] + max(n - 1, 0) * w['cooldown'][0] + reload[0]
    hi = aims * w['pre_attack'][1] + n * w['firing'][1] + max(n - 1, 0) * w['cooldown'][1] + reload[1]
    return lo, hi


def target_class(u):
    """the class (RequiredAntiMask) a target falls in"""
    kind = (u or {}).get('kind', '').split()
    if 'STRUCTURE' in kind:
        return 'ANTI_STRUCTURE'
    if 'AIRCRAFT' in kind:
        return 'ANTI_AIRBORNE_VEHICLE'
    return 'ANTI_GROUND'


def circle(u):
    """the radius of the bounding circle in the plane (a box: its corner)"""
    g = (u or {}).get('geometry')
    if not g:
        return 0.0
    if g['type'] == 'BOX':
        return (g['major'] ** 2 + g['minor'] ** 2) ** 0.5
    return g['major']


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
        anti = target_class(target)
        firing = slot_weapons(u, anti)
        w = firing[0] if firing else None
        print('== %s (%s)%s' % (tmpl, side_of(u), ', %d slots fire' % len(firing) if len(firing) > 1 else ''))
        rows = []
        fight = ms[0]
        if w:
            # every slot's weapon fires on its own: their shot rates add up
            fast = sum(max(x['clip'], 1) / cycle(x)[0] for x in firing if cycle(x)[0] > 0)
            slow = sum(max(x['clip'], 1) / cycle(x)[1] for x in firing if cycle(x)[1] > 0)
            shots = int(fight['shots'])
            got = float(fight['interval']) if shots > 1 else None
            if len(firing) == 1 and w['clip'] > 1 and shots > w['clip']:
                # (a clip: its shots close together, then the reload; the average over a part of a clip is off,
                # so per shot = a whole clip's time, the shortest gaps and the longest one, over its size)
                n = w['clip']
                got = ((n - 1) * float(fight['min_interval']) + float(fight['max_interval'])) / n
            rows.append(('shot interval (s)', (1 / fast, 1 / slow) if fast and slow else None, got))
            # (the range is measured between the bounding circles of the two, as in Zero Hour, whose code
            # SAGE keeps: the centre distance less both radii)
            gap = float(fight['first_shot_distance'])
            if gap >= 0:
                gap -= circle(target) + circle(u)
            rows.append(('first shot gap (<= range)', w['range'], gap if float(fight['first_shot_distance']) >= 0 else None))
            if len(firing) > 1:
                # several slots: the damage per second they do together (the shots of different weapons mix)
                dps = 0.0
                for x in firing:
                    sc = scalar(armors, target['armor'], x.get('damage_type')) if target else None
                    lo_x, hi_x = cycle(x)
                    if sc is None or 'damage' not in x or lo_x + hi_x <= 0:
                        dps = None
                        break
                    dps += max(x['clip'], 1) * 2 / (lo_x + hi_x) * x['damage'] * sc
                first = int(fight['first_shot'])
                seconds = (int(fight['frames']) - first) / 30.0 if first >= 0 else 0
                rows.append(('damage per second', dps, float(fight['damage']) / seconds if seconds > 0 else None))
            sc = scalar(armors, target['armor'], w.get('damage_type')) if target else None
            exp = w['damage'] * sc if sc is not None and 'damage' in w and len(firing) == 1 else None
            # (the last shot's damage may come after the measurement ends; shots that land in the same frame
            # are counted as one hit: then per shot)
            hits, shots = int(fight['hits']), int(fight['shots'])
            count = hits if hits >= shots - 1 else shots
            # (a slow projectile's last shots land after the measurement ends: per hit)
            if w.get('speed') and float(w['speed']) < 5000 and any(n == 'ProjectileNugget' for n in w.get('nuggets', [])) and hits:
                count = hits
            per = float(fight['damage']) / count if count else None
            if len(firing) == 1:
                rows.append(('damage per shot', exp, per))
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
                # (two logic frames: times are rounded up to frames, and a shot takes a frame of the attack)
                ok = exp[0] - 0.067 <= got <= exp[1] + 0.067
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
