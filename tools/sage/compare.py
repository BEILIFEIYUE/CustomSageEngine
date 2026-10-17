"""Compare decoded assets with the mod's source XML, field by field.

Children with the same tag are matched by best agreement, not by position (the compiler may
reorder list items). Values written as "=$CONSTANT" and xi:include elements in the source cannot
be checked and are counted separately.
"""
import glob
import math
import os
import re
import xml.etree.ElementTree as ET

from sagehash import sage_hash

NS = '{uri:ea.com:eala:asset}'


def _num(s):
    s = s.strip()
    unit = ''
    if s.endswith('ms'):
        try:
            return float(s[:-2]) / 1000, 's'
        except ValueError:
            return None
    if s and s[-1] in 'sdr%':
        unit, s = s[-1], s[:-1]
    try:
        v = float(s)
    except ValueError:
        return None
    if unit == 'r':
        v, unit = math.degrees(v), 'd'
    return v, unit


def _hash_equal(name, decoded):
    """decoded value is an unresolved hash: compare against the hash of the source name"""
    if re.fullmatch(r'0x[0-9A-F]{8}', decoded):
        h = int(decoded, 16)
        return h in (sage_hash(name), sage_hash(name.lower()))
    return False


ANIM_TOLERANCE = 0.03  # animations are compressed lossily (rotation keys, adaptive delta)


def same(a, b, path=''):
    if '/Channels/' in path:
        na, nb = _num(a), _num(b)
        if na and nb:
            return abs(na[0] - nb[0]) <= max(ANIM_TOLERANCE, 0.01 * abs(na[0]))
    if a == b or a.lower() == b.lower():  # names are case-insensitive (instance ids)
        return True
    if re.fullmatch(r'[A-Za-z]+:\S+', a) and not re.fullmatch(r'[A-Za-z]+:\S+', b):
        a = a.split(':', 1)[1]  # "AudioEvent:Name" style references
        if a == b:
            return True
    if _hash_equal(a, b):
        return True
    if len(a.split()) > 1 and len(a.split()) == len(b.split()) and \
            all(x == y or _hash_equal(x, y) for x, y in zip(a.split(), b.split())):
        return True
    na, nb = _num(a), _num(b)
    if na and nb:
        return abs(na[0] - nb[0]) <= 1e-3 * max(1, abs(na[0])) and (na[1] == nb[1] or not na[1] or not nb[1])
    if a.lower() in ('true', 'false') or b.lower() in ('true', 'false'):
        return a.lower() == b.lower()
    return set(a.split()) == set(b.split())


def walk(src, dec, path, out):
    if dec is not None and all(k in src.attrib and k in dec.attrib for k in 'XYZW'):
        # a quaternion: q and -q are the same rotation
        try:
            if sum(float(src.get(k)) * float(dec.get(k)) for k in 'XYZW') < 0:
                dec = ET.Element(dec.tag, {k: str(-float(dec.get(k))) if k in 'XYZW' else v
                                           for k, v in dec.attrib.items()})
        except ValueError:
            pass
    for k, v in src.attrib.items():
        if k in ('id', 'inheritFrom') or k.startswith('{'):
            continue
        p = path + '@' + k
        if v.startswith('='):
            out.append(('CONST', p, v, None))
            continue
        dv = dec.get(k) if dec is not None else None
        if dv is not None and v.split() and all(re.fullmatch(r'[+-][A-Za-z_][A-Za-z0-9_]*', x) for x in v.split()):
            # inherited bit list edited with +FLAG / -FLAG: check the edits are applied
            have = set(dv.split())
            ok = all((x[1:] in have) == (x[0] == '+') for x in v.split())
            out.append(('OK' if ok else 'DIFF', p, v, dv))
            continue
        if dv is None:
            out.append(('OK' if v == '' else 'MISSING', p, v, None))
        elif k == 'Weight' and _num(v) and _num(dv) and abs(_num(v)[0] - _num(dv)[0]) <= 0.5 / 255 + 1e-6:
            out.append(('OK', p, v, dv))  # bone weights are stored as bytes (x/255)
        else:
            out.append(('OK' if same(v, dv, p) else 'DIFF', p, v, dv))
    taken = set()
    # long runs of same-tag children (vertices, triangles...) are matched by position
    positional = {}
    if dec is not None:
        counts = {}
        for ch in src:
            if isinstance(ch.tag, str):
                counts[ch.tag] = counts.get(ch.tag, 0) + 1
        for tag, c in counts.items():
            if c > 16:
                positional[tag[len(NS):]] = iter([x for x in dec if x.tag == tag[len(NS):]])
    for ch in src:
        if not isinstance(ch.tag, str):
            continue
        if not ch.tag.startswith(NS):
            out.append(('INCLUDE', path + '/' + ch.tag, ch.get('href'), None))
            continue
        tag = ch.tag[len(NS):]
        if any(k.endswith('}joinAction') and v == 'Remove' for k, v in ch.attrib.items()):
            continue  # removes an inherited module; nothing to find in the output
        if tag in positional:
            dn = next(positional[tag], None)
            p = path + '/' + tag
            if ch.text and ch.text.strip() and len(ch) == 0:
                dv = dn.text if dn is not None else None
                out.append(('OK' if dv is not None and same(ch.text.strip(), dv, p) else 'DIFF', p, ch.text.strip(), dv))
            else:
                if dn is None:
                    out.append(('MISSING', p, '<element>', None))
                walk(ch, dn, p, out)
            continue
        cands = [x for x in (dec if dec is not None else []) if x.tag == tag and id(x) not in taken]

        def score(x):
            o = []
            walk(ch, x, '', o)
            return sum(1 for r in o if r[0] == 'OK') - sum(1 for r in o if r[0] in ('DIFF', 'MISSING'))

        dn = max(cands, key=score) if cands else None
        if dn is not None:
            taken.add(id(dn))
        p = path + '/' + tag
        if dn is None and len(ch) == 0 and not (ch.text or '').strip() and \
                not [k for k in ch.attrib if not k.startswith('{') and k != 'id']:
            continue  # an empty element carries no data
        if ch.text and ch.text.strip() and len(ch) == 0:
            dv = dn.text if dn is not None else None
            out.append(('OK' if dv is not None and same(ch.text.strip(), dv, p) else 'DIFF', p, ch.text.strip(), dv))
        else:
            if dn is None:
                out.append(('MISSING', p, '<element>', None))
            walk(ch, dn, p, out)


def load_sources(folder):
    src = {}
    for p in glob.glob(os.path.join(folder, '**', '*.xml'), recursive=True) + \
            glob.glob(os.path.join(folder, '**', '*.w3x'), recursive=True):
        try:
            root = ET.parse(p).getroot()
        except ET.ParseError:
            continue
        for c in root:
            if isinstance(c.tag, str) and c.get('id'):
                # the same id can be declared in several files (old copies, includes): keep all
                src.setdefault((c.tag.replace(NS, ''), c.get('id')), []).append(c)
    return src


def compare_all(dec, source_dir, asset_names, verbose=False):
    src = load_sources(source_dir)
    total = dict(OK=0, DIFF=0, MISSING=0, CONST=0, INCLUDE=0)
    clean = True
    for name in asset_names:
        t, _, i = name.partition(':')
        if (t, i) not in src:
            print('%s: no source XML found' % name)
            continue
        out = []
        try:
            decoded = dec.decode(name)
        except Exception as e:  # keep going; report the asset as failed
            print('%-45s FAILED: %s: %s' % (name, type(e).__name__, e))
            clean = False
            continue
        best = None
        for cand in src[(t, i)]:
            o = []
            walk(cand, decoded, '', o)
            score = sum(1 for r in o if r[0] == 'OK') - sum(1 for r in o if r[0] in ('DIFF', 'MISSING'))
            if best is None or score > best[0]:
                best = (score, o)
        out = best[1]
        c = {k: sum(1 for o in out if o[0] == k) for k in total}
        for k in total:
            total[k] += c[k]
        print('%-45s ok %4d  diff %3d  missing %3d  (constants %d, includes %d, warnings %d)'
              % (name, c['OK'], c['DIFF'], c['MISSING'], c['CONST'], c['INCLUDE'], len(set(dec.warn))))
        for o in out:
            if o[0] in ('DIFF', 'MISSING') or (verbose and o[0] != 'OK'):
                print('    %-8s %s  source=%r decoded=%r' % o)
        clean = clean and c['DIFF'] == 0 and c['MISSING'] == 0
    print('TOTAL ok %(OK)d  diff %(DIFF)d  missing %(MISSING)d  constants %(CONST)d  includes %(INCLUDE)d' % total)
    return clean
