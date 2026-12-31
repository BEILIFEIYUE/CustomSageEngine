"""fsmtable_check.py <dump> --tsv <IDA dir> [--extra <state_defs.tsv> ...] [--mode N] [--brief]: compare the engine's SageFsm
tables with the IDA tables.

  customsageengine.exe -dumpFsmTables fsm.txt
  python tools/ra3/fsmtable_check.py fsm.txt --tsv <...>/ida_exports_round15/.../20261102T034441Z_b2 \
      --extra <...>/ida_exports_round17/.../20261103T032232Z_b1/state_defs.tsv \
      --extra <...>/ida_exports_round18/.../20261104T014247Z_b1234/state_defs_r18.tsv \
      --extra <...>/ida_exports_round19/.../20261104T153640Z_b1234/state_defs_r19.tsv \
      --extra <...>/ida_exports_round20/.../20261105T041536Z_b1234/state_defs_r20.tsv \
      --extra tools/ra3/fsm_hand_rows.tsv
(--extra: the same later rounds' files the .inl was generated with, in the same order, gen_fsm_table.py --extra)

The dump (-dumpFsmTables, GameLogic/SageFsm.h) has, for each game table, the root machine of each mode, the machines
built in (states: number, success, failure, conditions), and the original's machines it was generated with
(RA3FsmTable.inl, tools/ra3/gen_fsm_table.py). This checks two things against state_defs_active.tsv:
  1. the original's machines built in are the TSV's (else the .inl is out of date: regenerate it; exit status 1);
  2. for each mode, the machine the engine builds against the original's main machine of that mode: the state numbers
     only one of them has, and for the numbers both have, success / failure and the conditions' destinations.
In rules 4 F0 the table is neutral (Generals' states under Red Alert 3's numbers), so 2 lists many differences: they
are what the later steps remove.
"""
import argparse
import collections
import csv
import json
import os
import sys


def read_dump(path):
    tables = []
    t = None
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.rstrip('\r\n')
            if not line or line.startswith('#'):
                continue
            p = line.split('\t')
            kind = p[0]
            kv = {}
            for x in p[1:]:
                if '=' in x:
                    k, v = x.split('=', 1)
                    kv[k] = v
            if kind == 'table':
                t = {'name': p[1], 'kv': kv, 'modes': {}, 'machines': collections.OrderedDict(),
                     'omachines': collections.OrderedDict(), 'omodes': {}}
                tables.append(t)
            elif kind == 'end':
                break
            elif t is None:
                raise SystemExit('%s: "%s" before any table' % (path, kind))
            elif kind == 'mode':
                t['modes'][p[1]] = (p[2], kv.get('orig', '-'))
            elif kind == 'machine':
                t['machines'][p[1]] = {'orig': kv.get('orig'), 'rows': []}
            elif kind == 'state':
                t['machines'][p[1]]['rows'].append({'id': int(p[2]), 'success': int(kv['success']),
                                                    'failure': int(kv['failure']), 'class': kv.get('class', '-'),
                                                    'make': kv.get('make', '-'), 'child': kv.get('child', '-'),
                                                    'conds': []})
            elif kind == 'cond':
                rows = t['machines'][p[1]]['rows']
                row = [r for r in rows if r['id'] == int(p[2])][-1]
                row['conds'].append((int(kv['to']), int(kv['arg']), kv.get('name', '-')))
            elif kind == 'omode':
                t['omodes'][int(p[1])] = (p[2], p[3])
            elif kind == 'omachine':
                t['omachines'][p[1]] = {'context': kv['context'], 'ctor': kv['ctor'].upper(),
                                        'base': kv['base'].upper(), 'rows': []}
            elif kind == 'ostate':
                t['omachines'][p[1]]['rows'].append({'id': int(p[2]), 'success': int(kv['success']),
                                                     'failure': int(kv['failure']), 'class': kv.get('class', ''),
                                                     'conds': []})
            elif kind == 'ocond':
                rows = t['omachines'][p[1]]['rows']
                row = [r for r in rows if r['id'] == int(p[2])][-1]
                row['conds'].append((int(kv['fn'], 16), int(kv['to']), int(kv['arg']), int(kv['word3'], 16)))
    return tables


def read_tsv(tsv_dir):
    """(context, ctor) -> rows, as gen_fsm_table.py reads them (deduplicated by site and number)"""
    path = os.path.join(tsv_dir, 'state_defs_active.tsv')
    groups = collections.OrderedDict()
    seen = set()
    with open(path, encoding='utf-8', newline='') as f:
        for r in csv.DictReader(f, delimiter='\t'):
            key = (r['machine_or_context'], alias(r['root_constructor_hex']))
            dkey = (key, r['site_hex'].upper(), int(r['id']))
            if dkey in seen:
                continue
            seen.add(dkey)
            conds = [(int(c['function']), int(c['destination']), int(c['argument']), int(c['word3']) & 0xFFFFFFFF)
                     for c in json.loads(r['conditions'] or '[]')]
            groups.setdefault(key, []).append({'id': int(r['id']), 'class': r['literal_getName_class'],
                                               'success': int(r['success']), 'failure': int(r['failure']),
                                               'conds': conds})
    return groups


# gen_fsm_table.py's OVERLAY_BASE: a builder whose rows all replace runs this base constructor first (round 18)
OVERLAY_BASE = {'811490': '8016A0', '827510': '820760', '837850': '8370C0'}
# (F3-0) gen_fsm_table.py's CTOR_ALIAS: 8122C0 is read as 81E180 (an address inside its builder)
CTOR_ALIAS = {'8122C0': '81E180'}
# (F3-0) the (context, ctor) of the "branch" machines (fsm_hand_rows.tsv: another machine of a builder already there)
BRANCHES = set()


def alias(ctor):
    c = ctor.strip().upper()
    return CTOR_ALIAS.get(c, c)
# the (context, ctor) of the machines read_extra composed over their base: tsv_rows takes their rows as they are
COMPOSED = set()


def read_extra(path, groups):
    """a later round's state_defs.tsv (round 17 b1, round 18 state_defs_r18.tsv), as gen_fsm_table.py --extra reads it:
    the machines whose constructor `groups` has none of; a builder with "default" rows those only, one without all its
    rows; rows without a class dropped; a later registration of a number in the earlier one's place; a builder whose
    rows replace (OVERLAY_BASE) composed over its base's rows"""
    have = {k for (ctx, k) in groups if (ctx, k) not in BRANCHES}
    with open(path, encoding='utf-8', newline='') as f:
        rows_in = list(csv.DictReader(f, delimiter='\t'))
    # (F3-0) gen_fsm_table.py's reading: CTOR_ALIAS; "fix" rows after the machines; "branch" rows a machine of their own
    for r in rows_in:
        r['builder_hex'] = alias(r['builder_hex'])
    fixes = [r for r in rows_in if r.get('kind') == 'fix']
    rows_in = [r for r in rows_in if r.get('kind') != 'fix']
    has_default = {r['builder_hex'].strip().upper() for r in rows_in if r['variant'] == 'default'}
    added = collections.OrderedDict()
    overlay = set()
    for r in rows_in:
        ctor = r['builder_hex'].strip().upper()
        branch = r.get('kind') == 'branch'
        if (ctor in have and not branch) or (ctor in has_default and r['variant'] != 'default'):
            continue
        if r['class'].strip() in ('', '?'):
            continue
        key = (r['machine'] or 'root@%s' % ctor, ctor)
        if branch:
            BRANCHES.add(key)
        conds = [(int(c['function']), int(c['destination']), int(c['argument']), int(c['word3']) & 0xFFFFFFFF)
                 for c in json.loads(r['conditions'] or '[]')]
        row = {'id': int(r['state_id']), 'class': r['class'], 'success': int(r['success']),
               'failure': int(r['failure']), 'conds': conds}
        if r.get('kind') == 'replace':
            overlay.add(ctor)
        rows = added.setdefault(key, [])
        for i, old in enumerate(rows):
            if old['id'] == row['id']:
                rows[i] = row
                break
        else:
            rows.append(row)
    # the base: the last machine of that constructor (gen_fsm_table.py's by_ctor), this file's own included
    by_ctor = {}
    for (ctx, k), rows in list(groups.items()) + list(added.items()):
        by_ctor[k] = rows
    for (ctx, ctor), own in added.items():
        base = OVERLAY_BASE.get(ctor)
        if ctor not in overlay or base not in by_ctor:
            continue
        rows = [dict(x) for x in by_ctor[base]]
        for r in own:
            for i, old in enumerate(rows):
                if old['id'] == r['id']:
                    rows[i] = r
                    break
            else:
                rows.append(r)
        added[(ctx, ctor)] = rows
        COMPOSED.add((ctx, ctor))
    groups.update(added)
    for r in fixes:
        ctor = r['builder_hex'].strip().upper()
        keys = [k for k in groups if k[1] == ctor and k not in BRANCHES and not k[0].startswith('root@')]
        if len(keys) != 1:
            raise SystemExit('%s: fix row %s %s: %d machines of that builder' % (path, ctor, r['state_id'], len(keys)))
        conds = [(int(c['function']), int(c['destination']), int(c['argument']), int(c['word3']) & 0xFFFFFFFF)
                 for c in json.loads(r['conditions'] or '[]')]
        row = {'id': int(r['state_id']), 'class': r['class'], 'success': int(r['success']),
               'failure': int(r['failure']), 'conds': conds}
        rows = groups[keys[0]]
        for i, old in enumerate(rows):
            if old['id'] == row['id']:
                rows[i] = row
                break
        else:
            rows.append(row)
    return groups


def tsv_rows(groups, om):
    """the TSV's rows of an original machine of the dump (a composed one: its base's, the constructor's on top)"""
    ctor = om['ctor'].lstrip('0') or '0'
    base = om['base'].lstrip('0') or '0'

    def find(context, c):
        for (ctx, k), rows in groups.items():
            if ctx == context and (k.lstrip('0') or '0') == c:
                return rows
        return None

    if base == '0':
        return find(om['context'], ctor)
    if any(ctx == om['context'] and (k.lstrip('0') or '0') == ctor for (ctx, k) in COMPOSED):
        return find(om['context'], ctor)
    base_rows = None
    for (ctx, k), rows in groups.items():
        if ctx.startswith('root@') and (k.lstrip('0') or '0') == base:
            base_rows = rows
    over = find(om['context'], ctor)
    if base_rows is None or over is None:
        return None
    out = [dict(r) for r in base_rows]
    for r in over:
        for i, o in enumerate(out):
            if o['id'] == r['id']:
                out[i] = dict(r)
                break
        else:
            out.append(dict(r))
    return out


def check_orig(t, groups):
    bad = 0
    for name, om in t['omachines'].items():
        rows = tsv_rows(groups, om)
        if rows is None:
            print('  original %s (%s %s): not in the TSV' % (name, om['context'], om['ctor']))
            bad += 1
            continue
        a = [(r['id'], r['class'], r['success'], r['failure'], r['conds']) for r in om['rows']]
        b = [(r['id'], r['class'], r['success'], r['failure'], r['conds']) for r in rows]
        if a != b:
            bad += 1
            print('  original %s: differs from the TSV' % name)
            for x, y in zip(a, b):
                if x != y:
                    print('    built in %s\n    TSV      %s' % (x, y))
            if len(a) != len(b):
                print('    %d states built in, %d in the TSV' % (len(a), len(b)))
    return bad


def fmt_ids(ids, rows_by_id, key):
    return ' '.join('%d(%s)' % (i, rows_by_id[i][key]) for i in ids)


def compare(machine, orig_rows, brief):
    """-> (number of differences, lines)"""
    c = collections.OrderedDict((r['id'], r) for r in machine['rows'])
    o = collections.OrderedDict((r['id'], r) for r in orig_rows)
    only_c = [i for i in c if i not in o]
    only_o = [i for i in o if i not in c]
    both = [i for i in c if i in o]
    lines = ['  states: %d built, %d in the original, %d in both' % (len(c), len(o), len(both))]
    n = len(only_c) + len(only_o)
    first_c = next(iter(c), None)
    first_o = next(iter(o), None)
    if first_c != first_o:
        lines.append('  default state: built %s, original %s' % (first_c, first_o))
        n += 1
    order_c = [i for i in c if i in o]
    order_o = [i for i in o if i in c]
    if order_c != order_o:
        lines.append('  the states both have are defined in another order')
    if only_c:
        lines.append('  only built (%d): %s' % (len(only_c), fmt_ids(only_c, c, 'make')))
    if only_o:
        lines.append('  only original (%d): %s' % (len(only_o), fmt_ids(only_o, o, 'class')))
    sf = []
    cd = []
    for i in both:
        a, b = c[i], o[i]
        if (a['success'], a['failure']) != (b['success'], b['failure']):
            sf.append('    %d %s: success %d / %d, failure %d / %d' % (i, b['class'], a['success'], b['success'],
                                                                     a['failure'], b['failure']))
        ca = [x[0] for x in a['conds']]
        cb = [x[1] for x in b['conds']]
        if ca != cb:
            cd.append('    %d %s: built %s, original %s' % (i, b['class'], ca or '-',
                                                          ['%d (fn %06X arg %d)' % (x[1], x[0], x[2]) for x in b['conds']]))
    n += len(sf) + len(cd)
    if sf:
        lines.append('  success / failure differ (%d; built / original):' % len(sf))
        if not brief:
            lines += sf
    if cd:
        lines.append('  conditions differ (%d; their destinations):' % len(cd))
        if not brief:
            lines += cd
    return n, lines


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('dump', help='the -dumpFsmTables output')
    ap.add_argument('--tsv', required=True, help='the IDA export directory with state_defs_active.tsv')
    ap.add_argument('--extra', action='append', default=[],
                    help='a later round\'s state_defs.tsv the .inl was generated with (round 17 b1, round 18 '
                         'state_defs_r18.tsv); may repeat, in gen_fsm_table.py --extra\'s order')
    ap.add_argument('--mode', type=int, help='only this mode')
    ap.add_argument('--brief', action='store_true', help='counts only')
    args = ap.parse_args()
    tables = read_dump(args.dump)
    groups = read_tsv(args.tsv)
    for path in args.extra:
        read_extra(path, groups)
    orig_bad = 0
    total = 0
    for t in tables:
        print('== table %s (%s, variant %s, sites %s)' % (t['name'], t['kv'].get('ruleset'), t['kv'].get('variant'),
                                                          t['kv'].get('sites')))
        if t['omachines']:
            bad = check_orig(t, groups)
            print('  the original\'s machines built in: %d, %s' % (
                len(t['omachines']), 'all as in the TSV' if bad == 0 else '%d differ from the TSV (regenerate the .inl)' % bad))
            orig_bad += bad
        # modes with the same built machine and the same original machine are reported once
        pairs = collections.OrderedDict()
        for m in range(16):
            if args.mode is not None and m != args.mode:
                continue
            root, orig = t['modes'].get(str(m), ('-', '-'))
            if root == '-' or orig == '-':
                print('  mode %d: %s' % (m, 'no machine of the table (the engine\'s own)' if root == '-' else
                                         'built %s; the original has no machine for it' % root))
                continue
            pairs.setdefault((root, orig), []).append(m)
        for (root, orig), modes in pairs.items():
            om = t['omachines'].get(orig)
            rows = tsv_rows(groups, om) if om else None
            print('-- mode%s %s: built %s, original %s (%s%s)' % ('s' if len(modes) > 1 else '',
                  ', '.join(str(m) for m in modes), root, orig, om['ctor'] if om else '?',
                  ' over ' + om['base'] if om and om['base'].lstrip('0') else ''))
            if root not in t['machines']:
                print('  built machine %s: not in the dump' % root)
                continue
            if rows is None:
                print('  original %s: not in the TSV' % orig)
                continue
            n, lines = compare(t['machines'][root], rows, args.brief)
            total += n
            for line in lines:
                print(line)
    print('== %d difference(s) between the built machines and the original\'s; the original\'s built in: %s'
          % (total, 'as in the TSV' if orig_bad == 0 else '%d machine(s) out of date' % orig_bad))
    return 1 if orig_bad else 0


if __name__ == '__main__':
    sys.exit(main())
