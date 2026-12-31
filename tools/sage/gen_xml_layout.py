"""Generate the compiled layout of a SAGE game's "Xml"-group asset types, as tables for Sage::XmlView.

  python gen_xml_layout.py --game cc3 --schemas <CC3 SDK Schemas> \\
      --out EngineCore/GameEngine/Source/Common/System/SageXmlLayout_CC3.inl
  (--game kw: SageXmlLayout_KW.inl; --game cc4: SageXmlLayout_CC4.inl)

Command & Conquer 3 and Kane's Wrath (manifest version 5) compile every asset type -- GameObject, WeaponTemplate and
ArmorTemplate included -- as a plain structure laid out from the XSD (the rules: xmldecode.py and decode.RULES_V5).
Tiberian Twilight (CC4) has Red Alert 3's Tokenized GameObject, WeaponTemplate and ArmorTemplate (Common/SageTokenized.h)
and lays the other types out by its own rules (decode.RULES_CC4); those others are described.
This writes, for every type the game's asset types reach, where each field is and how it is stored, and the names of
the enumerations and bit flags they use (EngineCore/GameEngine/Include/Common/SageXmlView.h), so the engine reads those
assets by field name. Only the format: no data of the game.

Compared with tools/ra3/gen_ai_layout.py (Red Alert 3's AI assets) the version-5 rules are in the layout itself:
 - an object of a polymorphic root type has 0 in its type slot: the options of a polymorphic field get one with
   type hash 0 (the root type);
 - a polymorphic list whose array is not a relocation holds the items by value: XF_POLY_LIST fields carry the
   declared type (XmlField::type) so the reader can step through them.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import decode  # noqa: E402
from xsd import Schema, XS, XAS, local  # noqa: E402
from xmldecode import XmlDecoder, RUNTIME_TYPES, EMBEDDED_FILE_TYPES  # noqa: E402
from sagehash import sage_hash  # noqa: E402

# game -> decode.GAME_VERSION (manifest version, game: picks the format rules, decode.rule)
GAMES = {'ra3': (6, None), 'uprising': (7, None), 'cc3': (5, None), 'kw': (5, None), 'cc4': (7, 'cc4')}
ASSET_BASES = ('BaseAssetType', 'BaseInheritableAsset')
# asset types the engine reads in other ways (models, textures, audio files: SageW3D, SageAudio) or that are not
# plain structures (the terrain texture atlas)
EXCLUDE = {'W3DMesh', 'W3DContainer', 'W3DHierarchy', 'W3DAnimation', 'W3DCollisionBox', 'Texture', 'AudioFile',
           'TerrainTextureAtlas', 'OnDemandTexture', 'StringHashTable', 'AptAptData', 'AptConstData',
           'AptDatData', 'AptGeometryData'}

VALUE = {'real': 'XV_REAL', 'velocity': 'XV_VELOCITY', 'angle': 'XV_ANGLE', 'time': 'XV_TIME', 'percent': 'XV_PERCENT',
         'int': 'XV_INT', 'uint': 'XV_UINT', 'bool': 'XV_BOOL', 'byte': 'XV_BYTE', 'ushort': 'XV_USHORT',
         'short': 'XV_SHORT', 'hash': 'XV_HASH', 'weakref': 'XV_WEAKREF', 'ref': 'XV_REF', 'string': 'XV_STRING',
         'enum': 'XV_ENUM', 'flags': 'XV_FLAGS', 'list': 'XV_LIST'}


class _NoStream:
    manifest = None
    names = {}


class Gen:
    def __init__(self, schemas, game):
        decode.GAME_VERSION['manifest'], decode.GAME_VERSION['game'] = GAMES[game]
        self.S = Schema(schemas)
        self.dec = XmlDecoder(self.S, _NoStream())
        self.T = self.dec.T
        self.types, self.index, self.queue = [], {}, []
        self.enums, self.enum_index = [], {}
        self.subtypes = {}
        self.skipped = []

    def asset_types(self):
        out = []
        for n in sorted(self.S.complex):
            chain = [c for c, _ in self.S.chain(n)]
            if chain and chain[0] in ASSET_BASES and n not in ASSET_BASES and n not in EXCLUDE and \
                    not (decode.GAME_VERSION['manifest'] != 5 and n in decode.TOKENIZED) and \
                    not (decode.rule('embedded_file') and n in EMBEDDED_FILE_TYPES) and \
                    not n.endswith('Runtime'):
                out.append(n)
        return out

    def is_root_poly(self, t):
        return t in self.S.complex and self.S.complex[t].get(XAS + 'isPolymorphic') == 'true'

    def subtypes_of(self, t):
        if not self.subtypes:
            for n in list(self.S.complex):
                for base, _ in self.S.chain(n):
                    self.subtypes.setdefault(base, []).append(n)
        return sorted(set(self.subtypes.get(t, [t])))

    def type_id(self, t):
        if t not in self.index:
            self.index[t] = len(self.types)
            self.types.append(t)
            self.queue.append(t)
        return self.index[t]

    def enum_id(self, simple):
        if simple not in self.enum_index:
            kind, info = self.T.kind(simple)
            self.enum_index[simple] = len(self.enums)
            self.enums.append((simple, kind, info))
        return self.enum_index[simple]

    def value(self, simple):
        kind, info = self.T.kind(simple)
        if kind not in VALUE:
            raise ValueError('simple type %s: kind %s' % (simple, kind))
        if kind in ('enum', 'flags'):
            return VALUE[kind], self.enum_id(simple), 0, 'XV_NONE'
        if kind == 'list':
            ik, _ = self.T.kind(info)
            if ik not in VALUE or ik in ('list', 'flags'):
                raise ValueError('list of %s (%s)' % (info, ik))
            isize, _ = self.dec.simple_size(info)
            return VALUE[kind], self.enum_id(info) if ik == 'enum' else -1, isize, VALUE[ik]
        return VALUE[kind], -1, 0, 'XV_NONE'

    def element_name(self, declared, concrete, default):
        for e in self.S.complex.get(declared, XS).iter(XS + 'element') if declared in self.S.complex else ():
            if local(e.get('type')) == concrete:
                return e.get('name')
        return default

    def options_for_poly(self, declared, fname):
        """the concrete types a pointer to `declared` may hold (xmldecode.poly), with their element names"""
        if self.dec.has_choice(declared):
            cands = []
            for e in self.S.complex[declared].iter(XS + 'element'):
                et = local(e.get('type'))
                if et is None:
                    raise ValueError('anonymous choice type in %s' % declared)
                cands.append(et)
        else:
            cands = self.subtypes_of(declared)
        out = [(sage_hash(c), self.type_id(c), self.element_name(declared, c, fname))
               for c in cands if c in self.S.complex]
        if decode.rule('poly_root0'):
            # (version 5) an object of the polymorphic root type itself has 0 in its type slot
            roots = [c for c in [declared] + [local(e.get('type')) for e in self.S.complex[declared].iter(XS + 'element')]
                     if self.is_root_poly(c)]
            if roots:
                out.append((0, self.type_id(roots[0]), self.element_name(declared, roots[0], fname)))
        return out

    def options_for_choice(self, node):
        out = []
        types = []
        for e in node.iter(XS + 'element'):
            et = local(e.get('type'))
            if et is None or et not in self.S.complex:
                raise ValueError('choice element %s: type %s' % (e.get('name'), et))
            out.append((sage_hash(et), self.type_id(et), e.get('name')))
            types.append((et, e.get('name')))
        if decode.rule('poly_root0'):
            roots = [(t, n) for t, n in types if self.is_root_poly(t)]
            if roots:
                out.append((0, self.type_id(roots[0][0]), roots[0][1]))
        return out

    def field(self, f):
        d = {'name': f.name, 'offset': f.offset, 'value': 'XV_NONE', 'enum': -1, 'type': -1, 'isize': 0,
             'ikind': 'XV_NONE', 'options': []}
        if f.kind in ('header', 'typehash'):
            return None
        if f.kind == 'vertexdata':
            raise ValueError('vertex data')
        if f.kind in ('attribute', 'text'):
            d['kind'] = {'attribute': 'XF_ATTR_PTR' if f.mode == 'pointer' else 'XF_ATTR', 'text': 'XF_TEXT'}[f.kind]
            d['value'], d['enum'], d['isize'], d['ikind'] = self.value(f.type)
            return d
        if f.kind == 'refchoice':
            d['kind'] = 'XF_REFCHOICE'
            d['options'] = [(h, -1, n) for h, n in sorted(self.dec.ref_choice(f.type).items())]
            return d
        if f.kind == 'choice':
            d['kind'] = 'XF_CHOICE'
            d['options'] = self.options_for_choice(f.node)
            return d
        if f.kind == 'choicelist':
            d['kind'] = 'XF_CHOICELIST_PTR' if f.mode == 'pointer' else 'XF_CHOICELIST'
            d['options'] = self.options_for_choice(f.node)
            return d
        assert f.kind == 'element', f.kind
        t = f.type
        if t in self.S.complex:
            if f.mode in ('list', 'pointer') and self.dec.by_pointer(t):
                d['kind'] = 'XF_POLY_LIST' if f.mode == 'list' else (
                    'XF_POLY_WRAPPED' if self.dec.has_choice(t) else 'XF_POLY_PTR')
                d['options'] = self.options_for_poly(t, f.name)
                if f.mode == 'list' and decode.rule('poly_byvalue'):
                    d['type'] = self.type_id(t)     # (items by value when the array holds no pointers)
                return d
            d['kind'] = {'list': 'XF_STRUCT_LIST', 'pointer': 'XF_STRUCT_PTR', 'inline': 'XF_STRUCT'}[f.mode]
            d['type'] = self.type_id(t)
            return d
        d['kind'] = {'list': 'XF_SIMPLE_LIST', 'pointer': 'XF_SIMPLE_PTR', 'inline': 'XF_SIMPLE'}[f.mode]
        d['value'], d['enum'], d['isize'], d['ikind'] = self.value(t)
        if d['kind'] == 'XF_SIMPLE_LIST':
            d['isize'], _ = self.dec.simple_size(t)
        return d

    def run(self, roots):
        for r in roots:
            self.type_id(r)
        self.layouts = {}
        while self.queue:
            t = self.queue.pop(0)
            try:
                # (an asset type compiled into a run-time form: CC4's PathMusicEvent; xmldecode.RUNTIME_TYPES)
                fields, size, _ = self.dec.layout(RUNTIME_TYPES.get(t, t) if t in roots else t)
                rows = []
                for f in fields:
                    x = self.field(f)
                    if x is not None:
                        rows.append(x)
            except Exception as e:      # noqa: BLE001 -- a type the tables cannot describe: left empty, reported
                self.skipped.append((t, '%s: %s' % (type(e).__name__, e)))
                fields, size, rows = [], 0, []
            self.layouts[t] = (size, rows)


def c_str(s):
    return '"%s"' % s.replace('\\', '\\\\').replace('"', '\\"')


def write(g, out, namespace, game, roots):
    L = ['// GENERATED by tools/sage/gen_xml_layout.py --game %s from the SDK schemas. Do not edit.' % game,
         '// The compiled layout of the game\'s "Xml"-group asset types, for Sage::XmlView (Common/SageXmlView.h).',
         '// %d types (%d asset types), %d enumerations.' % (len(g.types), len(roots), len(g.enums))]
    for t, why in g.skipped:
        L.append('// not described (left empty): %s (%s)' % (t, why))
    L += ['', 'namespace %s' % namespace, '{', '', 'using namespace Sage;', '', 'static const XmlEnumName s_enumNames[] = {']
    enum_rows, pos = [], 0
    for simple, kind, info in g.enums:
        items = sorted(info.items())
        enum_rows.append((simple, kind, pos, len(items), 'ALL' in info.values(), sum(1 for k in info if k >= 0)))
        L += ['\t{%d, %s},' % (v, c_str(n)) for v, n in items]
        pos += len(items)
    if pos == 0:
        L.append('\t{0, ""},')
    L += ['};', '', 'static const XmlEnum s_enums[] = {']
    L += ['\t{%s, %s, %d, %d, %s, %d},' % (c_str(s), 'true' if k == 'flags' else 'false', fi, c,
                                           'true' if a else 'false', nn) for s, k, fi, c, a, nn in enum_rows]
    if not enum_rows:
        L.append('\t{"", false, 0, 0, false, 0},')
    L += ['};', '', 'static const XmlOption s_options[] = {']
    opt_pos = 0
    for t in g.types:
        for d in g.layouts[t][1]:
            d['ofirst'] = opt_pos
            for h, ti, n in d['options']:
                L.append('\t{0x%08Xu, %d, %s},' % (h, ti, c_str(n)))
                opt_pos += 1
    if opt_pos == 0:
        L.append('\t{0, -1, ""},')
    L += ['};', '', 'static const XmlField s_fields[] = {']
    fpos, type_rows = 0, []
    for t in g.types:
        size, fields = g.layouts[t]
        type_rows.append((t, size, fpos, len(fields)))
        for d in fields:
            L.append('\t{%s, %d, %s, %s, %d, %d, %d, %s, %d, %d},' % (
                c_str(d['name']), d['offset'], d['kind'], d['value'], d['enum'], d['type'], d['isize'], d['ikind'],
                d['ofirst'], len(d['options'])))
            fpos += 1
    if fpos == 0:
        L.append('\t{"", 0, XF_ATTR, XV_NONE, -1, -1, 0, XV_NONE, 0, 0},')
    L += ['};', '', 'static const XmlType s_types[] = {']
    L += ['\t{%s, 0x%08Xu, %d, %d, %d},' % (c_str(t), sage_hash(t), size, first, count)
          for t, size, first, count in type_rows]
    L += ['};', '', 'static const XmlLayout s_layout = {s_types, %d, s_fields, s_options, s_enums, %d, s_enumNames};'
          % (len(type_rows), len(enum_rows)), '', '} // namespace %s' % namespace, '']
    with open(out, 'w', newline='\n') as f:
        f.write('\n'.join(L))
    return fpos, opt_pos


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--game', required=True, choices=sorted(GAMES))
    ap.add_argument('--schemas', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--namespace', help='default: SageXmlLayout_<GAME>')
    ap.add_argument('--roots', help='comma-separated asset types (default: every asset type of the schemas)')
    args = ap.parse_args()
    g = Gen(args.schemas, args.game)
    roots = args.roots.split(',') if args.roots else g.asset_types()
    g.run(roots)
    fields, options = write(g, args.out, args.namespace or 'SageXmlLayout_' + args.game.upper(), args.game, roots)
    print('%s: %d asset types, %d types, %d fields, %d options, %d enumerations; %d types not described'
          % (args.game, len(roots), len(g.types), fields, options, len(g.enums), len(g.skipped)))
    for t, why in g.skipped:
        print('  not described: %s (%s)' % (t, why))


if __name__ == '__main__':
    main()
