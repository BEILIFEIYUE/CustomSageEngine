"""unitcheck.py -- the engine's definitions of a SAGE game's units against the SDK's source XML (CustomSageEngine 0.4).

The importer (EngineCore/GameEngine/Source/Common/System/SageObjectImport.cpp) turns each GameObject of a game's data into
engine INI. stream_test's IMPORTDUMP=1 writes all of it. This compares the numbers that make a unit with the game's
own source XML (CnC_Modding_Support <game>/Xml), which knows nothing of our decoder or importer:

  health        the first Body module's MaxHealth
  cost          BuildCost (Command & Conquer 3 / Kane's Wrath: an attribute; Red Alert 3 / Tiberian Twilight:
                ObjectResourceInfo/BuildCost Amount)
  build time    BuildTime
  vision        VisionRange, ShroudClearingRange (attributes, or VisionInfo)
  speed         the NORMAL LocomotorSet's Speed (the engine's locomotor for SET_NORMAL)
  armor         the ArmorSet without conditions: each damage type's percent, the side / rear scalars
                (Tiberian Twilight: each damage type's DamageSetting, IsDefault, else MEDIUM, else the first)
  weapons       the slots of the WeaponSetUpdate (the engine's WeaponSet without conditions): range, clip size and
                damage (the first DamageNugget, or the one of a ProjectileNugget's warhead)

The SDK's XML is not always the version of the installed data (patches change numbers): a difference is either the
importer's or the data's. --cmp <cmp_*.txt> (the offline tests' field-by-field comparison of the decoded data with the
same XML) marks the assets whose data differs from the XML; those differences are listed apart.

  python unitcheck.py --xml "<SDK>/Tiberium Wars/Xml" --dump cc3_importdump.txt [--game cc3] [--cmp cmp_cc3.txt]
                      [--only <regex of object names>] [--list N]
"""
import argparse
import collections
import glob
import os
import re
import sys
import xml.etree.ElementTree as ET

NS = '{uri:ea.com:eala:asset}'


def tag(e):
    return e.tag.split('}')[-1] if isinstance(e.tag, str) else ''


class Defined(str):
    """a source value that came from a define (=$NAME): the offline comparison does not check those, so a difference
    may be the data's"""


class DefinedNumber(float):
    pass


def num(s):
    """'300.0', '0.3s', '1500ms', '45d', '75%' -> float (seconds for times); None when not a number"""
    if s is None:
        return None
    defined = isinstance(s, Defined)
    s = s.strip()
    scale = 1.0
    if s.endswith('ms'):
        s, scale = s[:-2], 0.001
    elif s and s[-1] in 'sd%':
        s = s[:-1]
    try:
        v = float(s) * scale
    except ValueError:
        return None
    return DefinedNumber(v) if defined else v


# ---------------------------------------------------------------------------------------------------------------------
# the source XML

class Source:
    def __init__(self, folder):
        self.assets = {}      # (type, id lower) -> element (the first declaration)
        self.declared = collections.Counter()   # (type, id lower) -> declarations outside the maps
        self.defines = {}     # $NAME -> value
        files = glob.glob(os.path.join(folder, '**', '*.xml'), recursive=True)
        # (the maps' own copies of objects come last: the game's own declarations win)
        files.sort(key=lambda p: ('maps' in p.lower().replace('\\', '/').split('/'), p.lower()))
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
                    self.assets.setdefault(key, c)
                    if 'maps' not in p.lower().replace('\\', '/').split('/'):
                        self.declared[key] += 1

    def get(self, t, name):
        return self.assets.get((t, name.lower())) if name else None

    def value(self, s, depth=0):
        """'=$NAME' -> the define's value (a Defined string)"""
        defined = False
        while s is not None and s.startswith('=$') and depth < 8:
            s = self.defines.get(s[2:])
            depth += 1
            defined = True
        return Defined(s) if defined and s is not None else s

    def chain(self, e):
        """the element and the ones it inherits from (inheritFrom), nearest first"""
        out = []
        while e is not None and len(out) < 16 and e not in out:
            out.append(e)
            parent = e.get('inheritFrom')
            e = self.get(tag(e), parent) if parent else None
        return out

    def ambiguous(self, e):
        """whether the SDK declares the element, or one it inherits from, more than once (an old copy in another
        folder: which one the game was built from is not known)"""
        return e is not None and any(self.declared[(tag(x), x.get('id', '').lower())] > 1 for x in self.chain(e))

    def attr(self, e, name):
        for x in self.chain(e):
            if x.get(name) is not None:
                return self.value(x.get(name))
        return None

    def child(self, e, path):
        """the first element at path (tags separated by '/', '*' any) in the element or what it inherits from"""
        for x in self.chain(e):
            found = find(x, path)
            if found is not None:
                return found
        return None

    def children(self, e, path):
        for x in self.chain(e):
            found = findall(x, path)
            if found:
                return found
        return []


def findall(e, path):
    cur = [e]
    for part in path.split('/'):
        nxt = []
        for c in cur:
            for ch in c:
                if part == '*' or tag(ch) == part:
                    nxt.append(ch)
        cur = nxt
    return cur


def find(e, path):
    r = findall(e, path)
    return r[0] if r else None


# ---------------------------------------------------------------------------------------------------------------------
# the engine definitions (IMPORTDUMP)

class Block:
    def __init__(self, kind, name):
        self.kind, self.name, self.lines = kind, name, []


def read_dump(path):
    """'==== <GameObject> ok' sections; in each, the top-level blocks. Returns {object name: {(kind, name): Block}}"""
    sections = {}
    cur = None
    block = None
    with open(path, encoding='utf-8', errors='replace') as f:
        for raw in f:
            line = raw.rstrip('\r\n')
            if line.startswith('==== '):
                parts = line[5:].split(' ', 1)
                cur = sections.setdefault(parts[0], {}) if parts[0] not in sections else None
                block = None
                continue
            if cur is None:
                continue
            if block is None:
                m = re.match(r'([A-Za-z]+) (\S+)$', line)
                if m:
                    block = Block(m.group(1), m.group(2))
                    cur.setdefault((m.group(1), m.group(2).lower()), block)
                continue
            if line == 'End':
                block = None
                continue
            block.lines.append(line)
    return sections


def field(block, name, indent=2):
    pre = ' ' * indent + name + ' = '
    for l in block.lines:
        if l.startswith(pre):
            return l[len(pre):].strip()
    return None


def sub_blocks(block, header):
    """'  <header>' groups at indent 2 (ArmorSet, WeaponSet): their lines at indent 4"""
    out, cur = [], None
    for l in block.lines:
        if l == '  ' + header:
            cur = []
            out.append(cur)
        elif cur is not None and l.startswith('    '):
            cur.append(l.strip())
        elif cur is not None:
            cur = None
    return out


def unconditioned(groups):
    for g in groups:
        if 'Conditions = None' in g or not any(x.startswith('Conditions =') for x in g):
            return g
    return groups[0] if groups else []


def engine_object(sec, name):
    o = sec.get(('Object', name.lower()))
    if o is None:
        return None
    r = {'block': o}
    r['cost'] = num(field(o, 'BuildCost'))
    r['build_time'] = num(field(o, 'BuildTime'))
    r['vision'] = num(field(o, 'VisionRange'))
    r['shroud'] = num(field(o, 'ShroudClearingRange'))
    for l in o.lines:
        if l.startswith('    MaxHealth = '):
            r['health'] = num(l.split('=', 1)[1])
            break
    loco = field(o, 'Locomotor')
    if loco and loco.split()[0] == 'SET_NORMAL' and len(loco.split()) > 1:
        lb = sec.get(('Locomotor', loco.split()[1].lower()))
        if lb:
            r['speed'] = num(field(lb, 'Speed'))
    arm = [x for x in unconditioned(sub_blocks(o, 'ArmorSet')) if x.startswith('Armor =')]
    if arm:
        r['armor'] = arm[0].split('=', 1)[1].strip()
    r['weapons'] = [x.split('=', 1)[1].split() for x in unconditioned(sub_blocks(o, 'WeaponSet')) if x.startswith('Weapon =')]
    return r


def engine_armor(sec, name):
    b = sec.get(('Armor', name.lower()))
    if b is None:
        return None
    out = {}
    for l in b.lines:
        m = re.match(r'  Armor = (\S+) (\S+)%$', l)
        if m:
            out[m.group(1)] = float(m.group(2))
        m = re.match(r'  (Side|Rear)DamageScalar = (\S+)%$', l)
        if m:
            out[m.group(1).upper() + '_SCALAR'] = float(m.group(2))
    return out


def engine_weapon(sec, name):
    b = sec.get(('Weapon', name.lower()))
    if b is None:
        return None
    clip = field(b, 'ClipSize')
    return {'range': num(field(b, 'AttackRange')), 'clip': num(clip) if clip is not None else 0.0, 'damage': num(field(b, 'PrimaryDamage'))}


# ---------------------------------------------------------------------------------------------------------------------
# the source's numbers

SLOT = {'PRIMARY_WEAPON': 'PRIMARY', 'SECONDARY_WEAPON': 'SECONDARY', 'TERTIARY_WEAPON': 'TERTIARY'}


def source_object(src, go, game):
    r = {}
    if game in ('cc3', 'kw'):
        r['cost'] = num(src.attr(go, 'BuildCost'))
    else:
        bc = src.child(go, 'ObjectResourceInfo/BuildCost')
        r['cost'] = num(src.value(bc.get('Amount'))) if bc is not None else None
    r['build_time'] = num(src.attr(go, 'BuildTime'))
    vi = src.child(go, 'VisionInfo')
    r['vision'] = num(src.value(vi.get('VisionRange'))) if vi is not None and vi.get('VisionRange') else num(src.attr(go, 'VisionRange'))
    r['shroud'] = num(src.value(vi.get('ShroudClearingRange'))) if vi is not None and vi.get('ShroudClearingRange') else \
        num(src.attr(go, 'ShroudClearingRange'))
    for b in src.children(go, 'Body/*'):
        if b.get('MaxHealth') is not None:
            r['health'] = num(src.value(b.get('MaxHealth')))
            break
    for ls in src.children(go, 'LocomotorSet'):
        if (ls.get('Condition') or 'NORMAL') == 'NORMAL':
            r['speed'] = num(src.value(ls.get('Speed')))
            r['locomotor'] = ls.get('Locomotor')
            break
    for a in src.children(go, 'ArmorSet'):
        if not a.get('Conditions'):
            r['armor'] = a.get('Armor')
            break
    weapons = []
    for m in src.children(go, 'Behaviors/WeaponSetUpdate'):
        for slot in m:
            for w in slot:
                # (the weapons the object has as it starts: no status or upgrade they need)
                if tag(w) == 'Weapon' and w.get('Template') and not w.get('ObjectStatus') and not w.get('Upgrade'):
                    weapons.append((SLOT.get(w.get('Ordering') or 'PRIMARY_WEAPON', w.get('Ordering')), w.get('Template')))
        break
    r['weapons'] = weapons
    return r


def source_armor(src, name, game):
    a = src.get('ArmorTemplate', name)
    if a is None:
        return None
    out = {}
    for x in src.chain(a)[::-1]:
        for e in x:
            if tag(e) != 'Armor' or not e.get('Damage'):
                continue
            pct = e.get('Percent')
            if pct is None:
                ds = [d for d in e if tag(d) == 'DamageSetting']
                pick = [d for d in ds if d.get('IsDefault') == 'true'] or [d for d in ds if d.get('Lethality') == 'MEDIUM'] or ds[:1]
                pct = pick[0].get('Percent') if pick else None
            v = num(src.value(pct))
            if v is not None:
                # (the percent type: "75" and "75%" are both 75 %, "0.75" is not used)
                out[e.get('Damage')] = v
        for k in ('SideDamageScalar', 'RearDamageScalar'):
            if x.get(k) is not None:
                out[k[:4].upper() + '_SCALAR'] = num(src.value(x.get(k)))
    return out


def first_damage(src, w, depth=0):
    """the first DamageNugget's damage, of the weapon or of a ProjectileNugget's warhead: (damage, the weapon element
    that has it); (None, None)"""
    if w is None or depth > 4:
        return None, None
    for n in src.children(w, 'Nuggets/*'):
        t = tag(n)
        if t == 'DamageNugget' and n.get('Damage') is not None:
            return num(src.value(n.get('Damage'))), w
    for n in src.children(w, 'Nuggets/*'):
        if n.get('WarheadTemplate'):
            d, e = first_damage(src, src.get('WeaponTemplate', n.get('WarheadTemplate')), depth + 1)
            if d is not None:
                return d, e
    return None, None


def source_weapon(src, name):
    w = src.get('WeaponTemplate', name)
    if w is None:
        return None
    damage, by = first_damage(src, w)
    return {'range': num(src.attr(w, 'AttackRange')), 'clip': num(src.attr(w, 'ClipSize')), 'damage': damage,
            'damage_by': by if by is not None else w}


# ---------------------------------------------------------------------------------------------------------------------

def same(a, b):
    if a is None or b is None:
        return a == b
    return abs(a - b) <= 1e-3 * max(1.0, abs(a)) + 1e-4


def strip_prefix(name, prefix):
    return name[len(prefix):] if prefix and name.lower().startswith(prefix.lower()) else name


def load_cmp(path):
    """the assets whose decoded data differs from the XML (lines '<Type>:<Name>  ok N  diff D  missing M ...')"""
    out = set()
    if not path:
        return out
    for line in open(path, encoding='utf-8', errors='replace'):
        m = re.match(r'(\w+):(\S+)\s+ok\s+\d+\s+diff\s+(\d+)\s+missing\s+(\d+)', line)
        if m and (int(m.group(3)) or int(m.group(4))):
            out.add((m.group(1), m.group(2).lower()))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--xml', required=True, help='the SDK Xml folder of the game')
    ap.add_argument('--dump', required=True, help="stream_test IMPORTDUMP=1 output")
    ap.add_argument('--game', default='cc3', choices=['ra3', 'uprising', 'cc3', 'kw', 'cc4'])
    ap.add_argument('--cmp', help="the offline tests' cmp_<game>.txt: assets whose data differs from the XML")
    ap.add_argument('--known', help='known differences: lines "<game|*> <field> <regex of the item>  # why" '
                    '(unitcheck_known.txt)')
    ap.add_argument('--prefix', help="the prefix the importer gives the game's definitions (0.5: RA3_ for Red Alert 3 and "
                    "Uprising, whose objects have none; CC3_, KW_, CC4_ for objects and definitions alike)")
    ap.add_argument('--only', help='regex of the object names to check')
    ap.add_argument('--list', type=int, default=40, help='differences listed per field')
    a = ap.parse_args()
    if a.prefix is None:
        a.prefix = {'cc3': 'CC3_', 'kw': 'KW_', 'cc4': 'CC4_'}.get(a.game, 'RA3_')
    object_prefix = '' if a.game in ('ra3', 'uprising') else a.prefix

    src = Source(a.xml)
    sections = read_dump(a.dump)
    data_differs = load_cmp(a.cmp)
    known = []
    if a.known:
        for line in open(a.known, encoding='utf-8'):
            line = line.split('#', 1)[0].strip()
            if line:
                g, f, rx = re.match(r'(\S+)\s+(weapon \S+|\S+)\s+(.*)$', line).groups()
                if g in ('*', a.game):
                    known.append((f, re.compile(rx.strip())))
    stats = collections.defaultdict(collections.Counter)
    diffs = collections.defaultdict(list)
    objects = 0

    # what a difference is: the importer's ('different'), or one the source cannot settle: the data differs from the
    # XML there (the offline comparison), the SDK has two declarations of it, the value comes from a define, or it is
    # in the known list
    def check(fld, who, want, got, asset, ambiguous=False):
        if want is None:
            stats[fld]['no source value'] += 1
            return
        if same(want, got):
            stats[fld]['same'] += 1
            return
        if any(f == fld and rx.search(who) for f, rx in known):
            why = 'known'
        elif any(x in data_differs for x in (asset if isinstance(asset, list) else [asset])):
            why = 'data differs'
        elif ambiguous:
            why = 'two in the SDK'
        elif isinstance(want, DefinedNumber):
            why = 'from a define'
        else:
            why = 'different'
        stats[fld][why] += 1
        diffs[fld].append((why, who, want, got))

    for name, sec in sorted(sections.items(), key=lambda kv: kv[0].lower()):
        if a.only and not re.search(a.only, name):
            continue
        go = src.get('GameObject', name)
        eng = engine_object(sec, object_prefix + name)
        if go is None or eng is None:
            continue
        objects += 1
        want = source_object(src, go, a.game)
        # (the element and what it inherits from: a value the object inherits is the parent's)
        asset = [('GameObject', x.get('id', '').lower()) for x in src.chain(go)]
        amb = src.ambiguous(go)
        for fld in ('health', 'cost', 'build_time', 'vision', 'shroud', 'speed'):
            check(fld, name, want.get(fld), eng.get(fld), asset, amb)
        if want.get('armor'):
            sa = source_armor(src, want['armor'], a.game)
            ea = engine_armor(sec, a.prefix + want['armor']) if eng.get('armor') else None
            if sa is not None:
                if ea is None:
                    why = 'two in the SDK' if amb else 'different'
                    stats['armor'][why] += 1
                    diffs['armor'].append((why, name, want['armor'], eng.get('armor')))
                else:
                    arm = src.get('ArmorTemplate', want['armor'])
                    arm_assets = [('ArmorTemplate', x.get('id', '').lower()) for x in src.chain(arm)]
                    for dmg, v in sorted(sa.items()):
                        got = ea.get(dmg, ea.get('DEFAULT') if not dmg.endswith('_SCALAR') else 100.0)
                        check('armor', '%s %s %s' % (name, want['armor'], dmg), v, got, arm_assets, amb or src.ambiguous(arm))
        # (the engine has three weapon slots; the importer gives the game's slots (each with its own PRIMARY..) the
        # engine's in order: the weapons are compared as a set)
        eng_weapons = collections.Counter(strip_prefix(x[1], a.prefix).lower() for x in eng.get('weapons', []) if len(x) > 1)
        for slot, wname in want.get('weapons', []):
            sw = source_weapon(src, wname)
            if sw is None:
                continue
            if eng_weapons[wname.lower()] <= 0:
                why = 'known' if any(f == 'weapons' and rx.search('%s %s' % (name, wname)) for f, rx in known) else \
                    'two in the SDK' if amb else 'not in the engine set'
                stats['weapons'][why] += 1
                diffs['weapons'].append((why, name, wname, ' '.join(sorted(eng_weapons.elements())) or '-'))
                continue
            eng_weapons[wname.lower()] -= 1
            stats['weapons']['same'] += 1
            ew = engine_weapon(sec, a.prefix + wname)
            if ew is None:
                continue
            asset_w = [('WeaponTemplate', x.get('id', '').lower()) for x in src.chain(src.get('WeaponTemplate', wname))]
            amb_w = amb or src.ambiguous(src.get('WeaponTemplate', wname))
            for fld in ('range', 'clip', 'damage'):
                want_v = sw[fld]
                if fld == 'clip' and want_v is None:
                    want_v = 0.0
                if fld == 'damage':
                    # (the damage may be the warhead's: its own asset)
                    by = sw['damage_by']
                    check('weapon damage', '%s %s' % (name, wname), want_v, ew[fld],
                          [('WeaponTemplate', x.get('id', '').lower()) for x in src.chain(by)], amb or src.ambiguous(by))
                    continue
                check('weapon ' + fld, '%s %s' % (name, wname), want_v, ew[fld], asset_w, amb_w)

    print('%d objects with source XML (of %d in the dump)' % (objects, len(sections)))
    for fld in sorted(stats):
        c = stats[fld]
        print('  %-14s ' % fld + '  '.join('%s %d' % (k, v) for k, v in sorted(c.items())))
    for fld in sorted(diffs):
        rows = diffs[fld]
        mine = [r for r in rows if r[0] in ('different', 'not in the engine set')]
        print('\n%s: %d different, %d the source does not settle' % (fld, len(mine), len(rows) - len(mine)))
        for why, who, want, got in mine[:a.list]:
            print('  %-60s xml %-12s engine %s' % (who, want, got))
        for why, who, want, got in [r for r in rows if r not in mine][:a.list]:
            print('  (%s) %-50s xml %-12s engine %s' % (why, who, want, got))
    return 0


if __name__ == '__main__':
    sys.exit(main())
