#!/usr/bin/env python3
r"""matrix.py -- CustomSageEngine R11.2 (2): the rule matrix, who can attack and damage whom, the data's answer against the
engine's.

    python matrix.py gen     --xml <SageXml> --out <folder> [--win-out <the folder as Windows sees it>] [--per N]
                             [--only <regex>] [--env NAME=VALUE]
        The attackers (the three factions' units and buildings, Units/ and Structures/, that have a weapon as they
        start) against a few targets (a conscript, a Hammer tank, a barracks, a Twinblade and an Apollo in the air, a
        hydrofoil on the water, an Akula below it, a Riptide on the water and on land), each pair in turn on
        map_mp_2_feasel1: a land lane (both on land) and a shore lane (one on the water, or both). For a pair: both
        put down (the target holds its fire; one in the air is sent up), the scenario verb "query" after a second
        (what the engine says), after four seconds (whether the attacker took it on by itself), then an attack order
        and ten seconds later the last "query". Writes <out>/mx_NN.txt (scenarios of --per pairs per lane, default
        45), <out>/pairs.tsv and <out>/job.sh (runs them on Windows through runwin.sh, a log each in <out>/logs/;
        --env: also set for the games).

    python matrix.py compare --xml <SageXml> --logs <folder> [--out <folder>]
        What the data says against what the engine did, a row per pair (matrix.tsv) and a summary
        (matrix_summary.txt). The data's answer, for the attacker's weapons that it has as it starts (no upgrade,
        and the statuses it has there: a Riptide on the water WATER_LOCOMOTOR_ACTIVE; a weapon that asks for another
        status, the Hammer's cannon GENERIC_TOGGLE_STATE, counts when the engine has it):
          the weapon may target the target: RequiredAntiMask has one of the target's classes, ForbiddenAntiMask none
            (the classes: on land ANTI_GROUND, a building ANTI_STRUCTURE and ANTI_GROUND, on the water ANTI_WATER,
            below it ANTI_SUBMERGED, in the air ANTI_AIRBORNE_VEHICLE / _INFANTRY; and ANTI_INFANTRY / ANTI_VEHICLE
            by its KindOf. A model, from how the data uses ForbiddenAntiMask: the original's code is an IDA question);
          it damages it: a damage nugget (directly or in a ProjectileNugget's warhead) whose SpecialObjectFilter
            takes the target (the original's seven steps as the engine has them, R11.2 (4): Rule NONE needs all of
            Include; a filter that asks for a status the target does not have fails), times the target's armor for
            its DamageType. A weapon that hurts only through objects it makes (WeaponOCLNugget, lasers, special
            powers) is "maybe".
        Flags of a pair: engine-attacks-undamageable (the engine lets it attack what no weapon damages: a dog
        against a tank), engine-refuses (a weapon would damage it, the engine says no), chosen-not-candidate (the
        engine's choice does not damage it while another weapon would), forced-no-damage (ordered to attack, in
        reach, none in ten seconds; forced-out-of-reach: it did not get there), damage-unexpected, auto-unexpected
        (it took on by itself what it cannot damage), weapons-differ (the weapons the engine has against those the
        data gives it), dead-before-query. In the summary: each target's classes, the model's and the engine's
        (WeaponSet.cpp getVictimAntiMask), and anti-differs (a weapon's "may target" in the data and in the engine).

The report has Electronic Arts' names in it: it goes in build/ (not committed).
"""
import argparse
import collections
import math
import os
import re
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import audit  # noqa: E402  (xml_files: the data the units are made of)

FACTIONS = ["Allied", "Soviet", "Japan"]
NOT_ATTACKERS = {"Soviet_BombingRun"}   # (the protocol's bombers)
ATTACKER_DIRS = ["Units", "Structures"]

# (key, GameObject, where: land / air / water / sub)
TARGETS = [
    ("inf", "SovietAntiInfantryInfantry", "land"),
    ("veh", "SovietAntiVehicleVehicleTech1", "land"),
    ("bld", "AlliedBarracks", "land"),
    ("heli", "SovietAntiGroundAircraft", "air"),
    ("jet", "AlliedFighterAircraft", "air"),
    ("ship", "AlliedAntiAirShip", "water"),
    ("sub", "SovietAntiNavyShipTech2", "sub"),
    ("amphw", "AlliedAntiInfantryVehicle", "water"),
    ("amphl", "AlliedAntiInfantryVehicle", "land"),
]

# map_mp_2_feasel1 (probed with the scenario verb "probe"): the land lane east of the first start position's bay,
# the shore lane on the west coast (water to x 1100 at y 2600, land from 1125)
LAND_A = (2500.0, 2000.0)
SHORE_LAND = (1175.0, 2600.0)
SHORE_BUILDING = (1260.0, 2600.0)
SHORE_WATER = (975.0, 2600.0)
# (a target in the air is sent up first: the first query when it is there)
# (ten seconds after the order: artillery that charges first and moves out of its minimum range; what a pair leaves
# behind, a beam or a field, is gone before the next one)
PAIR_FRAMES = 570
T_STATIC, T_AUTO, T_ORDER, T_FORCED, T_REMOVE = 40, 130, 131, 431, 432

# Red Alert 3's weapon classes (WeaponAntiBitFlags) and the engine's bits for them (Weapon.h)
ENGINE_ANTI = {"ANTI_AIRBORNE_VEHICLE": 0x01, "ANTI_AIRBORNE_INFANTRY": 0x20, "ANTI_GROUND": 0x100, "ANTI_WATER": 0x200,
               "ANTI_SUBMERGED": 0x400, "ANTI_STRUCTURE": 0x800, "ANTI_LIFTED_GROUND_UNIT": 0x1000,
               "ANTI_INFANTRY": 0x2000, "ANTI_VEHICLE": 0x4000, "ANTI_PROJECTILE": 0x04, "ANTI_SMALL_MISSILE": 0x08,
               "ANTI_MINE": 0x10, "ANTI_BALLISTIC_MISSILE": 0x40, "ANTI_PARACHUTE": 0x80}
DEFAULT_REQUIRED = "ANTI_GROUND ANTI_WATER ANTI_STRUCTURE"
DAMAGE_NUGGETS = {"DamageNugget", "DOTNugget", "LeechHealthDamageNugget", "LeechPercentMaxHealthDamageNugget",
                  "DamageAndSpawnNugget", "FireOnObjectsNugget", "LineDamageNugget", "DamageContainedNugget"}
INDIRECT_NUGGETS = {"WeaponOCLNugget", "ActivateLaserNugget", "SpecialPowerNugget", "ActivateLinearDamageNugget",
                    "ActivateCircularDamageNugget", "SecondaryDamageNugget", "AttachNugget", "GrapplingHookNugget",
                    "ActivateLiftObjectNugget"}


def tag(e):
    return e.tag.split('}')[-1] if isinstance(e.tag, str) else ''


def num(s, default=None):
    if s is None:
        return default
    s = s.strip()
    scale = 1.0
    if s.endswith('ms'):
        s, scale = s[:-2], 0.001
    elif s and s[-1] in 'sd%':
        s = s[:-1]
    try:
        return float(s) * scale
    except ValueError:
        return default


# ---------------------------------------------------------------------------------------------------------------------
# the data

class Data:
    def __init__(self, xml):
        self.xml = xml
        self.assets = {}       # (tag, id lower) -> element
        self.paths = {}        # (tag, id lower) -> file
        self.defines = {}
        # (GlobalData first: the weapons, armor and locomotors; not the campaign's overrides)
        files = [p for p in audit.xml_files(xml, "faction") if 'CampaignOverrides' not in p]
        files.sort(key=lambda p: 0 if os.sep + 'GlobalData' + os.sep in p or '/GlobalData/' in p else 1)
        for p in files:
            try:
                root = ET.parse(p).getroot()
            except (ET.ParseError, UnicodeDecodeError, ValueError):
                continue
            for c in root:
                t = tag(c)
                if t == 'Defines':
                    for d in c:
                        if d.get('name') is not None and d.get('value') is not None:
                            self.defines.setdefault(d.get('name'), d.get('value'))
                elif c.get('id'):
                    key = (t, c.get('id').lower())
                    if key not in self.assets:
                        self.assets[key] = c
                        self.paths[key] = p

    def get(self, t, name):
        return self.assets.get((t, name.lower())) if name else None

    def value(self, s):
        for _ in range(8):
            if s is None or not s.startswith('=$'):
                break
            s = self.defines.get(s[2:])
        return s

    def chain(self, e):
        out = []
        while e is not None and len(out) < 16 and e not in out:
            out.append(e)
            parent = e.get('inheritFrom')
            e = self.get(tag(e), parent) if parent else None
        return out

    def attr(self, e, name, default=None):
        for x in self.chain(e):
            if x.get(name) is not None:
                return self.value(x.get(name))
        return default

    def children(self, e, path):
        for x in self.chain(e):
            found = findall(x, path)
            if found:
                return found
        return []

    # objects

    def kindof(self, go):
        """KindOf, with a "+NAME" / "-NAME" list changing what it inherits"""
        out = set()
        for x in self.chain(go)[::-1]:
            v = self.value(x.get('KindOf'))
            if v is None:
                continue
            words = v.split()
            if words and all(w[0] in '+-' for w in words):
                for w in words:
                    (out.add if w[0] == '+' else out.discard)(w[1:])
            else:
                out = set(w.lstrip('+') for w in words if not w.startswith('-'))
        return out

    def max_health(self, go):
        for b in self.children(go, 'Body/*'):
            if b.get('MaxHealth') is not None:
                return num(self.value(b.get('MaxHealth')), 0.0)
        return 0.0

    def surfaces(self, go):
        out = set()
        for ls in self.children(go, 'LocomotorSet'):
            if (ls.get('Condition') or 'NORMAL') != 'NORMAL':
                continue
            lt = self.get('LocomotorTemplate', ls.get('Locomotor'))
            if lt is not None:
                out |= set((self.attr(lt, 'Surfaces') or '').split())
        return out

    def medium(self, go):
        k = self.kindof(go)
        s = self.surfaces(go)
        if 'STRUCTURE' in k or not s:
            return 'struct'
        if 'AIR' in s or 'AIRCRAFT' in k:
            return 'air'
        water = bool(s & {'WATER', 'DEEP_WATER'})
        if 'GROUND' in s and water:
            return 'amph'
        return 'water' if water else 'land'

    def armor(self, go):
        for a in self.children(go, 'ArmorSet'):
            if not a.get('Conditions'):
                t = self.get('ArmorTemplate', a.get('Armor'))
                if t is None:
                    return {}
                out = {}
                for x in self.chain(t)[::-1]:
                    for e in x:
                        if tag(e) == 'Armor' and e.get('Damage'):
                            v = num(self.value(e.get('Percent')))
                            if v is not None:
                                out[e.get('Damage')] = v
                return out
        return {}

    def weapons(self, go):
        """(slot, ordering, template, required statuses, forbidden statuses, upgrade) of the WeaponSetUpdates"""
        out = []
        for m in self.children(go, 'Behaviors/WeaponSetUpdate'):
            for slot in m:
                for w in slot:
                    if tag(w) == 'Weapon' and w.get('Template'):
                        out.append(("%s%s" % (tag(slot).replace('WeaponSlot', ''), slot.get('ID') or ''),
                                    w.get('Ordering') or 'PRIMARY_WEAPON', w.get('Template'),
                                    set((w.get('ObjectStatus') or '').split()),
                                    set((w.get('ForbiddenObjectStatus') or '').split()), w.get('Upgrade')))
        return out

    def weapon(self, name):
        return self.get('WeaponTemplate', name)


def findall(e, path):
    cur = [e]
    for part in path.split('/'):
        cur = [ch for c in cur for ch in c if part == '*' or tag(ch) == part]
    return cur


# ---------------------------------------------------------------------------------------------------------------------
# the data's answer

class Victim:
    def __init__(self, data, key, name, where):
        self.key, self.name, self.where = key, name, where
        self.go = data.get('GameObject', name)
        self.kinds = data.kindof(self.go) if self.go is not None else set()
        self.armor = data.armor(self.go) if self.go is not None else {}
        self.health = data.max_health(self.go) if self.go is not None else 0.0
        cls = set()
        if where == 'air':
            cls.add('ANTI_AIRBORNE_INFANTRY' if 'INFANTRY' in self.kinds else 'ANTI_AIRBORNE_VEHICLE')
        elif where == 'water':
            cls.add('ANTI_WATER')
        elif where == 'sub':
            cls.add('ANTI_SUBMERGED')
        else:
            cls.add('ANTI_GROUND')
        # (R11.2 (4), IDA round 5 0x711780) a building is no INFANTRY or VEHICLE; in the air a vehicle or an aircraft
        # is a vehicle first; on the ground INFANTRY, else VEHICLE
        if 'STRUCTURE' in self.kinds:
            cls.add('ANTI_STRUCTURE')
        elif where == 'air' and ('VEHICLE' in self.kinds or 'AIRCRAFT' in self.kinds):
            cls.add('ANTI_VEHICLE')
            cls.discard('ANTI_AIRBORNE_INFANTRY')
            cls.add('ANTI_AIRBORNE_VEHICLE')
        elif 'INFANTRY' in self.kinds:
            cls.add('ANTI_INFANTRY')
        elif 'VEHICLE' in self.kinds or 'AIRCRAFT' in self.kinds or 'SHIP' in self.kinds:
            cls.add('ANTI_VEHICLE')
        self.classes = cls

    def engine_classes(self):
        return sum(ENGINE_ANTI[c] for c in self.classes)


def filter_takes(data, f, victim):
    """(takes, why not): the original's seven steps for an enemy target with no statuses"""
    if f is None:
        return True, ''
    rel = set((f.get('Relationship') or '').split())
    if rel and 'ENEMIES' not in rel:
        return False, 'relationship %s' % ' '.join(sorted(rel))
    things_in = [(e.text or '').strip().lower() for e in f if tag(e) == 'IncludeThing']
    things_out = [(e.text or '').strip().lower() for e in f if tag(e) == 'ExcludeThing']
    # (R11.2 (4), IDA round 5: 0x4DFF50, 0x4DC740) IncludeThing passes the thing test, the statuses still count;
    # NONE needs all of Include
    if victim.name.lower() not in things_in:
        if victim.name.lower() in things_out:
            return False, 'ExcludeThing'
        exclude = set((data.value(f.get('Exclude')) or '').split())
        if exclude & victim.kinds:
            return False, 'Exclude %s' % ' '.join(sorted(exclude & victim.kinds))
        rule = f.get('Rule') or 'NONE'
        include = set((data.value(f.get('Include')) or '').split())
        if rule == 'UNPARSED':
            return False, 'Rule UNPARSED'
        if rule == 'NONE' and not (include and include <= victim.kinds):
            return False, 'Rule NONE Include %s' % (' '.join(sorted(include)) or '-')
        if rule == 'ANY' and not (include & victim.kinds):
            return False, 'Rule %s Include %s' % (rule, ' '.join(sorted(include)) or '-')
    if (f.get('StatusBitFlags') or '').strip():
        return False, 'needs status %s' % f.get('StatusBitFlags').strip()
    return True, ''


def nugget_damage(data, w, victim, depth=0):
    """(damage, indirect, notes) of a weapon's nuggets against the victim"""
    dmg, indirect, notes = 0.0, False, []
    if w is None or depth > 6:
        return dmg, indirect, notes
    for n in data.children(w, 'Nuggets/*'):
        t = tag(n)
        if any(tag(c) == 'RequiredUpgrade' for c in n):
            notes.append('%s needs an upgrade' % t)
            continue
        sof = next((c for c in n if tag(c) == 'SpecialObjectFilter'), None)
        if t in DAMAGE_NUGGETS or t == 'ProjectileNugget' or t in INDIRECT_NUGGETS:
            ok, why = filter_takes(data, sof, victim)
            if not ok:
                notes.append('%s filter: %s' % (t, why))
                continue
        if t in DAMAGE_NUGGETS:
            d = num(data.value(n.get('Damage')), 0.0)
            if t == 'LeechPercentMaxHealthDamageNugget':
                d = max(d, (num(n.get('PercentMaxHealthToTake'), 100.0) / 100.0) * victim.health)
            if t == 'DOTNugget':
                iv, du = num(n.get('DamageInterval'), 0.0), num(n.get('DamageDuration'), 0.0)
                if iv > 0:
                    d *= max(1.0, du / iv)
            dtype = n.get('DamageType') or 'UNDEFINED'
            pct = victim.armor.get(dtype, victim.armor.get('DEFAULT', 100.0))
            if d > 0 and pct <= 0:
                notes.append('%s %s: armor 0%%' % (t, dtype))
            dmg += d * pct / 100.0
            if t == 'FireOnObjectsNugget' and n.get('Weapon'):
                indirect = True
        elif t == 'ProjectileNugget' and n.get('WarheadTemplate'):
            d, ind, nn = nugget_damage(data, data.weapon(n.get('WarheadTemplate')), victim, depth + 1)
            dmg += d
            indirect = indirect or ind
            notes += nn
        elif t in INDIRECT_NUGGETS:
            indirect = True
    return dmg, indirect, notes


def weapon_answer(data, name, victim):
    """the data's answer for one weapon: (may target, damage, indirect, range, minimum range, notes)"""
    w = data.weapon(name)
    if w is None:
        return False, 0.0, False, 0.0, 0.0, ['no such weapon']
    req = set((data.attr(w, 'RequiredAntiMask') or data.attr(w, 'AntiMask') or DEFAULT_REQUIRED).split())
    forb = set((data.attr(w, 'ForbiddenAntiMask') or '').split())
    notes = []
    may = bool(req & victim.classes) and not (forb & victim.classes)
    if not (req & victim.classes):
        notes.append('RequiredAntiMask %s' % ' '.join(sorted(req)))
    if forb & victim.classes:
        notes.append('ForbiddenAntiMask %s' % ' '.join(sorted(forb & victim.classes)))
    dmg, ind, nn = nugget_damage(data, w, victim)
    rng = num(data.attr(w, 'AttackRange'), 0.0)
    mn = num(data.attr(w, 'MinimumAttackRange'), 0.0)
    return may, dmg, ind, rng, mn, notes + nn


def attacker_statuses(medium, placed):
    """the statuses the attacker has where it is put down (that weapons ask for)"""
    return {'WATER_LOCOMOTOR_ACTIVE'} if medium == 'amph' and placed == 'water' else set()


MODELED_STATUSES = {'WATER_LOCOMOTOR_ACTIVE'}


def data_answer(data, attacker, victim, placed):
    """the attacker's weapons as it starts where it is put down: [(slot, weapon, may, damage, indirect, range, min,
    notes, conditional)], and the weapons it does not have there. A weapon that asks for a status not modeled here
    (GENERIC_TOGGLE_STATE: the Hammer's cannon or its leech beam) is conditional: it counts when the engine has it"""
    go = data.get('GameObject', attacker)
    st = attacker_statuses(data.medium(go), placed)
    have, without = [], []
    for slot, order, tmpl, need, forbid, upgrade in data.weapons(go):
        if upgrade:
            without.append((tmpl, 'upgrade %s' % upgrade))
            continue
        modeled = (need | forbid) <= MODELED_STATUSES
        if modeled and ((need and not need <= st) or (forbid & st)):
            without.append((tmpl, 'status %s' % ' '.join(sorted(need or forbid))))
            continue
        may, dmg, ind, rng, mn, notes = weapon_answer(data, tmpl, victim)
        have.append((slot, tmpl, may, dmg, ind, rng, mn, notes, not modeled))
    return have, without


# ---------------------------------------------------------------------------------------------------------------------
# gen

def attackers(data, only=None):
    out = []
    names = set()
    for (t, low), e in sorted(data.assets.items(), key=lambda kv: kv[0][1]):
        if t != 'GameObject':
            continue
        rel = os.path.relpath(data.paths[(t, low)], data.xml).replace('\\', '/').split('/')
        if len(rel) < 3 or rel[0] not in FACTIONS or rel[1] not in ATTACKER_DIRS:
            continue
        name = e.get('id')
        if name in NOT_ATTACKERS or (only and not re.search(only, name)):
            continue
        ws = [w for w in data.weapons(e) if not w[5] and not (w[3] - MODELED_STATUSES)]
        if not ws:
            continue
        names.add(name)
        out.append(name)
    # (a variant of another one: AlliedAntiInfantryVehicle_Ground, the same unit from another factory)
    return [n for n in out if not any(n != m and n.startswith(m + '_') for m in names)]


def placement(data, attacker, target):
    """(lane, where the attacker is put: land / water, attacker position, target position) for a pair"""
    key, name, where = target
    med = data.medium(data.get('GameObject', attacker))
    water_target = where in ('water', 'sub')
    if med == 'water':
        if water_target:
            return 'shore', 'water', SHORE_WATER, None
        return 'shore', 'water', SHORE_WATER, SHORE_BUILDING if key == 'bld' else SHORE_LAND
    if water_target:
        if med == 'amph':
            return 'shore', 'water', SHORE_WATER, None
        return 'shore', 'land', SHORE_BUILDING if med == 'struct' else SHORE_LAND, SHORE_WATER
    return 'land', 'land', LAND_A, None


def distance(data, attacker, victim, placed, building):
    have, _ = data_answer(data, attacker, victim, placed)
    cands = [h for h in have if h[2] and (h[3] > 0 or h[4]) and not h[8]] or \
            [h for h in have if h[2] and (h[3] > 0 or h[4])]
    if cands:
        best = max(cands, key=lambda h: h[3])
        d = max(best[6] + 40.0, min(best[5] * 0.7, 300.0))
    else:
        d = 120.0
    d = max(d, 60.0)
    return d + (60.0 if building else 0.0)


def cmd_gen(args):
    data = Data(args.xml)
    atk = attackers(data, args.only)
    victims = {t[0]: Victim(data, *t) for t in TARGETS}
    lanes = {'land': [], 'shore': []}
    pairs = []
    for a in atk:
        for t in TARGETS:
            lane, placed, apos, vpos = placement(data, a, t)
            v = victims[t[0]]
            if vpos is None:
                d = distance(data, a, v, placed, t[0] == 'bld')
                vpos = (apos[0] + d, apos[1]) if lane == 'land' else (apos[0] - d, apos[1])
            pairs.append((a, t, lane, placed, apos, vpos))
            lanes[lane].append(len(pairs) - 1)
    os.makedirs(args.out, exist_ok=True)
    os.makedirs(os.path.join(args.out, 'logs'), exist_ok=True)
    per = args.per
    files = max(math.ceil(len(lanes['land']) / per), math.ceil(len(lanes['shore']) / per))
    names = []
    with open(os.path.join(args.out, 'pairs.tsv'), 'w', encoding='utf-8') as pt:
        pt.write('tag\tfile\tlane\tattacker\tattacker medium\tplaced\ttarget\ttarget object\ttarget where\tax\tay\tvx\tvy\n')
        for f in range(files):
            fname = 'mx_%02d' % f
            names.append(fname)
            lines = ['# CustomSageEngine rule matrix (tools/ra3/matrix.py gen): generated, not committed',
                     'faction: Allies Soviet', '0: money 50000',
                     '0: spawn pwr1 me AlliedPowerPlant at 1300 1900 facing 0',
                     '0: spawn pwr2 me AlliedPowerPlant at 1450 1900 facing 0',
                     '0: spawn pwr3 me AlliedPowerPlant at 1600 1900 facing 0']
            end = 0
            for lane in ('land', 'shore'):
                chunk = lanes[lane][f * per:(f + 1) * per]
                for k, i in enumerate(chunk):
                    a, t, ln, placed, apos, vpos = pairs[i]
                    s = 20 + k * PAIR_FRAMES
                    tg = 'p%04d' % i
                    an, vn = 'a%04d' % i, 'v%04d' % i
                    lines.append('%d: spawn %s me %s at %.0f %.0f facing %d' % (s, an, a, apos[0], apos[1],
                                                                             0 if vpos[0] >= apos[0] else 180))
                    lines.append('%d: spawn %s enemy %s at %.0f %.0f facing %d' % (s, vn, t[1], vpos[0], vpos[1],
                                                                                180 if vpos[0] >= apos[0] else 0))
                    lines.append('%d: %s stance HOLD_FIRE' % (s + 1, vn))
                    if t[2] == 'air':
                        lines.append('%d: %s move at %.0f %.0f' % (s + 1, vn, vpos[0] + 30, vpos[1]))
                    lines.append('%d: query %s %s %s:s' % (s + T_STATIC, an, vn, tg))
                    lines.append('%d: query %s %s %s:a' % (s + T_AUTO, an, vn, tg))
                    lines.append('%d: %s attack %s' % (s + T_ORDER, an, vn))
                    lines.append('%d: query %s %s %s:f' % (s + T_FORCED, an, vn, tg))
                    lines.append('%d: remove %s' % (s + T_REMOVE, an))
                    lines.append('%d: remove %s' % (s + T_REMOVE, vn))
                    end = max(end, s + PAIR_FRAMES)
                    pt.write('\t'.join([tg, fname, ln, a, data.medium(data.get('GameObject', a)), placed, t[0], t[1],
                                        t[2], '%.0f' % apos[0], '%.0f' % apos[1], '%.0f' % vpos[0],
                                        '%.0f' % vpos[1]]) + '\n')
            lines.append('%d: quit' % (end + 10))
            with open(os.path.join(args.out, fname + '.txt'), 'w', encoding='utf-8') as sf:
                sf.write('\n'.join(lines) + '\n')
    win = args.win_out or args.out
    with open(os.path.join(args.out, 'job.sh'), 'w', encoding='utf-8', newline='\n') as j:
        j.write('# matrix.py gen: each scenario headless on map_mp_2_feasel1 (through runwin.sh)\n')
        j.write('REPO="$(cd "$(dirname "$0")/.." && pwd)"\nEXE="$REPO/build/xmake/GeneralsMD/customsageengine.exe"\n')
        j.write('OUT="$REPO/%s"\nexport MILES_EMU_MUTE=1\n: > "$OUT/logs/summary.txt"\n' % os.path.relpath(args.out, args.repo).replace('\\', '/'))
        for e in args.env or []:
            j.write('export %s\n' % e)
        j.write('for s in %s; do\n' % ' '.join(names))
        j.write('  timeout -k 5 %d "$EXE" -setCwd \'C:\\personal\\GeneralsGameCode\\GeneralsMD\\RA3Base\' -ra3game C:/personal/56134 '
                '-ra3lang english -quickstart -nologo -noshellmap -headless -noFPSLimit -ra3skirmish map_mp_2_feasel1 '
                '-ra3scenario "%s/$s.txt" > /dev/null 2> "$OUT/logs/$s.txt"\n' % (args.timeout, win))
        j.write('  echo "$s: exit $? $(grep -ac \'\\[ra3matrix\\]\' "$OUT/logs/$s.txt") queries" >> "$OUT/logs/summary.txt"\n')
        j.write('done\necho done >> "$OUT/logs/summary.txt"\n')
    print('%d attackers, %d targets, %d pairs (land %d, shore %d), %d scenarios' % (
        len(atk), len(TARGETS), len(pairs), len(lanes['land']), len(lanes['shore']), files))
    for t in TARGETS:
        v = victims[t[0]]
        print('  target %-6s %-32s %-6s classes %s kinds %s' % (t[0], t[1], t[2], ' '.join(sorted(v.classes)),
                                                              ' '.join(sorted(v.kinds & {'INFANTRY', 'VEHICLE', 'STRUCTURE', 'AIRCRAFT', 'SHIP', 'AMPHIBIOUS'}))))
    if args.list:
        for a in atk:
            print('  %-44s %s' % (a, data.medium(data.get('GameObject', a))))


# ---------------------------------------------------------------------------------------------------------------------
# compare

LINE = re.compile(r'\[ra3matrix\] (p\d+):([saf]) (.*)')


def strip(name):
    """the engine's name of a Red Alert 3 weapon: RA3_<id>"""
    return name[4:] if name.startswith('RA3_') else name


def read_logs(folder):
    out = {}
    for f in sorted(os.listdir(folder)):
        if not f.endswith('.txt') or f == 'summary.txt':
            continue
        with open(os.path.join(folder, f), encoding='utf-8', errors='replace') as h:
            for line in h:
                m = LINE.search(line)
                if not m:
                    continue
                rest = m.group(3)
                if rest.startswith('gone'):
                    out[(m.group(1), m.group(2))] = {'gone': True}
                    continue
                d = dict(kv.split('=', 1) for kv in rest.split() if '=' in kv)
                slots = []
                for s in (d.get('slots') or '-').split(','):
                    p = s.split(':')
                    if len(p) >= 6:
                        slots.append((int(p[0]), p[1], p[2] == '1', float(p[3]), float(p[4]), float(p[5])))
                d['slotlist'] = slots
                h0 = d.get('health', '-1/-1').split('/')
                d['hp'], d['hpmax'] = float(h0[0]), float(h0[1])
                out[(m.group(1), m.group(2))] = d
    return out


def cmd_compare(args):
    data = Data(args.xml)
    victims = {t[0]: Victim(data, *t) for t in TARGETS}
    logs = read_logs(args.logs)
    pairs_path = os.path.join(os.path.dirname(os.path.abspath(args.logs)), 'pairs.tsv')
    pairs = []
    with open(pairs_path, encoding='utf-8') as h:
        head = h.readline().rstrip('\n').split('\t')
        for line in h:
            pairs.append(dict(zip(head, line.rstrip('\n').split('\t'))))
    os.makedirs(args.out, exist_ok=True)
    flags_count = collections.Counter()
    examples = collections.defaultdict(list)
    anti = {}                       # (weapon, target key) -> (data may, engine may, notes)
    classes = {}                    # target key -> {engine vmask values}
    rows = []
    for p in pairs:
        tg, a, tk = p['tag'], p['attacker'], p['target']
        v = victims[tk]
        have, without = data_answer(data, a, v, p['placed'])
        s, au, fo = logs.get((tg, 's')), logs.get((tg, 'a')), logs.get((tg, 'f'))
        flags, notes = [], []
        if not s or s.get('gone'):
            flags.append('no-query')
            rows.append([tg, p['lane'], a, tk, '', '', '', '', '', '', '', '', '', '', '', ' '.join(flags), ''])
            flags_count.update(flags)
            examples['no-query'].append('%s > %s' % (a, tk))
            continue
        eslots = {strip(x[1]): x for x in s['slotlist']}
        # (a conditional weapon counts when the engine has it: the status it asks for is the engine's to know)
        have = [h for h in have if not h[8] or h[1] in eslots]
        cands = [h for h in have if h[2] and h[3] > 0]
        maybe = [h for h in have if h[2] and h[3] <= 0 and h[4]]
        dcan = 'yes' if cands else ('maybe' if maybe else 'no')
        classes.setdefault(tk, collections.Counter())[s.get('vmask', '?')] += 1
        eplayer = s.get('player')
        ecan = eplayer in ('yes', 'aftermoving')
        dnames = {h[1] for h in have}
        conditional = {h[1] for h in have if h[8]}
        known = dnames | {t for t, _ in without} | conditional
        lacks = dnames - set(eslots)
        extra = set(eslots) - known
        if lacks or extra:
            flags.append('weapons-differ')
            if lacks:
                notes.append('engine lacks ' + ' '.join(sorted(lacks)))
            if extra:
                notes.append('engine also ' + ' '.join(sorted(extra)))
        for h in have:
            if h[1] in eslots:
                key = (h[1], tk)
                if key not in anti:
                    anti[key] = (h[2], eslots[h[1]][2], '; '.join(n for n in h[7] if 'AntiMask' in n))
        h0, hmax = s['hp'], s['hpmax']
        dead0 = s.get('dead') == '1'
        ha = au['hp'] if au and not au.get('gone') else None
        hf = fo['hp'] if fo and not fo.get('gone') else None
        killed = fo is None or fo.get('gone') or fo.get('dead') == '1'
        # (hurt before the first query: by the attacker as soon as it was there, which counts as taking it on itself)
        damaged_a = h0 < hmax - 0.01 or (ha is not None and ha < h0 - 0.01) or (au is not None and au.get('dead') == '1')
        damaged_f = killed or (hf is not None and ((ha is not None and hf < ha - 0.01) or hf < h0 - 0.01))
        auto_on = damaged_a or (au is not None and au.get('attacking') == '1')
        if dead0:
            flags.append('dead-before-query')
        else:
            if ecan and dcan == 'no':
                flags.append('engine-attacks-undamageable')
            # (an aircraft that has already dropped its clip on it has to reload first)
            if not ecan and dcan == 'yes' and h0 >= hmax - 0.01:
                flags.append('engine-refuses')
        chosen = strip(s.get('weapon', 'none'))
        if ecan and cands and chosen not in {c[1] for c in cands} and chosen != 'none':
            flags.append('chosen-not-candidate')
        reach = max([c[5] for c in cands] or [0.0])
        near = min([c[6] for c in cands] or [0.0])
        fdist = float(fo['dist']) if fo and not fo.get('gone') and 'dist' in fo else float(s.get('dist', 0))
        if dcan == 'yes' and ecan and not damaged_f and not dead0:
            flags.append('forced-no-damage' if near - 10 <= fdist <= reach + 40 else 'forced-out-of-reach')
        if dcan == 'no' and (damaged_f or damaged_a):
            flags.append('damage-unexpected')
        if dcan == 'no' and auto_on:
            flags.append('auto-unexpected')
        if dcan != 'yes':
            why = []
            for h in have:
                for n in h[7] or (['damage 0'] if h[3] <= 0 else []):
                    if '%s: %s' % (h[1], n) not in why:
                        why.append('%s: %s' % (h[1], n))
            notes += why[:3]
        flags_count.update(flags)
        for fl in flags:
            examples[fl].append('%s > %s' % (a, tk))
        rows.append([tg, p['lane'], a, tk, dcan,
                     ','.join('%s:%.0f' % (c[1], c[3]) for c in cands) or ','.join('%s:?' % c[1] for c in maybe) or '-',
                     eplayer or '?', s.get('ai', '?'), chosen, s.get('estimate', '?'),
                     '%.0f' % h0, '%.0f' % ha if ha is not None else '-',
                     ('dead' if killed else '%.0f' % hf if hf is not None else '-'),
                     s.get('dist', '?'), fo.get('dist', '?') if fo and not fo.get('gone') else '-',
                     ' '.join(flags + (['auto'] if auto_on else [])), '; '.join(notes)])
    with open(os.path.join(args.out, 'matrix.tsv'), 'w', encoding='utf-8') as h:
        h.write('tag\tlane\tattacker\ttarget\tdata\tdata weapons (damage)\tengine player\tengine ai\tengine weapon\t'
                'estimate\thealth\tafter 4 s\tafter the order\tdistance\tdistance at the end\tflags\tnotes\n')
        for r in rows:
            h.write('\t'.join(str(x) for x in r) + '\n')
    with open(os.path.join(args.out, 'matrix_summary.txt'), 'w', encoding='utf-8') as h:
        h.write('rule matrix: %d pairs, %d with queries\n\n' % (len(pairs), sum(1 for p in pairs if (p['tag'], 's') in logs)))
        for fl, n in flags_count.most_common():
            h.write('%-30s %5d   e.g. %s\n' % (fl, n, '; '.join(examples[fl][:6])))
        h.write('\nthe targets\' classes (the model / what the engine has):\n')
        for t in TARGETS:
            v = victims[t[0]]
            h.write('  %-6s %-30s model 0x%04x (%s)  engine %s\n' % (t[0], t[1], v.engine_classes(), ' '.join(sorted(v.classes)),
                                                                     ', '.join('%s x%d' % kv for kv in sorted(classes.get(t[0], {}).items()))))
        h.write('\nanti-differs (a weapon\'s "may target" in the data against the engine\'s, each weapon and target once):\n')
        for (w, tk), (dm, em, notes) in sorted(anti.items()):
            if dm != em:
                h.write('  %-50s %-6s data %-3s engine %-3s %s\n' % (w, tk, 'yes' if dm else 'no', 'yes' if em else 'no', notes))
    print('%d pairs; flags: %s' % (len(pairs), ', '.join('%s %d' % kv for kv in flags_count.most_common())))
    print('wrote %s' % os.path.join(args.out, 'matrix_summary.txt'))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    g = sub.add_parser('gen')
    g.add_argument('--xml', required=True)
    g.add_argument('--out', required=True)
    g.add_argument('--repo', default='.')
    g.add_argument('--win-out', help='the output folder as the game sees it (Windows path)')
    g.add_argument('--per', type=int, default=45)
    g.add_argument('--timeout', type=int, default=150)
    g.add_argument('--only')
    g.add_argument('--env', action='append', help='an environment variable for the games (CSE_RA3_GAP=1)')
    g.add_argument('--list', action='store_true')
    g.set_defaults(func=cmd_gen)
    c = sub.add_parser('compare')
    c.add_argument('--xml', required=True)
    c.add_argument('--logs', required=True)
    c.add_argument('--out', default='build/ra3audit')
    c.set_defaults(func=cmd_compare)
    args = ap.parse_args()
    args.func(args)


if __name__ == '__main__':
    main()
