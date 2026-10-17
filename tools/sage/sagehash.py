"""SAGE (RA3 / C&C3) string hash: EA's variant of Paul Hsieh's SuperFastHash.

- type IDs and field names: hash of the name as written (case-sensitive)
- instance IDs: hash of the lower-cased name
Reference implementation: OpenSAGE src/OpenSage.Game/Content/AssetHash.cs
"""

M = 0xFFFFFFFF


def sage_hash(s: str) -> int:
    b = s.encode('latin-1')
    n = len(b)
    if n == 0:
        return 0
    h = n
    i = 0
    for _ in range(n >> 2):
        h = (h + (b[i + 1] << 8 | b[i])) & M
        h ^= (((b[i + 3] << 8 | b[i + 2]) ^ (h << 5)) << 11) & M
        h = (h + (h >> 11)) & M
        i += 4
    rest = n % 4
    if rest == 1:
        h = (h + b[i]) & M
        h = ((h << 10) ^ h) & M
        h = (h + (h >> 1)) & M
    elif rest == 2:
        h = (h + (b[i + 1] << 8 | b[i])) & M
        h ^= (h << 11) & M
        h = (h + (h >> 17)) & M
    elif rest == 3:
        h = (h + (b[i + 1] << 8 | b[i])) & M
        h ^= ((h ^ (b[i + 2] << 2)) << 16) & M
        h = (h + (h >> 11)) & M
    h ^= (h << 3) & M
    h = (h + (h >> 5)) & M
    h ^= (h << 2) & M
    h = (h + (h >> 15)) & M
    h ^= (h << 10) & M
    return h


def instance_hash(name: str) -> int:
    return sage_hash(name.lower())


if __name__ == '__main__':
    # self-check against a StringHashes.xml produced by the SDK: python sagehash.py StringHashes.xml
    import re
    import sys
    pairs = re.findall(r'Hash="(\d+)" Text="([^"]*)"', open(sys.argv[1], encoding='utf-8').read())
    ok = sum(1 for h, t in pairs if int(h) in (sage_hash(t), instance_hash(t)))
    print('%d / %d hashes match' % (ok, len(pairs)))
