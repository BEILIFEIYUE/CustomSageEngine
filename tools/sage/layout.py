"""Print the compiled layout of an "Xml"-group type (field offsets inside the instance).

  python layout.py --schemas <SDK Schemas dir> LocomotorTemplate [Type ...]

The engine reads these types with fixed offsets; this is where they come from.
"""
import argparse

from xsd import Schema
from xmldecode import XmlDecoder


class _NoStream:
    manifest = None
    names = {}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('types', nargs='+')
    ap.add_argument('--schemas', required=True)
    args = ap.parse_args()
    dec = XmlDecoder(Schema(args.schemas), _NoStream())
    for t in args.types:
        fields, size, align = dec.layout(t)
        print('%s: %d bytes, align %d' % (t, size, align))
        for f in fields:
            print('  %4d  %-4d %-10s %-8s %-36s %s' % (f.offset, f.size, f.kind, f.mode, f.name, f.type))


if __name__ == '__main__':
    main()
