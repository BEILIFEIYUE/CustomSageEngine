"""RefPack (EA's LZ77 variant, "10 FB" header) decompression.

The same format as Generals' EngineCore/Libraries/Source/Compression/EAC/refdecode.cpp. RA3 compresses
the large asset streams (static/global/audio .manifest/.bin/.relo/.imp) with it.
"""


def is_refpack(data):
    return len(data) >= 5 and (data[0] & 0x3E) == 0x10 and data[1] == 0xFB


def decompress(src):
    flags = src[0]
    if not is_refpack(src):
        raise ValueError('not RefPack data')
    w = 4 if flags & 0x80 else 3
    i = 2
    if flags & 0x01:          # compressed size present (ignored)
        i += w
    size = int.from_bytes(src[i:i + w], 'big')
    i += w
    out = bytearray()
    n = len(src)
    while i < n:
        b0 = src[i]
        if b0 < 0x80:                                   # 2-byte command
            b1 = src[i + 1]; i += 2
            plain = b0 & 3
            length = ((b0 & 0x1C) >> 2) + 3
            offset = ((b0 & 0x60) << 3) + b1 + 1
        elif b0 < 0xC0:                                 # 3-byte command
            b1, b2 = src[i + 1], src[i + 2]; i += 3
            plain = b1 >> 6
            length = (b0 & 0x3F) + 4
            offset = ((b1 & 0x3F) << 8) + b2 + 1
        elif b0 < 0xE0:                                 # 4-byte command
            b1, b2, b3 = src[i + 1], src[i + 2], src[i + 3]; i += 4
            plain = b0 & 3
            length = ((b0 & 0x0C) << 6) + b3 + 5
            offset = ((b0 & 0x10) << 12) + (b1 << 8) + b2 + 1
        elif b0 < 0xFC:                                 # literal run
            i += 1
            plain = ((b0 & 0x1F) << 2) + 4
            out += src[i:i + plain]; i += plain
            continue
        else:                                           # end, with up to 3 literals
            i += 1
            plain = b0 & 3
            out += src[i:i + plain]
            break
        out += src[i:i + plain]; i += plain
        start = len(out) - offset
        if offset >= length:
            out += out[start:start + length]
        else:                                           # overlapping copy
            for k in range(length):
                out.append(out[start + k])
    if len(out) != size:
        raise ValueError('RefPack: expected %d bytes, got %d' % (size, len(out)))
    return bytes(out)
