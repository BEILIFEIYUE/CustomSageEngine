"""Decoder for RA3 "Xml" group assets (everything that is not Tokenized).

These are plain C structures laid out from the XSD. Layout rules (checked against the
relocation table, which lists every pointer in an instance):

* An asset starts with a 4-byte header (from BaseAssetType). A polymorphic object starts with
  the hash of its concrete type name (4 bytes).
* Then, for each type from the root base down: its attributes in order, then its elements in order.
  Pipeline-only attributes (xas:pipelineOnly) are not stored.
* Attributes declared use="optional" are stored behind a pointer (null = not set).
* Sizes: float/int/enum/reference 4, bool/byte 1, string {length, pointer} 8,
  bit flags 4 per 32 values, simple list {count, pointer} 8. Natural alignment.
* Elements: repeated (maxOccurs > 1) -> {count, pointer to array}; optional (minOccurs = 0) or
  polymorphic -> pointer; required -> inline; by-value types -> inline.
"""
import struct
import xml.etree.ElementTree as ET

from sagehash import sage_hash
from xsd import XS, XAS, local
from decode import SimpleTypes, SIZES
from w3dmesh import VERTEX_ELEMENTS, decode_vertex_data
from w3danim import to_source

ASSET_BASES = ('BaseAssetType', 'BaseInheritableAsset')
RUNTIME_TYPES = {'W3DAnimation': 'W3DAnimationRuntime'}


class Field:
    __slots__ = ('name', 'kind', 'type', 'offset', 'size', 'align', 'mode', 'node')

    def __init__(self, name, kind, typ, size, align, mode, node):
        self.name, self.kind, self.type, self.size, self.align, self.mode, self.node = \
            name, kind, typ, size, align, mode, node
        self.offset = 0


class XmlDecoder:
    def __init__(self, schema, stream, names=None):
        self.S = schema
        self.T = SimpleTypes(schema)
        self.st = stream
        self.m = stream.manifest
        self.names = names or {}
        self.warn = []
        self.keep_runtime = False  # W3DAnimation: True = output the compiled channels as stored
        self._layouts = {}
        self._type_by_hash = {sage_hash(t): t for t in schema.complex}

    # ---- layout --------------------------------------------------------------------------
    def is_polymorphic(self, typ):
        for t, _ in self.S.chain(typ):
            if self.S.complex[t].get(XAS + 'isPolymorphic') == 'true':
                return True
        return False

    def has_choice(self, typ):
        """the type's own content is a choice (not a choice nested in an inline child type)"""
        if typ not in self.S.complex:
            return False
        for ch in self.S.complex[typ]:
            if ch.tag == XS + 'choice':
                return True
            if ch.tag == XS + 'sequence' and len(list(ch)) == 1 and ch[0].tag == XS + 'choice':
                return True
        return False

    def choice_list_type(self, typ):
        """a type that is just a repeated choice (module lists, nugget lists)"""
        if typ not in self.S.complex:
            return None
        ch = self.S.complex[typ].find(XS + 'choice')
        if ch is not None and ch.get('maxOccurs', '1') != '1':
            return ch
        return None

    def ref_choice(self, typ):
        """a choice between references (e.g. <Mesh> or <CollisionBox>): stored as one reference;
        the referenced asset's type tells which element it was"""
        if typ not in self.S.complex:
            return None
        c = self.S.complex[typ]
        ch = c.find(XS + 'choice')
        if ch is None or ch.get('maxOccurs', '1') != '1' or len(list(c)) != 1:
            return None
        els = list(ch.iter(XS + 'element'))
        if els and all(local(e.get('type')) not in self.S.complex and
                       self.T.kind(local(e.get('type')))[0] == 'ref' for e in els):
            return {sage_hash(e.get(XAS + 'refType') or local(e.get('type'))[:-3]): e.get('name') for e in els}
        return None

    def by_pointer(self, typ):
        """declared as a polymorphic root or a choice: the concrete type is only known at run time"""
        return self.S.complex[typ].get(XAS + 'isPolymorphic') == 'true' or self.has_choice(typ)

    def simple_size(self, typ):
        kind, info = self.T.kind(typ)
        if kind == 'flags':
            return 4 * ((max(info) + 32) // 32), 4
        if kind == 'list':
            return 8, 4
        s = SIZES.get(kind)
        if s is None:
            raise ValueError('no size for simple type %s (%s)' % (typ, kind))
        return s, min(s, 4)

    def layout(self, typ):
        """-> (fields, size, align)"""
        if typ in self._layouts:
            return self._layouts[typ]
        fields = []
        chain = self.S.chain(typ)
        if chain and chain[0][0] in ASSET_BASES:
            fields.append(Field('<header>', 'header', None, 4, 4, 'skip', None))
        elif self.is_polymorphic(typ):
            fields.append(Field('<type>', 'typehash', None, 4, 4, 'skip', None))
        for tname, items in chain:
            if tname in ASSET_BASES:
                continue
            level = []
            sc = self.S.complex[tname].find(XS + 'simpleContent')
            if sc is not None:
                # <Element attr="..">value</Element>: the value comes first
                ext = sc[0]
                base = local(ext.get('base'))
                if base not in self.S.complex:
                    size, align = self.simple_size(base)
                    level.append(Field('<text>', 'text', base, size, align, 'inline', ext))
            for kind, n, t, node in items:
                if kind == 'attribute':
                    if tname == 'W3DMesh' and n == 'VertexData':
                        # the "dummy hook for the custom data": pointer to the vertex buffer block
                        level.append(Field(n, 'vertexdata', t, 4, 4, 'pointer', node))
                        continue
                    if node.get(XAS + 'pipelineOnly') == 'true' or node.get('use') == 'prohibited':
                        continue
                    if node.get('use') == 'optional':
                        # explicitly optional attributes are stored out of line, behind a pointer
                        level.append(Field(n, 'attribute', t, 4, 4, 'pointer', node))
                    else:
                        size, align = self.simple_size(t)
                        level.append(Field(n, 'attribute', t, size, align, 'inline', node))
            for kind, n, t, node in items:
                if kind == 'element':
                    if tname == 'W3DMesh' and n in VERTEX_ELEMENTS:
                        continue  # stored in the vertex buffer instead
                    level.append(self.element_field(n, t, node))
                elif kind == 'group' and node.get('maxOccurs', '1') == '1':
                    # a single choice between elements: each alternative is an optional pointer
                    for e in node.findall(XS + 'element'):
                        en, et = e.get('name'), local(e.get('type'))
                        if et is None and e.find(XS + 'complexType') is not None:
                            et = '%s.%s' % (tname, en)
                            self.S.complex[et] = e.find(XS + 'complexType')
                        level.append(Field(en, 'element', et, 4, 4, 'pointer', e))
                elif kind == 'group':
                    # a repeated choice inside the type: list of polymorphic items
                    level.append(Field(n, 'choice', tname, 8, 4, 'list', node))
            # members of one class are ordered by alignment, largest first (bools end up last)
            level.sort(key=lambda f: -f.align)
            if self.S.complex[tname].get(XAS + 'tag') == 'ColorTag' and [f.name for f in level[:3]] == ['R', 'G', 'B']:
                level[0], level[2] = level[2], level[0]  # byte colours are stored B, G, R, A (D3DCOLOR)
            fields += level
        o = 0
        align = 1
        for f in fields:
            o = (o + f.align - 1) // f.align * f.align
            f.offset = o
            o += f.size
            align = max(align, f.align)
        if self.S.complex[typ].get(XAS + 'tag') == 'ColorTag':
            align = 4  # a byte colour is one 32-bit D3DCOLOR
        size = (o + align - 1) // align * align
        self._layouts[typ] = (fields, size, align)
        return self._layouts[typ]

    def element_field(self, n, t, node):
        maxo = node.get('maxOccurs', '1')
        mino = node.get('minOccurs', '1')
        if maxo != '1':
            return Field(n, 'element', t, 8, 4, 'list', node)
        if self.choice_list_type(t) is not None and maxo == '1':
            # stored like a list: {count, pointer to array of pointers to the items};
            # behind a pointer when the element is optional
            if mino == '0' and node.get(XAS + 'byValue') != 'true':
                return Field(n, 'choicelist', t, 4, 4, 'pointer', self.choice_list_type(t))
            return Field(n, 'choicelist', t, 8, 4, 'list', self.choice_list_type(t))
        if self.ref_choice(t) is not None and maxo == '1':
            return Field(n, 'refchoice', t, 4, 4, 'inline', node)
        if t in self.S.complex and self.has_choice(t) and maxo == '1':
            # a single choice: the concrete type is only known at run time -> pointer
            return Field(n, 'element', t, 4, 4, 'pointer', node)
        if t in self.S.complex:
            by_value = 'true' in (self.S.complex[t].get(XAS + 'byValue'), node.get(XAS + 'byValue'))
            if by_value or (mino != '0' and not self.by_pointer(t)):
                _, size, align = self.layout(t)
                return Field(n, 'element', t, size, align, 'inline', node)
            return Field(n, 'element', t, 4, 4, 'pointer', node)
        if mino == '0':
            return Field(n, 'element', t, 4, 4, 'pointer', node)
        size, align = self.simple_size(t)
        return Field(n, 'element', t, size, align, 'inline', node)

    # ---- decode --------------------------------------------------------------------------
    def u32(self, o): return struct.unpack_from('<I', self.d, o)[0]

    def value(self, off, typ):
        # reuse the Tokenized decoder's value reader
        from decode import Decoder
        if not hasattr(self, '_vd'):
            self._vd = Decoder.__new__(Decoder)
            self._vd.S, self._vd.T, self._vd.m, self._vd.names = self.S, self.T, self.m, self.names
            self._vd.warn, self._vd.cur = self.warn, ''
        return self._vd.value(self.d, self.a, off, typ)

    def ptr(self, at):
        self.pointers.add(at)
        return self.u32(at)

    def struct(self, base, typ, elem):
        fields, _, _ = self.layout(typ)
        for f in fields:
            o = base + f.offset
            if f.kind in ('header', 'typehash'):
                continue
            if f.kind == 'attribute' and f.mode == 'pointer':
                p = self.ptr(o)
                if p:
                    v = self.simple(p, f.type)
                    if v is not None and v != '':
                        elem.set(f.name, v)
                continue
            if f.kind == 'attribute':
                v = self.simple(o, f.type)
                if v is not None and v != '':
                    elem.set(f.name, v)
            elif f.kind == 'text':
                elem.text = self.simple(o, f.type)
            elif f.kind == 'vertexdata':
                p = self.ptr(o)
                if p:
                    for k in (8, 16, 24):
                        self.pointers.add(p + k)
                    decode_vertex_data(self.d, p, elem)
            elif f.kind == 'refchoice':
                idx = self.u32(o)
                refs = self.m.refs_of(self.a)
                if 0 < idx <= len(refs):
                    tid, iid = refs[idx - 1]
                    e = ET.SubElement(elem, f.name)
                    ET.SubElement(e, self.ref_choice(f.type).get(tid, 'Ref')).text = self.names.get(iid, '0x%08X' % iid)
            elif f.kind == 'choice':
                self.choice_list(o, f, elem)
            elif f.kind == 'choicelist':
                if f.mode == 'pointer':
                    o = self.ptr(o)
                    if o == 0:
                        continue
                self.choice_list(o, f, ET.SubElement(elem, f.name))
            else:
                self.element(o, f, elem)

    def simple(self, o, t):
        """read an inline simple value, noting the pointer inside strings and lists"""
        kind, info = self.T.kind(t)
        if kind == 'list':
            # {count, pointer to packed items}
            n = self.u32(o)
            p = self.ptr(o + 4)
            size, _ = self.simple_size(info)
            return ' '.join(self.simple(p + i * size, info) or '' for i in range(n))
        if kind == 'string':
            self.pointers.add(o + 4)
        return self.value(o, t)

    def element(self, o, f, parent):
        t = f.type
        if f.mode == 'list':
            n = self.u32(o)
            p = self.ptr(o + 4)
            if n == 0:
                return
            if t in self.S.complex:
                if self.by_pointer(t):
                    for i in range(n):
                        self.poly(self.ptr(p + 4 * i), t, f.name, parent)
                else:
                    _, size, _ = self.layout(t)
                    for i in range(n):
                        self.struct(p + i * size, t, ET.SubElement(parent, f.name))
            else:
                size, _ = self.simple_size(t)
                for i in range(n):
                    v = self.simple(p + i * size, t)
                    if v is not None:
                        ET.SubElement(parent, f.name).text = v
            return
        if f.mode == 'pointer':
            p = self.ptr(o)
            if p == 0:
                return
            if t in self.S.complex:
                if self.by_pointer(t):
                    cont = ET.SubElement(parent, f.name) if self.has_choice(t) else parent
                    self.poly(p, t, f.name, cont)
                else:
                    self.struct(p, t, ET.SubElement(parent, f.name))
            else:
                v = self.simple(p, t)
                if v is not None:
                    ET.SubElement(parent, f.name).text = v
            return
        if t in self.S.complex:
            self.struct(o, t, ET.SubElement(parent, f.name))
        else:
            v = self.simple(o, t)
            if v is not None:
                ET.SubElement(parent, f.name).text = v

    def poly(self, p, declared, name, parent):
        h = self.u32(p)
        concrete = self._type_by_hash.get(h)
        if concrete is None:
            self.warn.append('%s: unknown polymorphic type %08x' % (name, h))
            return
        ename = name
        for e in self.S.complex.get(declared, ET.Element('x')).iter(XS + 'element'):
            if local(e.get('type')) == concrete:
                ename = e.get('name')
        self.struct(p, concrete, ET.SubElement(parent, ename))

    def choice_list(self, o, f, parent):
        n = self.u32(o)
        p = self.ptr(o + 4)
        names = {local(e.get('type')): e.get('name') for e in f.node.iter(XS + 'element')}
        for i in range(n):
            q = self.ptr(p + 4 * i)
            concrete = self._type_by_hash.get(self.u32(q))
            if concrete is None:
                self.warn.append('choice item: unknown type %08x' % self.u32(q))
                continue
            self.struct(q, concrete, ET.SubElement(parent, names.get(concrete, concrete)))

    def decode(self, asset_name):
        self.a = self.m.by_name[asset_name]
        self.d = self.st.instance(self.a)
        self.pointers = set()
        root = ET.Element(self.a['type'], {'id': self.a['id']})
        # W3DAnimation is compiled into the run-time form the XSD describes as W3DAnimationRuntime
        layout_type = RUNTIME_TYPES.get(self.a['type'], self.a['type'])
        self.struct(0, layout_type, root)
        if self.a['type'] == 'W3DAnimation' and not self.keep_runtime:
            relo_check_root = root
            root = to_source(root)
        relo = set(self.st.relocations(self.a))
        # strings/lists that are empty have a null pointer and no relocation entry
        nonnull = {p for p in self.pointers if p + 4 <= len(self.d) and self.u32(p) != 0}
        if nonnull != relo:  # checked on the run-time form
            self.warn.append('pointer check failed: missing %s extra %s'
                             % (sorted(hex(x) for x in relo - nonnull), sorted(hex(x) for x in nonnull - relo)))
        return root
