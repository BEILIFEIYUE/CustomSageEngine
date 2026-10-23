"""Generals / Zero Hour (and Red Alert 3) .map files: decompression and the chunk structure.

A map is a "data chunk" file (GeneralsMD DataChunk.cpp):

    "CkMp", Int32 name count, then per name: length byte, name, UInt32 id
    chunks: UInt32 id (index into the names), UInt16 version, Int32 data size, data

Maps shipped in the .big archives are usually compressed: "EAR\\0" + UInt32 size + RefPack data,
or "ZLn\\0" + UInt32 size + zlib data.  The game reads uncompressed maps as well, so this module
writes them uncompressed.  Red Alert 3's archives compress the whole entry once more (RefPack), and
its property lists have a sixth type (5: an asset reference, written as an ASCII string).

Only the chunks needed for editing waypoints are parsed (ObjectsList and its Object chunks); all
other chunks are kept as raw bytes and written back unchanged.
"""

import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sage'))
import refpack  # noqa: E402

DICT_BOOL, DICT_INT, DICT_REAL, DICT_ASCIISTRING, DICT_UNICODESTRING, DICT_ASSETREF = range(6)


def decompress(data):
    for _ in range(3):
        tag = data[:4]
        if tag == b'CkMp':
            break
        if tag == b'EAR\0':
            data = refpack.decompress(data[8:])
        elif tag[:2] == b'ZL' and tag[3:4] == b'\0':
            data = zlib.decompress(data[8:])
        elif refpack.is_refpack(data):
            data = refpack.decompress(data)
        else:
            break
    return data


class Reader:
    def __init__(self, data, pos=0):
        self.data = data
        self.pos = pos

    def take(self, n):
        b = self.data[self.pos:self.pos + n]
        if len(b) != n:
            raise ValueError('read past the end')
        self.pos += n
        return b

    def u8(self):
        return self.take(1)[0]

    def u16(self):
        return struct.unpack('<H', self.take(2))[0]

    def i32(self):
        return struct.unpack('<i', self.take(4))[0]

    def u32(self):
        return struct.unpack('<I', self.take(4))[0]

    def f32(self):
        return struct.unpack('<f', self.take(4))[0]

    def astr(self):
        return self.take(self.u16()).decode('latin-1')

    def ustr(self):
        n = self.u16()
        return self.take(2 * n).decode('utf-16-le')


class Writer:
    def __init__(self):
        self.parts = []

    def raw(self, b):
        self.parts.append(bytes(b))

    def u8(self, v):
        self.raw(struct.pack('<B', v))

    def u16(self, v):
        self.raw(struct.pack('<H', v))

    def i32(self, v):
        self.raw(struct.pack('<i', v))

    def u32(self, v):
        self.raw(struct.pack('<I', v))

    def f32(self, v):
        self.raw(struct.pack('<f', v))

    def astr(self, s):
        b = s.encode('latin-1')
        self.u16(len(b))
        self.raw(b)

    def ustr(self, s):
        b = s.encode('utf-16-le')
        self.u16(len(b) // 2)
        self.raw(b)

    def bytes(self):
        return b''.join(self.parts)


class Chunk:
    """A chunk: name, version, and either raw data or (for container chunks) child chunks."""

    def __init__(self, name, version, data=b'', children=None):
        self.name = name
        self.version = version
        self.data = data
        self.children = children


class MapObject:
    """The data of an "Object" chunk (version >= 2: with a dictionary of properties)."""

    def __init__(self):
        self.x = self.y = self.z = 0.0
        self.angle = 0.0
        self.flags = 0
        self.name = ''
        self.props = []      # [(key name, type, value)] in file order

    def get(self, key, default=None):
        for k, _, v in self.props:
            if k == key:
                return v
        return default

    def set(self, key, typ, value):
        for i, (k, _, _) in enumerate(self.props):
            if k == key:
                self.props[i] = (key, typ, value)
                return
        self.props.append((key, typ, value))

    def remove(self, key):
        self.props = [p for p in self.props if p[0] != key]


class MapFile:
    CONTAINERS = {'ObjectsList'}

    def __init__(self, data):
        data = decompress(data)
        r = Reader(data)
        if r.take(4) != b'CkMp':
            raise ValueError('not a chunk file')
        self.names = {}          # id -> name
        for _ in range(r.i32()):
            n = r.u8()
            name = r.take(n).decode('latin-1')
            self.names[r.u32()] = name
        self.ids = {v: k for k, v in self.names.items()}
        self.chunks = self._read_chunks(r, len(data))

    @classmethod
    def load(cls, path):
        with open(path, 'rb') as f:
            return cls(f.read())

    def _read_chunks(self, r, end):
        chunks = []
        while r.pos < end:
            cid = r.u32()
            ver = r.u16()
            size = r.i32()
            name = self.names[cid]
            body_end = r.pos + size
            if name in self.CONTAINERS:
                chunks.append(Chunk(name, ver, children=self._read_chunks(r, body_end)))
            else:
                chunks.append(Chunk(name, ver, data=r.take(size)))
            r.pos = body_end
        return chunks

    def name_id(self, name):
        if name not in self.ids:
            nid = max(self.names) + 1 if self.names else 1
            self.names[nid] = name
            self.ids[name] = nid
        return self.ids[name]

    def find(self, name):
        return next((c for c in self.chunks if c.name == name), None)

    # -- objects -------------------------------------------------------------------------

    def objects(self):
        lst = self.find('ObjectsList')
        return [] if lst is None else [c for c in lst.children if c.name == 'Object']

    def read_object(self, chunk):
        if chunk.version < 2:
            raise ValueError('objects without properties (version 1) are not supported')
        r = Reader(chunk.data)
        o = MapObject()
        o.x, o.y, o.z = r.f32(), r.f32(), r.f32()
        o.angle = r.f32()
        o.flags = r.i32()
        o.name = r.astr()
        for _ in range(r.u16()):
            kt = r.i32()
            typ, key = kt & 0xFF, self.names[kt >> 8]
            if typ == DICT_BOOL:
                v = r.u8() != 0
            elif typ == DICT_INT:
                v = r.i32()
            elif typ == DICT_REAL:
                v = r.f32()
            elif typ == DICT_ASCIISTRING:
                v = r.astr()
            elif typ == DICT_UNICODESTRING:
                v = r.ustr()
            elif typ == DICT_ASSETREF:
                v = r.astr()
            else:
                raise ValueError('bad property type %d' % typ)
            o.props.append((key, typ, v))
        if r.pos != len(chunk.data):
            raise ValueError('object chunk has %d unread bytes' % (len(chunk.data) - r.pos))
        return o

    def write_object(self, o, version=3):
        w = Writer()
        w.f32(o.x)
        w.f32(o.y)
        w.f32(o.z)
        w.f32(o.angle)
        w.i32(o.flags)
        w.astr(o.name)
        w.u16(len(o.props))
        for key, typ, v in o.props:
            w.i32((self.name_id(key) << 8) | typ)
            if typ == DICT_BOOL:
                w.u8(1 if v else 0)
            elif typ == DICT_INT:
                w.i32(v)
            elif typ == DICT_REAL:
                w.f32(v)
            elif typ == DICT_ASCIISTRING:
                w.astr(v)
            elif typ == DICT_UNICODESTRING:
                w.ustr(v)
            elif typ == DICT_ASSETREF:
                w.astr(v)
        return Chunk('Object', version, data=w.bytes())

    def waypoints(self):
        """[(chunk, MapObject)] of the waypoint objects (those with a waypointID)."""
        out = []
        for c in self.objects():
            o = self.read_object(c)
            if o.get('waypointID') is not None:
                out.append((c, o))
        return out

    # -- writing -------------------------------------------------------------------------

    def _write_chunks(self, w, chunks):
        for c in chunks:
            w.u32(self.name_id(c.name))
            w.u16(c.version)
            if c.children is not None:
                inner = Writer()
                self._write_chunks(inner, c.children)
                body = inner.bytes()
            else:
                body = c.data
            w.i32(len(body))
            w.raw(body)

    def to_bytes(self):
        body = Writer()
        self._write_chunks(body, self.chunks)   # first: may add names
        w = Writer()
        w.raw(b'CkMp')
        w.i32(len(self.names))
        for nid in sorted(self.names):
            b = self.names[nid].encode('latin-1')
            w.u8(len(b))
            w.raw(b)
            w.u32(nid)
        w.raw(body.bytes())
        return w.bytes()

    def save(self, path):
        with open(path, 'wb') as f:
            f.write(self.to_bytes())
