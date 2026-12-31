#!/usr/bin/env python3
"""units.py -- CustomSageEngine R5: Red Alert 3 units, what the data says against what the game does.

The game writes what Red Alert 3's data says about every multiplayer unit and building
(RA3_UNIT_REPORT=1 or =exit: "[ra3unit] <JSON>" and "[ra3armor] <JSON>" lines on stderr), and
what a unit did in a scenario ("measure" commands: "[ra3measure] ..." lines).

    python units.py table   <facts.txt> [name ...]          the reference values, as a table
    python units.py bench   <facts.txt> <unit> [--target T] [--seconds S] [--out file]
                                                             a scenario that measures the unit
    python units.py compare <facts.txt> <run.txt> [--target T] [--sea]
                                                             expected against measured, per unit
    python units.py coverage <facts.txt> [--all] [--strict]  every unit's abilities and the scenarios
                                                             (tools/ra3/scenarios) that use them (R5.13)
    python units.py produce <facts.txt> [--out file]         a scenario: every factory makes everything it can,
                                                             one after another; the money and when each comes
                                                             out against BuildCost and BuildTime (R6.3)
    python units.py power   <facts.txt> [--out file]         a scenario that puts down every object that makes
                                                             or uses power, one after another, and checks the
                                                             player's power after each (R6.2)
    python units.py upgrades <facts.txt> [--out file]        a scenario: every unit at each veterancy level and
                                                             after each upgrade (full health, vision, range,
                                                             attribute modifiers, speed, damage taken) (R6.10 (4))
    python units.py summary <facts.txt> [name ...]           the values at each level and after each upgrade (R6.10 (4))

The bench scenario (map_mp_2_feasel1, the flat grass north of the first start position's bay; --sea: the sea
west of it, for ships that go only on water, against a ship):
  1. the unit and a target of the enemy (default SovietPowerPlant; it holds its fire) a little outside the
     unit's range; the unit attacks it for S seconds (default 20);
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
import os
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
        if available(w) or surfaced(u, w):
            return w['weapon']
    return None


def surfaced(u, w):
    """(R5.13) a submarine's weapon it fires surfaced: it comes up to fire (its weapon while submerged is a dummy that
    only brings it up)"""
    return 'SUBMARINE' in u.get('kind', '').split() and w['status'] == 'SURFACED' and not w['upgrade']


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
        if (available(w) or surfaced(u, w)) and anti in w['weapon']['anti'].split():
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


def target_class(u, sea=False):
    """the class (RequiredAntiMask) a target falls in (sea: it is on the water)"""
    kind = (u or {}).get('kind', '').split()
    if 'STRUCTURE' in kind:
        return 'ANTI_STRUCTURE'
    if 'AIRCRAFT' in kind:
        return 'ANTI_AIRBORNE_VEHICLE'
    return 'ANTI_WATER' if sea else 'ANTI_GROUND'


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
    if args.sea:
        # (R5.13) a ship that goes only on water: the sea west of the first start position, the target north of it
        # (a ship of the enemy that holds its fire)
        place = ['0: spawn a me %s at 330 1880 facing 90' % args.unit,
                 '0: spawn t enemy %s near a 0 %d facing 270' % (args.target, int(rng + 60)),
                 '0: t stance HOLD_FIRE']
        where = 'the sea west of the first start position'
    else:
        # the flat grass north of the first start position's bay (R3.12: anchor); (R5.13) a unit that cannot move (a
        # base defence): the target well in its range (the gap between the two at 80% of it)
        tu = units.get(args.target)
        dx = int(rng + 60) if u.get('speed') else int(0.8 * rng + circle(u) + circle(tu))
        place = ['0: anchor at 1520 1980',
                 '0: spawn a me %s near start -420 -140 facing 0' % args.unit,
                 '0: spawn t enemy %s near a %d 0 facing 180' % (args.target, dx),
                 '0: t stance HOLD_FIRE']
        where = 'the flat grass north of the first start position\'s bay'
    lines = [
        '# bench for %s (tools/ra3/units.py bench): attacks %s for %d s, then drives 600 north and back' % (args.unit, args.target, args.seconds),
        '# map: -ra3skirmish map_mp_2_feasel1 (%s)' % where,
        '',
    ] + place + [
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
        anti = target_class(target, getattr(args, 'sea', False))
        firing = slot_weapons(u, anti)
        w = firing[0] if firing else None
        print('== %s (%s)%s' % (tmpl, side_of(u), ', %d slots fire' % len(firing) if len(firing) > 1 else ''))
        if tmpl in FLOWN_BY_A_POWER:
            # (R6.10 (4)) an aircraft a power sends: it flies its way and goes (the bench cannot drive it)
            print('  (flown by a power: %s)' % FLOWN_BY_A_POWER[tmpl])
            continue
        rows = []
        fight = ms[0]
        if w:
            # every slot's weapon fires on its own: their shot rates add up
            fast = sum(max(x['clip'], 1) / cycle(x)[0] for x in firing if cycle(x)[0] > 0)
            slow = sum(max(x['clip'], 1) / cycle(x)[1] for x in firing if cycle(x)[1] > 0)
            shots = int(fight['shots'])
            got = float(fight['interval']) if shots > 1 else None
            # (R5.13) the target destroyed before the first clip was out and reloaded: no reload among the gaps
            died = int(fight.get('target_died', -1))
            if died >= 0 and w['clip'] > 1 and shots <= w['clip'] * len(firing):
                got = None
            if len(firing) == 1 and w['clip'] > 1 and shots > w['clip']:
                # (a clip: its shots close together, then the reload; the average over a part of a clip is off,
                # so per shot = a whole clip's time, the shortest gaps and the longest one, over its size)
                n = w['clip']
                got = ((n - 1) * float(fight['min_interval']) + float(fight['max_interval'])) / n
            same_slots = len(firing) > 1 and len(set(x['name'] for x in firing)) == 1
            if same_slots:
                # (R5.13) several slots with the same weapon (the Shogun's two turrets): one slot's own shots (the
                # slot that fired most), as one weapon
                per_slot = [(int(v), k[:-len('_shots')]) for k, v in fight.items() if k.startswith('slot') and k.endswith('_shots')]
                if per_slot:
                    n_shots, key = max(per_slot)
                    n = max(w['clip'], 1)
                    got = float(fight[key + '_interval'])
                    if n > 1 and n_shots > n:
                        got = ((n - 1) * float(fight[key + '_min_interval']) + float(fight[key + '_max_interval'])) / n
                    elif n > 1:
                        got = None
                    fast, slow = n / cycle(w)[0], n / cycle(w)[1]
            label, exp = 'shot interval (s)', (1 / fast, 1 / slow) if fast and slow else None
            # (R6.10 (4)) a weapon that reloads at its airfield (AutoReloadsClip RETURN_TO_BASE): one clip's shots, without
            # the reload
            if w.get('auto_reload') == 2 and shots <= max(w['clip'], 1) * len(firing):
                each = 1 if w.get('pre_attack_type', 'PER_SHOT') == 'PER_SHOT' else 0
                exp = (each * w['pre_attack'][0] + w['firing'][0] + w['cooldown'][0],
                       each * w['pre_attack'][1] + w['firing'][1] + w['cooldown'][1])
                label = 'shot interval, one clip (s)'
            # (R6.10 (4)) an aircraft that comes round for its passes (CirclesForAttack): it fires when it is round again,
            # at most this often
            elif u.get('circles_for_attack') and exp:
                exp = (exp[0], 99.0)
                label = 'shot interval, passes (s)'
            rows.append((label, exp, got))
            # (the range is measured between the bounding circles of the two, as in Zero Hour, whose code
            # SAGE keeps: the centre distance less both radii)
            gap = float(fight['first_shot_distance'])
            if gap >= 0:
                gap -= circle(target) + circle(u)
            rows.append(('first shot gap (<= range)', w['range'], gap if float(fight['first_shot_distance']) >= 0 else None))
            # (R5.13) several slots with the same weapon (the Shogun's two turrets): per shot as one weapon
            same = len(set(x['name'] for x in firing)) == 1
            if len(firing) > 1 and not same:
                # several slots with different weapons (R5.13): each weapon's hits their own size (the shots mix: a rate
                # over 20 s is off by the bursts of the clips); every weapon's damage is among the sizes of the hits
                # measured, and the frequent sizes are some weapon's (or two hits in one frame)
                exps = []
                for x in firing:
                    sc = scalar(armors, target['armor'], x.get('damage_type')) if target else None
                    if sc is not None and 'damage' in x:
                        exps.append(x['damage'] * sc)
                sizes = [(float(a), int(c)) for a, c in (e.split(':') for e in fight.get('hits_by_amount', '').split(',') if ':' in e)]
                near = lambda a, e: abs(a - e) <= max(0.05 * e, 0.05)
                if exps and sizes:
                    common = [a for a, c in sizes if c >= 3]
                    # (hits in one frame are one: of a weapon twice, or of two weapons)
                    sums = exps + [e + f for i, e in enumerate(exps) for f in exps[i:]]
                    ok = all(any(near(a, e) for a, _ in sizes) for e in exps) and \
                        all(any(near(a, e) for e in sums) for a in common)
                    rows.append(('damage per hit, each weapon', '/'.join('%.2f' % e for e in exps),
                                 '/'.join('%.2f' % a for a, _ in sizes[:len(exps) + 1]), ok))
            sc = scalar(armors, target['armor'], w.get('damage_type')) if target else None
            exp = w['damage'] * sc if sc is not None and 'damage' in w and (len(firing) == 1 or same) else None
            # (R5.13) the damage from the shooter (a shotgun) tapers off to taper_off at its radius: at the gap
            # between the two (from the shooter's bounding circle, as the range)
            if exp is not None and w.get('at_self') and w.get('radius') and w.get('taper_off', -1) >= 0 and gap >= 0:
                exp = (w['damage'] - (w['damage'] - w['taper_off']) * min(gap, w['radius']) / w['radius']) * sc
            # (the last shot's damage may come after the measurement ends; shots that land in the same frame
            # are counted as one hit: then per shot)
            hits, shots = int(fight['hits']), int(fight['shots'])
            count = hits if hits >= shots - 1 else shots
            # (a slow projectile's last shots land after the measurement ends: per hit)
            if w.get('speed') and float(w['speed']) < 5000 and any(n == 'ProjectileNugget' for n in w.get('nuggets', [])) and hits:
                count = hits
            per = float(fight['damage']) / count if count else None
            # (R5.13) a submarine: its dummy shots (that bring it up) do 1 now and then: the middle hit
            if 'SUBMARINE' in u.get('kind', '').split() and 'hit_median' in fight:
                per = float(fight['hit_median'])
            # (R5.13) a sweep each shot starts (the Dolphin's sonar wave): its damage on top, per shot
            sw = u.get('sweep')
            starts = any(n in ('ActivateLinearDamageNugget', 'ActivateCircularDamageNugget') for n in w.get('nuggets', []))
            if sw and starts and exp is not None and target:
                sc_sw = scalar(armors, target['armor'], sw.get('damage_type'))
                if sc_sw is not None:
                    exp += sw['damage'] * sc_sw
                    per = float(fight['damage']) / shots if shots else None
            # (R5.13) shots that scatter and damage that tapers off: a shot that lands off the centre does less;
            # the full damage is the most (and the hits to destroy the target the fewest)
            scatters = w.get('scatter', 0) > 0 and w.get('radius', 0) > 0 and w.get('taper_off', -1) >= 0
            if len(firing) == 1 or same:
                died = int(fight.get('target_died', -1))
                if died >= 0 and exp and target and target.get('health'):
                    # (R5.13) the target destroyed: its last hit took only what was left; the hits it took instead
                    least = float(-(-target['health'] // exp))
                    # (several slots: their shots may land in the same frame, one hit as counted)
                    several = len(firing) > 1
                    if several:
                        least = float(-(-target['health'] // (exp * len(firing))))
                    note = ' (scatter: at least)' if scatters else ' (slots at once: at least)' if several else ''
                    # (R6.10 (4)) the hits it took, when they were enough (a bomber's clip: its bombs on the way when the
                    # target died), but not more than the shots, and not the tiny ones (the Dolphin's wave each shot, a
                    # submarine's dummy now and then)
                    sizes = [(float(a), int(c)) for a, c in (e.split(':') for e in fight.get('hits_by_amount', '').split(',') if ':' in e)]
                    real = hits - sum(c for a, c in sizes if a < 0.1 * exp)
                    took = float(min(real, count)) if real >= least else float(count)
                    rows.append(('hits to destroy the target' + note, (least, 99.0) if note else least, took))
                else:
                    rows.append(('damage per shot' + (' (scatter: at most)' if scatters else ''),
                                 (0.0, exp) if scatters and exp is not None else exp, per))
        for drive in ms[1:3]:
            # (R5.13) an amphibious unit: its land or its water speed, whichever it drove at
            got = float(drive['top_speed'])
            exp = u.get('speed')
            if u.get('speeds') and exp is not None:
                exp = min(u['speeds'], key=lambda v: abs(v - got))
            rows.append(('top speed', exp, got))
        if len(ms) > 2:
            turn = 180.0 / u['turn_time'] if u.get('turn_time') else None
            got = float(ms[2]['top_turn_rate'])
            # (R5.13) an amphibious unit: its land or its water locomotor's
            if turn is not None and u.get('turn_times'):
                rates = [180.0 / x for x in u['turn_times'] if x]
                if rates:
                    turn = min(rates, key=lambda v: abs(v - got))
            rows.append(('top turn rate (deg/s)', turn, got))
        for row in rows:
            what, exp, got = row[:3]
            if len(row) > 3:
                # (worked out already)
                worst = max(worst, 0 if row[3] else 1)
                print('  %-28s expected %-10s measured %-10s %s' % (what, exp, got, 'ok' if row[3] else 'DIFFERS'))
                continue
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


# (R6.10 (4)) aircraft a power sends (they fly their way to the target and go: the bench cannot drive them), and the
# scenarios that test them
FLOWN_BY_A_POWER = {
    'AlliedSupersonicBomber': 'the Allies\' Precision Strike, powers4',
    'SovietSupportBomber': 'the Soviets\' Desolator Airstrike, powers4',
    'Soviet_BombingRun': 'Natasha\'s bombing run, powers4',
}


# (R5.13) abilities a scenario does not use by the "ability" command: what uses them, or where they belong
OTHERWISE = {
    'SpecialPower_PaintTargetTrigger': 'by its weapon, the target painter (modifiers)',
    'SpecialPower_PaintTargetTrigger_HighTechnology': 'by its weapon, after an upgrade (R6)',
    'SpecialPower_WeaponScrambler': 'by its weapon, the scrambler (scrambler)',
    'SpecialPower_AthenaCannonTrigger': 'by its weapon, the cannon (the bench)',
    'SpecialPower_JapanScoutInfantryAttachWeaponDummy': 'by its weapon, attaching (attach)',
    'SpecialPower_PrimageDisguise': 'by itself, standing still (disguise)',
    'SpecialPower_UnpackReplaceSelf': 'R6 (building)',
    'SpecialPower_PackReplaceSelf': 'R6 (building)',
    'SpecialPower_ConstructSovietBunker': 'R6 (building)',
    'SpecialPowerVacuumBomb': 'R6 (super weapons)',
    'SpecialPower_EjectPassengersUntargeted': 'R6 (the bombers of the protocols)',
    'SpecialPowerCaptureControlPoint': 'not in skirmish (control points)',
}


def cmd_coverage(args):
    """(R5.13) every unit's abilities, and the scenarios that use each ("<alias> ability <power>" for an alias
    spawned as that unit)"""
    import glob
    units, _ = read_facts(args.facts)
    used = {}  # (template, power) -> scenarios
    for path in sorted(glob.glob(os.path.join(args.scenarios, '*.txt'))):
        alias = {}
        scenario = os.path.splitext(os.path.basename(path))[0]
        with open(path, encoding='utf-8', errors='replace') as f:
            for line in f:
                line = line.split('#', 1)[0].strip()
                m = re.match(r'^(?:\d+|every \d+|after \d+)\s*:\s*(.*)$', line)
                if not m:
                    continue
                w = m.group(1).split()
                if len(w) >= 4 and w[0] == 'spawn':
                    alias[w[1]] = w[3].replace('RA3_', '')
                elif len(w) >= 3 and w[1] == 'ability' and w[0] in alias:
                    used.setdefault((alias[w[0]], w[2].replace('RA3_', '')), set()).add(scenario)
                elif len(w) >= 4 and w[1] == 'voice' and w[2] == 'ability' and w[0] in alias:
                    used.setdefault((alias[w[0]], w[3].replace('RA3_', '')), set()).add(scenario + ' (voice)')
    total = covered = otherwise = 0
    missing = []
    for name in sorted(units):
        abilities = units[name].get('abilities', [])
        if not abilities:
            continue
        cells = []
        for a in abilities:
            total += 1
            by = sorted(s for s in used.get((name, a), ()) if not s.endswith('(voice)'))
            if by:
                covered += 1
                cells.append('%s (%s)' % (a, ', '.join(by)))
            elif a in OTHERWISE:
                otherwise += 1
                cells.append('%s: %s' % (a, OTHERWISE[a]))
            else:
                missing.append((name, a))
                cells.append('%s: NOT TESTED' % a)
        if args.all or any(c.endswith('NOT TESTED') for c in cells):
            print('%s (%s): %s' % (name, side_of(units[name]), '; '.join(cells)))
    print('%d of %d abilities used by a scenario, %d otherwise (by a weapon, by itself) or later (R6), %d not tested'
          % (covered, total, otherwise, len(missing)))
    return 1 if missing and args.strict else 0


def cmd_power(args):
    """(R6.2) every object with an EnergyProduction, put down one after another for the local player (on the grass
    north of the anchor, a grid 120 apart); after each, the power it makes and uses since the start ("mark power")
    must have grown by that much: EnergyProduction > 0 makes, < 0 uses"""
    units, _ = read_facts(args.facts)
    objs = sorted((u for u in units.values() if u.get('energy') and side_of(u) != '?'),
                  key=lambda u: (side_of(u), u['name']))
    out = ['# Power (R6.2), made by tools/ra3/units.py power: every object that makes or uses power (EnergyProduction),',
           '# put down one after another; the power the local player makes and uses grows by its EnergyProduction.',
           '# Map: -ra3skirmish map_mp_2_feasel1; without graphics: -headless -noFPSLimit.',
           '', '0: anchor at 1520 1980', '1: mark power']
    made = used = 0
    t = 4
    for i, u in enumerate(objs):
        dx, dy = -540 + (i % 10) * 120, 120 + (i // 10) * 120
        e = int(u['energy'])
        if e > 0:
            made += e
        else:
            used -= e
        out.append('%d: spawn p%d me %s near start %d %d facing 270' % (t, i, u['name'], dx, dy))
        out.append('%d: expect power produced = %d' % (t + 1, made))
        out.append('%d: expect power consumed = %d' % (t + 1, used))
        t += 3
    out.append('%d: quit' % (t + 2))
    text = '\n'.join(out) + '\n'
    if args.out:
        with open(args.out, 'w', encoding='utf-8') as f:
            f.write(text)
        print('%d objects: makes %d, uses %d -> %s' % (len(objs), made, used, args.out))
    else:
        sys.stdout.write(text)


def cmd_produce(args):
    """(R6.3) every factory of the three sides (an object whose command set builds units; not the airfields: their
    aircraft need parking places, R6.6) put down for the local player with what its units need (every RequiredObject,
    the first of requires_any, the NeededUpgrades given to the player), ten power plants and 10 000 000; at frame 10 it
    queues everything it builds. Expected: the money goes down by the sum of their BuildCosts at once; the n-th comes
    out BuildTime x 30 + the door's opening time x 30 frames after the one before (the first: after the queueing).
    Naval yards on the sea west of the start position; the others on the grass north of it."""
    units, _ = read_facts(args.facts)
    factories = sorted((u for u in units.values() if u.get('builds') and side_of(u) != '?'
                        and 'AIRFIELD' not in u.get('kind', '').split()), key=lambda u: (side_of(u), u['name']))
    out = ['# Production of every unit (R6.3), made by tools/ra3/units.py produce: every factory makes all it can,',
           '# one after another; the money and when each comes out (BuildCost, BuildTime, the door).',
           '# Map: -ra3skirmish map_mp_2_feasel1; without graphics: -headless -noFPSLimit.', '',
           '0: anchor at 1520 1980', '0: money 10000000']
    for i in range(10):
        out.append('0: spawn pp%d me SovietPowerPlant near start %d %d facing 270' % (i, -900 + i * 200, 1200))
    needed = set()
    for f in factories:
        for b in [f['name']] + list(f['builds']):
            u = units.get(b, {})
            needed.update(u.get('requires', []))
            if u.get('requires_any'):
                needed.add(u['requires_any'][0])
    needed -= set(f['name'] for f in factories)
    for i, n in enumerate(sorted(needed)):
        out.append('0: spawn rq%d me %s near start %d %d facing 270' % (i, n, -900 + (i % 10) * 200, 1450 + (i // 10) * 220))
    land = sea = 0
    events = []   # (frame, unit)
    cost = 0
    for k, f in enumerate(factories):
        name = 'f%d' % k
        if 'NavalYard' in f['name']:
            out.append('0: spawn %s me %s near start -1150 %d facing 270' % (name, f['name'], -300 + sea * 350))
            sea += 1
        else:
            out.append('0: spawn %s me %s near start %d %d facing 270' % (name, f['name'], -800 + (land % 6) * 320,
                                                                        300 + (land // 6) * 420))
            land += 1
        t = 10
        door = round(float(f.get('door_open', 0)) * 30)
        for b in f['builds']:
            u = units.get(b)
            if not u:
                continue
            out.append('10: %s produce %s' % (name, b))
            cost += int(u.get('cost', 0))
            # (the next one starts the frame after this one is out)
            t += round(float(u.get('build_time', 0)) * 30) + door + 1
            events.append((t, b))
    # the upgrades its units need: on the factory (an object upgrade) or the player's (the command gives a player
    # upgrade to the player)
    for k, f in enumerate(factories):
        ups = sorted(set(up for b in f['builds'] for up in units.get(b, {}).get('needs_upgrades', [])))
        for up in ups:
            out.append('1: f%d upgrade RA3_%s' % (k, up))
    out.append('11: expect money = %d' % (10000000 - cost))
    # (and what each factory still has to make, for the log)
    for k in range(len(factories)):
        out.append('every 150: expect f%d queue >= 0' % k)
    # what the buildings give when they are up (a refinery's free miner)
    count = {}
    for f in factories + [units[n] for n in needed if n in units]:
        for sp in f.get('spawns', []):
            count[sp] = count.get(sp, 0) + 1
    last = 0
    def made(b, by):
        return count.get(b, 0) + sum(1 for t2, b2 in events if b2 == b and t2 <= by)
    for t, b in sorted(events):
        out.append('%d: expect objects %s = %d' % (t - 3, b, made(b, t - 3)))
        out.append('%d: expect objects %s >= %d' % (t + 3, b, made(b, t + 3)))
        last = max(last, t)
    out.append('%d: quit' % (last + 10))
    lines = out[:5] + sorted(out[5:], key=lambda l: int(l.split(':')[0]) if not l.startswith('every') else 0)
    text = '\n'.join(lines) + '\n'
    if args.out:
        with open(args.out, 'w', encoding='utf-8') as f:
            f.write(text)
        print('%d factories, %d units, %d frames -> %s' % (len(factories), len(events), last + 10, args.out))
    else:
        sys.stdout.write(text)


def modifiers_of(facts_list):
    """(R6.10 (4)) {ATTRIBUTE: product} of attribute modifiers' facts ("modifiers": [[TYPE, value], ...])"""
    out = {}
    for m in facts_list:
        for t, v in m.get('modifiers', []):
            out[t] = out.get(t, 1.0) * v
    return out


def level_modifiers(u, rank):
    """(R6.10 (4)) the attribute modifiers a unit has at that veterancy rank (1 regular .. 4 heroic): those of every
    rank up to it (each level adds its own)"""
    mods = []
    for lv in u.get('levels', []):
        if 1 < lv['rank'] <= rank:
            mods += lv['modifiers']
    return mods


def is_sea(u):
    """a ship or a submarine (on the sea)"""
    kind = u.get('kind', '').split()
    return 'SHIP' in kind or 'SUBMARINE' in kind


# the attribute types whose effect the scenario reads off the object itself; the others as the modifier's product
SEEN = {'HEALTH_MULT': 'maxhealth', 'VISION': 'vision'}


def heroic_weapon(u):
    """(R6.10 (4)) the main weapon of a heroic unit: its weapon set's entry for the statuses its heroic level's upgrades
    give (StatusBitsUpgrade: WEAPON_UPGRADED_01, the _Veteran weapons) in the main weapon's slot, if it has one"""
    ups = set(up for lv in u.get('levels', []) if lv['rank'] == 4 for up in lv.get('upgrades', []))
    given = set(st for su in u.get('status_upgrades', []) if ups & set(su['upgrades']) for st in su['set'].split())
    main = None
    for w in u.get('weapons', []):
        if available(w) or surfaced(u, w):
            main = w
            break
    if not main:
        return None
    for w in u.get('weapons', []):
        if (w['slot'], w['slot_id'], w['ordering']) == (main['slot'], main['slot_id'], main['ordering']) and \
                w['status'] and set(w['status'].split()) <= given and not w['upgrade']:
            return w['weapon']
    return main['weapon']


def upgraded_checks(name, u, mods, t, heroic=False):
    """the expectations for an object with those modifiers' products (heroic: its heroic weapon)"""
    out = []
    for typ, v in sorted(mods.items()):
        if typ in SEEN and SEEN[typ] == 'maxhealth' and u.get('health'):
            out.append('%d: expect %s maxhealth = %.2f' % (t, name, u['health'] * v))
        elif typ in SEEN and SEEN[typ] == 'vision' and u.get('vision'):
            out.append('%d: expect %s vision = %.2f' % (t, name, u['vision'] * v))
        out.append('%d: expect %s modifier %s = %.3f' % (t, name, typ, v))
    if 'RANGE' in mods:
        # (the main weapon's; the engine keeps a quarter cell inside it: 2.5)
        w = heroic_weapon(u) if heroic else main_weapon(u)
        # (not a submarine's: it is under water, its weapon a dummy till it comes up)
        if w and w.get('range') and 'SUBMARINE' not in u.get('kind', '').split():
            out.append('%d: expect %s range RA3_%s = %.2f' % (t, name, w['name'], max(w['range'] * mods['RANGE'] - 2.5, 0)))
    return out


def cmd_upgrades(args):
    """(R6.10 (4)) a scenario: what the veterancy levels and the upgrades bring every unit (its facts' "levels" and
    "upgrade_modifiers"): a copy of it at each level, a copy with each object upgrade, a copy after every player upgrade;
    their full health, vision, weapon range and the attribute modifiers they have. Units on the grass north of the
    anchor (ships on the sea west of it), 60 apart; those with a SPEED modifier also drive 300 (measured: the top
    speed), those with an ARMOR modifier take a Guardian tank's shell (60 CANNON)."""
    units, armors = read_facts(args.facts)
    out = ['# What veterancy and upgrades bring (R6.10 (4)), made by tools/ra3/units.py upgrades: full health, vision,',
           '# weapon range and the attribute modifiers of each unit at each level and after each upgrade.',
           '# Map: -ra3skirmish map_mp_2_feasel1; without graphics: -headless -noFPSLimit.', '',
           '0: anchor at 1520 1980', '0: money 1000000']
    land = sea = 0
    n = 0
    t = 5
    events = []

    def place(u):
        nonlocal land, sea
        if is_sea(u):
            x, y = 230 + (sea % 4) * 70, 1500 + (sea // 4) * 70
            sea += 1
        else:
            x, y = 900 + (land % 20) * 60, 1450 + (land // 20) * 60
            land += 1
        return x, y

    def spawn(u, frame):
        nonlocal n
        name = 'x%d' % n
        n += 1
        x, y = place(u)
        events.append('%d: spawn %s me %s at %d %d facing 90' % (frame, name, u['name'], x, y))
        events.append('%d: %s stance HOLD_FIRE' % (frame, name))
        return name

    def behaviour(name, u, mods, frame):
        # (a speed: it drives 300 north; a damage taken: a Guardian tank's shell)
        if 'SPEED' in mods and u.get('speed'):
            events.append('%d: measure %s' % (frame, name))
            events.append('%d: %s move near %s 0 300' % (frame, name, name))
            events.append('%d: expect %s topspeed >= %.2f' % (frame + 300, name, u['speed'] * mods['SPEED'] * 0.97))
            events.append('%d: expect %s topspeed <= %.2f' % (frame + 300, name, u['speed'] * mods['SPEED'] * 1.03))
        if 'ARMOR' in mods and u.get('health'):
            sc = scalar(armors, u.get('armor'), 'CANNON')
            if sc is not None:
                events.append('%d: g%s fire RA3_AlliedAntiVehicleVehicleTech1Cannon %s' % (frame, name, name))
                hurt = 60 * sc * mods['ARMOR']
                full = u['health'] * mods.get('HEALTH_MULT', 1.0)
                events.append('%d: expect %s health = %.2f' % (frame + 60, name, full - hurt))
                return 'g' + name
        return None

    shooters = []
    # the levels: a copy at each
    for name in sorted(units):
        u = units[name]
        if side_of(u) == '?':
            continue
        for rank in (2, 3, 4):
            mods = modifiers_of(level_modifiers(u, rank))
            if not mods:
                continue
            x = spawn(u, t)
            events.append('%d: %s level %d' % (t + 1, x, rank - 1))
            events.extend(upgraded_checks(x, u, mods, t + 3, heroic=rank == 4))
            t += 2
    # the object upgrades: a copy with each
    players = set()
    for name in sorted(units):
        u = units[name]
        for um in u.get('upgrade_modifiers', []):
            mods = modifiers_of([um['modifier']])
            if any(um.get('player', [])):
                players.update(up for up, pl in zip(um['upgrades'], um['player']) if pl)
                continue
            x = spawn(u, t)
            events.append('%d: %s upgrade RA3_%s' % (t + 1, x, um['upgrades'][0]))
            events.extend(upgraded_checks(x, u, mods, t + 3))
            g = behaviour(x, u, mods, t + 5)
            if g:
                shooters.append((g, t))
            t += 2
    # the player upgrades: all of them, then a copy of each unit they change
    t += 5
    first = None
    for name in sorted(units):
        u = units[name]
        mods_list = [um['modifier'] for um in u.get('upgrade_modifiers', []) if any(um.get('player', []))]
        if not mods_list:
            continue
        mods = modifiers_of(mods_list)
        x = spawn(u, t + 2)
        if first is None:
            first = x
            for up in sorted(players):
                events.append('%d: %s upgrade RA3_%s' % (t + 3, x, up))
        events.extend(upgraded_checks(x, u, mods, t + 6))
        g = behaviour(x, u, mods, t + 8)
        if g:
            shooters.append((g, t + 2))
        t += 2
    # the shooters (the enemy's, holding their fire): by their targets
    for g, frame in shooters:
        target = g[1:]
        events.append('%d: spawn %s enemy AlliedAntiVehicleVehicleTech1 near %s 100 0 facing 180' % (frame + 1, g, target))
        events.append('%d: %s stance HOLD_FIRE' % (frame + 1, g))
    last = max(int(e.split(':')[0]) for e in events)
    events.append('%d: quit' % (last + 10))
    events.sort(key=lambda e: int(e.split(':')[0]))
    text = '\n'.join(out + events) + '\n'
    if args.out:
        with open(args.out, 'w', encoding='utf-8') as f:
            f.write(text)
        print('%d copies, %d player upgrades, %d frames -> %s' % (n, len(players), last + 10, args.out))
    else:
        sys.stdout.write(text)


def cmd_summary(args):
    """(R6.10 (4)) the R6 summary: every unit's values regular, veteran, elite and heroic, and after the upgrades that
    change them (from its facts): full health, damage, shots a second, range, vision, speed; a markdown table"""
    units, _ = read_facts(args.facts)
    print('| unit | side | | health | damage | rate | range | vision | speed |')
    print('|---|---|---|---|---|---|---|---|---|')

    def row(name, side, label, u, mods):
        w = main_weapon(u)
        f = lambda key, base: ('%.0f' % (base * mods.get(key, 1.0))) if base else '-'
        rate = None
        if w:
            lo, hi = cycle(w)
            rate = max(w['clip'], 1) / ((lo + hi) / 2) if lo + hi > 0 else None
        print('| %s | %s | %s | %s | %s | %s | %s | %s | %s |' % (
            name, side, label, f('HEALTH_MULT', u.get('health')),
            ('%.1f' % (w['damage'] * mods.get('DAMAGE_MULT', 1.0))) if w and 'damage' in w else '-',
            ('%.2f' % (rate * mods.get('RATE_OF_FIRE', 1.0))) if rate else '-',
            f('RANGE', w['range'] if w else None), f('VISION', u.get('vision')), f('SPEED', u.get('speed'))))

    for name in args.names or sorted(units):
        u = units.get(name)
        if not u or side_of(u) == '?':
            continue
        row(name, side_of(u), 'regular', u, {})
        for rank, label in ((2, 'veteran'), (3, 'elite'), (4, 'heroic')):
            mods = modifiers_of(level_modifiers(u, rank))
            if mods:
                row('', '', label, u, mods)
        for um in u.get('upgrade_modifiers', []):
            mods = modifiers_of([um['modifier']])
            row('', '', '+' + ' '.join(um['upgrades']), u, mods)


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
    b.add_argument('--sea', action='store_true', help='a ship that goes only on water: on the sea, against a ship')
    b.add_argument('--out')
    c = sub.add_parser('compare')
    c.add_argument('facts')
    c.add_argument('run')
    c.add_argument('--target', default='SovietPowerPlant')
    c.add_argument('--sea', action='store_true', help='the target was on the water')
    v = sub.add_parser('coverage', help='every unit\'s abilities and the scenarios that use them')
    v.add_argument('facts')
    v.add_argument('--scenarios', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), 'scenarios'))
    v.add_argument('--all', action='store_true', help='also the units whose abilities are all used')
    v.add_argument('--strict', action='store_true', help='exit 1 when one is not used')
    r = sub.add_parser('produce', help='a scenario: every factory makes all it can; money and times')
    r.add_argument('facts')
    r.add_argument('--out')
    w = sub.add_parser('power', help='a scenario: every object that makes or uses power, and the player\'s power')
    w.add_argument('facts')
    w.add_argument('--out')
    g = sub.add_parser('upgrades', help='a scenario: what veterancy and upgrades bring every unit (R6.10 (4))')
    g.add_argument('facts')
    g.add_argument('--out')
    m = sub.add_parser('summary', help='every unit\'s values at each level and after its upgrades (R6.10 (4))')
    m.add_argument('facts')
    m.add_argument('names', nargs='*')
    args = ap.parse_args()
    if args.cmd == 'upgrades':
        cmd_upgrades(args)
    elif args.cmd == 'summary':
        cmd_summary(args)
    elif args.cmd == 'power':
        cmd_power(args)
    elif args.cmd == 'produce':
        cmd_produce(args)
    elif args.cmd == 'table':
        cmd_table(args)
    elif args.cmd == 'bench':
        cmd_bench(args)
    elif args.cmd == 'coverage':
        sys.exit(cmd_coverage(args))
    else:
        sys.exit(cmd_compare(args))


if __name__ == '__main__':
    main()
