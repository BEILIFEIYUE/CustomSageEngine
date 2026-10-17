"""Texture and AudioFile assets.

Texture:   [4-byte header][pointer -> DDS data][size of DDS data], the DDS file follows.
           The compiler keeps the DDS as it will be loaded, so it can be written out as is.
           File/OutputFormat/GenerateMipMaps are pipeline-only; they are rebuilt from the DDS.
AudioFile: runtime ::AudioFileInfo
           [header][subtitle string {len, ptr}][sample count][sample rate][pointer -> 8-byte
           EA audio header][header size][channels]. The sound data is not in the stream (it is
           a separate .snd file), and the source File path is not stored.
"""
import struct

DDS_FORMATS = {b'DXT1': 'DXT1', b'DXT2': 'DXT3', b'DXT3': 'DXT3', b'DXT4': 'DXT5', b'DXT5': 'DXT5'}


def texture_dds(d):
    hdr, ptr, size = struct.unpack_from('<3I', d)
    dds = d[ptr:ptr + size]
    if dds[:4] != b'DDS ':
        raise ValueError('texture does not contain a DDS file')
    return dds


def dds_info(dds):
    """(OutputFormat, has mipmaps, kind) from the DDS header"""
    flags, h, w, pitch, depth, mips = struct.unpack_from('<6I', dds, 8)
    pf_flags, fourcc, bits = struct.unpack_from('<I4sI', dds, 80)
    amask = struct.unpack_from('<I', dds, 104)[0]
    caps2 = struct.unpack_from('<I', dds, 112)[0]
    if pf_flags & 4:
        fmt = DDS_FORMATS.get(fourcc, fourcc.decode('latin-1'))
    elif bits == 32:
        fmt = 'A8R8G8B8' if (pf_flags & 1) and amask else 'X8R8G8B8'
    elif bits == 16:
        fmt = 'R5G6B5'
    else:
        fmt = None
    kind = 'CubeTexture' if caps2 & 0x200 else 'VolumeTexture' if caps2 & 0x200000 else 'StandardTexture'
    return fmt, mips > 1, kind


def texture_attrs(name, dds):
    fmt, mips, kind = dds_info(dds)
    a = {'id': name, 'File': name + '.dds'}
    if kind != 'StandardTexture':
        a['Type'] = kind
    if fmt and fmt != 'DXT1':
        a['OutputFormat'] = fmt
    if not mips:
        a['GenerateMipMaps'] = 'false'
    return a


def audiofile_attrs(name, d):
    hdr, slen, sptr, samples, rate, aptr, asize, channels = struct.unpack_from('<8I', d)
    a = {'id': name, 'File': 'AUDIO:%s.wav' % name, 'PCSampleRate': str(rate)}
    sub = d[sptr:sptr + slen].decode('latin-1')
    if sub.lower() != ('DIALOGEVENT:%sSubTitle' % name).lower():
        a['SubtitleStringName'] = sub
    return a
