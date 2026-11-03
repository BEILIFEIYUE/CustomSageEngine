#!/usr/bin/env python3
"""Reads Red Alert 3's own replays (.RA3Replay, version 1.12): the header, the commands, the camera.

(Comparing with the original, V0 of claude/红警3原版对照方案.md.) Only the format is read; nothing of EA's is copied.

  python ra3replay.py summary  <file.RA3Replay> [--names <names.txt>]
  python ra3replay.py commands <file.RA3Replay> [--names <names.txt>] [--camera]
  python ra3replay.py json     <file.RA3Replay> [--names <names.txt>]

--names: a file of SAGE asset names (one per line, e.g. the GameObject ids from MODSDK's SageXml or our engine's
RA3_UNIT_REPORT): the hashes in the commands (instance ids: SuperFastHash of the lower-cased name) are shown by name.
Without it the RA3 names of tools/sage/unitcheck-style lists next to this file (ra3names.txt) are tried.

Format (found from the user's replays, 2026-10-27):
- header: "RA3 REPLAY HEADER", version numbers, title / description / map name / map id (UTF-16, 0-terminated), the
  players (uint32 id, UTF-16 name), "CNC3RPL", the mod ("RA3"), a time stamp, the game's settings string (the same
  "M=...;MC=...;SD=...;S=..." string as our LAN games), the saver, the file name, the date, "1.12.3444.25830".
- then chunks: uint32 time code (the original's logic frame: 15 a second), uint8 type, uint32 size, data, uint32 0;
  ended by time code 0x7FFFFFFF and "RA3 REPLAY FOOTER". Type 1: commands, type 2: the player's camera.
- a commands chunk: 0x01, uint32 count, then each command: command byte, player byte (player = byte / 8 - 2; the low 3
  bits go with the command: 2 for the orders 00..48, 1 for F5..FF, 0 for the end-of-game 01, so '01 12' and '01 10'
  are different commands: COMMANDS is looked up by (command, low bits) first), arguments, 0xFF. Each argument group
  starts with a byte: high nibble = count - 1, low nibble = type (0 int, 1 real, 2 bool (1 byte), 4 object id, 5 int
  (seen as the target of 10 'enter' given on the minimap: map objects 68, 75, the 75 sent as type 4 in test1; an
  object id of another kind, e.g. of an object under the fog?),
  7 location (3 reals), 8 int; the rest are not seen yet and stop the decoding).
- object ids are numbered in creation order for everything (both players' units and buildings, the free Prospector
  of a refinery, survivors of sold buildings, ...): a produced unit takes its id when it comes out, not when queued.
- hashes in the arguments are SAGE instance ids (units, buildings, upgrades, special powers): see ra3names.txt.
"""
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'sage'))
try:
    from sagehash import instance_hash
except ImportError:          # (stand-alone)
    instance_hash = None

FPS = 15                     # the original's logic frames a second

# argument types: (size in bytes, name)
ARG_TYPES = {0: (4, 'int'), 1: (4, 'real'), 2: (1, 'bool'), 4: (4, 'obj'), 5: (4, 'int5'), 7: (12, 'pos'), 8: (4, 'int8')}

# what the commands are, as far as known (checked against the user's videos of test1 and test2, 2026-10-27; '?' = a
# guess; see build/ra3ref/test2/timeline.md for the evidence). "power" = a SpecialPowerTemplate (an ability).
COMMANDS = {
    (0x01, 0): 'end of game',       # no arguments, low bits 0: the last command of test1 and test2
    0x00: 'power pos+angle',        # power, position, angle, target 0, (0, 1), unit: Prospector unpack
    0x01: 'power on object',        # power, target, (0, 1), unit, target's position: shrink ray, EMP missile
    0x02: 'rally point',            # (building, 0) position, false, 0: test1 (barracks)
    0x03: 'start upgrade',          # (upgrade, 1), building: Upgrade_AlliedTech2/3 at the construction yard
    0x04: 'cancel upgrade',         # (upgrade, 1), building: sent twice (hold, then cancel?)
    0x05: 'produce',                # building, unit, false, queue (2 infantry, 3 vehicles, 4 aircraft, 6 navy)
    0x07: 'construct',              # construction yard, (building, queue: 0 buildings, 1 superweapons/defenses): test1
    0x08: 'cancel construct',       # construction yard, (0, building): sent twice (hold, then cancel?)
    0x09: 'place building',         # construction yard, (building, 1), position, angle: test1
    0x0A: 'sell',                   # building (survivor infantry come out)
    0x0C: 'evacuate',               # 1, transport: IFV
    0x0D: 'attack',                 # target: enemy units; an IFV with an engineer inside on a damaged own unit = repair
    0x0E: 'force attack',           # target (ctrl): own units
    0x0F: 'force fire pos',         # position (ctrl on the ground): Vindicator bombs, Athena beam, ...
    0x10: 'enter',                  # (0, target): garrison, IFV, bomber; (0, int5 id): target clicked on the minimap
    0x14: 'move',                   # position
    0x15: 'attack move',            # position (test10: A, then the ground; the attack move button lit)
    0x16: 'force move?',            # (not seen: after 0x15 in Generals' order of the messages)
    0x1A: 'stop?',                  # no arguments
    0x21: 'crc',                    # crc, (0, frame), (false, false): every 45 frames
    0x2C: 'move facing',            # position, angle, int (2..4, ?), (false, false): right-drag with the facing preview
    0x47: '?47',                    # 0: frame 1 of every replay
    0x48: 'harvest?',               # object: a Prospector sent to the ore mine 973 (an object of the map)
    0xF5: 'select',                 # (true, false), objects (none: clicked on nothing)
    0xF8: 'deselect all',           # true
    0xF9: 'unselect object',        # object: a selected unit went into a building or transport
    0xFE: 'power',                  # (power, 0, 1), (unit, 0): toggles and powers without a target
    0xFF: 'power at pos',           # power, position, target 0, (0, 1), unit or building: Dolphin jump, superweapons
}


def command_name(cmd, pbyte):
    """by (command, low bits of the player byte) first, then by command"""
    return COMMANDS.get((cmd, pbyte & 7), COMMANDS.get(cmd, '?'))


class Reader:
    def __init__(self, data, pos=0):
        self.d = data
        self.p = pos

    def u8(self):
        v = self.d[self.p]
        self.p += 1
        return v

    def u32(self):
        v = struct.unpack_from('<I', self.d, self.p)[0]
        self.p += 4
        return v

    def raw(self, n):
        v = self.d[self.p:self.p + n]
        self.p += n
        return v

    def wstr(self):
        """UTF-16 string ended by a 0 character"""
        start = self.p
        while self.d[self.p:self.p + 2] != b'\0\0':
            self.p += 2
        s = self.d[start:self.p].decode('utf-16-le', 'replace')
        self.p += 2
        return s


def parse_settings(s):
    """the game's settings string: M=map;MC=..;MS=..;SD=seed;GSID=..;GT=..;PC=..;RU=rules;S=slots"""
    out = {}
    for part in s.split(';'):
        if '=' in part:
            k, v = part.split('=', 1)
            out[k] = v
    slots = []
    for i, slot in enumerate(out.get('S', '').split(':')):
        if not slot or slot == 'X':
            slots.append({'slot': i, 'kind': 'empty' if slot == 'X' else ''})
            continue
        f = slot.split(',')
        kind = f[0][0]
        e = {'slot': i, 'kind': {'H': 'human', 'C': 'computer', 'O': 'open'}.get(kind, kind)}
        if kind == 'H':
            # H<name>,<ip>,<port>,<accepted>,<color>,<faction>,<start>,<team>,...
            e.update(name=f[0][1:], fields=f[1:])
        elif kind == 'C':
            # C<difficulty letter>,<color>,<faction>,<start>,<team>,...
            e.update(difficulty=f[0][1:], fields=f[1:])
        else:
            e.update(fields=f)
        slots.append(e)
    out['slots'] = slots
    if 'M' in out:
        m = out['M']
        out['map'] = m[3:] if len(m) > 3 and m[:3].isdigit() else m
    return out


def parse_header(d):
    r = Reader(d)
    magic = r.raw(17)
    if magic != b'RA3 REPLAY HEADER':
        raise ValueError('not a Red Alert 3 replay')
    h = {}
    h['hnumber1'] = r.u8()
    h['version'] = [r.u32() for _ in range(4)]      # 1, 12, build 3444, 25830
    h['hnumber2'] = r.u8()
    r.u8()
    h['title'] = r.wstr()
    h['description'] = r.wstr()
    h['map_name'] = r.wstr()
    h['map_id'] = r.wstr()
    n = r.u8()
    players = []
    for _ in range(n):
        pid = r.u32()
        players.append({'id': pid, 'name': r.wstr()})
    h['players'] = players
    # the rest is found from "CNC3RPL": its length and the offset before it
    m = d.find(b'CNC3RPL\0', r.p)
    if m < 0:
        raise ValueError('no CNC3RPL')
    h['offset'] = struct.unpack_from('<I', d, m - 8)[0]
    r.p = m + 8
    h['mod'] = r.raw(22).split(b'\0')[0].decode('latin-1')
    h['timestamp'] = r.u32()
    r.raw(31)
    n = r.u32()
    settings = r.raw(n).decode('latin-1')
    h['settings_string'] = settings
    h['settings'] = parse_settings(settings)
    h['saver'] = r.u8()
    r.u32()
    r.u32()
    n = r.u32()
    h['file_name'] = r.raw(2 * n).decode('utf-16-le', 'replace')
    st = struct.unpack_from('<8H', d, r.p)
    r.p += 16
    h['date'] = '%04d-%02d-%02d %02d:%02d:%02d' % (st[0], st[1], st[3], st[4], st[5], st[6])
    n = r.u32()
    h['exe_version'] = r.raw(n).decode('latin-1')
    h['exe_hash'] = r.u32()
    h['header_end'] = r.p
    return h


def find_chunks(d, start):
    """the first offset after the header from which the chunks run through to the footer"""
    footer = d.rfind(b'RA3 REPLAY FOOTER')

    def walk(p):
        out = []
        while p + 9 <= len(d):
            t, ty, size = struct.unpack_from('<IBI', d, p)
            if t == 0x7FFFFFFF:
                return out, p
            if ty not in (1, 2, 3, 4) or p + 9 + size + 4 > len(d):
                return None, p
            if struct.unpack_from('<I', d, p + 9 + size)[0] != 0:
                return None, p
            out.append((t, ty, d[p + 9:p + 9 + size]))
            p += 9 + size + 4
        return None, p

    for s in range(start, min(start + 4096, len(d))):
        chunks, end = walk(s)
        if chunks and (footer < 0 or end + 4 == footer or end == footer - 4 or end <= footer):
            if d[end:end + 4] == b'\xff\xff\xff\x7f':
                return s, chunks, footer
    raise ValueError('no chunks found')


def parse_args(data, p):
    """the arguments of a command from p up to its 0xFF: [(type name, [values])], new p, ok"""
    args = []
    while p < len(data):
        b = data[p]
        if b == 0xFF:
            return args, p + 1, True
        count, ty = (b >> 4) + 1, b & 0x0F
        if ty not in ARG_TYPES:
            return args, p, False
        size, name = ARG_TYPES[ty]
        p += 1
        vals = []
        for _ in range(count):
            if p + size > len(data):
                return args, p, False
            if ty == 1:
                vals.append(round(struct.unpack_from('<f', data, p)[0], 4))
            elif ty == 2:
                vals.append(bool(data[p]))
            elif ty == 7:
                vals.append(tuple(round(x, 2) for x in struct.unpack_from('<3f', data, p)))
            else:
                vals.append(struct.unpack_from('<I', data, p)[0])
            p += size
        args.append((name, vals))
    return args, p, False


def parse_commands(data):
    """a commands chunk: [{cmd, player, pbyte, args, ok}]"""
    out = []
    if not data or data[0] != 1:
        return out
    n = struct.unpack_from('<I', data, 1)[0]
    p = 5
    for _ in range(n):
        if p + 2 > len(data):
            break
        cmd, pb = data[p], data[p + 1]
        args, p2, ok = parse_args(data, p + 2)
        out.append({'cmd': cmd, 'player': (pb >> 3) - 2, 'pbyte': pb, 'args': args, 'ok': ok,
                    'raw': data[p:p2].hex(' ') if not ok else None})
        if not ok:
            break
        p = p2
    return out


def parse_camera(data):
    """a camera chunk: 01, uint32 0, 00, 0F, uint32 frame, flags; with flag 1 the position (3 reals); with flag 2 four
    more reals (the view: pitch?, 0, 0, zoom?)"""
    r = Reader(data)
    try:
        r.u8()
        r.u32()
        r.u8()
        r.u8()
        frame = r.u32()
        flags = r.u8()
        # (test9) byte 2 is the player's slot: a LAN replay has every human's camera
        cam = {'frame': frame, 'flags': flags, 'player': data[2]}
        if flags & 1:
            cam['pos'] = tuple(round(x, 2) for x in struct.unpack_from('<3f', data, r.p))
            r.p += 12
        if flags & 2:
            cam['view'] = tuple(round(x, 4) for x in struct.unpack_from('<4f', data, r.p))
            r.p += 16
        if r.p < len(data):
            cam['rest'] = data[r.p:].hex(' ')
        return cam
    except (IndexError, struct.error):
        return {'raw': data.hex(' ')}


def load_names(path=None):
    names = {}
    paths = [path] if path else [os.path.join(HERE, 'ra3names.txt')]
    for p in paths:
        if p and os.path.exists(p) and instance_hash:
            for line in open(p, encoding='utf-8', errors='replace'):
                n = line.strip().split()[0] if line.strip() else ''
                if n:
                    names[instance_hash(n)] = n
    return names


def read(path, names=None):
    d = open(path, 'rb').read()
    h = parse_header(d)
    start, chunks, footer = find_chunks(d, h['header_end'])
    h['chunks_start'] = start
    tail = d[footer + 17:] if footer >= 0 else b''
    h['last_frame'] = struct.unpack_from('<I', tail, 0)[0] if len(tail) >= 4 else None
    cmds, cams, other = [], [], []
    for t, ty, data in chunks:
        if ty == 1:
            for c in parse_commands(data):
                c['frame'] = t
                cmds.append(c)
        elif ty == 2:
            c = parse_camera(data)
            c['time'] = t
            cams.append(c)
        else:
            other.append({'time': t, 'type': ty, 'raw': data.hex(' ')})
    return h, cmds, cams, other


def fmt_arg(name, vals, names):
    def one(v):
        if name in ('int', 'int5', 'int8') and isinstance(v, int) and v in names:
            return names[v]
        if name in ('int', 'int5', 'int8') and isinstance(v, int) and v > 0xFFFF:
            return '0x%08x' % v
        return str(v)
    s = ','.join(one(v) for v in vals)
    return '%s:%s' % (name, s) if len(vals) == 1 else '%s:[%s]' % (name, s)


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(1)
    mode, path = sys.argv[1], sys.argv[2]
    names = load_names(sys.argv[sys.argv.index('--names') + 1] if '--names' in sys.argv else None)
    h, cmds, cams, other = read(path, names)
    if mode == 'json':
        json.dump({'header': h, 'commands': cmds, 'camera': cams, 'other': other}, sys.stdout, indent=1,
                  default=str, ensure_ascii=False)
        return
    st = h['settings']
    print('replay   %s  (%s, saved %s)' % (os.path.basename(path), h['exe_version'], h['date']))
    print('map      %s  (%s)' % (h['map_name'], st.get('map')))
    print('seed     %s   rules %s' % (st.get('SD'), st.get('RU')))
    for p in h['players']:
        print('player   %s (id %d)' % (p['name'], p['id']))
    for s in st['slots']:
        if s.get('kind') not in ('empty', ''):
            print('slot %d   %s %s %s' % (s['slot'], s['kind'], s.get('name', s.get('difficulty', '')),
                                         ','.join(s.get('fields', []))))
    last = h['last_frame']
    print('frames   %s (%.1f s at %d a second); %d commands, %d camera chunks, %d other chunks' %
          (last, (last or 0) / FPS, FPS, len(cmds), len(cams), len(other)))
    if mode == 'summary':
        from collections import Counter
        c = Counter((x['cmd'], x['pbyte'] & 7, x['player']) for x in cmds if x['cmd'] != 0x21)
        for (cmd, low, pl), n in sorted(c.items()):
            print('  %02X %-16s player %d: %d' % (cmd, command_name(cmd, low), pl, n))
        bad = [x for x in cmds if not x['ok']]
        if bad:
            print('  not decoded: %d (first: frame %d %s)' % (len(bad), bad[0]['frame'], bad[0]['raw']))
        return
    events = [(x['frame'], 0, x) for x in cmds] + ([(c.get('frame', c['time']), 1, c) for c in cams]
                                                    if '--camera' in sys.argv else [])
    for f, kind, x in sorted(events, key=lambda e: (e[0], e[1])):
        if kind == 1:
            print('%5d %6.2fs  camera %s %s' % (f, f / FPS, x.get('pos', ''), x.get('view', '')))
            continue
        if x['cmd'] == 0x21 and '--crc' not in sys.argv:
            continue
        a = ' '.join(fmt_arg(n, v, names) for n, v in x['args'])
        print('%5d %6.2fs  p%d %02X %-16s %s%s' % (f, f / FPS, x['player'], x['cmd'],
                                                   command_name(x['cmd'], x['pbyte']), a,
                                                   '' if x['ok'] else '  !! ' + (x['raw'] or '')))


if __name__ == '__main__':
    main()
