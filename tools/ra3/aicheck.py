"""Checks the engine's reading of Red Alert 3's skirmish AI data (R8.1).

  python tools/ra3/aicheck.py ref   --data <dir> --schemas <SDK Schemas> --out ref.xml [--names <dir> ...]
                                    [--sdk <SDK SageXml dir>]
  python tools/ra3/aicheck.py check --ref ref.xml --dump dump.xml [-v]

ref:   decodes every AI asset of the game's "global" stream with tools/sage (xmldecode.py), as the engine sees it:
       <dir>/data/global[.N].manifest (+ .bin, .relo, .imp; taken out of GlobalStream.big and CoreN.big), the newest
       version of each asset (one a patch lists without data comes from the newest older version with the same
       contents, as SageAssetDatabase does). With --sdk, also compares them with the SDK's source XML
       (tools/sage/compare.py: the fields the source sets).
check: compares the engine's dump (customsageengine.exe ... -ra3aidump dump.xml) with ref.xml: the same assets, and in
       each the same elements, attributes and values (numbers within 1e-3, names and their hashes alike).
"""
import argparse
import glob
import os
import re
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sage'))

from sagefiles import Stream  # noqa: E402
from xsd import Schema  # noqa: E402
from xmldecode import XmlDecoder  # noqa: E402
from decode import load_names  # noqa: E402
from compare import same  # noqa: E402
from gen_ai_layout import fix_optional_defaults  # noqa: E402

ROOTS = ['AIPersonalityDefinition', 'AIStrategicStateDefinition', 'AIBuildStateDefinition', 'AIBudgetStateDefinition',
         'AIStrategicStateName', 'AIMicroManagerData', 'AITargetingHeuristic', 'SkirmishOpeningMove', 'ArmyDefinition',
         'AIData']


def versions(data):
    """[(version, manifest path)], newest first (the base stream: version 0)"""
    out = []
    for p in glob.glob(os.path.join(data, 'data', 'global*.manifest')):
        m = re.fullmatch(r'global(?:\.(\d+))?\.manifest', os.path.basename(p))
        if m:
            out.append((int(m.group(1) or 0), p))
    return sorted(out, reverse=True)


def cmd_ref(args):
    schema = Schema(args.schemas)
    fix_optional_defaults(schema)
    names = []
    for n in args.names or []:
        names += glob.glob(os.path.join(n, '**', '*.xml'), recursive=True) if os.path.isdir(n) else [n]
    names = load_names(names)
    streams = []
    for v, p in versions(args.data):
        st = Stream(p)
        streams.append((v, st, XmlDecoder(schema, st, names)))
    if not streams:
        sys.exit('no global*.manifest under %s/data' % args.data)
    newest = streams[0][1].manifest
    chosen = []  # (type order, name, decoder)
    unlinked = 0
    for a in newest.assets:
        if a['type'] not in ROOTS:
            continue
        dec = None
        if a['instsize'] or a['relosize'] or a['impsize']:
            dec = streams[0][2]
        else:
            for v, st, d in streams[1:]:
                b = st.manifest.by_name.get(a['name'])
                if b and (b['instsize'] or b['relosize'] or b['impsize']) and b['insthash'] == a['insthash']:
                    dec = d
                    break
        if dec is None:
            unlinked += 1
            continue
        chosen.append((ROOTS.index(a['type']), a['name'].split(':', 1)[1].lower(), a['name'], dec))
    chosen.sort(key=lambda c: (c[0], c[1]))
    root = ET.Element('RA3AIDump')
    warnings = 0
    counts = {}
    for _, _, name, dec in chosen:
        dec.warn = []
        e = dec.decode(name)
        root.append(e)
        counts[e.tag] = counts.get(e.tag, 0) + 1
        for w in sorted(set(dec.warn)):
            print('warning: %s: %s' % (name, w), file=sys.stderr)
            warnings += 1
    ET.indent(root, '\t')
    with open(args.out, 'w', encoding='utf-8') as f:
        f.write('<?xml version="1.0" encoding="utf-8"?>\n' + ET.tostring(root, encoding='unicode') + '\n')
    print('%d assets (%s), %d without data, %d warnings -> %s' % (
        len(chosen), ', '.join('%s %d' % (t, counts.get(t, 0)) for t in ROOTS), unlinked, warnings, args.out))
    if args.sdk:
        sdk_check(root, args.sdk, args.verbose)


NS = '{uri:ea.com:eala:asset}'


def src_match(s, d, path, out):
    """the fields the source sets (s) against the decoded asset (d); a list's items are matched with any item of the
    decoded list (an asset that inherits has its parent's items too)"""
    for k, v in s.attrib.items():
        if k in ('id', 'inheritFrom') or k.startswith('{'):
            continue
        dv = d.get(k)
        if dv is None and v.strip() == '':
            continue  # (an empty value: nothing stored)
        toks = v.split()
        if toks and all(t[0] in '+-' for t in toks):
            # flags added to / taken from the inherited ones
            have = set((dv or '').split())
            if any((t[0] == '+') != (t[1:] in have) for t in toks):
                out.append('%s@%s: source %r, decoded %r' % (path, k, v, dv))
            continue
        if dv is None:
            out.append('%s@%s: source %r, not decoded' % (path, k, v))
        elif not same(v, dv):
            out.append('%s@%s: source %r, decoded %r' % (path, k, v, dv))
    st, dt = (s.text or '').strip(), (d.text or '').strip()
    if st and not same(st, dt):
        out.append('%s: text: source %r, decoded %r' % (path, st, dt))
    used = set()
    dch = list(d)
    for c in s:
        if not isinstance(c.tag, str):
            continue
        tag = c.tag.replace(NS, '')
        best = None
        for i, x in enumerate(dch):
            if x.tag != tag or i in used:
                continue
            o = []
            src_match(c, x, '%s/%s' % (path, tag), o)
            if not o:
                best = (i, o)
                break
            if best is None or len(o) < len(best[1]):
                best = (i, o)
        if best is None:
            out.append('%s/%s: in the source, not decoded' % (path, tag))
            continue
        used.add(best[0])
        out.extend(best[1])


def sdk_check(root, sdk, verbose):
    src = {}
    for p in glob.glob(os.path.join(sdk, '**', '*.xml'), recursive=True):
        try:
            top = ET.parse(p).getroot()
        except ET.ParseError:
            continue
        for c in top:
            if isinstance(c.tag, str) and c.get('id'):
                src.setdefault((c.tag.replace(NS, ''), c.get('id').lower()), []).append(c)
    checked = differ = 0
    nosource = {}
    for e in root:
        cands = src.get((e.tag, e.get('id').lower()))
        if not cands:
            nosource[e.tag] = nosource.get(e.tag, 0) + 1
            continue
        best = None
        for c in cands:
            o = []
            src_match(c, e, '%s:%s' % (e.tag, e.get('id')), o)
            if best is None or len(o) < len(best):
                best = o
        checked += 1
        if best:
            differ += 1
            print('%s:%s: %d differences from the SDK source' % (e.tag, e.get('id'), len(best)))
            for o in best[:12]:
                print('    ' + o)
        elif verbose:
            print('%s:%s: as the SDK source' % (e.tag, e.get('id')))
    print('SDK source: %d assets checked, %d differ; no source for %s' % (
        checked, differ, ', '.join('%s %d' % kv for kv in sorted(nosource.items()))))


def diff(a, b, path, out):
    """a: the reference, b: the dump"""
    if a.tag != b.tag:
        out.append('%s: element %s, dump has %s' % (path, a.tag, b.tag))
        return
    for k in sorted(set(a.attrib) | set(b.attrib)):
        va, vb = a.get(k), b.get(k)
        if va is None or vb is None:
            out.append('%s@%s: reference %r, dump %r' % (path, k, va, vb))
        elif not same(va, vb) and not same(vb, va):
            out.append('%s@%s: reference %r, dump %r' % (path, k, va, vb))
    ta, tb = (a.text or '').strip(), (b.text or '').strip()
    if ta != tb and not (ta and tb and (same(ta, tb) or same(tb, ta))):
        out.append('%s: text reference %r, dump %r' % (path, ta, tb))
    ca, cb = list(a), list(b)
    if len(ca) != len(cb):
        out.append('%s: %d children in the reference (%s), %d in the dump (%s)' % (
            path, len(ca), ' '.join(c.tag for c in ca[:8]), len(cb), ' '.join(c.tag for c in cb[:8])))
    for i, (x, y) in enumerate(zip(ca, cb)):
        diff(x, y, '%s/%s[%d]' % (path, x.tag, i), out)


def cmd_check(args):
    ref = ET.parse(args.ref).getroot()
    dump = ET.parse(args.dump).getroot()
    r = {(e.tag, e.get('id').lower()): e for e in ref}
    d = {(e.tag, e.get('id').lower()): e for e in dump}
    missing = sorted(set(r) - set(d))
    extra = sorted(set(d) - set(r))
    bad = 0
    counts = {}
    for k in sorted(set(r) & set(d)):
        out = []
        diff(r[k], d[k], '%s:%s' % k, out)
        counts[k[0]] = counts.get(k[0], 0) + 1
        if out:
            bad += 1
            print('%s:%s: %d differences' % (k[0], r[k].get('id'), len(out)))
            for o in out[:args.limit]:
                print('    ' + o)
    for k in missing[:20]:
        print('not in the dump: %s:%s' % k)
    for k in extra[:20]:
        print('only in the dump: %s:%s' % k)
    print('compared %d assets (%s): %d differ; %d not in the dump, %d only in the dump' % (
        sum(counts.values()), ', '.join('%s %d' % (t, counts.get(t, 0)) for t in ROOTS), bad, len(missing),
        len(extra)))
    sys.exit(0 if bad == 0 and not missing and not extra else 1)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    s = sub.add_parser('ref')
    s.add_argument('--data', required=True)
    s.add_argument('--schemas', required=True)
    s.add_argument('--out', required=True)
    s.add_argument('--names', nargs='*')
    s.add_argument('--sdk')
    s.add_argument('-v', '--verbose', action='store_true')
    s.set_defaults(fn=cmd_ref)
    s = sub.add_parser('check')
    s.add_argument('--ref', required=True)
    s.add_argument('--dump', required=True)
    s.add_argument('--limit', type=int, default=12)
    s.set_defaults(fn=cmd_check)
    args = ap.parse_args()
    args.fn(args)


if __name__ == '__main__':
    main()
