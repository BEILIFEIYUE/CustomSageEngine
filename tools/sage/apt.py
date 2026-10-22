#!/usr/bin/env python3
"""apt.py -- OpenCNC (R7.2): Red Alert 3's user interface movies (APT): .apt, .const, .dat, .ru.

    python apt.py dump <screen.apt> <screen.const>            the structure, one line per record (see dump())
    python apt.py compare <screen.apt> <screen.const> <x.xml>  against an apt2xml / AptEditor XML of the same file
    python apt.py stream <data/aptui/screen.manifest>          dump, from the screen's stream (an extracted Apt.big)
    python apt.py survey <folder> [<screens pack>]             every screen of an extracted Apt.big: read, counted;
                                                               with the SDK's screens pack, checked against its .tac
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
                out.append('    action')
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
    """an .ru file: [(kind, colour, image, matrix, width, triangle points, line points)], the parts in order"""
    parts = []
    for line in text.replace('\r', '').split('\n'):
        line = line.strip(' \t\0')
        if not line or line == 'c':
            continue
        if line.startswith('s '):
            f = line[2:].split(':')
            if f[0] == 's':
                parts.append(['solid', ru_color(f, 1), 0, None, 0.0, [], []])
            elif f[0] == 'tc':
                parts.append(['texture', ru_color(f, 1), int(f[5]), [f32(float(x)) for x in f[6:12]], 0.0, [], []])
            elif f[0] == 'l':
                parts.append(['line', ru_color(f, 2), 0, None, f32(float(f[1])), [], []])
            else:
                raise ValueError('unknown style %r' % line)
            continue
        if line[:2] not in ('t ', 'l '):
            raise ValueError('unknown line %r' % line)
        f = [f32(float(x)) for x in line[2:].split(':')]
        if not parts:
            parts.append(['solid', 0xffffffff, 0, None, 0.0, [], []])
        n = 3 if line[0] == 't' else 2
        (parts[-1][5] if line[0] == 't' else parts[-1][6]).extend((f[2 * k], f[2 * k + 1]) for k in range(n))
    return parts


def geometry_dump(text):
    out = []
    for kind, color, image, matrix, width, tris, lines in geometry_parts(text):
        if kind == 'solid':
            s = '  solid color=%08x' % color
        elif kind == 'texture':
            s = '  texture color=%08x image=%d matrix=%s' % (color, image, ','.join(fmt(x) for x in matrix))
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
        engine = [l for l in open(path, 'rb').read().decode('latin-1').split('\n') if l and not l.startswith('atlas ')]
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
            diffs = check_tac(apt, open(os.path.join(f, tacs[0]), 'rb').read().decode('latin-1'))
            if diffs:
                tac_failed += 1
                print('tac %s: %s' % (name, '; '.join(diffs[:3])))
    print('%d screens the same as the engine read them, %d different' % (same, differ))
    if sdk:
        print('tac: %d screens checked, %d with differences' % (tac_checked, tac_failed))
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


def check_tac(apt, tac_text):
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


def main(argv):
    if len(argv) >= 3 and argv[0] == 'dump':
        apt = AptFile(open(argv[1], 'rb').read(), open(argv[2], 'rb').read())
        print('\n'.join(dump(apt)))
        return 0
    if len(argv) >= 4 and argv[0] == 'compare':
        import aptxml
        apt = AptFile(open(argv[1], 'rb').read(), open(argv[2], 'rb').read())
        return aptxml.compare(apt, argv[3])
    if len(argv) >= 2 and argv[0] == 'check':
        return check(argv[1], argv[2] if len(argv) >= 3 else None)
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
