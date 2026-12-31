"""Generate RA3AILayout.inl: the compiled layout of Red Alert 3's skirmish AI assets (R8.1).

  python tools/ra3/gen_ai_layout.py --schemas <SDK Schemas dir> \
      --out EngineCore/GameEngine/Source/GameLogic/AI/RA3AILayout.inl

The AI assets are "Xml"-group types: plain structures laid out from the XSD (tools/sage/xmldecode.py has
the rules). This writes, for every type the AI's root assets reach, where each of its fields is and how
it is stored, and the names of the enumerations and bit flags they use, as tables for Sage::XmlView
(EngineCore/GameEngine/Include/Common/SageXmlView.h). Only the format: no data of the game.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sage'))

from xsd import Schema, XS, local  # noqa: E402
from xmldecode import XmlDecoder  # noqa: E402
from sagehash import sage_hash  # noqa: E402

ROOTS = ['AIPersonalityDefinition', 'AIStrategicStateDefinition', 'AIBuildStateDefinition', 'AIBudgetStateDefinition',
         'AIStrategicStateName', 'AIMicroManagerData', 'AITargetingHeuristic', 'SkirmishOpeningMove', 'ArmyDefinition',
         'AIData', 'LogicCommand', 'LogicCommandSet']

# simple value kinds (decode.py SimpleTypes) -> Sage::XmlValue
VALUE = {'real': 'XV_REAL', 'velocity': 'XV_VELOCITY', 'angle': 'XV_ANGLE', 'time': 'XV_TIME', 'percent': 'XV_PERCENT',
         'int': 'XV_INT', 'uint': 'XV_UINT', 'bool': 'XV_BOOL', 'byte': 'XV_BYTE', 'ushort': 'XV_USHORT',
         'short': 'XV_SHORT', 'hash': 'XV_HASH', 'weakref': 'XV_WEAKREF', 'ref': 'XV_REF', 'string': 'XV_STRING',
         'enum': 'XV_ENUM', 'flags': 'XV_FLAGS', 'list': 'XV_LIST'}


def fix_optional_defaults(schema):
    """An attribute declared use="optional" with a default is stored inline, like a required one (the stream's
    relocations say so: AITargetingHeuristic's SortType at +8 is not a pointer); xmldecode.py puts every optional
    attribute behind a pointer. The schema in memory is changed to say so (tools/sage is left as it is)."""
    for c in list(schema.complex.values()):
        for a in c.iter(XS + 'attribute'):
            if a.get('use') == 'optional' and a.get('default') is not None:
                del a.attrib['use']


class _NoStream:
    manifest = None
    names = {}


class Gen:
    def __init__(self, schemas):
        self.S = Schema(schemas)
        fix_optional_defaults(self.S)
        self.dec = XmlDecoder(self.S, _NoStream())
        self.T = self.dec.T
        self.types = []          # names, in order
        self.index = {}
        self.enums = []          # simple type names
        self.enum_index = {}
        self.queue = []
        self.subtypes = {}

    def subtypes_of(self, t):
        """t and every type derived from it (the concrete type of a polymorphic object)"""
        if not self.subtypes:
            for n in self.S.complex:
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
        kind, info = self.T.kind(simple)
        key = simple
        if key not in self.enum_index:
            self.enum_index[key] = len(self.enums)
            self.enums.append((simple, kind, info))
        return self.enum_index[key]

    def value(self, simple):
        """-> (value kind, extra): extra = enum index; for a list: (item kind, item size, item enum)"""
        kind, info = self.T.kind(simple)
        if kind not in VALUE:
            raise ValueError('simple type %s: kind %s' % (simple, kind))
        if kind in ('enum', 'flags'):
            return VALUE[kind], self.enum_id(simple), 0, -1
        if kind == 'list':
            ik, iinfo = self.T.kind(info)
            if ik not in VALUE or ik in ('list', 'flags'):
                raise ValueError('list of %s (%s)' % (info, ik))
            isize, _ = self.dec.simple_size(info)
            return VALUE[kind], self.enum_id(info) if ik == 'enum' else -1, isize, VALUE[ik]
        return VALUE[kind], -1, 0, -1

    def options_for_poly(self, declared, fname):
        """concrete types a pointer to `declared` may hold, each with its element name (xmldecode.poly)"""
        out = []
        if self.dec.has_choice(declared):
            cands = []
            for e in self.S.complex[declared].iter(XS + 'element'):
                et = local(e.get('type'))
                if et is None and e.find(XS + 'complexType') is not None:
                    raise ValueError('anonymous choice type in %s' % declared)
                cands.append(et)
        else:
            cands = self.subtypes_of(declared)
        for c in cands:
            if c not in self.S.complex:
                continue
            ename = fname
            for e in self.S.complex[declared].iter(XS + 'element'):
                if local(e.get('type')) == c:
                    ename = e.get('name')
            out.append((sage_hash(c), self.type_id(c), ename))
        return out

    def options_for_choice(self, node):
        out = []
        for e in node.iter(XS + 'element'):
            et = local(e.get('type'))
            if et is None or et not in self.S.complex:
                raise ValueError('choice element %s: type %s' % (e.get('name'), et))
            out.append((sage_hash(et), self.type_id(et), e.get('name')))
        return out

    def field(self, f):
        """-> dict for one field (xmldecode.XmlDecoder.struct / element)"""
        d = {'name': f.name, 'offset': f.offset, 'value': 'XV_NONE', 'enum': -1, 'type': -1, 'isize': 0,
             'ikind': 'XV_NONE', 'options': []}
        if f.kind in ('header', 'typehash'):
            return None
        if f.kind == 'attribute':
            d['kind'] = 'XF_ATTR_PTR' if f.mode == 'pointer' else 'XF_ATTR'
            d['value'], d['enum'], d['isize'], ik = self.value(f.type)
            d['ikind'] = ik if ik != -1 else 'XV_NONE'
            return d
        if f.kind == 'text':
            d['kind'] = 'XF_TEXT'
            d['value'], d['enum'], d['isize'], ik = self.value(f.type)
            d['ikind'] = ik if ik != -1 else 'XV_NONE'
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
                return d
            d['kind'] = {'list': 'XF_STRUCT_LIST', 'pointer': 'XF_STRUCT_PTR', 'inline': 'XF_STRUCT'}[f.mode]
            d['type'] = self.type_id(t)
            return d
        d['kind'] = {'list': 'XF_SIMPLE_LIST', 'pointer': 'XF_SIMPLE_PTR', 'inline': 'XF_SIMPLE'}[f.mode]
        d['value'], d['enum'], d['isize'], ik = self.value(t)
        d['ikind'] = ik if ik != -1 else 'XV_NONE'
        if d['kind'] == 'XF_SIMPLE_LIST':
            d['isize'], _ = self.dec.simple_size(t)
        return d

    def run(self):
        for r in ROOTS:
            self.type_id(r)
        self.layouts = {}
        while self.queue:
            t = self.queue.pop(0)
            fields, size, _ = self.dec.layout(t)
            self.layouts[t] = (size, [x for x in (self.field(f) for f in fields) if x is not None])


def c_str(s):
    return '"%s"' % s.replace('\\', '\\\\').replace('"', '\\"')


def write(g, out, schemas):
    L = []
    L.append('// GENERATED by tools/ra3/gen_ai_layout.py from the RA3 SDK schemas. Do not edit.')
    L.append('// The compiled layout of the skirmish AI\'s assets (R8.1): for Sage::XmlView (Common/SageXmlView.h).')
    L.append('// %d types, %d enumerations; roots: %s.' % (len(g.types), len(g.enums), ', '.join(ROOTS)))
    L.append('')
    L.append('namespace RA3AILayout')
    L.append('{')
    L.append('')
    L.append('using namespace Sage;')
    L.append('')
    # enum names
    L.append('static const XmlEnumName s_enumNames[] = {')
    enum_rows = []
    pos = 0
    for simple, kind, info in g.enums:
        items = sorted(info.items())
        has_all = 'ALL' in info.values()
        enum_rows.append((simple, kind, pos, len(items), has_all, sum(1 for k in info if k >= 0)))
        for v, n in items:
            L.append('\t{%d, %s},' % (v, c_str(n)))
        pos += len(items)
    if pos == 0:
        L.append('\t{0, ""},')
    L.append('};')
    L.append('')
    L.append('static const XmlEnum s_enums[] = {')
    for simple, kind, first, count, has_all, nonneg in enum_rows:
        L.append('\t{%s, %s, %d, %d, %s, %d},' % (c_str(simple), 'true' if kind == 'flags' else 'false', first, count,
                                                 'true' if has_all else 'false', nonneg))
    L.append('};')
    L.append('')
    # options
    L.append('static const XmlOption s_options[] = {')
    opt_pos = 0
    field_rows = []
    for t in g.types:
        size, fields = g.layouts[t]
        for d in fields:
            d['ofirst'] = opt_pos
            for h, ti, n in d['options']:
                L.append('\t{0x%08Xu, %d, %s},' % (h, ti, c_str(n)))
                opt_pos += 1
    if opt_pos == 0:
        L.append('\t{0, -1, ""},')
    L.append('};')
    L.append('')
    L.append('static const XmlField s_fields[] = {')
    fpos = 0
    type_rows = []
    for t in g.types:
        size, fields = g.layouts[t]
        type_rows.append((t, size, fpos, len(fields)))
        L.append('\t// %s' % t)
        for d in fields:
            L.append('\t{%s, %d, %s, %s, %d, %d, %d, %s, %d, %d},' % (
                c_str(d['name']), d['offset'], d['kind'], d['value'], d['enum'], d['type'], d['isize'], d['ikind'],
                d['ofirst'], len(d['options'])))
            fpos += 1
    L.append('};')
    L.append('')
    L.append('static const XmlType s_types[] = {')
    for t, size, first, count in type_rows:
        L.append('\t{%s, 0x%08Xu, %d, %d, %d},' % (c_str(t), sage_hash(t), size, first, count))
    L.append('};')
    L.append('')
    L.append('static const XmlLayout s_layout = {s_types, %d, s_fields, s_options, s_enums, %d, s_enumNames};'
             % (len(type_rows), len(enum_rows)))
    L.append('')
    L.append('} // namespace RA3AILayout')
    L.append('')
    with open(out, 'w', newline='\n') as f:
        f.write('\n'.join(L))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--schemas', required=True)
    ap.add_argument('--out', required=True)
    args = ap.parse_args()
    g = Gen(args.schemas)
    g.run()
    write(g, args.out, args.schemas)
    print('%d types, %d fields, %d enumerations' % (len(g.types), sum(len(g.layouts[t][1]) for t in g.types),
                                                    len(g.enums)))


if __name__ == '__main__':
    main()
