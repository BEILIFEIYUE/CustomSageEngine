#!/usr/bin/env python3
"""apt.py -- CustomSageEngine (R7.2): Red Alert 3's user interface movies (APT): .apt, .const, .dat, .ru.

    python apt.py dump <screen.apt> <screen.const>            the structure, one line per record (see dump())
    python apt.py compare <screen.apt> <screen.const> <x.xml>  against an apt2xml / AptEditor XML of the same file
    python apt.py stream <data/aptui/screen.manifest>          dump, from the screen's stream (an extracted Apt.big)
    python apt.py survey <folder> [<screens pack>]             every screen of an extracted Apt.big: read, counted;
                                                               with the SDK's screens pack, checked against its .tac
    python apt.py layout <folder> <screen>[@where][,...] <frames> <width> <height> [<engine stderr>]   (RA3_APT_HIDE)
                                                               what the engine draws after playing the screens
                                                               (aptplay.py), or the differences from its
                                                               RA3_APT_DUMP (with RA3_APT_STEP)
    python apt.py loose <folder>                               every screen under a folder of loose files (EA's build
                                                               output, as Command & Conquer 3's screens come): read,
                                                               and checked against the .tac beside it
    python apt.py check <folder> [<screens pack>]              the screens the engine wrote (stream_test APT=all
                                                               APTOUT=<folder>): read again here and compared, and
                                                               checked against the .tac

The game's Apt.big has a stream per screen (data\\aptui\\<screen>.manifest) whose AptAptData, AptConstData and AptDatData
assets hold the .apt, .const and .dat files as they were (after a 12-byte header: 0, a pointer to the bytes, their
size), and an AptGeometryData asset per shape (.ru text). Written from the files themselves (and SWF's semantics); see
the format notes in tools/sage/README.md.
"""
import struct
import sys

SIGNATURE = 0x09876543
CHARACTER_TYPES = {1: 'shape', 2: 'edittext', 3: 'font', 4: 'button', 5: 'sprite', 6: 'sound', 7: 'image',
                   8: 'morph', 9: 'movie', 10: 'statictext', 11: 'none', 12: 'video'}
ITEM_TYPES = {1: 'action', 2: 'label', 3: 'place', 4: 'remove', 5: 'background', 6: 'sound', 7: 'stopsound',
              8: 'initaction'}


def fmt(x):
    """a float as the dumps write it (also the engine's dump: %g)"""
    s = '%g' % x
    return '0' if s == '-0' else s


# --- action code (EA's form of ActionScript bytecode) -------------------------------------------------------
# the instructions' names and arguments: 'a' aligns to 4 bytes, 'b' a byte, 'h' 2 bytes, 'i' 4 bytes; checked against
# EA's listings (.tac): check_tac
OPS = {
    0x00: ('end', ''), 0x04: ('nextFrame', ''), 0x05: ('prevFrame', ''), 0x06: ('play', ''), 0x07: ('stop', ''),
    0x08: ('toggleQuality', ''), 0x09: ('stopSounds', ''), 0x0A: ('add', ''), 0x0B: ('subtract', ''),
    0x0C: ('multiply', ''), 0x0D: ('divide', ''), 0x0E: ('equals', ''), 0x0F: ('lessThan', ''), 0x10: ('and', ''),
    0x11: ('or', ''), 0x12: ('not', ''), 0x13: ('stringEq', ''), 0x14: ('stringLength', ''), 0x15: ('substring', ''),
    0x17: ('pop', ''), 0x18: ('int', ''), 0x1C: ('getVariable', ''), 0x1D: ('setVariable', ''),
    0x20: ('setTarget2', ''), 0x21: ('concat', ''), 0x22: ('getProperty', ''), 0x23: ('setProperty', ''),
    0x24: ('duplicateClip', ''), 0x25: ('removeClip', ''), 0x26: ('trace', ''), 0x27: ('startDrag', ''),
    0x28: ('stopDrag', ''), 0x29: ('stringLess', ''), 0x2A: ('throw', ''), 0x2B: ('cast', ''),
    0x2C: ('implements', ''), 0x30: ('random', ''), 0x31: ('mbLength', ''), 0x32: ('ord', ''), 0x33: ('chr', ''),
    0x34: ('getTimer', ''), 0x35: ('mbSubstring', ''), 0x36: ('mbOrd', ''), 0x37: ('mbChr', ''), 0x3A: ('delete', ''),
    0x3B: ('delete2', ''), 0x3C: ('varEquals', ''), 0x3D: ('callFunction', ''), 0x3E: ('return', ''),
    0x3F: ('modulo', ''), 0x40: ('new', ''), 0x41: ('var', ''), 0x42: ('initArray', ''), 0x43: ('initObject', ''),
    0x44: ('typeof', ''), 0x45: ('targetPath', ''), 0x46: ('enumerate', ''), 0x47: ('add', ''), 0x48: ('lessThan', ''),
    0x49: ('equals', ''), 0x4A: ('toNumber', ''), 0x4B: ('toString', ''), 0x4C: ('dup', ''), 0x4D: ('swap', ''),
    0x4E: ('getMember', ''), 0x4F: ('setMember', ''), 0x50: ('increment', ''), 0x51: ('decrement', ''),
    0x52: ('callMethod', ''), 0x53: ('newMethod', ''), 0x54: ('instanceOf', ''), 0x55: ('enumerateValue', ''),
    0x58: ('op58', ''), 0x59: ('pushzero', ''), 0x5A: ('pushone', ''), 0x5B: ('callfp', ''), 0x5D: ('callmp', ''), 0x5E: ('callmsv', ''),
    0x60: ('bitwiseAnd', ''), 0x61: ('bitwiseOr', ''), 0x62: ('bitwiseXor', ''), 0x63: ('shiftLeft', ''),
    0x64: ('shiftRight', ''), 0x65: ('shiftRight2', ''), 0x66: ('strictEquals', ''), 0x67: ('greaterThan', ''),
    0x68: ('stringGreater', ''), 0x69: ('extends', ''),
    0x70: ('pushthisgv', ''), 0x71: ('pushglobalgv', ''), 0x72: ('pushzerosv', ''), 0x73: ('pushtrue', ''),
    0x74: ('pushfalse', ''), 0x75: ('pushnull', ''), 0x76: ('pushundef', ''),
    0x81: ('gotoFrame', 'ai'), 0x83: ('getURL', 'aii'), 0x87: ('setRegister', 'ai'), 0x88: ('constants', 'aii'),
    0x8B: ('setTarget', 'ai'), 0x8C: ('gotoLabel', 'ai'), 0x96: ('push', 'aii'),
    0x99: ('jmp', 'ai'), 0x9A: ('getURL2', ''),
    0x9D: ('jnz', 'ai'), 0x9F: ('gotoFrame2', 'ai'),
    0xA1: ('pushs', 'ai'), 0xA2: ('pushsdb', 'b'), 0xA3: ('pushsdw', 'h'), 0xA4: ('pushsgv', 'ai'),
    0xA5: ('pushsgm', 'ai'), 0xA6: ('pushssv', 'ai'), 0xA7: ('pushssm', 'ai'),
    0xAE: ('pushsdbgv', 'b'), 0xAF: ('pushsdbgm', 'b'),
    0xB0: ('dcallfp', 'b'), 0xB1: ('dcallfsv', 'b'), 0xB2: ('dcallmp', 'b'), 0xB3: ('dcallmsv', 'b'),
    0xB4: ('pushfloat', 'i'), 0xB5: ('pushbyte', 'b'), 0xB6: ('pushshort', 'h'), 0xB7: ('pushlong', 'i'),
    0xB9: ('pushregister', 'b'),
}
FUNCTION2 = 0x8E      # name, parameters, registers and flags, their table, the body's size, 8 bytes; the body follows
FUNCTION = 0x9B       # name, parameters, their table, the body's size, 8 bytes; the body follows


def walk_code(d, off, functions=True):
    """the instructions at an offset of an .apt, in order: (offset, opcode, name, args); with functions their records
    ('function2' / 'function') and bodies and an 'endfunction' after each, else only the code outside them. Ends at the
    code's end (0), an unknown instruction ('UNKNOWN') or the file's end."""
    out = []
    ends = []
    o = off
    while len(out) < 100000:
        while ends and o >= ends[-1]:
            ends.pop()
            if functions:
                out.append((o, None, 'endfunction', None))
        if o >= len(d):
            break
        op = d[o]
        if op in (FUNCTION2, FUNCTION):
            p = (o + 1 + 3) & ~3
            size = struct.unpack_from('<I', d, p + (16 if op == FUNCTION2 else 12))[0]
            body = p + (28 if op == FUNCTION2 else 24)
            if functions:
                out.append((o, op, 'function2' if op == FUNCTION2 else 'function', [size]))
                ends.append(body + size)
                o = body
            else:
                o = body + size
            continue
        if op not in OPS:
            out.append((o, op, 'UNKNOWN', None))
            break
        name, spec = OPS[op]
        a = o + 1
        args = []
        for f in spec:
            if f == 'a':
                a = (a + 3) & ~3
            elif f == 'b':
                args.append(d[a]); a += 1
            elif f == 'h':
                args.append(struct.unpack_from('<H', d, a)[0]); a += 2
            else:
                args.append(struct.unpack_from('<I', d, a)[0]); a += 4
        out.append((o, op, name, args))
        if op == 0 and not ends:
            break
        o = a
    return out


class AptFile:
    def __init__(self, apt, const):
        self.d = apt
        self.c = const
        if not apt.startswith(b'Apt Data:'):
            raise ValueError('not an .apt file')
        if not const.startswith(b'Apt constant file\x1a'):
            raise ValueError('not an .apt .const file')
        self.movie_offset = self.cu32(0x14)
        self.constants = self.read_constants()
        self.chars = {}
        m = self.movie_offset
        if self.u32(m) != 9 or self.u32(m + 4) != SIGNATURE:
            raise ValueError('no movie record at 0x%x' % m)
        self.movie = self.read_character(m)

    # --- raw access
    def u32(self, o):
        return struct.unpack_from('<I', self.d, o)[0]

    def i32(self, o):
        return struct.unpack_from('<i', self.d, o)[0]

    def f32(self, o):
        return struct.unpack_from('<f', self.d, o)[0]

    def cu32(self, o):
        return struct.unpack_from('<I', self.c, o)[0]

    def string(self, o):
        if o == 0:
            return None
        e = self.d.index(b'\0', o)
        return self.d[o:e].decode('latin-1')

    # --- .const: the constants the action bytecode pushes by index
    def read_constants(self):
        n = self.cu32(0x18)
        table = self.cu32(0x1c)
        out = []
        for i in range(n):
            kind, value = struct.unpack_from('<II', self.c, table + 8 * i)
            if kind == 1:
                e = self.c.index(b'\0', value)
                out.append(('string', self.c[value:e].decode('latin-1')))
            else:
                out.append((kind, value))
        return out

    def controls(self, code):
        """what the code at an offset does to its timeline, unconditionally at its top level and with a constant frame
        or label: [('stop',), ('play',), ('goto', frame from 0), ('goto', 'label'), (R7.6) ('visible', child, bool)]
        (the engine's frameControls)"""
        top = [i for i in walk_code(self.d, code, functions=False) if i[2] != 'UNKNOWN']
        cond = set()
        for k, (o, op, name, args) in enumerate(top):
            if name in ('jmp', 'jnz'):
                rel = args[0] - (1 << 32) if args[0] & 0x80000000 else args[0]
                target = ((o + 1 + 3) & ~3) + 4 + rel
                for q in range(k + 1, len(top)):
                    if top[q][0] < target:
                        cond.add(q)
        pool = []
        out = []
        for k, (o, op, name, args) in enumerate(top):
            if name == 'constants':
                pool = [self.u32(args[1] + 4 * q) for q in range(args[0])]
                continue
            if k in cond:
                continue
            if name in ('setMember', 'setProperty') and k >= 3:
                # (R7.6) child._visible = true / false; setProperty('child', 7, true / false)
                t, p, v = top[k - 3], top[k - 2], top[k - 1]

                def pushed(i):
                    if i[2] in ('pushs', 'pushsgv'):
                        return self.string(i[3][0]) or ''
                    if i[2] in ('pushsdb', 'pushsdw', 'pushsdbgv'):
                        j = i[3][0]
                        if j < len(pool) and pool[j] < len(self.constants) and self.constants[pool[j]][0] == 'string':
                            return self.constants[pool[j]][1]
                    return None
                if v[2] not in ('pushtrue', 'pushfalse'):
                    continue
                if name == 'setMember':
                    if t[2] not in ('pushsgv', 'pushsdbgv') or pushed(p) != '_visible':
                        continue
                elif t[2] in ('pushsgv', 'pushsdbgv') or p[2] != 'pushbyte' or p[3][0] != 7:
                    continue
                target = pushed(t)
                if not target or any(ch in target for ch in './:'):
                    continue
                out.append(('visible', target, v[2] == 'pushtrue'))
                continue
            if name == 'stop':
                out.append(('stop',))
            elif name == 'play':
                out.append(('play',))
            elif name == 'gotoFrame':
                out.append(('goto', args[0]))
            elif name == 'gotoLabel':
                out.append(('goto', self.string(args[0]) or ''))
            elif name == 'gotoFrame2' and k > 0:
                p = top[k - 1]
                target = None
                if p[2] == 'pushs':
                    target = self.string(p[3][0]) or ''
                elif p[2] in ('pushsdb', 'pushsdw'):
                    i = p[3][0]
                    if i < len(pool) and pool[i] < len(self.constants) and self.constants[pool[i]][0] == 'string':
                        target = self.constants[pool[i]][1]
                elif p[2] in ('pushbyte', 'pushshort', 'pushlong'):
                    bits = {'pushbyte': 8, 'pushshort': 16, 'pushlong': 32}[p[2]]
                    v = p[3][0]
                    if v & (1 << (bits - 1)):
                        v -= 1 << bits
                    if v < 1:
                        continue
                    target = v - 1      # (frame numbers count from 1)
                if target is None:
                    continue
                if isinstance(target, str) and target and target.isdigit():
                    target = int(target) - 1
                out.append(('goto', target))
                out.append(('play',) if args[0] & 1 else ('stop',))
        return out

    def hides_itself(self, code):
        """whether the code (a placement's load event) hides what it is on: this._visible = false at its top level,
        unconditionally (setProperty('', 7, false)), as most of the HUD's stages do (the engine's hidesItself)"""
        top = [i for i in walk_code(self.d, code, functions=False) if i[2] != 'UNKNOWN']
        cond = set()
        for k, (o, op, name, args) in enumerate(top):
            if name in ('jmp', 'jnz'):
                rel = args[0] - (1 << 32) if args[0] & 0x80000000 else args[0]
                target = ((o + 1 + 3) & ~3) + 4 + rel
                for q in range(k + 1, len(top)):
                    if top[q][0] < target:
                        cond.add(q)
        pool = []
        for k, (o, op, name, args) in enumerate(top):
            if name == 'constants':
                pool = [self.u32(args[1] + 4 * q) for q in range(args[0])]
                continue
            if name != 'setProperty' or k < 3 or k in cond:
                continue
            t, p, v = top[k - 3], top[k - 2], top[k - 1]
            target = None
            if t[2] == 'pushs':
                target = self.string(t[3][0]) or ''
            elif t[2] in ('pushsdb', 'pushsdw'):
                i = t[3][0]
                if i < len(pool) and pool[i] < len(self.constants) and self.constants[pool[i]][0] == 'string':
                    target = self.constants[pool[i]][1]
            if target == '' and p[2] == 'pushbyte' and p[3][0] == 7 and v[2] == 'pushfalse':
                return True
        return False

    # --- characters
    def bounds(self, o):
        return [self.f32(o + 4 * k) for k in range(4)]   # x0, y0, x1, y1

    def matrix(self, o):
        return [self.f32(o + 4 * k) for k in range(6)]   # m00 m01 m10 m11 tx ty: x' = m00 x + m10 y + tx

    def read_frames(self, count, offset):
        frames = []
        for f in range(count):
            n, items = self.u32(offset + 8 * f), self.u32(offset + 8 * f + 4)
            frames.append([self.read_item(self.u32(items + 4 * k)) for k in range(n)])
        return frames

    def read_item(self, o):
        t = self.u32(o)
        kind = ITEM_TYPES.get(t, 'item%d' % t)
        it = {'kind': kind}
        if t == 1:
            it['code'] = self.u32(o + 4)
            it['controls'] = self.controls(it['code'])
        elif t == 2:
            it['label'] = self.string(self.u32(o + 4))
            it['flags'] = self.u32(o + 8)
            it['frame'] = self.u32(o + 12)
        elif t == 3:
            it['flags'] = self.u32(o + 4)
            it['depth'] = self.i32(o + 8)
            it['character'] = self.i32(o + 12)
            it['matrix'] = self.matrix(o + 16)
            it['color'] = self.u32(o + 40)          # ARGB
            it['unknown'] = self.u32(o + 44)
            it['ratio'] = self.f32(o + 48)
            it['name'] = self.string(self.u32(o + 52))
            it['clipdepth'] = self.i32(o + 56)
            events = []
            ca = self.u32(o + 60)
            if ca:
                n, arr = self.u32(ca), self.u32(ca + 4)
                for e in range(n):
                    events.append({'flags': self.u32(arr + 12 * e), 'key': self.u32(arr + 12 * e + 4),
                                   'code': self.u32(arr + 12 * e + 8)})
            it['clipactions'] = events
            # (R7.6) a load event that hides it
            it['hidden'] = any(e['flags'] & 1 and self.hides_itself(e['code']) for e in events)
        elif t == 4:
            it['depth'] = self.i32(o + 4)
        elif t == 5:
            it['color'] = self.u32(o + 4)
        elif t == 8:
            it['sprite'] = self.u32(o + 4)
            it['code'] = self.u32(o + 8)
        else:
            it['words'] = [self.u32(o + 4 * k) for k in range(1, 4)]
        return it

    def read_character(self, o):
        t = self.u32(o)
        if self.u32(o + 4) != SIGNATURE:
            raise ValueError('bad character signature at 0x%x' % o)
        kind = CHARACTER_TYPES.get(t, 'type%d' % t)
        ch = {'kind': kind}
        if t == 9:
            ch['frames'] = self.read_frames(self.u32(o + 8), self.u32(o + 12))
            n, arr = self.u32(o + 20), self.u32(o + 24)
            ch['width'], ch['height'] = self.u32(o + 28), self.u32(o + 32)
            ch['ms'] = self.u32(o + 36)
            ni, ip, ne, ep = self.u32(o + 40), self.u32(o + 44), self.u32(o + 48), self.u32(o + 52)
            ch['imports'] = [{'movie': self.string(self.u32(ip + 16 * k)), 'name': self.string(self.u32(ip + 16 * k + 4)),
                              'character': self.u32(ip + 16 * k + 8)} for k in range(ni)]
            ch['exports'] = [{'name': self.string(self.u32(ep + 8 * k)), 'character': self.u32(ep + 8 * k + 4)}
                             for k in range(ne)]
            ch['count'] = n
            for k in range(1, n):
                co = self.u32(arr + 4 * k)
                self.chars[k] = self.read_character(co) if co else {'kind': 'empty'}
        elif t == 5:
            ch['frames'] = self.read_frames(self.u32(o + 8), self.u32(o + 12))
        elif t == 1:
            ch['bounds'] = self.bounds(o + 8)
            ch['geometry'] = self.u32(o + 24)
        elif t == 7:
            ch['image'] = self.u32(o + 8)
        elif t == 2:
            ch['bounds'] = self.bounds(o + 8)
            ch['font'] = self.u32(o + 24)
            ch['align'] = self.u32(o + 28)
            ch['color'] = self.u32(o + 32)
            ch['height'] = self.f32(o + 36)
            ch['readonly'] = self.u32(o + 40)
            ch['multiline'] = self.u32(o + 44)
            ch['wordwrap'] = self.u32(o + 48)
            ch['text'] = self.string(self.u32(o + 52))
            ch['variable'] = self.string(self.u32(o + 56))
        elif t == 3:
            ch['name'] = self.string(self.u32(o + 8))
            n, arr = self.u32(o + 12), self.u32(o + 16)
            ch['glyphs'] = [self.u32(arr + 4 * k) for k in range(n)]
        elif t == 4:
            ch['menu'] = self.u32(o + 8)
            ch['bounds'] = self.bounds(o + 12)
            nt, nv, vp, tp = self.u32(o + 28), self.u32(o + 32), self.u32(o + 36), self.u32(o + 40)
            ch['vertices'] = [(self.f32(vp + 8 * k), self.f32(vp + 8 * k + 4)) for k in range(nv)]
            ch['triangles'] = [struct.unpack_from('<3H', self.d, tp + 6 * k) for k in range(nt)]
            nr, rp, na, ap = self.u32(o + 44), self.u32(o + 48), self.u32(o + 52), self.u32(o + 56)
            recs = []
            for k in range(nr):
                r = rp + 68 * k
                recs.append({'flags': self.u32(r), 'character': self.u32(r + 4), 'depth': self.i32(r + 8),
                             'matrix': self.matrix(r + 12), 'mul': [self.f32(r + 36 + 4 * q) for q in range(4)],
                             'add': [self.f32(r + 52 + 4 * q) for q in range(4)]})
            ch['records'] = recs
            ch['actions'] = [{'flags': self.u32(ap + 8 * k), 'code': self.u32(ap + 8 * k + 4)} for k in range(na)]
        elif t == 8:
            ch['start'] = self.u32(o + 8)
            ch['end'] = self.u32(o + 12)
        else:
            ch['words'] = [self.u32(o + 4 * k) for k in range(2, 6)]
        return ch


def dump_frames(out, frames):
    for f, items in enumerate(frames):
        out.append('  frame %d' % f)
        for it in items:
            k = it['kind']
            if k == 'action':
                s = '    action'
                for c in it['controls']:
                    if c[0] == 'visible':
                        s += ' %s "%s"' % ('show' if c[2] else 'hide', c[1])
                    elif c[0] != 'goto':
                        s += ' ' + c[0]
                    elif isinstance(c[1], str):
                        s += ' goto "%s"' % c[1]
                    else:
                        s += ' goto %d' % c[1]
                out.append(s)
            elif k == 'label':
                out.append('    label "%s" frame=%d flags=%x' % (it['label'] or '', it['frame'], it['flags']))
            elif k == 'place':
                s = '    place flags=%d depth=%d' % (it['flags'], it['depth'])
                if it['flags'] & 2:
                    s += ' character=%d' % it['character']
                if it['flags'] & 4:
                    s += ' matrix=%s' % ','.join(fmt(x) for x in it['matrix'])
                if it['flags'] & 8:
                    s += ' color=%08x' % it['color']
                if it['flags'] & 16:
                    s += ' ratio=%s' % fmt(it['ratio'])
                if it['flags'] & 32:
                    s += ' name="%s"' % (it['name'] or '')
                if it['flags'] & 64:
                    s += ' clipdepth=%d' % it['clipdepth']
                out.append(s)
                for e in it['clipactions']:
                    out.append('      clipaction flags=%x key=%d' % (e['flags'], e['key']))
            elif k == 'remove':
                out.append('    remove depth=%d' % it['depth'])
            elif k == 'background':
                out.append('    background %08x' % it['color'])
            elif k == 'initaction':
                out.append('    initaction sprite=%d' % it['sprite'])
            else:
                out.append('    %s %s' % (k, ' '.join('%x' % w for w in it.get('words', []))))


def dump(apt):
    """the structure as text, one line per record (the engine's stream_test APT= writes the same)"""
    m = apt.movie
    out = ['movie frames=%d size=%dx%d ms=%d characters=%d constants=%d' % (len(m['frames']), m['width'],
           m['height'], m['ms'], m['count'], len(apt.constants))]
    for i in m['imports']:
        out.append('import %d "%s" "%s"' % (i['character'], i['movie'] or '', i['name'] or ''))
    for e in m['exports']:
        out.append('export %d "%s"' % (e['character'], e['name'] or ''))
    out.append('character 0 movie')
    dump_frames(out, m['frames'])
    for cid in sorted(apt.chars):
        ch = apt.chars[cid]
        k = ch['kind']
        if k == 'sprite':
            out.append('character %d sprite frames=%d' % (cid, len(ch['frames'])))
            dump_frames(out, ch['frames'])
        elif k == 'shape':
            out.append('character %d shape bounds=%s geometry=%d' % (cid, ','.join(fmt(x) for x in ch['bounds']),
                                                                     ch['geometry']))
        elif k == 'image':
            out.append('character %d image %d' % (cid, ch['image']))
        elif k == 'edittext':
            out.append('character %d edittext bounds=%s font=%d align=%d color=%08x height=%s readonly=%d '
                       'multiline=%d wordwrap=%d text="%s" variable="%s"' % (
                           cid, ','.join(fmt(x) for x in ch['bounds']), ch['font'], ch['align'], ch['color'],
                           fmt(ch['height']), ch['readonly'], ch['multiline'], ch['wordwrap'], ch['text'] or '',
                           ch['variable'] or ''))
        elif k == 'font':
            out.append('character %d font "%s" glyphs=%d' % (cid, ch['name'] or '', len(ch['glyphs'])))
        elif k == 'button':
            out.append('character %d button bounds=%s vertices=%d triangles=%d records=%d actions=%d menu=%d' % (
                cid, ','.join(fmt(x) for x in ch['bounds']), len(ch['vertices']), len(ch['triangles']),
                len(ch['records']), len(ch['actions']), ch['menu']))
            for r in ch['records']:
                out.append('  record flags=%d character=%d depth=%d matrix=%s mul=%s add=%s' % (
                    r['flags'], r['character'], r['depth'], ','.join(fmt(x) for x in r['matrix']),
                    ','.join(fmt(x) for x in r['mul']), ','.join(fmt(x) for x in r['add'])))
            for a in ch['actions']:
                out.append('  action flags=%x' % a['flags'])
        elif k == 'morph':
            out.append('character %d morph %d %d' % (cid, ch['start'], ch['end']))
        elif k == 'empty':
            out.append('character %d empty' % cid)
        else:
            out.append('character %d %s %s' % (cid, k, ' '.join('%x' % w for w in ch.get('words', []))))
    return out


def f32(x):
    """x as a 32-bit float (the engine keeps them so)"""
    return struct.unpack('<f', struct.pack('<f', x))[0]


def ru_color(f, i):
    r, g, b, a = (int(x) & 255 for x in f[i:i + 4])
    return (a << 24) | (r << 16) | (g << 8) | b


def geometry_parts(text):
    """an .ru file: [(kind, colour, image, matrix, width, triangle points, line points, wrap)], the parts in order
    (wrap: a texture that repeats, "tw", Kane's Wrath; "tc" clamps)"""
    parts = []
    for line in text.replace('\r', '').split('\n'):
        line = line.strip(' \t\0')
        if not line or line == 'c':
            continue
        if line.startswith('s '):
            f = line[2:].split(':')
            if f[0] == 's':
                parts.append(['solid', ru_color(f, 1), 0, None, 0.0, [], [], False])
            elif f[0] in ('tc', 'tw'):
                parts.append(['texture', ru_color(f, 1), int(f[5]), [f32(float(x)) for x in f[6:12]], 0.0, [], [],
                              f[0] == 'tw'])
            elif f[0] == 'l':
                parts.append(['line', ru_color(f, 2), 0, None, f32(float(f[1])), [], [], False])
            else:
                raise ValueError('unknown style %r' % line)
            continue
        if line[:2] not in ('t ', 'l '):
            raise ValueError('unknown line %r' % line)
        f = [f32(float(x)) for x in line[2:].split(':')]
        if not parts:
            parts.append(['solid', 0xffffffff, 0, None, 0.0, [], [], False])
        n = 3 if line[0] == 't' else 2
        (parts[-1][5] if line[0] == 't' else parts[-1][6]).extend((f[2 * k], f[2 * k + 1]) for k in range(n))
    return parts


def geometry_dump(text):
    out = []
    for kind, color, image, matrix, width, tris, lines, wrap in geometry_parts(text):
        if kind == 'solid':
            s = '  solid color=%08x' % color
        elif kind == 'texture':
            s = '  texture color=%08x image=%d matrix=%s%s' % (color, image, ','.join(fmt(x) for x in matrix),
                                                           ' wrap' if wrap else '')
        else:
            s = '  line width=%s color=%08x' % (fmt(width), color)
        s += ' triangles=%d lines=%d' % (len(tris) // 3, len(lines) // 2)
        pts = tris or lines
        if pts:
            s += ' first=%s,%s last=%s,%s' % (fmt(pts[0][0]), fmt(pts[0][1]), fmt(pts[-1][0]), fmt(pts[-1][1]))
        out.append(s)
    return out


def screen_dump(apt, geometry, dat):
    """the dump of a screen: the movie's, then each geometry's ({AptID: .ru text}) and the .dat's images (the engine's
    stream_test APT= writes the same, and its atlases)"""
    import re
    out = dump(apt)
    for gid in sorted(geometry):
        parts = geometry_dump(geometry[gid])
        out.append('geometry %d parts=%d' % (gid, len(parts)))
        out.extend(parts)
    images = {}
    for line in dat.replace('\r', '').split('\n'):
        m = re.match(r'(\d+)->(\d+)', line)
        if m:
            images[int(m.group(1))] = 'atlas %d' % int(m.group(2))
        m = re.match(r'(\d+)=(\S+) (\S+) (\S+) (\S+)', line)
        if m:     # (an image with a texture of its own, apt_<screen>_<image>: the part it uses)
            images[int(m.group(1))] = 'own ' + ','.join(fmt(f32(float(x))) for x in m.groups()[1:])
    for i in sorted(images):
        out.append('image %d %s' % (i, images[i]))
    return out


def check(folder, sdk=None):
    """the files stream_test wrote (APT=all APTOUT=<folder>): this reading of each screen against the engine's
    (<screen>.dump.txt), and, with the SDK's screens pack, against its .tac"""
    import glob
    import os
    same = differ = 0
    tac_checked = tac_failed = 0
    code_same = code_differ = 0
    folders = {}
    if sdk:
        folders = {f.lower(): os.path.join(sdk, f) for f in os.listdir(sdk) if os.path.isdir(os.path.join(sdk, f))}
    for path in sorted(glob.glob(os.path.join(folder, '*.dump.txt'))):
        base = path[:-len('.dump.txt')]
        name = os.path.basename(base)
        apt = AptFile(open(base + '.apt', 'rb').read(), open(base + '.const', 'rb').read())
        geometry = {}
        current = None
        for line in open(base + '.ru', 'rb').read().decode('latin-1').split('\n'):
            if line.startswith('== '):
                current = int(line[3:])
                geometry[current] = ''
            elif current is not None:
                geometry[current] += line + '\n'
        mine = screen_dump(apt, geometry, open(base + '.dat', 'rb').read().decode('latin-1'))
        mine = '\n'.join(mine).split('\n')     # (a text with a line break in it is two lines in the engine's file)
        engine = [l for l in open(path, 'rb').read().decode('latin-1').split('\n')
                  if l and not l.startswith('atlas ') and not l.startswith('name ')]
        if mine == engine:
            same += 1
        else:
            differ += 1
            for k, (a, b) in enumerate(zip(mine, engine)):
                if a != b:
                    print('%s line %d: python %r, engine %r' % (name, k + 1, a, b))
                    break
            else:
                print('%s: %d lines here, %d from the engine' % (name, len(mine), len(engine)))
        f = folders.get(name)
        tacs = [t for t in os.listdir(f) if t.lower().endswith('.tac')] if f else []
        if tacs:
            tac_checked += 1
            stats = [0, 0, []]
            diffs = check_tac(apt, open(os.path.join(f, tacs[0]), 'rb').read().decode('latin-1'), stats)
            code_same += stats[0]
            code_differ += stats[1]
            if diffs:
                tac_failed += 1
                print('tac %s: %s' % (name, '; '.join(diffs[:3])))
            for e in stats[2][:2]:
                print('tac code %s: %s' % (name, e))
    print('%d screens the same as the engine read them, %d different' % (same, differ))
    if sdk:
        print('tac: %d screens checked, %d with differences; the code of %d frames the same, %d different' % (
            tac_checked, tac_failed, code_same, code_differ))
    return 1 if differ else 0


def stream_parts(manifest_path):
    """a screen's stream (data\\aptui\\<screen>.manifest of Apt.big): its .apt, .const and .dat bytes, its geometry
    ({AptID: .ru text}) and the names of its textures"""
    import sagefiles
    st = sagefiles.Stream(manifest_path)
    out = {'apt': None, 'const': None, 'dat': None, 'geometry': {}, 'textures': [], 'ondemand': []}
    for a in st.manifest.assets:
        t = a['type']
        if t in ('AptAptData', 'AptConstData', 'AptDatData', 'AptGeometryData'):
            inst = st.instance(a)
            ptr, size = struct.unpack_from('<II', inst, 4)   # (0, the bytes, their size; geometry: then its AptID)
            data = inst[ptr:ptr + size]
            if t == 'AptAptData':
                out['apt'] = data
            elif t == 'AptConstData':
                out['const'] = data
            elif t == 'AptDatData':
                out['dat'] = data
            else:
                out['geometry'][struct.unpack_from('<I', inst, 12)[0]] = data   # (its AptID: the shapes' geometry)
        elif t == 'Texture':
            out['textures'].append(a['id'])
        elif t == 'OnDemandTexture':
            out['ondemand'].append(a['id'])
    return out


BUTTON_CONDITIONS = {'idleToOverUp': 1, 'overUpToIdle': 2, 'overUpToOverDown': 4, 'overDownToOverUp': 8,
                     'overDownToOutDown': 16, 'outDownToOverDown': 32, 'outDownToIdle': 64, 'idleToOverDown': 128,
                     'overDownToIdle': 256}


def tac_code(tac_text):
    """the instructions of each frame's code in a .tac: {(movie clip or 0, frame): [names]}"""
    import re
    blocks = {}
    clip = 0
    cur = None
    for line in tac_text.replace('\r', '').split('\n'):
        t = re.sub(r"'(?:[^'\\]|\\.)*'", "''", line).split('//')[0]
        m = re.match(r'\s*&defineMovieClip (\d+)', t)
        if m and line.startswith('  &'):
            clip, cur = int(m.group(1)), None
            continue
        if line.startswith('  &end // of define'):
            clip, cur = 0, None
            continue
        m = re.match(r'\s*&frame (\d+)\s*$', t)
        if m:
            if clip and line.startswith('    &frame'):
                cur = blocks.setdefault((clip, int(m.group(1))), [])
            elif line.startswith('  &frame'):
                cur = blocks.setdefault((0, int(m.group(1))), [])
            else:
                cur = None
            continue
        if cur is None:
            continue
        if re.match(r'\s*&end // of frame', line):
            cur.append('end')
            cur = None
            continue
        if re.match(r'\s*&(placeMovieClip|onClipEvent|on|initMovieClip)\b', t):
            cur = None
            continue
        for tok in re.findall(r'&(\w+)', t):
            if tok == 'end' and 'of function' in line:
                continue
            cur.append('getURL2' if tok == 'loadVariables' else tok)
    return blocks


def check_tac(apt, tac_text, code_stats=None):
    """against the .tac EA's tool wrote next to the screen (the SDK's screens pack; it lists the action code): the
    movie's size, frames and rate, the movie clips that have code (their frame count, which frames have code, the
    placements with clip events), the buttons' events, the exports. Returns the differences."""
    import re
    diffs = []
    lines = tac_text.replace('\r', '').split('\n')
    m = re.search(r'total frames: (\d+), frame rate: (\d+) fps, (\d+)x(\d+) px', lines[0])
    if m:
        frames, rate, w, h = (int(x) for x in m.groups())
        mv = apt.movie
        if (frames, w, h) != (len(mv['frames']), mv['width'], mv['height']) or round(1000.0 / mv['ms']) != rate:
            diffs.append('movie: tac %s, file %d frames %dx%d %d ms' % (m.groups(), len(mv['frames']), mv['width'],
                                                                         mv['height'], mv['ms']))

    def code_frames(ch):
        return set(f for f, items in enumerate(ch['frames']) if any(it['kind'] == 'action' for it in items))

    def clip_placements(ch):
        return sorted((it['character'], it['name'] or '') for items in ch['frames'] for it in items
                      if it['kind'] == 'place' and it['flags'] & 128)   # (with HasClipActions, even without events)

    current = None        # (character, kind, frames listed, total frames, button events, placements with events)
    top_frames = set()
    top_places = []
    exports = []

    def finish(cur):
        if cur is None:
            return
        cid, kind, frames, total, events, places = cur
        ch = apt.chars.get(cid)
        if kind == 'clip':
            if ch is None or ch['kind'] != 'sprite':
                diffs.append('movie clip %d: file has %s' % (cid, ch and ch['kind']))
            elif len(ch['frames']) != total:
                diffs.append('movie clip %d: tac %d frames, file %d' % (cid, total, len(ch['frames'])))
            elif frames != code_frames(ch):
                diffs.append('movie clip %d: code in frames %s (tac), %s (file)' % (cid, sorted(frames),
                                                                                 sorted(code_frames(ch))))
            elif sorted(places) != clip_placements(ch):
                diffs.append('movie clip %d: clip events on %s (tac), %s (file)' % (cid, sorted(places),
                                                                                 clip_placements(ch)))
        else:
            if ch is None or ch['kind'] != 'button':
                diffs.append('button %d: file has %s' % (cid, ch and ch['kind']))
            elif sorted(events) != sorted(a['flags'] for a in ch['actions']):
                diffs.append('button %d: events %s (tac), %s (file)' % (cid, sorted(events),
                                                                     sorted(a['flags'] for a in ch['actions'])))

    in_exports = False
    for line in lines:
        t = line.strip()
        m = re.match(r'&defineMovieClip (\d+) // total frames: (\d+)', t)
        if m and line.startswith('  &'):
            finish(current)
            current = (int(m.group(1)), 'clip', set(), int(m.group(2)), [], [])
            continue
        m = re.match(r'&defineButton (\d+)', t)
        if m and line.startswith('  &'):
            finish(current)
            current = (int(m.group(1)), 'button', set(), 0, [], [])
            continue
        if line.startswith('  &end // of define'):
            finish(current)
            current = None
            continue
        m = re.match(r'&frame (\d+)$', t)
        if m:
            if current is not None and line.startswith('    &'):
                current[2].add(int(m.group(1)))
            elif line.startswith('  &'):
                top_frames.add(int(m.group(1)))
            continue
        m = re.match(r"&placeMovieClip (\d+)(?: &as '(.*)')?", t)
        if m:
            place = (int(m.group(1)), m.group(2) or '')
            if current is not None and line.startswith('    &'):
                current[5].append(place)
            elif line.startswith('  &'):
                top_places.append(place)
            continue
        if t.startswith('&on ') and current is not None and current[1] == 'button':
            bits = 0
            for name in re.findall(r'&(\w+)', t[4:]):
                bits |= BUTTON_CONDITIONS.get(name, 0)
            key = re.search(r"&keyPress '(.)'", t)     # (SWF's CondKeyPress: the key's code in bits 9..15)
            if key:
                bits |= (ord(key.group(1)) & 0x7F) << 9
            current[4].append(bits)
            continue
        if t == '&exportAssets':
            in_exports = True
            continue
        if in_exports:
            m = re.match(r"(\d+) &as '(.*)'", t)
            if m:
                exports.append((int(m.group(1)), m.group(2)))
            elif t.startswith('&end'):
                in_exports = False
    finish(current)
    if top_frames != code_frames(apt.movie):
        diffs.append('movie: code in frames %s (tac), %s (file)' % (sorted(top_frames), sorted(code_frames(apt.movie))))
    if sorted(top_places) != clip_placements(apt.movie):
        diffs.append('movie: clip events on %s (tac), %s (file)' % (sorted(top_places), clip_placements(apt.movie)))
    if sorted(exports) != sorted((e['character'], e['name']) for e in apt.movie['exports']):
        diffs.append('exports differ: tac %d, file %d' % (len(exports), len(apt.movie['exports'])))
    # the code of each frame, instruction by instruction (code_stats: [same, different, examples])
    if code_stats is not None:
        chars = {0: apt.movie}
        chars.update(apt.chars)
        for (clip, frame), want in tac_code(tac_text).items():
            ch = chars.get(clip)
            if not ch or frame >= len(ch.get('frames', [])):
                continue
            got = []
            for it in ch['frames'][frame]:
                if it['kind'] == 'action':
                    for o, op, name, args in walk_code(apt.d, it['code']):
                        if name == 'endfunction':
                            continue
                        if name == 'gotoFrame2':
                            name = 'gotoAndPlay' if args[0] & 1 else 'gotoAndStop'
                        got.append(name)
            if got == want:
                code_stats[0] += 1
            else:
                code_stats[1] += 1
                k = next((i for i, (x, y) in enumerate(zip(got, want)) if x != y), min(len(got), len(want)))
                if len(code_stats[2]) < 6:
                    code_stats[2].append('clip %d frame %d: here %s, tac %s' % (clip, frame, got[k:k + 2], want[k:k + 3]))
    return diffs


def survey(folder, sdk=None):
    """every screen of an extracted Apt.big (<folder>/data/aptui): reads each, counts what it has, checks the imports"""
    import glob
    import os
    screens = {}
    failed = 0
    for m in sorted(glob.glob(os.path.join(folder, 'data', 'aptui', '*.manifest'))):
        name = os.path.basename(m)[:-len('.manifest')]
        try:
            parts = stream_parts(m)
            apt = AptFile(parts['apt'], parts['const'])
            screens[name] = (apt, parts)
        except Exception as e:     # (reported, the survey goes on)
            failed += 1
            print('FAILED %s: %s' % (name, e))
    kinds = {}
    items = {}
    unknown_geometry = 0
    for name, (apt, parts) in screens.items():
        for ch in apt.chars.values():
            kinds[ch['kind']] = kinds.get(ch['kind'], 0) + 1
            if ch['kind'] == 'shape' and ch['geometry'] not in parts['geometry']:
                unknown_geometry += 1
        for ch in [apt.movie] + list(apt.chars.values()):
            for fr in ch.get('frames', []):
                for it in fr:
                    items[it['kind']] = items.get(it['kind'], 0) + 1
    print('%d screens read, %d failed' % (len(screens), failed))
    print('characters: ' + ', '.join('%s %d' % kv for kv in sorted(kinds.items())))
    print('frame items: ' + ', '.join('%s %d' % kv for kv in sorted(items.items())))
    print('shapes without their geometry: %d' % unknown_geometry)
    # the imports: <movie>'s last part names a screen, which exports the name
    lower = {n.lower(): n for n in screens}
    bad = 0
    total = 0
    for name, (apt, parts) in screens.items():
        for i in apt.movie['imports']:
            total += 1
            other = lower.get(i['movie'].replace('\\', '/').split('/')[-1].lower())
            if other is None or i['name'] not in [e['name'] for e in screens[other][0].movie['exports']]:
                bad += 1
                print('import not found: %s: %s from %s' % (name, i['name'], i['movie']))
    print('imports: %d, %d not found' % (total, bad))
    tac_failed = 0
    if sdk:
        # each screen's folder in the SDK's screens pack has its .tac (the folder's name is the screen's)
        folders = {f.lower(): os.path.join(sdk, f) for f in os.listdir(sdk) if os.path.isdir(os.path.join(sdk, f))}
        checked = 0
        for name, (apt, parts) in sorted(screens.items()):
            f = folders.get(name)
            tacs = [t for t in os.listdir(f) if t.lower().endswith('.tac')] if f else []
            if not tacs:
                continue
            checked += 1
            diffs = check_tac(apt, open(os.path.join(f, tacs[0]), 'rb').read().decode('latin-1'))
            if diffs:
                tac_failed += 1
                print('tac %s: %s' % (name, '; '.join(diffs[:4])))
        print('tac: %d screens checked, %d with differences' % (checked, tac_failed))
    return 1 if failed or bad else 0


def loose(folder):
    """every screen under a folder of loose files (EA's build output, as Command & Conquer 3's screens come):
    <screen>.apt and .const, read; <screen>_geometry\\*.ru, parsed; checked against the .tac beside them"""
    import glob
    import os
    dirs = {}
    for path in glob.glob(os.path.join(folder, '**', '*.apt'), recursive=True):
        dirs.setdefault(os.path.basename(path)[:-4], os.path.dirname(path))
    read = failed = tac_same = tac_differ = code_same = code_differ = shapes = bad_shapes = 0
    for name in sorted(dirs):
        d = dirs[name]
        try:
            apt = AptFile(open(os.path.join(d, name + '.apt'), 'rb').read(),
                          open(os.path.join(d, name + '.const'), 'rb').read())
        except Exception as e:      # (a report, not a stop)
            failed += 1
            print('%s: %s' % (name, e))
            continue
        read += 1
        for ru in glob.glob(os.path.join(d, name + '_geometry', '*.ru')):
            try:
                geometry_parts(open(ru, 'rb').read().decode('latin-1'))
                shapes += 1
            except Exception as e:
                bad_shapes += 1
                print('%s %s: %s' % (name, os.path.basename(ru), e))
        tacs = [t for t in os.listdir(d) if t.lower().endswith('.tac')]
        if not tacs:
            continue
        stats = [0, 0, []]
        diffs = check_tac(apt, open(os.path.join(d, tacs[0]), 'rb').read().decode('latin-1'), stats)
        code_same += stats[0]
        code_differ += stats[1]
        if diffs or stats[1]:
            tac_differ += 1
            print('tac %s: %s' % (name, '; '.join((diffs + stats[2])[:3])))
        else:
            tac_same += 1
    print('%d screens read, %d failed; %d shapes, %d failed' % (read, failed, shapes, bad_shapes))
    print('tac: %d screens the same, %d different; the code of %d frames the same, %d different' % (
        tac_same, tac_differ, code_same, code_differ))
    return 1 if failed or bad_shapes or tac_differ else 0


def main(argv):
    import os
    if len(argv) >= 3 and argv[0] == 'dump':
        apt = AptFile(open(argv[1], 'rb').read(), open(argv[2], 'rb').read())
        print('\n'.join(dump(apt)))
        return 0
    if len(argv) >= 4 and argv[0] == 'compare':
        import aptxml
        apt = AptFile(open(argv[1], 'rb').read(), open(argv[2], 'rb').read())
        return aptxml.compare(apt, argv[3])
    if len(argv) >= 6 and argv[0] == 'layout':
        import aptplay
        hidden = os.environ.get('RA3_APT_HIDE', '').split(',') if os.environ.get('RA3_APT_HIDE') else []
        mine = aptplay.layout(argv[1], argv[2], int(argv[3]), int(argv[4]), int(argv[5]), hidden)
        if len(argv) < 7:
            print('\n'.join(mine))
            return 0
        # against the engine's dump (its stderr): the lines from its first "screen" line
        import re
        engine = []
        # (the line ends only: a text's own carriage return stays, "Label\rLabel" in Command & Conquer 3's buttons)
        for line in open(argv[6], 'rb').read().decode('latin-1').replace('\r\n', '\n').split('\n'):
            if line.startswith('[ra3apt] '):
                line = line[len('[ra3apt] '):]
                if line.startswith('screen ') or engine:
                    if not (line.startswith('showing ') or line.startswith('draw:')):
                        engine.append(line)
        def same(a, b):
            if a == b:
                return True
            # (a text the engine looked up among the game's strings: "$KEY" here)
            m = re.match(r'(text \S+ \S+ )"\$[^"]*"( .*)$', a)
            return bool(m) and re.match(re.escape(m.group(1)) + r'".*"' + re.escape(m.group(2)) + '$', b) is not None
        diffs = 0
        for k in range(max(len(mine), len(engine))):
            a = mine[k] if k < len(mine) else '<none>'
            b = engine[k] if k < len(engine) else '<none>'
            if not same(a, b):
                diffs += 1
                if diffs <= 10:
                    print('line %d:\n  here   %s\n  engine %s' % (k + 1, a, b))
        print('%d lines here, %d from the engine, %d different' % (len(mine), len(engine), diffs))
        return 1 if diffs else 0
    if len(argv) >= 2 and argv[0] == 'check':
        return check(argv[1], argv[2] if len(argv) >= 3 else None)
    if len(argv) >= 2 and argv[0] == 'loose':
        return loose(argv[1])
    if len(argv) >= 2 and argv[0] == 'survey':
        return survey(argv[1], argv[2] if len(argv) >= 3 else None)
    if len(argv) >= 2 and argv[0] == 'stream':
        parts = stream_parts(argv[1])
        apt = AptFile(parts['apt'], parts['const'])
        print('\n'.join(dump(apt)))
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
