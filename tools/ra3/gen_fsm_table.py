"""Generate RA3FsmTable.inl: Red Alert 3's original state machines, as the reverse engineering found them (rules 4, F0).

  python tools/ra3/gen_fsm_table.py --tsv <IDA round 15 b2 dir> \
      [--extra <IDA round 17 b1 state_defs.tsv>] [--extra <IDA round 18 b1234 state_defs_r18.tsv>] \
      [--extra <IDA round 19 b1234 state_defs_r19.tsv>] \
      [--modes <round 11 factory_modes.tsv>] [--nested <round 11 nested_machines.tsv>] \
      --out GeneralsMD/Code/GameEngine/Source/GameLogic/AI/RA3FsmTable.inl

Reads state_defs_active.tsv (the original constructors' effective defineState calls: one machine per constructor and
context, its states in registration order, each with its success / failure and its conditions) and writes them as
SageFsm::OrigTable data (GameLogic/SageFsm.h) for RA3FsmTable.cpp: the original's class names (logs, describePath),
-dumpFsmTables, and the rows later steps build native machines from. --extra adds, from a later round's state_defs.tsv
(round 17: builder_hex, variant, machine, state_id, class, success, failure, the callbacks, conditions), the machines
whose constructor state_defs_active.tsv does not have (round 17: 803CB0 MoveToGoalStateMachine, the child machine of
UnitAIMoveToGoalState; 812610 JetMoveToGoalStateMachine; ...), their "default" variant only, after the others.
--extra may repeat; the files are read in order and each adds only constructors still missing (round 18
state_defs_r18.tsv, after round 17: 23 more child machines; round 19 state_defs_r19.tsv, after both: 803970
MoveToAttackPositionStateMachine, 70 machines in all). A builder without "default" rows (round 18: a clue per
call site, "branch@<site>") takes all its rows, a later registration of a number replacing the earlier one; rows without
a class are dropped; a builder whose rows all replace (811490 over 8016A0, 827510 over 820760, 837850 over 8370C0: it
runs that base constructor first) gets the base's rows with its own in place (OVERLAY_BASE). The machines the engine
runs are not here: they
are in RA3FsmTable.cpp (F0: the neutral table, exactly RA3StateMachine's states).

The main machine of each mode (the AI module's StateMachine field, RA3MachineMode) comes from the IDA round 11
factory_modes.tsv (built in below; --modes reads it again). A mode whose constructor registers rows of its own on top of
its initializer's (3 Horde: 80F5F0 over 810BD0) gets a composed machine: the initializer's rows, those of the same
number replaced in place, new numbers added at the end.

tools/ra3/fsmtable_check.py compares the -dumpFsmTables output with the same TSV.
"""
import argparse
import collections
import csv
import json
import os
import sys

# IDA round 11, 20261031T172638Z_offline_b1/factory_modes.tsv: mode, the SDK's name, the constructor, its initializer
MODES = [
    (0, 'AIStateMachine', '7F8D60', '816990'),
    (1, 'CombinedHelicopterAIStateMachine', '80EDF0', '81DE50'),
    (2, 'HelicopterAIStateMachine', '7FF0A0', '80EE50'),
    (3, 'HordeAIStateMachine', '80F5F0', '810BD0'),
    (4, 'JetAIStateMachine', '7FF0C0', '80F710'),
    (5, 'OffensiveStructureAIStateMachine', '80FD20', '81E1A0'),
    (6, 'StructureAIStateMachine', '7FF1B0', '7FF1D0'),
    (7, 'UnitAIStateMachine', '7FF370', '810BD0'),
    (8, 'OreNodeStateMachine', '7FF120', '810440'),
    (9, 'OreMinerStateMachine', '7FF0E0', '80FD40'),
    (10, 'OreMinerOffensiveStateMachine', '7FF100', '810170'),
    (11, 'OreRefineryStateMachine', '', ''),
    (12, 'DisguiseWhenIdleAIStateMachine', '80EE10', '81DEE0'),
    (13, 'TransportHelicopterAIStateMachine', '7FF2D0', '810B20'),
    (14, 'StrafingRunAIStateMachine', '7FF190', '810A10'),
    (15, 'DiveBomberJetAIStateMachine', '80EE30', '80F710'),
]
MODE_COUNT = 16


def read_tsv(path):
    with open(path, encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f, delimiter='\t'))


def read_modes(path):
    out = []
    for r in read_tsv(path):
        out.append((int(r['sdk_mode']), r['sdk_name'], r['ctor_hex'].strip().upper(), r['initializer_hex'].strip().upper()))
    return sorted(out)


def read_nested(path):
    """class -> the first child machine constructor its state builds (round 11 nested_machines.tsv)"""
    out = {}
    for r in read_tsv(path):
        out.setdefault(r['state'], int(r['child_constructor_hex'], 16))
    return out


class Machine:
    def __init__(self, context, ctor):
        self.context = context      # the TSV's machine_or_context
        self.ctor = ctor            # hex string
        self.base = ''              # a composed machine: its initializer (hex)
        self.name = context
        self.rows = []              # dicts: id, cls, success, failure, conds [(fn, to, arg, word3)]


def load_machines(tsv_dir):
    """the machines of state_defs_active.tsv in the file's order; rows deduplicated by (site, id) within a machine
    (the AIAttackMove context under 816990 is the same three registrations four times)"""
    rows = read_tsv(os.path.join(tsv_dir, 'state_defs_active.tsv'))
    machines = collections.OrderedDict()
    seen = set()
    for r in rows:
        key = (r['machine_or_context'], r['root_constructor_hex'].upper())
        m = machines.get(key)
        if m is None:
            m = machines[key] = Machine(key[0], key[1])
        dkey = (key, r['site_hex'].upper(), int(r['id']))
        if dkey in seen:
            continue
        seen.add(dkey)
        conds = []
        for c in json.loads(r['conditions'] or '[]'):
            conds.append((int(c['function']), int(c['destination']), int(c['argument']), int(c['word3']) & 0xFFFFFFFF))
        row = {'id': int(r['id']), 'cls': r['literal_getName_class'], 'success': int(r['success']),
               'failure': int(r['failure']), 'conds': conds, 'child': 0}
        # (active rows: a "replace" has already taken the place of the define it replaces)
        for i, old in enumerate(m.rows):
            if old['id'] == row['id']:
                raise SystemExit('machine %s %s: state %d twice' % (key[0], key[1], row['id']))
        m.rows.append(row)
    return list(machines.values())


def load_extra(path, machines):
    """the machines of a round 17 state_defs.tsv whose constructor none of `machines` has, in the file's order, appended
    to `machines`; "default" variant rows only (round 17 also has 807C10 / 822F20 "circles", "linear_attack",
    "circles_attack": the same machine built for CirclesForAttack or not, left out); -> the constructors added"""
    have = {m.ctor for m in machines}
    added = collections.OrderedDict()
    rows_in = read_tsv(path)
    # (r18b patch) round 18's state_defs_r18.tsv has no "default": its variant is a clue per call ("branch@<site>").
    # A builder with "default" rows keeps only those (round 17); one without takes all its rows (a later registration
    # of a number replaces the earlier one, as below). Rows without a class ("?": Hex-Rays' copy of the allocation-failed
    # path, 802830 86) are dropped.
    has_default = {r['builder_hex'].strip().upper() for r in rows_in if r['variant'] == 'default'}
    overlay = {}
    for r in rows_in:
        ctor = r['builder_hex'].strip().upper()
        if ctor in have or (ctor in has_default and r['variant'] != 'default'):
            continue
        if r['class'].strip() in ('', '?'):
            continue
        name = r['machine'] or 'root@%s' % ctor
        m = added.get(ctor)
        if m is None:
            m = added[ctor] = Machine(name, ctor)
        conds = []
        for c in json.loads(r['conditions'] or '[]'):
            conds.append((int(c['function']), int(c['destination']), int(c['argument']), int(c['word3']) & 0xFFFFFFFF))
        row = {'id': int(r['state_id']), 'cls': r['class'], 'success': int(r['success']),
               'failure': int(r['failure']), 'conds': conds, 'child': 0}
        if r.get('kind') == 'replace':
            overlay[ctor] = True
        # (a later registration of a number takes the earlier one's place: 8377B0 JetGuardPositionStateMachine builds
        # GuardPosition's rows, then 1 again as JetAIMoveToGoalState)
        for j, old in enumerate(m.rows):
            if old['id'] == row['id']:
                m.rows[j] = row
                break
        else:
            m.rows.append(row)
    # (r18b patch) a builder whose rows are all 614B00 replaces runs a base constructor first (round 18 fsm_child.c:
    # 811490 calls 8016A0, 827510 calls 820760, 837850 calls 8370C0): its machine is the base's rows with its own in place
    by_ctor = {m.ctor: m for m in machines}
    by_ctor.update(added)
    for ctor, m in added.items():
        base = OVERLAY_BASE.get(ctor)
        if not (overlay.get(ctor) and base and base in by_ctor):
            continue
        rows = [dict(x) for x in by_ctor[base].rows]
        for r in m.rows:
            for j, old in enumerate(rows):
                if old['id'] == r['id']:
                    rows[j] = r
                    break
            else:
                rows.append(r)
        m.rows = rows
        m.base = base
    machines.extend(added.values())
    return list(added.keys())


OVERLAY_BASE = {'811490': '8016A0', '827510': '820760', '837850': '8370C0'}


def name_machines(machines, modes):
    """a root machine: the name of the first mode it is the whole machine of ("root@..." when none); another: its
    context's name, "<name>@<constructor>" when that name is not unique"""
    for m in machines:
        if m.context.startswith('root@'):
            names = [n for (mode, n, ctor, init) in modes if init == m.ctor and not any(
                x.ctor == ctor and not x.context.startswith('root@') for x in machines)]
            m.name = names[0] if names else m.context.split(' ')[0]
        else:
            m.name = m.context
    count = collections.Counter(m.name for m in machines)
    for m in machines:
        if count[m.name] > 1 and not m.context.startswith('root@'):
            m.name = '%s@%s' % (m.context, m.ctor)
    count = collections.Counter(m.name for m in machines)
    for m in machines:
        if count[m.name] > 1:
            raise SystemExit('two machines named %s' % m.name)


def compose_modes(machines, modes):
    """-> mode -> machine index (-1: none); composed machines appended"""
    roots = {m.ctor: i for i, m in enumerate(machines) if m.context.startswith('root@')}
    others = {}
    for i, m in enumerate(machines):
        if not m.context.startswith('root@'):
            others.setdefault(m.ctor, i)
    mode_machine = [-1] * MODE_COUNT
    for (mode, name, ctor, init) in modes:
        if mode < 0 or mode >= MODE_COUNT or not init:
            continue
        if init not in roots:
            raise SystemExit('mode %d: no machine for its initializer %s' % (mode, init))
        base = machines[roots[init]]
        if ctor in others and ctor != init:
            over = machines[others[ctor]]
            c = Machine(over.context, ctor)     # (the overlay's context: fsmtable_check.py finds both parts by it)
            c.base = init
            c.name = name
            c.rows = [dict(r) for r in base.rows]
            for r in over.rows:
                for j, old in enumerate(c.rows):
                    if old['id'] == r['id']:
                        c.rows[j] = dict(r)
                        break
                else:
                    c.rows.append(dict(r))
            machines.append(c)
            mode_machine[mode] = len(machines) - 1
        else:
            mode_machine[mode] = roots[init]
    return mode_machine


def cstr(s):
    return '"%s"' % s.replace('\\', '\\\\').replace('"', '\\"')


def write(out, tsv_dir, machines, mode_machine, modes, nested_used, extra=None, extra_ctors=()):
    nrows = sum(len(m.rows) for m in machines)
    nconds = sum(len(r['conds']) for m in machines for r in m.rows)
    source = 'IDA %s' % os.path.basename(os.path.normpath(tsv_dir))
    extra = list(extra or [])
    for e in extra:
        source += ' + %s' % os.path.basename(os.path.dirname(os.path.abspath(e)))
    L = []
    L.append('// GENERATED by tools/ra3/gen_fsm_table.py from the IDA exports (%s/state_defs_active.tsv%s). Do not edit.'
             % (os.path.basename(os.path.normpath(tsv_dir)),
                ''.join(' + %s/%s' % (os.path.basename(os.path.dirname(os.path.abspath(e))), os.path.basename(e))
                        for e in extra) + (': %s' % ' '.join(extra_ctors) if extra else '')))
    L.append('// Red Alert 3\'s original state machines (rules 4, F0): %d machines, %d states, %d conditions%s.'
             % (len(machines), nrows, nconds, ', child machines from nested_machines.tsv' if nested_used else ''))
    L.append('// For RA3FsmTable.cpp (SageFsm::OrigTable, GameLogic/SageFsm.h); the modes: IDA round 11 factory_modes.tsv.')
    L.append('')
    L.append('namespace RA3FsmOrig')
    L.append('{')
    L.append('')
    L.append('static const SageFsm::OrigCond s_conds[] = {')
    for m in machines:
        for r in m.rows:
            for (fn, to, arg, w3) in r['conds']:
                L.append('\t{0x%06X, %d, %d, 0x%08X},\t// %s %d' % (fn, to, arg, w3, m.name, r['id']))
    if nconds == 0:
        L.append('\t{0, 0, 0, 0},')
    L.append('};')
    L.append('')
    L.append('static const SageFsm::OrigRow s_rows[] = {')
    cond = 0
    first_row = []
    row = 0
    for i, m in enumerate(machines):
        first_row.append(row)
        L.append('\t// %d %s (%s%s)' % (i, m.name, m.ctor, ' over ' + m.base if m.base else ''))
        for r in m.rows:
            L.append('\t{%d, %s, %d, %d, %d, %d, 0x%06X},' % (r['id'], cstr(r['cls']), r['success'], r['failure'], cond,
                                                            len(r['conds']), r['child']))
            cond += len(r['conds'])
            row += 1
    L.append('};')
    L.append('')
    L.append('static const SageFsm::OrigMachine s_machines[] = {')
    for i, m in enumerate(machines):
        L.append('\t{%s, %s, 0x%s, 0x%s, %d, %d},' % (cstr(m.name), cstr(m.context), m.ctor, m.base or '0', first_row[i],
                                                    len(m.rows)))
    L.append('};')
    L.append('')
    names = {mode: name for (mode, name, ctor, init) in modes}
    L.append('static const SageFsm::OrigTable s_table =')
    L.append('{')
    L.append('\t%s,' % cstr(source))
    L.append('\ts_machines, %d, s_rows, %d, s_conds, %d,' % (len(machines), nrows, nconds))
    L.append('\t{ %s },' % ', '.join(str(x) for x in mode_machine))
    L.append('\t{')
    for mode in range(MODE_COUNT):
        L.append('\t\t%s,' % cstr(names.get(mode, '')))
    L.append('\t},')
    L.append('};')
    L.append('')
    L.append('} // namespace RA3FsmOrig')
    L.append('')
    with open(out, 'w', newline='\r\n') as f:
        f.write('\n'.join(L))
    return nrows, nconds


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--tsv', required=True, help='the IDA export directory with state_defs_active.tsv')
    ap.add_argument('--modes', help='IDA round 11 factory_modes.tsv (default: the copy built in)')
    ap.add_argument('--nested', help='IDA round 11 nested_machines.tsv: the child machine of each state class')
    ap.add_argument('--extra', action='append', default=[],
                    help='a later round\'s state_defs.tsv (round 17 b1; round 18 state_defs_r18.tsv): machines the main '
                         'TSV lacks; may repeat, read in order')
    ap.add_argument('--out', required=True)
    args = ap.parse_args()
    modes = read_modes(args.modes) if args.modes else MODES
    machines = load_machines(args.tsv)
    extra_ctors = []
    for path in args.extra:
        extra_ctors += load_extra(path, machines)
    nested_used = False
    if args.nested:
        nested = read_nested(args.nested)
        for m in machines:
            for r in m.rows:
                r['child'] = nested.get(r['cls'], 0)
        nested_used = True
    name_machines(machines, modes)
    mode_machine = compose_modes(machines, modes)
    nrows, nconds = write(args.out, args.tsv, machines, mode_machine, modes, nested_used, args.extra, extra_ctors)
    print('%d machines, %d states, %d conditions; modes: %s' % (len(machines), nrows, nconds,
          ' '.join('%d=%s' % (i, machines[x].name if x >= 0 else '-') for i, x in enumerate(mode_machine))))


if __name__ == '__main__':
    main()
