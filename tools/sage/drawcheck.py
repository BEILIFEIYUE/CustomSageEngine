"""drawcheck.py <err.txt>: what each object of a lineup scenario drew (CSE_RA3_DRAWREPORT=1, 1.1).

drawcheck.py --offline <drawcheck.txt> --effects <Sage<Game>EffectData.cpp> [--xml <XMLDUMP> --bitflags <BitFlags.cpp>]:
without the game, what the models of every object with a build cost need (stream_test DRAWCHECK=all; multi-game 2.x):
objects without a model, effects that are not packed, textures not in the data, animations not in the data or made for
another skeleton (the engine does not play those), and with --xml the model conditions the engine does not have."""
import re, sys, collections


def offline(argv):
    args = dict(zip(argv[2::2], argv[3::2]))
    text = open(argv[1], encoding='utf-8', errors='replace').read().splitlines()
    packed = set()
    if '--effects' in args:
        src = open(args['--effects'], encoding='latin1').read()
        m = re.search(r'const Effect \*const effects\w*\[\] = \{([^}]*)\}', src)
        packed = {n.lower() for n in re.findall(r'&(\w+)_effect', m.group(1))} if m else set()
    objs, cur = [], None
    for l in text:
        m = re.match(r'drawcheck (\S+) (\S+) (unit|structure) draws (\d+)', l)
        if m:
            cur = {'name': m.group(1), 'side': m.group(2), 'kind': m.group(3), 'draws': int(m.group(4)), 'defaults': [],
                   'effects': [], 'textures': [], 'anims_missing': 0, 'skeleton': [], 'byname': []}
            objs.append(cur)
            continue
        if cur is None:
            continue
        m = re.match(r'  draw \d+: default (.*)', l)
        if m:
            cur['defaults'].append(m.group(1))
        m = re.match(r'  mesh (\S+) (\S+?)/\S*(.*)', l)
        if m:
            fx = re.sub(r'\.fx$', '', m.group(2), flags=re.I).lower()
            if packed and fx not in packed:
                cur['effects'].append((m.group(1), m.group(2)))
            cur['textures'] += re.findall(r'missing texture (\S+)', m.group(3))
        if re.match(r'  anim #\w+ MISSING', l):
            cur['anims_missing'] += 1
        m = re.match(r'  anim (\S+) SKELETON', l)
        if m and "another state's model" not in l:
            cur['skeleton'].append(m.group(1))
        m = re.match(r'  anim (\S+) ok by name', l)
        if m:
            cur['byname'].append(m.group(1))
    print('%d objects with a build cost' % len(objs))
    sides = collections.Counter(o['side'] for o in objs)
    print('  by side: ' + ', '.join('%s %d' % kv for kv in sorted(sides.items())))
    nomodel = [o for o in objs if not any(d.startswith('W3D') for d in o['defaults'])]
    print('\nwithout a model: %d' % len(nomodel))
    groups = collections.defaultdict(list)
    for o in nomodel:
        key = 'squads (Squad in the name)' if 'Squad' in o['name'] else 'no draw module' if not o['draws'] else 'other'
        groups[key].append(o['name'])
    for k, v in sorted(groups.items()):
        print('  %s: %d%s' % (k, len(v), '' if k.startswith('squads') else ': ' + ' '.join(sorted(v))))
    fx = collections.Counter(e for o in objs for _, e in o['effects'])
    print('\neffects not packed: %d meshes' % sum(fx.values()) + ''.join('\n  %s %d' % kv for kv in fx.most_common()))
    tex = collections.Counter(t for o in objs for t in o['textures'])
    print('\ntextures not in the data (by material constant): ' + (', '.join('%s %d' % kv for kv in tex.most_common()) or 'none'))
    am = [o for o in objs if o['anims_missing']]
    print('\nanimations not in the data: %d in %d objects' % (sum(o['anims_missing'] for o in am), len(am)))
    for o in am[:20]:
        print('  %s %d' % (o['name'], o['anims_missing']))
    bn = sorted({a for o in objs for a in o['byname']})
    print('\nanimations made for another skeleton with the same pivot names (played by name): %d (%d objects)' %
          (len(bn), sum(1 for o in objs if o['byname'])))
    sk = sorted({a for o in objs for a in o['skeleton']})
    print('\nanimations made for another skeleton (not played): %d (%d objects)' % (len(sk), sum(1 for o in objs if o['skeleton'])))
    for a in sk[:40]:
        print('  ' + a)
    if '--xml' in args and '--bitflags' in args:
        bf = open(args['--bitflags'], encoding='latin1').read()
        m = re.search(r'ModelConditionFlags::s_bitNameList\[\]\s*=\s*\{(.*?)\};', bf, re.S)
        names = set(re.findall(r'"([A-Z0-9_]+)"', m.group(1)))
        x = open(args['--xml'], encoding='utf-8', errors='replace').read()
        cnt = collections.Counter()
        for v in re.findall(r'ConditionsYes="([^"]*)"', x):
            for w in v.split():
                w = w.upper()
                if w != 'NONE' and w not in names and w != 'STRUCTURE_UNPACKING':
                    cnt[w] += 1
        print('\nmodel conditions in the data the engine does not have: %d' % len(cnt))
        print('  ' + ' '.join('%s(%d)' % kv for kv in cnt.most_common()))


if len(sys.argv) > 1 and sys.argv[1] == '--offline':
    offline(sys.argv[1:])
    sys.exit(0)
log = open(sys.argv[1], encoding='utf-8', errors='replace').read().splitlines()
objs = []   # (name, template, row)
for l in log:
    m = re.search(r'lineup (\w+) = (\S+) \(row (\d+)\)', l)
    if m: objs.append((m.group(1), m.group(2), int(m.group(3))))
failed = [l for l in log if 'could not be created' in l]
reports = collections.defaultdict(list)
for l in log:
    m = re.match(r'\[ra3report\] (\S+)/(-?\d+): (.*?), model state (-?\d+) of (\d+), animation state (-?\d+) of (\d+)', l)
    if m: reports[m.group(1).lower()].append((int(m.group(2)), m.group(3), int(m.group(4)), int(m.group(5)), int(m.group(6)), int(m.group(7))))
# (1.3.1) a squad (Command & Conquer 3, Kane's Wrath: CC3HordeContain) draws nothing itself: what it is made of
squads = {}
for l in log:
    m = re.match(r'\[ra3horde\] (\S+): \d+ members?:(.*)', l)
    if m: squads[m.group(1).lower()] = re.findall(r'(\S+) x(\d+)', m.group(2))
notes = {}
for l in log:
    m = re.search(r'note: (\S+): no draw module with model states', l)
    if m: notes[m.group(1).lower()] = 'no draw module with model states'
missing_fx = [l for l in log if 'is not converted' in l or 'could not create the program' in l]
nothing = [l for l in log if 'nothing to draw' in l]
conds = sorted(set(re.findall(r'model condition (\S+): the engine does not have it', '\n'.join(log))))
ok = bad = 0
rows = []
for name, tmpl, row in objs:
    short = tmpl
    keys = [k for k in reports if k == ('cc3_' + short).lower() or k == ('kw_' + short).lower() or k == ('cc4_' + short).lower() or k == short.lower()]
    r = reports[keys[0]] if keys else []
    models = [x for x in r if x[1] != 'no model']
    members = squads.get(keys[0]) if keys else None
    if not models and members:
        drawn = [(t, n) for t, n in members if any(x[1] != 'no model' for x in reports.get(t.lower(), []))]
        if drawn and len(drawn) == len(members):
            ok += 1
            status = 'ok (squad): ' + ', '.join('%s x%s' % (t, n) for t, n in members)
        else:
            bad += 1
            status = 'NO MODEL (squad): ' + ', '.join('%s x%s%s' % (t, n, '' if (t, n) in drawn else ' not drawn') for t, n in members)
        rows.append('%-5s %-40s %s' % (name, tmpl, status))
        continue
    if models:
        ok += 1
        status = 'ok: ' + ', '.join('%d:%s' % (x[0], x[1].split(':')[-1]) for x in sorted(r))
    else:
        bad += 1
        status = 'NO MODEL: ' + (notes.get(short.lower()) or notes.get(('cc3_' + short).lower()) or ('drawn without a model: ' + str(r) if r else 'never drawn'))
    rows.append('%-5s %-40s %s' % (name, tmpl, status))
print('\n'.join(rows))
print('\n%d objects: %d with a model, %d without; %d not created' % (len(objs), ok, bad, len(failed)))
if squads: print('squads (drawn by their members): %d kinds' % len(squads))
for l in failed: print('  ' + l)
print('effects missing: %d' % len(missing_fx))
for l in sorted(set(missing_fx))[:20]: print('  ' + l)
print('nothing to draw: %d' % len(nothing))
for l in sorted(set(nothing))[:30]: print('  ' + l)
print('model conditions the engine does not have (%d): %s' % (len(conds), ' '.join(conds)))
