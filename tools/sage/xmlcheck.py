"""Checks the engine's reading of a game's "Xml"-group assets (Sage::XmlView with the layout gen_xml_layout.py
generates) against tools/sage's decoder, asset by asset.

  python xmlcheck.py ref   --game cc3 --data <dir> --schemas <SDK Schemas> --out ref.xml [--start static global]
  python xmlcheck.py check --ref ref.xml --dump dump.xml [--limit 12]

ref:   loads the game's streams from loose files under <dir>/data the way SageAssetDatabase does (<stream>.version
       names the newest patch, the streams a manifest names are loaded first, a patch's entries without data take
       it from the newest older version with the same instance hash), then decodes the newest version of every asset
       whose type the layout describes (gen_xml_layout.Gen.asset_types) with xmldecode.py under the game's format
       rules (decode.rule). Names: every loaded asset's instance name, as stream_test gives the engine's dump.
check: compares the engine's dump (stream_test <dir>/data/static.manifest with GAME=cc3 XMLDUMP=dump.xml) with
       ref.xml: the same assets, and in each the same elements, attributes and values. A value counts as the same
       when it is written alike, or when compare.same says so (numbers within 1e-3, a name and its hash); those are
       counted apart, and the names that differ only in case (one asset's name spelt differently by two patches,
       or two assets of different types with the same instance id) apart from them.
"""
import argparse
import os
import re
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import decode  # noqa: E402
from sagefiles import Stream  # noqa: E402
from xsd import Schema  # noqa: E402
from xmldecode import XmlDecoder  # noqa: E402
from compare import same  # noqa: E402
from gen_xml_layout import GAMES, Gen  # noqa: E402


def family(file_name):
    """the stream a file name is a version of (SageAssetDatabase.cpp streamFamily): static.12, static_common_9 ->
    static, static_common"""
    return re.sub(r'(?<=.)_\d+$', '', file_name.split('.')[0].lower())


class Streams:
    """the streams under a data folder, loaded as SageAssetDatabase::loadStream loads them"""

    def __init__(self, data):
        self.data = data
        self.loaded = []        # Stream, in load order (a stream after the ones it names)
        self.names = {}
        self._seen = set()

    def load(self, path, follow=True):
        folder = os.path.dirname(path)
        base = path[:-len('.manifest')]
        file_name = os.path.basename(base)
        if follow and '.' not in file_name and os.path.exists(base + '.version'):
            v = open(base + '.version', 'rb').read().decode('latin-1').rstrip('\r\n \0')
            base += v
        key = (base + '.manifest').lower()
        if key in self._seen:
            return
        self._seen.add(key)
        if not os.path.exists(base + '.manifest'):
            print('not found: %s.manifest' % base, file=sys.stderr)
            return
        st = Stream(base + '.manifest')
        own = family(file_name)
        for dep in st.manifest.ref_manifests:
            dep_file = os.path.basename(dep.replace('\\', '/'))
            self.load(os.path.join(folder, dep.replace('\\', '/')), family(dep_file) != own)
        self.loaded.append(st)

    def newest(self):
        """(type id, instance id) -> (newest entry, (stream, entry) that has its data, or None)"""
        with_data, newest = {}, {}
        for st in self.loaded:
            for a in st.manifest.assets:
                self.names.setdefault(a['instid'], a['name'].split(':', 1)[1])
                k = (a['typeid'], a['instid'])
                if a['instsize'] == 0 and a['relosize'] == 0 and a['impsize'] == 0:
                    src = None
                    for s, e in reversed(with_data.get(k, [])):
                        if e['insthash'] == a['insthash']:
                            src = (s, e)
                            break
                    newest[k] = (a, src)
                else:
                    with_data.setdefault(k, []).append((st, a))
                    newest[k] = (a, (st, a))
        return newest


_CONTROL = re.compile('[\x00-\x08\x0b\x0c\x0e-\x1f]')


def printable(e):
    """a control character (not allowed in XML: a misread string) as \\xNN, as Sage::XmlView::dump writes it"""
    fix = lambda s: _CONTROL.sub(lambda m: '\\x%02X' % ord(m.group(0)), s) if s else s
    for x in e.iter():
        x.text = fix(x.text)
        for k, v in x.attrib.items():
            x.set(k, fix(v))


def cmd_ref(args):
    gen = Gen(args.schemas, args.game)          # (sets decode.GAME_VERSION for the game)
    types = set(gen.asset_types())
    S = gen.S
    streams = Streams(args.data)
    for s in args.start:
        streams.load(os.path.join(args.data, 'data', s + '.manifest'))
    newest = streams.newest()
    decoders = {}
    root = ET.Element('XmlDump')
    counts, nodata, warnings = {}, 0, 0
    for (tid, iid), (a, src) in sorted(newest.items(), key=lambda kv: (kv[1][0]['type'], kv[1][0]['name'].lower())):
        if a['type'] not in types:
            continue
        if src is None:
            nodata += 1
            continue
        st, e = src
        dec = decoders.get(id(st))
        if dec is None:
            dec = decoders[id(st)] = XmlDecoder(S, st, streams.names)
        dec.warn = []
        try:
            x = dec.decode(e['name'])
        except Exception as ex:     # noqa: BLE001 -- reported, the asset left out
            print('error: %s: %s: %s' % (e['name'], type(ex).__name__, ex), file=sys.stderr)
            warnings += 1
            continue
        printable(x)
        root.append(x)
        counts[a['type']] = counts.get(a['type'], 0) + 1
        for w in sorted(set(dec.warn)):
            print('warning: %s: %s' % (e['name'], w), file=sys.stderr)
            warnings += 1
    ET.indent(root, '\t')
    with open(args.out, 'w', encoding='utf-8') as f:
        f.write('<?xml version="1.0" encoding="utf-8"?>\n' + ET.tostring(root, encoding='unicode') + '\n')
    print('%s: %d streams, %d assets of %d types, %d without data, %d warnings -> %s' % (
        args.game, len(streams.loaded), sum(counts.values()), len(counts), nodata, warnings, args.out))


class Diff:
    def __init__(self):
        self.case = 0           # names that differ only in case
        self.near = 0           # other values compare.same calls the same, written differently

    def value(self, a, b, path):
        if a == b:
            return True
        if a.lower() == b.lower():
            self.case += 1
            return True
        if same(a, b, path) or same(b, a, path):
            self.near += 1
            return True
        return False

    def run(self, a, b, path, out):
        """a: the reference, b: the dump"""
        if a.tag != b.tag:
            out.append('%s: element %s, dump has %s' % (path, a.tag, b.tag))
            return
        for k in sorted(set(a.attrib) | set(b.attrib)):
            va, vb = a.get(k), b.get(k)
            if va is None or vb is None:
                out.append('%s@%s: reference %r, dump %r' % (path, k, va, vb))
            elif not self.value(va, vb, path):
                out.append('%s@%s: reference %r, dump %r' % (path, k, va, vb))
        ta, tb = (a.text or '').strip(), (b.text or '').strip()
        if ta != tb and not (ta and tb and self.value(ta, tb, path)):
            out.append('%s: text reference %r, dump %r' % (path, ta, tb))
        ca, cb = list(a), list(b)
        if len(ca) != len(cb):
            out.append('%s: %d children in the reference (%s), %d in the dump (%s)' % (
                path, len(ca), ' '.join(c.tag for c in ca[:8]), len(cb), ' '.join(c.tag for c in cb[:8])))
        for i, (x, y) in enumerate(zip(ca, cb)):
            self.run(x, y, '%s/%s[%d]' % (path, x.tag, i), out)


def cmd_check(args):
    ref = ET.parse(args.ref).getroot()
    dump = ET.parse(args.dump).getroot()
    r = {(e.tag, e.get('id').lower()): e for e in ref}
    d = {(e.tag, e.get('id').lower()): e for e in dump}
    missing = sorted(set(r) - set(d))
    extra = sorted(set(d) - set(r))
    bad = 0
    counts, bad_types = {}, {}
    diff = Diff()
    for k in sorted(set(r) & set(d)):
        out = []
        diff.run(r[k], d[k], '%s:%s' % k, out)
        counts[k[0]] = counts.get(k[0], 0) + 1
        if out:
            bad += 1
            bad_types[k[0]] = bad_types.get(k[0], 0) + 1
            if bad_types[k[0]] <= args.per_type:
                print('%s:%s: %d differences' % (k[0], r[k].get('id'), len(out)))
                for o in out[:args.limit]:
                    print('    ' + o)
    for k in missing[:20]:
        print('not in the dump: %s:%s' % k)
    for k in extra[:20]:
        print('only in the dump: %s:%s' % k)
    if bad_types:
        print('differ by type: ' + ', '.join('%s %d' % kv for kv in sorted(bad_types.items())))
    print('compared %d assets of %d types: %d differ; %d not in the dump, %d only in the dump; written differently '
          'but the same: %d names in another case, %d other values (compare.same)' % (
              sum(counts.values()), len(counts), bad, len(missing), len(extra), diff.case, diff.near))
    sys.exit(0 if bad == 0 and not missing and not extra else 1)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    s = sub.add_parser('ref')
    s.add_argument('--game', required=True, choices=sorted(GAMES))
    s.add_argument('--data', required=True, help='the folder that holds data/ (loose stream files)')
    s.add_argument('--schemas', required=True)
    s.add_argument('--out', required=True)
    s.add_argument('--start', nargs='+', default=['static'], help='streams to load (default: static)')
    s.set_defaults(fn=cmd_ref)
    s = sub.add_parser('check')
    s.add_argument('--ref', required=True)
    s.add_argument('--dump', required=True)
    s.add_argument('--limit', type=int, default=12, help='differences shown per asset')
    s.add_argument('--per-type', type=int, default=3, help='assets shown per type')
    s.set_defaults(fn=cmd_check)
    args = ap.parse_args()
    args.fn(args)


if __name__ == '__main__':
    main()
