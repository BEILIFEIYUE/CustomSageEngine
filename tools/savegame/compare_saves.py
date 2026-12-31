#!/usr/bin/env python3
"""Compare two Generals / Zero Hour save games block by block.

A save is a list of blocks: <length byte><block name><Int32 size><data>, ending with the
block name "SG_EOF".  This prints, for every block, whether the two files hold the same
data, and for blocks that differ the first differing offset.

Used by the CustomSageEngine save test (-testSaveAtFrame / -loadsave x.sav -testResaveAfterLoad):
a game that is loaded and saved again at once must give the same data, except for the
blocks that hold the save description and time (CHUNK_GameState) and client-only state.

usage: compare_saves.py a.sav b.sav
exit status: 0 when every block other than the ones listed in IGNORED is identical
"""

import struct
import sys

# Blocks that hold the save's own description / time, or client state that is rebuilt
# (and not saved back identically) after a load.
IGNORED = {"CHUNK_GameState"}


def read_blocks(path):
    data = open(path, "rb").read()
    blocks = []
    pos = 0
    while pos < len(data):
        n = data[pos]
        name = data[pos + 1 : pos + 1 + n].decode("ascii", "replace")
        pos += 1 + n
        if name == "SG_EOF":
            break
        (size,) = struct.unpack_from("<i", data, pos)
        pos += 4
        blocks.append((name, data[pos : pos + size]))
        pos += size
    return blocks


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    a = read_blocks(sys.argv[1])
    b = read_blocks(sys.argv[2])
    names_a = [n for n, _ in a]
    names_b = [n for n, _ in b]
    if names_a != names_b:
        print("block lists differ:")
        print("  " + " ".join(names_a))
        print("  " + " ".join(names_b))
        return 1
    bad = 0
    for (name, da), (_, db) in zip(a, b):
        if da == db:
            print(f"  same     {name:28s} {len(da):9d} bytes")
            continue
        first = next((i for i in range(min(len(da), len(db))) if da[i] != db[i]), min(len(da), len(db)))
        tag = "ignored " if name in IGNORED else "DIFFERS "
        if name not in IGNORED:
            bad += 1
        print(f"  {tag} {name:28s} {len(da):9d} / {len(db):9d} bytes, first difference at {first}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
