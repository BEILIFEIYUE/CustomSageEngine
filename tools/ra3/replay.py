#!/usr/bin/env python3
"""replay.py -- CustomSageEngine (R7.5): the commands a replay keeps, by kind (each player's).

    python replay.py <file.rep> [<message name prefix>]     counts; with a prefix, also each of those messages

A replay is a header (the game's settings) and then the network messages the logic carried out, each as
Recorder::writeToFile writes it: the frame (u32), the type (i32), the player (i32), how many kinds of arguments (u8),
for each kind its type (u8) and how many (u8), then the arguments. The header is not read: the messages start where a
chain of well-formed messages runs to the end of the file. The names are those of EngineCore/GameEngine/Include/Common/
MessageStream.h (the network messages are numbered from 1000).
"""
import os
import re
import struct
import sys

# argument types (GameMessageArgumentDataType) and their sizes in the file
SIZES = {0: 4, 1: 4, 2: 1, 3: 4, 4: 4, 5: 4, 6: 12, 7: 8, 8: 16, 9: 4, 10: 2}
FORMATS = {0: '<i', 1: '<f', 2: '<B', 3: '<I', 4: '<I', 5: '<I', 6: '<3f', 7: '<2i', 8: '<4i', 9: '<I', 10: '<H'}


def message_names():
    here = os.path.dirname(os.path.abspath(__file__))
    header = os.path.join(here, '..', '..', 'EngineCore', 'GameEngine', 'Include', 'Common', 'MessageStream.h')
    s = open(header, encoding='latin-1').read()
    a = s.index('MSG_BEGIN_NETWORK_MESSAGES = 1000')
    b = s.index('MSG_BEGIN_DEBUG_NETWORK_MESSAGES = 1900')
    body = re.sub(r'//[^\n]*', '', s[a:b])   # (first: "//****" lines would start a /* comment)
    body = re.sub(r'/\*.*?\*/', '', body, flags=re.S)
    names = {}
    for i, n in enumerate(re.findall(r'\b(MSG_[A-Z0-9_]+)\b', body)):
        names[1000 + i] = n
    names[1000] = 'CRC'
    return names


def parse(data, off):
    """the message at off: (frame, type, player, arguments, next offset), or None"""
    if off + 13 > len(data):
        return None
    frame, mtype, player, kinds = struct.unpack_from('<IiiB', data, off)
    if not (1000 <= mtype < 2000) or not (0 <= player < 32) or kinds > 16:
        return None
    p = off + 13
    layout = []
    for _ in range(kinds):
        if p + 2 > len(data):
            return None
        t, n = struct.unpack_from('<BB', data, p)
        if t not in SIZES:
            return None
        layout.append((t, n))
        p += 2
    args = []
    for t, n in layout:
        for _ in range(n):
            if p + SIZES[t] > len(data):
                return None
            v = struct.unpack_from(FORMATS[t], data, p)
            args.append(v[0] if len(v) == 1 else v)
            p += SIZES[t]
    return frame, mtype, player, args, p


def messages(data):
    """the messages: from the first offset whose chain of messages ends exactly at the end of the file"""
    for start in range(0, min(len(data), 1 << 20)):
        out = []
        off = start
        last = -1
        while off < len(data):
            m = parse(data, off)
            if not m or m[0] < last:
                break
            out.append(m)
            last = m[0]
            off = m[4]
        if off == len(data) and len(out) > 1:
            return out
    return []


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    data = open(argv[1], 'rb').read()
    names = message_names()
    msgs = messages(data)
    if not msgs:
        print('no messages found')
        return 1
    counts = {}
    for frame, mtype, player, args, _ in msgs:
        key = (names.get(mtype, str(mtype)), player)
        counts[key] = counts.get(key, 0) + 1
    print('%d messages, frames %d..%d' % (len(msgs), msgs[0][0], msgs[-1][0]))
    for (name, player), n in sorted(counts.items()):
        print('  %-36s player %d: %d' % (name, player, n))
    if len(argv) >= 3:
        for frame, mtype, player, args, _ in msgs:
            name = names.get(mtype, str(mtype))
            if name.startswith(argv[2]):
                print('frame %d %s player %d %s' % (frame, name, player, args))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
