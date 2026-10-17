"""Suggest ENUM_FIRST entries from `sage_dump.py compare` output.

  python learn_enums.py compare.txt [more.txt ...] --schemas <SDK Schemas dir>

For every DIFF where both the source and the decoded value are names of the same enum,
the index difference tells how far that enum's numbering is off.
"""
import argparse
import collections
import re

from xsd import Schema
from decode import SimpleTypes


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('files', nargs='+')
    p.add_argument('--schemas', required=True)
    args = p.parse_args()
    T = SimpleTypes(Schema(args.schemas))
    enums = {}
    for n in list(T.S.simple):
        k, info = T.kind(n)
        if k == 'enum':
            enums[n] = info  # value -> name
    tally = collections.Counter()
    example = {}
    for f in args.files:
        for line in open(f, encoding='utf-8'):
            m = re.match(r"\s+DIFF\s+(\S+)\s+source='([A-Z0-9_]+)' decoded='(\??[-A-Z0-9_]+)'", line)
            if not m:
                continue
            path, src, dec = m.groups()
            for n, values in enums.items():
                idx = {v: k for k, v in values.items()}
                if src not in idx:
                    continue
                if dec.startswith('?'):
                    d = int(dec[1:]) - idx[src]
                elif dec in idx:
                    d = idx[dec] - idx[src]
                else:
                    continue
                tally[(n, d)] += 1
                example[(n, d)] = (path, src, dec)
    for (n, d), c in tally.most_common(40):
        first = min(enums[n])
        print('%4d  %-40s first value should be %d (now %d)   e.g. %s' % (c, n, first + d, first, example[(n, d)]))


if __name__ == '__main__':
    main()
