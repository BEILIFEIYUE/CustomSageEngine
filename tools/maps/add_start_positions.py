#!/usr/bin/env python3
"""Add start positions (Player_N_Start waypoints) to a Generals / Zero Hour multiplayer map.

OpenCNC supports games with up to 12 playing slots, but the original maps have at most 8 start
positions.  This makes a copy of a map with more of them, for testing big games:

    add_start_positions.py <map> <output dir> [--count 12] [--name "Death Valley 12"]
                           [--pos X,Y ...] [--distance 450] [--big MapsZH.big]

<map> is a .map file, or with --big the path of a map inside a .big archive
(e.g. "Maps\\Death Valley\\Death Valley.map").  The new map is written uncompressed to
<output dir>/<name>/<name>.map; copy that folder into the "Maps" folder of the game's user data
(Documents\\Command and Conquer Generals Zero Hour Data\\Maps) and it shows up as a user map.

New start positions are either given with --pos (world coordinates, one per new position) or
placed automatically: around the existing start positions, at --distance from one of them, on
flat ground inside the playable area, as far as possible from all other start positions.  The
automatic positions are a starting point for tests; a real 12-player map needs to be designed
(resources, paths, balance) in WorldBuilder.

The map's localised name tag is removed, so the game shows the map under its file name.
"""

import argparse
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sage'))
import mapfile  # noqa: E402

MAP_XY_FACTOR = 10.0
MAP_HEIGHT_SCALE = MAP_XY_FACTOR / 16.0


class HeightMap:
    def __init__(self, chunk):
        r = mapfile.Reader(chunk.data)
        self.width, self.height = r.i32(), r.i32()
        self.border = r.i32() if chunk.version >= 3 else 0
        self.boundaries = []
        if chunk.version >= 4:
            self.boundaries = [(r.i32(), r.i32()) for _ in range(r.i32())]
        size = r.i32()
        self.data = r.take(size)

    def playable(self):
        """(x0, y0, x1, y1) of the playable area in world units."""
        if self.boundaries:
            bx, by = self.boundaries[0]
        else:
            bx, by = self.width - 2 * self.border, self.height - 2 * self.border
        return 0.0, 0.0, bx * MAP_XY_FACTOR, by * MAP_XY_FACTOR

    def at(self, x, y):
        i = int(x / MAP_XY_FACTOR) + self.border
        j = int(y / MAP_XY_FACTOR) + self.border
        i = max(0, min(self.width - 1, i))
        j = max(0, min(self.height - 1, j))
        return self.data[j * self.width + i] * MAP_HEIGHT_SCALE

    def roughness(self, x, y, radius):
        """Height range over a disc: small on flat ground."""
        hs = []
        step = MAP_XY_FACTOR * 2
        r = -radius
        while r <= radius:
            s = -radius
            while s <= radius:
                if r * r + s * s <= radius * radius:
                    hs.append(self.at(x + r, y + s))
                s += step
            r += step
        return max(hs) - min(hs)


def start_number(name):
    if name.startswith('Player_') and name.endswith('_Start'):
        try:
            return int(name[7:-6])
        except ValueError:
            return None
    return None


def find_symmetry(starts, hmap, tolerance=200.0):
    """A map symmetry that maps every start position onto one: point reflection through the
    centre, or a mirror along x or y.  Returns a function (x, y) -> (x, y), or None."""
    x0, y0, x1, y1 = hmap.playable()
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    candidates = [
        lambda x, y: (2 * cx - x, 2 * cy - y),
        lambda x, y: (2 * cx - x, y),
        lambda x, y: (x, 2 * cy - y),
    ]
    for f in candidates:
        if all(min(math.hypot(f(x, y)[0] - u, f(x, y)[1] - v) for u, v in starts) < tolerance
               for x, y in starts):
            return f
    return None


def place_automatically(starts, hmap, count, distance, flat_radius=120.0, max_rough=12.0):
    """Pick count new positions; starts: [(x, y)] of the existing ones.  On a symmetric map the
    positions are added in symmetric pairs, so both sides get the same number."""
    x0, y0, x1, y1 = hmap.playable()
    margin = 250.0
    symmetry = find_symmetry(starts, hmap) if count % 2 == 0 else None
    taken = list(starts)
    new = []

    def ok(x, y):
        return (x0 + margin <= x <= x1 - margin and y0 + margin <= y <= y1 - margin
                and hmap.roughness(x, y, flat_radius) <= max_rough)

    while len(new) < count:
        best, best_score = None, -1.0
        for sx, sy in starts:
            for k in range(24):
                a = 2 * math.pi * k / 24
                for d in (distance, distance * 0.75, distance * 1.25):
                    x, y = sx + d * math.cos(a), sy + d * math.sin(a)
                    if not ok(x, y):
                        continue
                    score = min(math.hypot(x - tx, y - ty) for tx, ty in taken)
                    group = [(x, y)]
                    if symmetry:
                        mx, my = symmetry(x, y)
                        if not ok(mx, my):
                            continue
                        score = min(score, math.hypot(x - mx, y - my),
                                    min(math.hypot(mx - tx, my - ty) for tx, ty in taken))
                        group.append((mx, my))
                    if score > best_score:
                        best, best_score = group, score
        if best is None:
            raise SystemExit('no flat place found for another start position; give them with --pos')
        taken.extend(best)
        new.extend(best)
    return new[:count]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('map')
    ap.add_argument('outdir')
    ap.add_argument('--count', type=int, default=12, help='start positions in the new map (default 12, at most 16)')
    ap.add_argument('--name', help='name of the new map (default: "<old name> <count>")')
    ap.add_argument('--pos', action='append', default=[], help='X,Y of a new start position (repeat)')
    ap.add_argument('--distance', type=float, default=450.0, help='automatic placement: distance from an existing start')
    ap.add_argument('--big', help='read <map> from this .big archive')
    args = ap.parse_args()

    if args.big:
        from sagefiles import BigArchive
        data = BigArchive(args.big).read(args.map)
    else:
        with open(args.map, 'rb') as f:
            data = f.read()
    old_name = os.path.splitext(os.path.basename(args.map.replace('\\', '/')))[0]
    name = args.name or '%s %d' % (old_name, args.count)

    m = mapfile.MapFile(data)
    hmap = HeightMap(m.find('HeightMapData'))
    waypoints = m.waypoints()
    starts = {}
    for chunk, o in waypoints:
        n = start_number(o.get('waypointName'))
        if n is not None:
            starts[n] = (chunk, o)
    if not starts or sorted(starts) != list(range(1, len(starts) + 1)):
        raise SystemExit('the map has no consecutive Player_N_Start waypoints: %s' % sorted(starts))
    have = len(starts)
    if not have < args.count <= 16:
        raise SystemExit('the map has %d start positions; --count must be more than that and at most 16' % have)
    want = args.count - have

    if args.pos:
        if len(args.pos) != want:
            raise SystemExit('give %d --pos values (one per new start position)' % want)
        positions = [tuple(float(v) for v in p.split(',')) for p in args.pos]
    else:
        positions = place_automatically([(o.x, o.y) for _, o in starts.values()], hmap, want, args.distance)

    template = starts[1][1]
    next_id = max(o.get('waypointID') for _, o in waypoints) + 1
    objects_list = m.find('ObjectsList')
    for k, (x, y) in enumerate(positions):
        number = have + 1 + k
        o = mapfile.MapObject()
        o.x, o.y, o.z = x, y, template.z
        o.angle, o.flags, o.name = template.angle, template.flags, template.name
        o.props = [p for p in template.props if not p[0].startswith('waypointPathLabel')]
        o.set('waypointID', mapfile.DICT_INT, next_id)
        o.set('waypointName', mapfile.DICT_ASCIISTRING, 'Player_%d_Start' % number)
        o.set('uniqueID', mapfile.DICT_ASCIISTRING, 'Waypoint %d' % next_id)
        objects_list.children.append(m.write_object(o, starts[1][0].version))
        print('Player_%d_Start at (%.0f, %.0f), height %.0f' % (number, x, y, hmap.at(x, y)))
        next_id += 1

    # show the map under its file name: drop the localised name tag
    world = m.find('WorldInfo')
    r = mapfile.Reader(world.data)
    props = []
    for _ in range(r.u16()):
        kt = r.i32()
        typ, key = kt & 0xFF, m.names[kt >> 8]
        v = {0: r.u8, 1: r.i32, 2: r.f32, 3: r.astr, 4: r.ustr}[typ]()
        props.append((key, typ, v))
    w = mapfile.Writer()
    props = [p for p in props if p[0] != 'mapName']
    w.u16(len(props))
    for key, typ, v in props:
        w.i32((m.name_id(key) << 8) | typ)
        {0: w.u8, 1: w.i32, 2: w.f32, 3: w.astr, 4: w.ustr}[typ](v)
    world.data = w.bytes()

    out_dir = os.path.join(args.outdir, name)
    os.makedirs(out_dir, exist_ok=True)
    out = os.path.join(out_dir, name + '.map')
    m.save(out)
    print('wrote %s (%d start positions)' % (out, args.count))


if __name__ == '__main__':
    main()
