"""Lists the TerrainTextureAtlas of a Red Alert 3 map: tile records (texture id, region) and the atlas sizes.
   python atlas_dump.py <game Data dir> <map name> <out dir>"""
import os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__)))
from sagefiles import BigArchive, Stream
import sagehash

data, mapname, out = sys.argv[1], sys.argv[2].lower(), sys.argv[3]
os.makedirs(out, exist_ok=True)
want = '\\%s\\' % mapname
got = {}
for big in sorted(os.listdir(data)):
    if not big.lower().endswith('.big'):
        continue
    try:
        b = BigArchive(os.path.join(data, big))
    except Exception:
        continue
    for name, off, size in b.entries:
        if want in name.lower() and name.lower() not in got:
            got[name.lower()] = big
            p = os.path.join(out, name.replace('\\', '/').split('/')[-1])
            open(p, 'wb').write(b.read(name))
print('files:', len(got))
for f in sorted(os.listdir(out)):
    if not f.endswith('.manifest'):
        continue
    try:
        s = Stream(os.path.join(out, f))
    except Exception as e:
        print(f, 'not readable:', e)
        continue
    for a in s.manifest.assets:
        if a['type'] != 'TerrainTextureAtlas':
            continue
        d = s.instance(a)
        if len(d) < 28:
            print(f, a['name'], 'linked (no data here)')
            continue
        count, tiles, dds, ddsSize, nrm, nrmSize = struct.unpack_from('<IIIIII', d, 4)
        print(f, a['name'], 'size', len(d), 'tiles', count, 'at', tiles, 'dds at', dds, ddsSize, 'normal at', nrm, nrmSize)
        w = struct.unpack_from('<I', d, dds + 16)[0]; h = struct.unpack_from('<I', d, dds + 12)[0]
        print('  base atlas %dx%d fourcc %r' % (w, h, d[dds + 84:dds + 88]))
        w = struct.unpack_from('<I', d, nrm + 16)[0]; h = struct.unpack_from('<I', d, nrm + 12)[0]
        print('  normal atlas %dx%d fourcc %r flags %x bits %d' % (w, h, d[nrm + 84:nrm + 88], struct.unpack_from('<I', d, nrm + 80)[0], struct.unpack_from('<I', d, nrm + 88)[0]))
        for i in range(count):
            tid, x0, y0, x1, y1 = struct.unpack_from('<IHHHH', d, tiles + 12 * i)
            print('  tile %08x  %4d %4d  %4d %4d  (%dx%d)' % (tid, x0, y0, x1, y1, x1 - x0, y1 - y0))
        open(os.path.join(out, 'atlas_base.dds'), 'wb').write(d[dds:dds + ddsSize])
        open(os.path.join(out, 'atlas_normal.dds'), 'wb').write(d[nrm:nrm + nrmSize])
