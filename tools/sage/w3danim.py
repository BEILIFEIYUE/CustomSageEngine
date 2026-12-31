"""W3DAnimation: convert the compiled run-time channels back to source-style channels.

The compiler stores W3DAnimation as the XSD's W3DAnimationRuntime: every channel is either
  * Timecoded: key frames (u16 frame number, bit 15 = binary move) with VectorLen floats each;
    frames between keys are interpolated, or
  * Delta: adaptive delta compression (the W3D "adaptive delta" scheme also used by Generals,
    see EngineCore/.../WW3D2/motchan.cpp): initial values, then for every 16 frames and every
    vector component a packet of one filter-table index byte followed by 16 deltas of NumBits
    bits (4: signed nibbles, 8: signed bytes); delta = factor * filtertable[index] * Scale.
Compression is lossy (error limits in CompressionSettings), so values match the source only
approximately.
"""
import math
import xml.etree.ElementTree as ET

FILTER = [1e-8, 1e-7, 1e-6, 1e-5, 1e-4, 1e-3, 1e-2, 1e-1, 1.0, 10.0, 100.0, 1e3, 1e4, 1e5, 1e6, 1e7]
FILTER += [1.0 - math.sin(math.radians(90.0 * i / 240.0)) for i in range(240)]


def _floats(s):
    return [float(x) for x in s.split()] if s else []


def _ints(s):
    return [int(x) for x in s.split()] if s else []


def timecoded(ch, nframes):
    vl = int(ch.get('VectorLen'))
    keys = _ints(ch.findtext('FrameAndBinaryFlag'))
    vals = _floats(ch.findtext('Values'))
    pts = [(k & 0x7FFF, bool(k & 0x8000), vals[i * vl:(i + 1) * vl]) for i, k in enumerate(keys)]
    out = []
    for f in range(nframes):
        prev = None
        for p in pts:
            if p[0] <= f:
                prev = p
        nxt = next((p for p in pts if p[0] > f), None)
        if prev is None:
            out.append(pts[0][2])
        elif nxt is None or prev[0] == f or nxt[1]:
            out.append(prev[2])  # exact key, last key, or a binary (step) move
        else:
            t = (f - prev[0]) / (nxt[0] - prev[0])
            if vl == 4:
                q = slerp(prev[2], nxt[2], t)
                # q and -q are the same rotation; follow the sign of the nearer key like the source does
                near = nxt[2] if t >= 0.5 else prev[2]
                if sum(x * y for x, y in zip(q, near)) < 0:
                    q = [-x for x in q]
                out.append(q)
            else:
                out.append([a + (b - a) * t for a, b in zip(prev[2], nxt[2])])
    return [normalize(v) if vl == 4 else v for v in out]


def delta(ch, nframes):
    vl = int(ch.get('VectorLen'))
    bits = int(ch.get('NumBits'))
    scale = float(ch.get('Scale'))
    data = _ints(ch.findtext('CompressedValues'))
    value = _floats(ch.get('Init'))
    packet = 1 + 16 * bits // 8
    cur = list(value)
    out = [list(value)] + [[0.0] * vl for _ in range(nframes - 1)]
    f = 1
    block = 0
    while f < nframes:
        for vi in range(vl):
            base = (block * vl + vi) * packet
            filt = FILTER[data[base]] * scale
            for k in range(16):
                if f + k >= nframes:
                    break
                if bits == 4:
                    b = data[base + 1 + k // 2]
                    q = (b >> 4) if k & 1 else (b & 0xF)
                    q = q - 16 if q & 8 else q
                else:
                    q = data[base + 1 + k]
                    q = q - 256 if q & 0x80 else q
                    q = q / 16.0
                cur[vi] += q * filt
                out[f + k][vi] = cur[vi]
        f += 16
        block += 1
    out = out[:nframes]
    return [normalize(v) if vl == 4 else v for v in out]


def slerp(a, b, t):
    d = sum(x * y for x, y in zip(a, b))
    if d < 0:  # take the short way round
        b, d = [-x for x in b], -d
    if d > 0.9995:
        return normalize([x + (y - x) * t for x, y in zip(a, b)])
    th = math.acos(min(1.0, d))
    sa, sb = math.sin((1 - t) * th), math.sin(t * th)
    return normalize([x * sa + y * sb for x, y in zip(a, b)])


def normalize(q):
    n = math.sqrt(sum(x * x for x in q)) or 1.0
    return [x / n for x in q]


def to_source(runtime):
    """runtime <W3DAnimation> (Channels/Timecoded|Delta) -> source-style <W3DAnimation>"""
    nframes = int(runtime.get('NumFrames'))
    src = ET.Element(runtime.tag, dict(runtime.attrib))
    chans = ET.SubElement(src, 'Channels')
    for ch in runtime.find('Channels') if runtime.find('Channels') is not None else []:
        frames = timecoded(ch, nframes) if ch.tag == 'Timecoded' else delta(ch, nframes)
        quat = ch.get('Type') == 'Orientation'
        out = ET.SubElement(chans, 'ChannelQuaternion' if quat else 'ChannelScalar',
                            {'Pivot': ch.get('Pivot'), 'Type': ch.get('Type'), 'FirstFrame': '0'})
        for v in frames:
            if quat:
                ET.SubElement(out, 'Frame', {k: '%.6f' % x for k, x in zip('XYZW', v)})
            else:
                ET.SubElement(out, 'Frame').text = '%.6f' % v[0]
    return src
