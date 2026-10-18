"""Decode single assets dumped by stream_test (DUMPASSET=Type:Name) back to XML.

  python decode_raw.py --schemas <SDK Schemas dir> [--names file.xml|dir ...] A.asset [B.asset ...]

stream_test mounts the whole game (patch chain, linked assets), so this decodes assets of the
original game as the engine sees them, without extracting any archive.
"""
import argparse
import glob
import os
import sys
import xml.etree.ElementTree as ET

from xsd import Schema
from decode import Decoder, TOKENIZED, load_names
from xmldecode import XmlDecoder


class RawAsset:
    def __init__(self, path):
        raw = open(path, 'rb').read()
        pos = 0

        def line():
            nonlocal pos
            e = raw.index(b'\n', pos)
            s = raw[pos:e].decode('latin-1')
            pos = e + 1
            return s

        self.name = line()
        n = int(line().split()[1])
        self.refs = [tuple(int(x) for x in line().split()) for _ in range(n)]
        n = int(line().split()[1])
        self.relo = [int(line()) for _ in range(n)]
        size = int(line().split()[1])
        self.data = raw[pos:pos + size]


class FakeStream:
    """just enough of sagefiles.Stream for the decoders"""

    def __init__(self, assets):
        self.manifest = self
        self.by_name = {}
        self._a = {}
        for r in assets:
            t, _, i = r.name.partition(':')
            a = {'name': r.name, 'type': t, 'id': i}
            self.by_name[r.name] = a
            self._a[r.name] = r

    def refs_of(self, a):
        return self._a[a['name']].refs

    def instance(self, a):
        return self._a[a['name']].data

    def relocations(self, a):
        return self._a[a['name']].relo


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('assets', nargs='+')
    ap.add_argument('--schemas', required=True)
    ap.add_argument('--names', nargs='*')
    args = ap.parse_args()
    files = []
    for n in args.names or []:
        files += glob.glob(os.path.join(n, '**', '*.xml'), recursive=True) if os.path.isdir(n) else [n]
    names = load_names(files)
    raws = [RawAsset(p) for p in args.assets]
    st = FakeStream(raws)
    schema = Schema(args.schemas)
    tok = Decoder(schema, st, names)
    xml = XmlDecoder(schema, st, names)
    for r in raws:
        t = r.name.partition(':')[0]
        d = tok if t in TOKENIZED else xml
        d.warn = []
        root = d.decode(r.name)
        ET.indent(root, '\t')
        print(ET.tostring(root, encoding='unicode'))
        for w in sorted(set(d.warn)):
            print('warning: %s: %s' % (r.name, w), file=sys.stderr)


if __name__ == '__main__':
    main()
