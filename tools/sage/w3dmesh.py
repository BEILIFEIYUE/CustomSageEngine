"""W3DMesh vertex data.

A compiled W3DMesh is laid out from the XSD like other "Xml" types, except that the vertex
elements (Vertices, Normals, Tangents, Binormals, VertexColors, TexCoords, BoneInfluences,
ShadeIndices) are replaced by one pointer (the XSD's dummy "VertexData" attribute) to:

    u32 vertex count, u32 stride, u32 -> vertex buffer,
    u32 declaration length, u32 -> declaration string,
    u32 bone count, u32 -> bone palette (u16 hierarchy pivot indices; vertex bone indices index it)

The declaration lists the interleaved vertex elements as "<usage><index>:<hex offset>:<format>",
e.g. "p0:00:3f32 n0:0C:3f32 c0:18:4u8n t0:1C:2f32". Usages: p position, n normal, g tangent,
b binormal, c colour, t texture coordinate, i bone indices, w bone weights.
"""
import struct
import xml.etree.ElementTree as ET

VERTEX_ELEMENTS = ('Vertices', 'Normals', 'Tangents', 'Binormals', 'VertexColors', 'TexCoords',
                   'BoneInfluences', 'ShadeIndices')


def fmt(v):
    return ('%.6f' % v)


def parse_declaration(s):
    out = []
    for item in s.split():
        usage, off, f = item.split(':')
        count = int(f[0])
        kind = f[1:]
        out.append((usage[0], int(usage[1:]), int(off, 16), count, kind))
    return out


# CC3 / Kane's Wrath store the declaration as a binary D3DVERTEXELEMENT9 array instead of text:
# u16 stream, u16 offset, u8 type, u8 method, u8 usage, u8 usage index; ends with stream 0xFF
D3D_USAGE = {0: 'p', 1: 'w', 2: 'i', 3: 'n', 5: 't', 6: 'g', 7: 'b', 10: 'c'}
D3D_TYPE = {0: (1, 'f32'), 1: (2, 'f32'), 2: (3, 'f32'), 3: (4, 'f32'), 4: (4, 'bgra'), 5: (4, 'u8'),
            8: (4, 'u8n'), 15: (2, 'f16'), 16: (4, 'f16')}


def parse_d3d_declaration(b):
    out = []
    for o in range(0, len(b) - 7, 8):
        stream, off, typ, method, usage, idx = struct.unpack_from('<HHBBBB', b, o)
        if stream == 0xFF:
            break
        if usage not in D3D_USAGE or typ not in D3D_TYPE:
            raise ValueError('vertex element usage %d type %d' % (usage, typ))
        count, kind = D3D_TYPE[typ]
        if usage == 2 and kind == 'bgra':
            # bone indices packed as D3DCOLOR: the shader undoes the swizzle (D3DCOLORtoUBYTE4),
            # so the bytes are the indices in memory order
            kind = 'u8'
        out.append((D3D_USAGE[usage], idx, off, count, kind))
    return out


def read(d, at, count, kind):
    if kind == 'bgra':   # D3DCOLOR in memory: B, G, R, A
        b, g, r, a = d[at:at + 4]
        return (r, g, b, a)
    if kind == 'f16':
        return struct.unpack_from('<%de' % count, d, at)
    if kind == 'f32':
        return struct.unpack_from('<%df' % count, d, at)
    if kind in ('u8', 'u8n'):
        return tuple(d[at:at + count])
    raise ValueError('vertex format %s' % kind)


def decode_vertex_data(d, p, mesh):
    """append the vertex elements decoded from the block at p to the <W3DMesh> element"""
    n, stride, vb, dlen, dptr, npal, ppal = struct.unpack_from('<7I', d, p)
    palette = struct.unpack_from('<%dH' % npal, d, ppal) if npal else ()
    raw = d[dptr:dptr + dlen]
    if raw and all(32 <= c < 127 for c in raw.rstrip(b'\0')):
        decl = parse_declaration(raw.decode('latin-1'))
    else:
        decl = parse_d3d_declaration(raw)
    by = {}
    for usage, idx, off, count, kind in decl:
        by[(usage, idx)] = [read(d, vb + i * stride + off, count, kind) for i in range(n)]

    def block(tag, child, values, names):
        e = ET.SubElement(mesh, tag)
        for v in values:
            ET.SubElement(e, child, {k: fmt(x) for k, x in zip(names, v)})

    for i in (0, 1):
        if ('p', i) in by:
            block('Vertices', 'V', by[('p', i)], 'XYZ')
    for i in (0, 1):
        if ('n', i) in by:
            block('Normals', 'N', by[('n', i)], 'XYZ')
    if ('g', 0) in by:
        block('Tangents', 'T', by[('g', 0)], 'XYZ')
    if ('b', 0) in by:
        block('Binormals', 'B', by[('b', 0)], 'XYZ')
    if ('c', 0) in by:
        block('VertexColors', 'C', [(c[0] / 255, c[1] / 255, c[2] / 255, c[3] / 255) for c in by[('c', 0)]], 'RGBA')
    for i in range(8):
        if ('t', i) in by:
            # the compiler flips V (Direct3D texture space)
            block('TexCoords', 'T', [(u, 1.0 - v) for u, v in by[('t', i)]], 'XY')
    if ('i', 0) in by:
        bones = by[('i', 0)]
        weights = by.get(('w', 0))
        slots = 2 if weights else 1
        for s in range(slots):
            e = ET.SubElement(mesh, 'BoneInfluences')
            for v in range(n):
                if not weights:
                    w = 1.0
                elif isinstance(weights[v][s], float):   # CC3 / Kane's Wrath: float weights
                    w = weights[v][s]
                else:
                    w = weights[v][s] / 255
                b = bones[v][s]
                b = palette[b] if b < len(palette) else b  # indices into the mesh's bone palette
                ET.SubElement(e, 'I', {'Bone': str(b), 'Weight': fmt(w)})
    return decl
