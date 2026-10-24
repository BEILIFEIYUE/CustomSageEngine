"""RA3 container formats: .skudef, BIG4/BIGF archives, asset stream manifests (version 6; version 5: CC3 / Kane's Wrath)."""
import os
import struct

import refpack


# ---------------------------------------------------------------------------
# .skudef: one command per line, e.g. "mod-game 1.12", "add-big test3_1.0.big"
# ---------------------------------------------------------------------------
def read_skudef(path):
    cmds = []
    for line in open(path, encoding='latin-1'):
        line = line.strip()
        if line and not line.startswith(';'):
            k, _, v = line.partition(' ')
            cmds.append((k, v.strip()))
    return cmds


# ---------------------------------------------------------------------------
# BIG archive. "BIG4"/"BIGF" + archive size (u32 LE) + file count (u32 BE) + header end (u32 BE),
# then per file: offset (u32 BE), size (u32 BE), NUL-terminated path.
# ---------------------------------------------------------------------------
class BigArchive:
    def __init__(self, path):
        self.path = path
        with open(path, 'rb') as f:
            head = f.read(16)
            self.magic = head[:4]
            if self.magic not in (b'BIG4', b'BIGF'):
                raise ValueError('%s: not a BIG archive (%r)' % (path, self.magic))
            self.archive_size = struct.unpack_from('<I', head, 4)[0]
            count, header_end = struct.unpack_from('>II', head, 8)
            table = f.read(header_end - 16)
        self.entries = []  # (name, offset, size)
        o = 0
        for _ in range(count):
            off, size = struct.unpack_from('>II', table, o)
            e = table.index(b'\0', o + 8)
            self.entries.append((table[o + 8:e].decode('latin-1'), off, size))
            o = e + 1

    def read(self, name):
        key = name.replace('/', '\\').lower()
        for n, off, size in self.entries:
            if n.lower() == key:
                with open(self.path, 'rb') as f:
                    f.seek(off)
                    return f.read(size)
        raise KeyError(name)

    def extract(self, out_dir):
        with open(self.path, 'rb') as f:
            for n, off, size in self.entries:
                p = os.path.join(out_dir, *n.split('\\'))
                os.makedirs(os.path.dirname(p), exist_ok=True)
                f.seek(off)
                with open(p, 'wb') as o:
                    o.write(f.read(size))


# ---------------------------------------------------------------------------
# Asset stream: <name>.manifest + .bin + .relo + .imp
# ---------------------------------------------------------------------------
ASSET_FIELDS = ('typeid', 'instid', 'typehash', 'insthash', 'refoff', 'refcount', 'nameoff', 'srcoff',
                'instsize', 'relosize', 'impsize', 'unk')


class Manifest:
    """Manifest version 6 (RA3 1.12). Header 0x30 bytes, 48-byte asset entries, then four buffers:
    asset references (typeid, instid) * n, referenced manifest names, asset names, source file names.
    Version 5 (Command & Conquer 3, Kane's Wrath): the same with 44-byte entries (no last field, 'unk' = 0).
    Version 7 (Uprising): 4 more bytes in front (00 00 00 00 07 00 00 01: the endianness and linked bytes, 0, the
    version), the rest as version 6; its .bin/.relo/.imp have a 4-byte mark (00 00 BB BA / BE BA / B1 BA) before
    the checksum."""

    def __init__(self, path):
        d = _read_stream_file(path, True)
        self.prefix = 4 if d[2:4] == b'\0\0' and d[4:6] == b'\x07\0' else 0
        (self.big_endian, self.linked, self.version) = struct.unpack_from('<BBH', d, 0)
        if self.prefix:
            self.version = 7
        (self.checksum, self.all_types_hash, count, self.instance_total, self.max_instance, self.max_relo,
         self.max_imp, refbuf, refmanbuf, namebuf, srcbuf) = struct.unpack_from('<IIIIIIIIIII', d, 4 + self.prefix)
        if self.version not in (5, 6, 7):
            raise ValueError('%s: unsupported manifest version %d' % (path, self.version))
        self.data_start = 8 if self.version == 7 else 4   # where the instances start in .bin/.relo/.imp
        entry = 44 if self.version == 5 else 48
        o = 0x30 + self.prefix
        self.assets = []
        for _ in range(count):
            fields = struct.unpack_from('<%dI' % (entry // 4), d, o) + (0,) * (12 - entry // 4)
            self.assets.append(dict(zip(ASSET_FIELDS, fields)))
            o += entry
        self.refs = d[o:o + refbuf]; o += refbuf
        self.ref_manifests = [x[1:].decode('latin-1') for x in d[o:o + refmanbuf].split(b'\0') if x]
        o += refmanbuf
        names = d[o:o + namebuf]; o += namebuf
        srcs = d[o:o + srcbuf]; o += srcbuf
        if o != len(d):
            raise ValueError('%s: %d trailing bytes' % (path, len(d) - o))
        for a in self.assets:
            a['name'] = _cstr(names, a['nameoff'])
            a['src'] = _cstr(srcs, a['srcoff'])
            a['type'], _, a['id'] = a['name'].partition(':')
        self.by_name = {a['name']: a for a in self.assets}

    def refs_of(self, a):
        return [struct.unpack_from('<II', self.refs, a['refoff'] + 8 * i) for i in range(a['refcount'])]


class Stream:
    """A manifest plus its .bin/.relo/.imp. Each file is <4-byte stream checksum> followed by the
    per-asset sections in manifest order."""

    def __init__(self, manifest_path):
        base = manifest_path[:-len('.manifest')]
        self.manifest = Manifest(manifest_path)
        ck = struct.pack('<I', self.manifest.checksum)
        self.bin = _read_stream_file(base + '.bin', False, ck)
        self.relo = _read_stream_file(base + '.relo', False, ck)
        self.imp = _read_stream_file(base + '.imp', False, ck)
        start = self.manifest.data_start
        for blob, what in ((self.bin, 'bin'), (self.relo, 'relo'), (self.imp, 'imp')):
            if struct.unpack_from('<I', blob, start - 4)[0] != self.manifest.checksum:
                raise ValueError('%s.%s: checksum does not match manifest' % (base, what))
        b = r = i = start
        for a in self.manifest.assets:
            a['bin_off'], a['relo_off'], a['imp_off'] = b, r, i
            b += a['instsize']; r += a['relosize']; i += a['impsize']
        if (b, r, i) != (len(self.bin), len(self.relo), len(self.imp)):
            raise ValueError('%s: section sizes do not add up' % base)

    def instance(self, a):
        return self.bin[a['bin_off']:a['bin_off'] + a['instsize']]

    def relocations(self, a):
        """offsets inside the instance that hold instance-relative pointers (list ends with 0xFFFFFFFF)"""
        r = self.relo[a['relo_off']:a['relo_off'] + a['relosize']]
        vals = struct.unpack('<%dI' % (len(r) // 4), r)
        return [v for v in vals if v != 0xFFFFFFFF]


def _read_stream_file(path, is_manifest, checksum=b''):
    """stream files of the original game are RefPack-compressed one by one"""
    d = open(path, 'rb').read()
    # (version 7's .bin/.relo/.imp start with a mark, 00 00 xx BA: not RefPack either)
    plain = d[:1] == b'\0' if is_manifest else (d[:4] == checksum or d[4:8] == checksum)
    return d if plain or not refpack.is_refpack(d) else refpack.decompress(d)


def _cstr(buf, off):
    return buf[off:buf.index(b'\0', off)].decode('latin-1')
