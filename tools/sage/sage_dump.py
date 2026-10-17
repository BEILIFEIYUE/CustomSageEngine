"""sage-dump: read Red Alert 3 mod/game data (.skudef, .big, asset streams).

  python sage_dump.py big     <file.big>                 list files in a BIG archive
  python sage_dump.py extract <file.big> <out dir>       extract a BIG archive
  python sage_dump.py assets  <stream.manifest>          list assets of a stream
  python sage_dump.py decode  <stream.manifest> <Type:Name | Type | tokenized | xml | all>
                              --schemas <SDK Schemas dir> [--names file.xml ...] [--out dir]
  python sage_dump.py compare <stream.manifest> --schemas <dir> --source <mod data dir> [--names ...]

decode/compare currently support the Tokenized types: GameObject, WeaponTemplate, ArmorTemplate.
"""
import argparse
import collections
import glob
import os
import sys
import xml.etree.ElementTree as ET

from sagefiles import BigArchive, Manifest, Stream
from xsd import Schema
from decode import Decoder, TOKENIZED, load_names
from xmldecode import XmlDecoder


def cmd_big(args):
    b = BigArchive(args.file)
    print('%s: %s, %d files, %d bytes' % (args.file, b.magic.decode(), len(b.entries), b.archive_size))
    for name, off, size in b.entries:
        print('%10d  %s' % (size, name))


def cmd_extract(args):
    b = BigArchive(args.file)
    b.extract(args.out)
    print('extracted %d files to %s' % (len(b.entries), args.out))


def cmd_assets(args):
    m = Manifest(args.manifest)
    print('%s: checksum %08X, types hash %08X, %d assets, references: %s'
          % (args.manifest, m.checksum, m.all_types_hash, len(m.assets), ', '.join(m.ref_manifests)))
    for t, n in collections.Counter(a['type'] for a in m.assets).most_common():
        print('%6d  %s' % (n, t))
    if args.verbose:
        for a in m.assets:
            print('%8d  %-50s %s' % (a['instsize'], a['name'], a['src']))


def make_decoder(args):
    names = []
    for n in args.names or []:
        names += glob.glob(os.path.join(n, '**', '*.xml'), recursive=True) if os.path.isdir(n) else [n]
    if getattr(args, 'source', None):
        names += glob.glob(os.path.join(args.source, '**', '*.xml'), recursive=True)
    return AssetDecoder(Schema(args.schemas), Stream(args.manifest), load_names(names))


ART = ('W3DMesh', 'W3DCollisionBox', 'W3DAnimation', 'W3DContainer', 'W3DHierarchy', 'Texture',
       'OnDemandTexture', 'AudioFile', 'Video')


class AssetDecoder:
    """picks the Tokenized or the Xml-group decoder by asset type"""

    def __init__(self, schema, stream, names):
        self.tok = Decoder(schema, stream, names)
        self.xml = XmlDecoder(schema, stream, names)
        self.m = stream.manifest
        self.warn = []

    def decode(self, name):
        d = self.tok if name.split(':')[0] in TOKENIZED else self.xml
        d.warn = self.warn = []
        return d.decode(name)


def select(m, what):
    if what == 'tokenized':
        return [a['name'] for a in m.assets if a['type'] in TOKENIZED]
    if what == 'xml':
        return [a['name'] for a in m.assets if a['type'] not in TOKENIZED and a['type'] not in ART]
    if what == 'all':
        return [a['name'] for a in m.assets if a['type'] not in ART]
    if ':' in what:
        return [what]
    return [a['name'] for a in m.assets if a['type'] == what]


def cmd_decode(args):
    dec = make_decoder(args)
    for name in select(dec.m, args.asset):
        dec.warn = []
        root = dec.decode(name)
        ET.indent(root, '\t')
        text = ET.tostring(root, encoding='unicode')
        if args.out:
            os.makedirs(args.out, exist_ok=True)
            with open(os.path.join(args.out, name.replace(':', '_') + '.xml'), 'w', encoding='utf-8') as f:
                f.write('<?xml version="1.0" encoding="utf-8"?>\n<AssetDeclaration xmlns="uri:ea.com:eala:asset">\n')
                f.write(text + '\n</AssetDeclaration>\n')
        else:
            print(text)
        for w in sorted(set(dec.warn)):
            print('warning: %s: %s' % (name, w), file=sys.stderr)


def cmd_compare(args):
    from compare import compare_all
    dec = make_decoder(args)
    sys.exit(0 if compare_all(dec, args.source, select(dec.m, args.asset), args.verbose) else 1)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='cmd', required=True)
    s = sub.add_parser('big'); s.add_argument('file'); s.set_defaults(fn=cmd_big)
    s = sub.add_parser('extract'); s.add_argument('file'); s.add_argument('out'); s.set_defaults(fn=cmd_extract)
    s = sub.add_parser('assets'); s.add_argument('manifest'); s.add_argument('-v', '--verbose', action='store_true')
    s.set_defaults(fn=cmd_assets)
    for name, fn in (('decode', cmd_decode), ('compare', cmd_compare)):
        s = sub.add_parser(name)
        s.add_argument('manifest')
        s.add_argument('asset', nargs='?', default='tokenized')
        s.add_argument('--schemas', required=True)
        s.add_argument('--names', nargs='*', help='XML files or folders used to turn hashes back into names')
        if name == 'decode':
            s.add_argument('--out')
        else:
            s.add_argument('--source', required=True, help='mod source data folder')
            s.add_argument('-v', '--verbose', action='store_true')
        s.set_defaults(fn=fn)
    args = p.parse_args()
    args.fn(args)


if __name__ == '__main__':
    main()
