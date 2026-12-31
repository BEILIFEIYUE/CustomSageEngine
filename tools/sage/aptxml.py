"""aptxml.py -- CustomSageEngine (R7.2): compares apt.py's reading of an .apt file with an XML of the same file written by
apt2xml or AptEditor (the community's converters), field by field. Used to check the format notes, not by the game.

The two converters write some fields differently (apt2xml writes the placements' flags, AptEditor does not):
- colours: the file has ARGB (0xAARRGGBB). apt2xml writes its bytes from the top as red, green, blue, alpha (so its
  "red" is the alpha, "green" the red...); AptEditor writes the real red, green, blue and alpha.
- rectangles: the file has x0 y0 x1 y1. apt2xml writes a shape's as "top left bottom right" in that order (its "bottom"
  is the right edge); AptEditor's names are right (left = x0, top = y0, right = x1, bottom = y1), and both name the
  edit texts' and buttons' right.
"""
import re
import xml.etree.ElementTree as ET

BUTTON_FLAG_NAMES = {'ButtonStateUp': 1, 'ButtonStateOver': 2, 'ButtonStateDown': 4, 'ButtonStateHitTest': 8}


def load(path):
    text = open(path, 'rb').read().decode('utf-8', 'replace')
    text = re.sub(r'&(?!amp;|lt;|gt;|quot;|apos;|#)', '&amp;', text)   # (apt2xml writes a bare &)
    return ET.fromstring(text)


class Checker:
    def __init__(self):
        self.checked = 0
        self.failed = []

    def eq(self, where, what, a, b):
        self.checked += 1
        if isinstance(a, float) or isinstance(b, float):
            ok = abs(float(a) - float(b)) <= 1e-4 + 1e-5 * abs(float(b))
        else:
            ok = a == b
        if not ok:
            self.failed.append('%s: %s: file %r, XML %r' % (where, what, a, b))
        return ok


APT2XML = True   # (set by compare: which converter wrote the XML)


def color(e):
    r, g, b, a = (int(e.get(n)) for n in ('red', 'green', 'blue', 'alpha'))
    if APT2XML:
        return (r << 24) | (g << 16) | (b << 8) | a
    return (a << 24) | (r << 16) | (g << 8) | b


def frames_of(e):
    fr = e.find('frames')
    return [] if fr is None else fr.findall('frame')


def compare_frames(ck, where, frames, xframes):
    ck.eq(where, 'frames', len(frames), len(xframes))
    for f, (items, xf) in enumerate(zip(frames, xframes)):
        w = '%s frame %d' % (where, f)
        xitems = [x for x in xf if x.tag in ('action', 'placeobject', 'removeobject', 'framelabel', 'background',
                                            'initaction')]
        kinds = {'action': 'action', 'placeobject': 'place', 'removeobject': 'remove', 'framelabel': 'label',
                 'background': 'background', 'initaction': 'initaction'}
        ck.eq(w, 'items', [i['kind'] for i in items], [kinds[x.tag] for x in xitems])
        for it, x in zip(items, xitems):
            k = it['kind']
            if k == 'place':
                if x.get('flags') is not None:
                    ck.eq(w, 'place flags', it['flags'], int(x.get('flags')))
                ck.eq(w, 'place depth', it['depth'], int(x.get('depth')))
                ck.eq(w, 'place character', it['character'], int(x.get('character')))
                for n, v in zip(('rotm00', 'rotm01', 'rotm10', 'rotm11', 'tx', 'ty'), it['matrix']):
                    ck.eq(w, 'place ' + n, v, float(x.get(n)))
                ck.eq(w, 'place color', '%08x' % it['color'], '%08x' % color(x))
                ck.eq(w, 'place ratio', it['ratio'], float(x.get('ratio')))
                ck.eq(w, 'place clipdepth', it['clipdepth'], int(x.get('clipdepth')))
                ck.eq(w, 'place unknown', it['unknown'], int(x.get('unknown', '0')))
                po = x.find('poname')
                ck.eq(w, 'place name', it['name'], po.get('name') if po is not None else None)
                ca = x.find('clipactions')
                xev = [] if ca is None else ca.findall('clipaction')
                ck.eq(w, 'clipactions', [(e['flags'], e['key']) for e in it['clipactions']],
                      [(int(e.get('flags')), int(e.get('flags2'))) for e in xev])
            elif k == 'remove':
                ck.eq(w, 'remove depth', it['depth'], int(x.get('depth')))
            elif k == 'label':
                ck.eq(w, 'label', it['label'], x.get('label'))
                ck.eq(w, 'label frame', it['frame'], int(x.get('frame')))
            elif k == 'background':
                ck.eq(w, 'background', it['color'], int(x.get('color')) & 0xffffffff)
            elif k == 'initaction':
                ck.eq(w, 'initaction sprite', it['sprite'], int(x.get('sprite')))


def compare(apt, xml_path):
    global APT2XML
    root = load(xml_path)
    APT2XML = any(p.get('flags') is not None for p in root.iter('placeobject')) or root.find('.//placeobject') is None
    ck = Checker()
    mc = root.find('movieclip')
    m = apt.movie
    imp = mc.find('imports')
    ck.eq('movie', 'imports', [(i['character'], i['movie'], i['name']) for i in m['imports']],
          [(int(x.get('character')), x.get('movie'), x.get('name')) for x in (imp.findall('import') if imp is not None else [])])
    exp = mc.find('exports')
    ck.eq('movie', 'exports', [(e['character'], e['name']) for e in m['exports']],
          [(int(x.get('character')), x.get('name')) for x in (exp.findall('export') if exp is not None else [])])
    compare_frames(ck, 'movie', m['frames'], frames_of(mc))

    xchars = {}
    for x in root:
        if x.tag != 'movieclip' and x.get('id') is not None:
            xchars[int(x.get('id'))] = x
    ck.eq('characters', 'ids', sorted(apt.chars), sorted(xchars))
    tags = {'sprite': 'sprite', 'shape': 'shape', 'image': 'image', 'edittext': 'edittext', 'font': 'font',
            'button': 'button', 'empty': 'empty', 'morph': 'morph'}
    for cid in sorted(apt.chars):
        ch = apt.chars[cid]
        x = xchars.get(cid)
        if x is None:
            continue
        w = 'character %d' % cid
        if not ck.eq(w, 'kind', tags.get(ch['kind'], ch['kind']), x.tag):
            continue
        k = ch['kind']
        if k == 'sprite':
            compare_frames(ck, w, ch['frames'], frames_of(x))
        elif k == 'shape':
            names = ('top', 'left', 'bottom', 'right') if APT2XML else ('left', 'top', 'right', 'bottom')
            for n, v in zip(names, ch['bounds']):
                ck.eq(w, n, v, float(x.get(n)))
            ck.eq(w, 'geometry', ch['geometry'], int(x.get('geometry')))
        elif k == 'image':
            ck.eq(w, 'image', ch['image'], int(x.get('image')))
        elif k == 'font':
            ck.eq(w, 'name', ch['name'], x.get('name'))
        elif k == 'edittext':
            for n, v in zip(('left', 'top', 'right', 'bottom'), ch['bounds']):
                ck.eq(w, n, v, float(x.get(n)))
            ck.eq(w, 'font', ch['font'], int(x.get('font')))
            ck.eq(w, 'alignment', ch['align'], int(x.get('alignment')))
            ck.eq(w, 'color', '%08x' % ch['color'], '%08x' % color(x))
            ck.eq(w, 'height', ch['height'], float(x.get('height')))
            for n in ('readonly', 'multiline', 'wordwrap'):
                ck.eq(w, n, ch[n], int(x.get(n)))
            t = x.find('ettext')
            v = x.find('etvar')
            ck.eq(w, 'text', ch['text'] or '', t.get('text') if t is not None else '')
            ck.eq(w, 'variable', ch['variable'] or '', v.get('variable') if v is not None else '')
        elif k == 'button':
            for n, v in zip(('left', 'top', 'right', 'bottom'), ch['bounds']):
                ck.eq(w, n, v, float(x.get(n)))
            vx = x.find('vertexes')
            xv = [(float(v.get('x')), float(v.get('y'))) for v in (vx.findall('vertex') if vx is not None else [])]
            ck.eq(w, 'vertices', len(ch['vertices']), len(xv))
            for (a, b), (c, d) in zip(ch['vertices'], xv):
                ck.eq(w, 'vertex x', a, c)
                ck.eq(w, 'vertex y', b, d)
            tr = x.find('triangles')
            ck.eq(w, 'triangles', [tuple(t) for t in ch['triangles']],
                  [(int(t.get('v1')), int(t.get('v2')), int(t.get('v3'))) for t in (tr.findall('triangle') if tr is not None else [])])
            br = x.find('buttonrecords')
            xr = br.findall('buttonrecord') if br is not None else []
            ck.eq(w, 'records', len(ch['records']), len(xr))
            for r, e in zip(ch['records'], xr):
                flags = e.get('flags')
                if flags is None:
                    flags = sum(BUTTON_FLAG_NAMES.get(f.get('value'), 0) for f in e.findall('buttonflags'))
                ck.eq(w, 'record flags', r['flags'], int(flags))
                ck.eq(w, 'record character', r['character'], int(e.get('character')))
                ck.eq(w, 'record depth', r['depth'], int(e.get('depth')))
                for n, v in zip(('rotm00', 'rotm01', 'rotm10', 'rotm11', 'tx', 'ty'), r['matrix']):
                    ck.eq(w, 'record ' + n, v, float(e.get(n)))
            ba = x.find('buttonactions')
            ck.eq(w, 'actions', len(ch['actions']), len(ba.findall('buttonaction')) if ba is not None else 0)
    for f in ck.failed[:40]:
        print('DIFF', f)
    print('%d checked, %d different' % (ck.checked, len(ck.failed)))
    return 1 if ck.failed else 0
