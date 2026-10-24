"""Red Alert 3 / SAGE .map files: containers, the chunk tree and a few chunk decoders.

A map in the game's archives is compressed twice: the archive entry is RefPack data, which expands
to "EAR\\0" + uncompressed size (u32) + RefPack data, which expands to the "CkMp" chunk file the
engine reads (the same layout as a Generals map: a table of chunk names, then id/version/size/data
chunks, some of which contain chunks).

  python ra3map.py chunks  <map or big> [map name]   # the chunk tree
  python ra3map.py heights <map or big> [map name]   # HeightMapData summary
  python ra3map.py scan    <big> [<big> ...]          # every map of the archives: size, versions, heights
"""
import struct
import sys

import refpack
import sagefiles


def expand(data):
    """the CkMp bytes of a map as stored in an archive or on disk"""
    for _ in range(3):
        if data[:4] == b'CkMp':
            return data
        if data[:4] == b'EAR\0':
            data = refpack.decompress(data[8:])
        elif refpack.is_refpack(data):
            data = refpack.decompress(data)
        else:
            break
    if data[:4] != b'CkMp':
        raise ValueError('not a map (%r)' % data[:4])
    return data


class Chunk:
    def __init__(self, name, version, data, start):
        self.name, self.version, self.data, self.start = name, version, data, start

    def __repr__(self):
        return '%s v%d (%d bytes)' % (self.name, self.version, len(self.data))


class MapFile:
    # chunks that contain chunks right after their own fields (field size in bytes before them)
    NESTED = {'ObjectsList': 0, 'PolygonTriggers': None, 'SidesList': None, 'PlayerScriptsList': 0,
              'ScriptList': 0, 'ScriptGroup': None, 'Script': None}

    def __init__(self, data):
        self.data = expand(data)
        d = self.data
        count = struct.unpack_from('<I', d, 4)[0]
        o = 8
        self.names = {}
        for _ in range(count):
            n = d[o]
            name = d[o + 1:o + 1 + n].decode('latin-1')
            self.names[struct.unpack_from('<I', d, o + 1 + n)[0]] = name
            o += 1 + n + 4
        self.top = self.read_chunks(o, len(d))

    def read_chunks(self, o, end):
        out = []
        d = self.data
        while o + 10 <= end:
            cid, ver, size = struct.unpack_from('<IHI', d, o)
            name = self.names.get(cid)
            if name is None or o + 10 + size > end:
                break
            out.append(Chunk(name, ver, d[o + 10:o + 10 + size], o + 10))
            o += 10 + size
        return out

    def chunk(self, name):
        for c in self.top:
            if c.name == name:
                return c
        return None


def heightmap(c):
    """HeightMapData: Generals versions 1-4 store bytes (MAP_HEIGHT_SCALE = 0.625 world units each), Red Alert 3
    (version 6+) stores u16 elevations in 1/16 of that unit: world height = value / 25.6 (R3.12; the sea is at 200).
    Returns a dict."""
    d, v = c.data, c.version
    w, h = struct.unpack_from('<ii', d, 0)
    o = 8
    border = 0
    borders = []
    if v >= 3:
        border = struct.unpack_from('<i', d, o)[0]
        o += 4
    if v >= 4:
        n = struct.unpack_from('<i', d, o)[0]
        o += 4
        per = 4 if v >= 6 else 2
        for _ in range(n):
            borders.append(struct.unpack_from('<%di' % per, d, o))
            o += 4 * per
    area = struct.unpack_from('<i', d, o)[0]
    o += 4
    if v >= 5:
        hs = struct.unpack_from('<%dH' % area, d, o)
        o += 2 * area
    else:
        hs = d[o:o + area]
        o += area
    return dict(version=v, width=w, height=h, border=border, borders=borders, area=area, heights=hs,
                end=o, size=len(d))


class Reader:
    def __init__(self, m, data, o=0):
        self.m, self.d, self.o = m, data, o

    def u8(self):
        v = self.d[self.o]
        self.o += 1
        return v

    def u16(self):
        v = struct.unpack_from('<H', self.d, self.o)[0]
        self.o += 2
        return v

    def i32(self):
        v = struct.unpack_from('<i', self.d, self.o)[0]
        self.o += 4
        return v

    def f32(self):
        v = struct.unpack_from('<f', self.d, self.o)[0]
        self.o += 4
        return v

    def astr(self):
        n = self.u16()
        v = self.d[self.o:self.o + n].decode('latin-1')
        self.o += n
        return v

    def ustr(self):
        n = self.u16()
        v = self.d[self.o:self.o + 2 * n].decode('utf-16-le')
        self.o += 2 * n
        return v

    def dict(self):
        """a property list as DataChunkInput::readDict reads it (key = name index << 8 | type)"""
        out = {}
        for _ in range(self.u16()):
            kt = self.i32()
            t, key = kt & 0xff, self.m.names.get(kt >> 8, '#%d' % (kt >> 8))
            if t == 0:
                out[key] = bool(self.u8())
            elif t == 1:
                out[key] = self.i32()
            elif t == 2:
                out[key] = self.f32()
            elif t == 3:
                out[key] = self.astr()
            elif t == 4:
                out[key] = self.ustr()
            elif t == 5:   # Red Alert 3: an ASCII string as well (an asset reference?)
                out[key] = ('t5', self.astr())
            else:
                raise ValueError('dict type %d at %d' % (t, self.o))
        return out


def objects(m):
    """ObjectsList: Object chunks of x, y, z, angle, flags, type name, properties"""
    c = m.chunk('ObjectsList')
    out = []
    for oc in m.read_chunks(c.start, c.start + len(c.data)):
        if oc.name != 'Object':
            continue
        r = Reader(m, m.data, oc.start)
        x, y, z, angle = r.f32(), r.f32(), r.f32(), r.f32()
        flags = r.i32()
        name = r.astr()
        props = r.dict()
        out.append(dict(x=x, y=y, z=z, angle=angle, flags=flags, name=name, props=props, version=oc.version,
                        left=oc.start + len(oc.data) - r.o))
    return out


def world_info(m):
    c = m.chunk('WorldInfo')
    return Reader(m, m.data, c.start).dict()


def blend_planes(version):
    """the planes after the four index arrays of BlendTileData, in their order: (name, 'bits' or 'bytes'). A bit plane
    has a row of ceil(width/8) bytes per line (least significant bit first), a byte plane a byte per vertex. Generals
    (version 8) has the first only; Command & Conquer 3 (version 24) taintability and a byte of flammability that Red
    Alert 3 (version 27) dropped for the shrubbery density. (Version 7, Generals: a shorter row, not read here.)"""
    planes = []
    if version > 6:
        planes.append(('impassable', 'bits'))
    if version >= 10:
        planes.append(('impassable_to_players', 'bits'))
    if version >= 11:
        planes.append(('passage_widths', 'bits'))
    if 14 <= version < 25:
        planes.append(('taintability', 'bits'))
    if version >= 15:
        planes.append(('extra_passability', 'bits'))
    if 16 <= version < 25:
        planes.append(('flammability', 'bytes'))
    if version >= 18:
        planes.append(('visibility', 'bits'))
    if version >= 24:
        planes += [('buildability', 'bits'), ('impassable_to_air', 'bits'), ('tiberium_growability', 'bits')]
    if version >= 25:
        planes.append(('shrubbery', 'bytes'))
    return planes


def blend_tiles(m):
    """BlendTileData (Command & Conquer 3: version 24, Red Alert 3: 27): per-vertex u16 arrays (tile, blend, three-way
    blend, cliff texture), the planes (blend_planes), then the texture list, the edge textures, the blends and the cliff
    texture mappings. 'end' is where the reading stopped: the chunk's size when every field was read."""
    c = m.chunk('BlendTileData')
    hm = heightmap(m.chunk('HeightMapData'))
    w, h = hm['width'], hm['height']
    d, v = c.data, c.version
    r = Reader(m, d)
    n = r.i32()
    assert n == w * h, (n, w, h)
    out = dict(version=v, width=w, height=h)
    for name in ('tiles', 'blends', 'three_way', 'cliff_textures'):
        out[name] = struct.unpack_from('<%dH' % n, d, r.o)
        r.o += 2 * n
    row = (w + 7) // 8
    out['planes'] = [p for p, _ in blend_planes(v)]
    for name, kind in blend_planes(v):
        size = row * h if kind == 'bits' else w * h
        out[name] = d[r.o:r.o + size]
        r.o += size
    cells, blends, cliffs, textures = r.i32(), r.i32(), r.i32(), r.i32()
    out.update(texture_cells=cells, blend_count=blends, cliff_count=cliffs)
    tex = []
    for _ in range(textures):
        start, count, size, magic = r.i32(), r.i32(), r.i32(), r.i32()
        tex.append(dict(start=start, count=count, size=size, magic=magic, name=r.astr()))
    out['textures'] = tex
    out['magic'] = (r.i32(), r.i32())       # the edge tiles and edge texture classes (none in the maps seen)
    out['rest_at'] = r.o
    edges = []
    for _ in range(out['magic'][1]):
        start, count, size = r.i32(), r.i32(), r.i32()
        edges.append(dict(start=start, count=count, size=size, name=r.astr()))
    out['edges'] = edges
    bad_flags = 0
    for _ in range(1, blends):
        r.i32()
        r.o += 6                            # horizontal, vertical, right / left diagonal, inverted, long diagonal
        r.i32()                             # custom blend edge class
        if r.i32() != 0x7ADA0000:           # (WorldHeightMap's FLAG_VAL)
            bad_flags += 1
    out['bad_flags'] = bad_flags
    r.o += max(0, cliffs - 1) * (4 + 8 * 4 + 2)
    out['end'] = r.o
    out['size'] = len(d)
    return out


def bit(plane, w, x, y):
    return (plane[y * ((w + 7) // 8) + x // 8] >> (x % 8)) & 1


def maps_in(path, name=None):
    if path.lower().endswith('.big'):
        big = sagefiles.BigArchive(path)
        for n, off, size in big.entries:
            if n.lower().endswith('.map') and (name is None or name.lower() in n.lower()):
                yield n, big.read(n)
    else:
        yield path, open(path, 'rb').read()


def show_tree(m, chunks, depth=0):
    for c in chunks:
        print('  ' * depth + repr(c))


def main(argv):
    cmd = argv[1]
    if cmd in ('chunks', 'heights'):
        for n, data in maps_in(argv[2], argv[3] if len(argv) > 3 else None):
            m = MapFile(data)
            print(n)
            if cmd == 'chunks':
                show_tree(m, m.top, 1)
            else:
                hm = heightmap(m.chunk('HeightMapData'))
                hs = hm.pop('heights')
                print('  ', hm, 'min', min(hs), 'max', max(hs))
            if len(argv) <= 3:
                break
    elif cmd == 'objects':
        for n, data in maps_in(argv[2], argv[3] if len(argv) > 3 else None):
            m = MapFile(data)
            print(n)
            print('  WorldInfo', world_info(m))
            objs = objects(m)
            kinds = {}
            for o in objs:
                kinds[o['name']] = kinds.get(o['name'], 0) + 1
            print('  %d objects, %d kinds' % (len(objs), len(kinds)))
            for o in objs:
                if 'waypointName' in o['props'] or o['name'].lower().endswith('waypoint'):
                    print('  waypoint', o['props'].get('waypointName'), '(%.0f, %.0f, %.0f)' % (o['x'], o['y'], o['z']))
            for k, v in sorted(kinds.items(), key=lambda kv: -kv[1])[:60]:
                print('   %4d %s' % (v, k))
            if objs:
                print('  first object', objs[0])
                print('  versions', sorted(set(o['version'] for o in objs)), 'left', sorted(set(o['left'] for o in objs)))
            break
    elif cmd == 'water':
        # StandingWaterAreas v2 (the fields PolygonTrigger::ParseStandingWaterAreasDataChunk reads)
        for n, data in maps_in(argv[2], argv[3] if len(argv) > 3 else None):
            m = MapFile(data)
            print(n)
            c = m.chunk('StandingWaterAreas')
            if c is None:
                print('  no StandingWaterAreas')
                break
            d, o = c.data, 0

            def rd(fmt):
                nonlocal o
                v = struct.unpack_from(fmt, d, o)
                o += struct.calcsize(fmt)
                return v[0]

            def rs():
                n2 = rd('<H')
                nonlocal o
                v = d[o:o + n2].decode('latin-1')
                o += n2
                return v
            print('  version', c.version)
            for _ in range(rd('<I')):
                wid, name, layer = rd('<I'), rs(), rs()
                uv, additive, bump, sky = rd('<f'), rd('<B'), rs(), rs()
                pts = [(rd('<f'), rd('<f')) for _ in range(rd('<I'))]
                height, shader, depth = rd('<i'), rs(), rs()
                xs, ys = [p[0] for p in pts], [p[1] for p in pts]
                print('  #%d %r layer %r uv %.3f additive %d bump %r sky %r points %d x %.0f..%.0f y %.0f..%.0f '
                      'height %d shader %r depth %r' % (wid, name, layer, uv, additive, bump, sky, len(pts), min(xs),
                                                        max(xs), min(ys), max(ys), height, shader, depth))
            for cn in ('GlobalLighting', 'GlobalWaterSettings', 'FogSettings', 'EnvironmentData', 'CameraSettings',
                       'PostEffectsChunk', 'MissionObjectives', 'RiverAreas'):
                cc = m.chunk(cn)
                if cc is not None:
                    print('  %s v%d %d bytes: %s' % (cn, cc.version, len(cc.data), cc.data[:96].hex()))
            break
    elif cmd == 'blend':
        for n, data in maps_in(argv[2], argv[3] if len(argv) > 3 else None):
            m = MapFile(data)
            b = blend_tiles(m)
            w, h = b['width'], b['height']
            print(n, 'v%d' % b['version'], '%dx%d' % (w, h), 'cells', b['texture_cells'], 'blends', b['blend_count'],
                  'cliffs', b['cliff_count'], 'magic', b['magic'], 'rest at', b['rest_at'], 'of', b['size'])
            for t in b['textures']:
                print('   texture', t)
            print('   end', b['end'], 'bad blend flags', b['bad_flags'])
            for name, kind in blend_planes(b['version']):
                if kind == 'bits':
                    ones = sum(bin(x).count('1') for x in b[name])
                    print('   %-24s %6.2f%% set' % (name, 100.0 * ones / (w * h)))
                else:
                    print('   %-24s values %s' % (name, sorted(set(b[name]))[:16]))
            print('   tiles max', max(b['tiles']), 'blends max', max(b['blends']), 'three_way max', max(b['three_way']),
                  'cliff max', max(b['cliff_textures']))
            if len(argv) > 4:
                # a PGM of a plane (argv[4] = plane name), for a look
                plane = b[argv[4]]
                with open(argv[5], 'wb') as f:
                    f.write(b'P5 %d %d 255\n' % (w, h))
                    for y in range(h - 1, -1, -1):
                        f.write(bytes(255 * bit(plane, w, x, y) for x in range(w)))
            break
    elif cmd == 'scan2':
        # the numbers the engine's fixed tables depend on, and the chunks around water
        for p in argv[2:]:
            for n, data in maps_in(p):
                try:
                    m = MapFile(data)
                    b = blend_tiles(m)
                    extra = []
                    for cn in ('StandingWaterAreas', 'RiverAreas', 'StandingWaveAreas', 'TriggerAreas', 'GlobalLighting',
                               'PolygonTriggers'):
                        c = m.chunk(cn)
                        if c is not None:
                            cnt = struct.unpack_from('<I', c.data, 0)[0] if len(c.data) >= 4 else -1
                            extra.append('%s v%d n%d' % (cn[:8], c.version, cnt))
                    print('%-60s v%d cells %4d blends %5d cliffs %4d tex %3d tiles %5d end %s  %s' % (
                        n.split('\\')[-1], b['version'], b['texture_cells'], b['blend_count'], b['cliff_count'],
                        len(b['textures']), max(b['tiles']),
                        'ok' if b['end'] == b['size'] and not b['bad_flags'] else '%d/%d flags %d' % (
                            b['end'], b['size'], b['bad_flags']), ' '.join(extra)))
                except Exception as e:  # noqa: BLE001 - a survey
                    print('%-60s ERROR %s' % (n, e))
    elif cmd == 'scan':
        for p in argv[2:]:
            for n, data in maps_in(p):
                try:
                    m = MapFile(data)
                    hm = heightmap(m.chunk('HeightMapData'))
                    hs = hm['heights']
                    vers = ' '.join('%s%d' % (c.name[:6], c.version) for c in m.top[:6])
                    print('%-70s %4dx%-4d b%-3d hmv%d min %5d max %5d  %s' % (
                        n, hm['width'], hm['height'], hm['border'], hm['version'], min(hs), max(hs), vers))
                except Exception as e:  # noqa: BLE001 - a survey
                    print('%-70s ERROR %s' % (n, e))


if __name__ == '__main__':
    main(sys.argv)
