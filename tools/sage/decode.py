"""Decoder for RA3 "Tokenized" assets: GameObject, WeaponTemplate, ArmorTemplate.

Format (worked out from the test3 mod against its source XML, see docs in README.md):

* An instance starts with a field table. Each entry is 12 bytes:
      field-name hash, field-type hash, offset of the value inside the instance
  and the table ends with an all-zero entry. Offset 0 means "not set".
* Simple values sit at the offset (float, int32, 1-byte bool, enum int32, bit-flag words,
  1-based index into the asset's reference list, instance-name hash for weak references,
  {length, pointer} for strings).
* A complex value's offset points at that type's own field table.
* Lists: the field points at [Count entry (hash "Count", size_t, offset of the count)]
  followed by one item entry (0xB151A0EB, type, offset) per element.
* Polymorphic values (module lists, choices): the offset points at
      [kind][concrete type hash][block pointer]
  and a block of a type with a base type is [1][base type hash][base block ptr][own field table].
* "by value" types (Color4, Vector3 ...) are stored inline as plain structs.
"""
import math
import re
import struct
import xml.etree.ElementTree as ET

from sagehash import sage_hash
from xsd import Schema, XS, XAS, local

COUNT = sage_hash('Count')
ITEM = 0xB151A0EB          # list item entry
HIDDEN = 0x19B042A0        # int32 field present in every polymorphic root type; name not known yet
LOGIC_FPS = 5              # Velocity values are stored per logic frame (source value / 5)

# Numeric value of an enum's first XSD value. Enums (and bit-flag lists) whose first value is
# INVALID start at -1, so INVALID is never a bit. A few others also start at -1; the XSD does not
# say which, these were found by comparing compiled data with source XML.
# Items may also carry an explicit xas:forceValue.
ENUM_FIRST = {
    'DamageFXType': -1, 'WeaponCategory': -1, 'UnitCategory': -1, 'TerrainScorchType': -1,
    'BuildPlacementType': 0, 'ArmorSetType': 0,
    'FXParticleSystem_GeometryType': 0, 'FXParticleSystem_WindMotion': 0, 'FXParticleSystem_WavefrontShape': 0,
}

# items some copies of the SDK's schemas have that the game's data (1.12) does not count: ObjectStatusType's first
# item HERO_INFANTRY (with it every status is one bit off: the engineer's tent's GENERIC_TOGGLE_STATE, the airport tech
# building's AIRBORNE_TARGET; SageEnums.h was made without it)
ENUM_SKIP = {
    'ObjectStatusType': {'HERO_INFANTRY'},
}


# CC3 / Kane's Wrath (manifest version 5): enums count from 0 even when the first item is INVALID;
# the exceptions below were found by comparing compiled data with source XML (set by Decoder for version 5)
ENUM_FIRST_V5 = {
    'FactionType': -1, 'DamageFXType': -1, 'ProductionQueueType': -1, 'MetagameOperationsEnums': -1,
    'LocomotorSetType': -1, 'UnitCategory': -1, 'ModelConditionFlagType': -1, 'WeaponCategory': -1,
    'TerrainScorchType': -1, 'VeterancyLevel': -1, 'UIFixedElementId': -1,
}
# CC4 (Tiberian Twilight) numbers enums as Red Alert 3 does except these (learned from its data, 220 + 47 enums)
ENUM_FIRST_CC4 = {'GameLODType': -1, 'AudioLODType': -1, 'TimeOfDayType': 0, 'AIUpgradeHeuristicType': 0}
GAME_VERSION = {'manifest': 6, 'game': None}

# Format rules that differ from Red Alert 3 / Uprising. CC3 / Kane's Wrath (manifest version 5) use all of them;
# Tiberian Twilight (CC4: manifest version 7 like Uprising, so it is told apart by GAME_VERSION['game'] = 'cc4')
# uses the subset in RULES_CC4, found by checking its data against the relocation tables and source XML.
RULES_V5 = {
    'ref0',               # references: 0-based index, every one listed in the .imp section
    'enum0',              # enums count from 0 (exceptions in ENUM_FIRST_V5)
    'simple_v5',          # SIMPLE_BASE_V5 (SageDurationUnsignedInt, anyURI)
    'optional_inline',    # optional attributes with a default or xas:byValue are stored inline
    'pipeline_elements',  # pipeline-only child elements are not compiled
    'level_pad',          # a derived class starts after its base's size padded to the base's alignment
    'color',              # Color3 / Color4 compile to a D3DCOLOR
    'choice_split',       # a repeated choice of non-polymorphic types: one list per alternative
    'poly_byvalue',       # a polymorphic list whose array is not a relocation is stored by value
    'poly_root0',         # an object of the polymorphic root type itself has 0 in its type slot
    # (CC4 only)
    # 'poly_asset_levels': an asset type that is also polymorphic has a 0 word in front of every class level,
    #                      and a derived class re-declaring a base attribute only changes the default
    # 'merge_choice':      a repeated choice added by a derived class extends the base's repeated choice list
    # 'list_byvalue':      Tokenized types: a list of a by-value struct (Vector3...) holds the plain structs
    # 'embedded_file':     AudioMixer / PathMusicMap hold the whole file (xmldecode.EMBEDDED_FILE_TYPES)
    # 'armor_percent':     ArmorTemplate's per-lethality DamageSetting list is compiled to one Percent
}
# (poly_root0: CC4's PlayerPowerButtonTemplate Data / Power, the root type PlayerPowerButtonTemplateData, has 0 too)
RULES_CC4 = {'optional_inline', 'simple_v5', 'poly_asset_levels', 'poly_byvalue', 'poly_root0', 'merge_choice',
             'list_byvalue', 'embedded_file', 'armor_percent'}
# Red Alert 3 and Uprising follow some of them too, as the relocation tables of every "Xml"-group asset say: an optional
# attribute with a default is stored inline (AITargetingHeuristic's SortType, UpgradeTemplate's), pipeline-only elements
# are not compiled (MissionTemplate's PrerequisiteTemplate), the root polymorphic type has 0 (Uprising's
# PlayerPowerButtonTemplate Data / Power), a polymorphic list can hold its items by value (Uprising's UIConfigList
# GeneralMovie); a FileReference (anyURI) is a string, and PathMusicMap holds its file ('anyuri_string':
# SageDurationUnsignedInt stays as it was, unlike simple_v5). None of them changes a Tokenized type.
RULES_RA3 = {'optional_inline', 'pipeline_elements', 'poly_root0', 'poly_byvalue', 'anyuri_string', 'embedded_file'}


def rule(name):
    """does the current game's data follow format rule <name> (see RULES_V5)?"""
    if GAME_VERSION['manifest'] == 5:
        return name in RULES_V5
    if GAME_VERSION.get('game') == 'cc4':
        return name in RULES_CC4
    return name in RULES_RA3


def enum_values(name, restriction):
    """-> {numeric value: name} for an enumeration restriction"""
    items = [e for e in restriction if e.tag == XS + 'enumeration' and e.get('value') not in ENUM_SKIP.get(name, ())]
    if rule('enum0'):
        first = ENUM_FIRST_V5.get(name, 0)
    elif GAME_VERSION.get('game') == 'cc4' and name in ENUM_FIRST_CC4:
        first = ENUM_FIRST_CC4[name]
    else:
        first = ENUM_FIRST.get(name, -1 if items[0].get('value') == 'INVALID' else 0)
    out = {}
    v = first
    for e in items:
        fv = e.get(XAS + 'forceValue')
        if fv is not None:
            # a number, or the name of an earlier item (alias)
            v = int(fv, 0) if re.fullmatch(r'-?(0x)?[0-9A-Fa-f]+', fv) else {n: k for k, n in out.items()}[fv]
        out.setdefault(v, e.get('value'))
        v += 1
    return out

SIMPLE_BASE = {
    'SageReal': 'real', 'Angle': 'angle', 'Time': 'time', 'Percentage': 'percent', 'Velocity': 'velocity',
    'SageInt': 'int', 'SageUnsignedInt': 'uint', 'SageBool': 'bool', 'SageUnsignedShort': 'ushort',
    'StringHash': 'hash', 'Poid': 'hash', 'AssetReference': 'ref', 'WeakReference': 'weakref',
    'int': 'int', 'unsignedInt': 'uint', 'unsignedShort': 'ushort', 'short': 'short',
    'unsignedByte': 'byte', 'byte': 'byte', 'float': 'real', 'double': 'real', 'boolean': 'bool',
    'string': 'string', 'token': 'string', 'normalizedString': 'string', 'AsciiString': 'string',
}
# CC3 / Kane's Wrath only (not checked against RA3 data): SageDurationUnsignedInt is declared as a string but
# compiled as an unsigned 32-bit count; FileReference (anyURI) is a string
SIMPLE_BASE_V5 = {'SageDurationUnsignedInt': 'uint', 'anyURI': 'string'}
SIZES = {'real': 4, 'velocity': 4, 'angle': 4, 'time': 4, 'percent': 4, 'int': 4, 'uint': 4, 'enum': 4,
         'ref': 4, 'weakref': 4, 'hash': 4, 'string': 8, 'bool': 1, 'byte': 1, 'ushort': 2, 'short': 2}


class SimpleTypes:
    """Maps an XSD simple type to (kind, info)."""

    def __init__(self, schema):
        self.S = schema
        self.cache = {}

    def kind(self, name):
        if name not in self.cache:
            self.cache[name] = self._kind(name, 0)
        return self.cache[name]

    def _kind(self, name, depth):
        if rule('simple_v5') and name in SIMPLE_BASE_V5:
            return SIMPLE_BASE_V5[name], None
        if rule('anyuri_string') and name == 'anyURI':
            return 'string', None
        if name in SIMPLE_BASE:
            return SIMPLE_BASE[name], None
        st = self.S.simple.get(name)
        if st is None or depth > 30:
            return 'unknown', name
        if st.get(XAS + 'isWeakRef') == 'true':
            return 'weakref', None
        for ch in st:
            tag = ch.tag.replace(XS, '')
            if tag == 'list':
                item = local(ch.get('itemType'))
                k, info = self._kind(item, depth + 1)
                if k == 'enum':
                    return 'flags', info  # bit n = enum value n
                return 'list', item
            if tag == 'restriction':
                if ch.get(XAS + 'tag') == 'StringHashTag':
                    return 'hash', None
                if any(e.tag == XS + 'enumeration' for e in ch):
                    return 'enum', enum_values(name, ch)
                return self._kind(local(ch.get('base')), depth + 1)
        return 'unknown', name


class Decoder:
    def imports_of(self, a):
        """instance offsets listed in the asset's .imp section (version 5 streams)"""
        key = a['name']
        if getattr(self, '_imp_key', None) != key:
            r = self.st.imp[a['imp_off']:a['imp_off'] + a['impsize']]
            self._imp = {v for v in struct.unpack('<%dI' % (len(r) // 4), r) if v != 0xFFFFFFFF}
            self._imp_key = key
        return self._imp

    def __init__(self, schema: Schema, stream, names=None):
        self.S = schema
        self.T = SimpleTypes(schema)
        self.st = stream
        self.m = stream.manifest
        self.names = names or {}
        self.warn = []
        self.cur = ''
        self._fields = {}
        self._type_by_hash = {sage_hash(t): t for t in schema.complex}

    # ---- schema helpers ------------------------------------------------------------------
    def fields(self, ctype):
        """field-name hash -> (kind, name, type, node) over the base chain, choice elements included"""
        if ctype not in self._fields:
            out = {}
            for _, items in self.S.chain(ctype):
                for kind, n, t, node in items:
                    if kind == 'group':
                        for e in node.iter(XS + 'element'):
                            out[sage_hash(e.get('name'))] = ('element', e.get('name'), local(e.get('type')), e)
                    elif n:
                        out[sage_hash(n)] = (kind, n, t, node)
            if ctype == 'ArmorListType' and rule('armor_percent'):
                # (CC4: the DamageSetting list (per lethality) is compiled down to one Percent per damage
                # type, as in Red Alert 3: the IsDefault setting, else MEDIUM, else the only one)
                out[sage_hash('Percent')] = ('attribute', 'Percent', 'Percentage', None)
            self._fields[ctype] = out
        return self._fields[ctype]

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

    def choice_by_type(self, typ):
        out = {}
        if typ in self.S.complex:
            for e in self.S.complex[typ].iter(XS + 'element'):
                out[sage_hash(local(e.get('type')))] = (e.get('name'), local(e.get('type')))
        return out

    # ---- raw reads -----------------------------------------------------------------------
    @staticmethod
    def u32(d, o): return struct.unpack_from('<I', d, o)[0]
    @staticmethod
    def i32(d, o): return struct.unpack_from('<i', d, o)[0]
    @staticmethod
    def f32(d, o): return struct.unpack_from('<f', d, o)[0]

    @staticmethod
    def fmt(v):
        if v != v or v in (float('inf'), float('-inf')):
            return repr(v)   # inf: a default like 99e99 stored as float32; nan: usually a misread field
        if abs(v - round(v)) < 1e-4:
            return '%d' % round(v)
        return ('%.6f' % v).rstrip('0').rstrip('.')

    def name_of(self, h):
        return self.names.get(h, '0x%08X' % h)

    # ---- simple values -------------------------------------------------------------------
    def value(self, d, a, off, typ):
        kind, info = self.T.kind(typ)
        if kind == 'real': return self.fmt(self.f32(d, off))
        if kind == 'velocity': return self.fmt(self.f32(d, off) * LOGIC_FPS)
        if kind == 'angle': return self.fmt(math.degrees(self.f32(d, off))) + 'd'
        if kind == 'time': return self.fmt(self.f32(d, off)) + 's'
        if kind == 'percent': return self.fmt(self.f32(d, off) * 100) + '%'
        if kind == 'int': return str(self.i32(d, off))
        if kind == 'uint': return str(self.u32(d, off))
        if kind == 'bool': return 'true' if d[off] else 'false'
        if kind == 'byte': return str(d[off])
        if kind == 'ushort': return str(struct.unpack_from('<H', d, off)[0])
        if kind == 'short': return str(struct.unpack_from('<h', d, off)[0])
        if kind in ('hash', 'weakref'):
            v = self.u32(d, off)
            return None if v == 0 else self.name_of(v)
        if kind == 'ref':
            idx = self.u32(d, off)  # 1-based index into the asset's reference list
            if rule('ref0'):
                # CC3 / Kane's Wrath: 0-based index, and every reference is listed in the .imp section
                # (the loader patches it into a pointer); a slot not listed there is empty
                if off not in self.imports_of(a):
                    return None
                idx += 1
            elif idx == 0:
                return None
            refs = self.m.refs_of(a)
            if idx > len(refs):
                self.warn.append('reference index %d out of range at %s' % (idx, self.cur))
                return '?ref%d' % idx
            return self.name_of(refs[idx - 1][1])
        if kind == 'string':
            n, p = struct.unpack_from('<II', d, off)
            if p == 0:
                return None
            if p + n > len(d):
                self.warn.append('string pointer outside instance at %s' % self.cur)
                return None
            return d[p:p + n].decode('latin-1')
        if kind == 'list':
            return self.simple_list(d, a, off, info)
        if kind == 'enum':
            v = self.i32(d, off)
            return info.get(v, '?%d' % v)
        if kind == 'flags':
            bits = []
            for w in range((max(info) + 32) // 32):
                v = self.u32(d, off + 4 * w)
                for b in range(32):
                    if v >> b & 1:
                        bits.append(info.get(w * 32 + b, '?%d' % (w * 32 + b)))
            if 'ALL' in info.values() and len(bits) >= len([k for k in info if k >= 0]) - 1:
                return 'ALL'
            return ' '.join(bits)
        self.warn.append('unsupported simple type %s (%s) at %s' % (typ, kind, self.cur))
        return None

    def simple_list(self, d, a, off, item_type):
        fh, _, coff = struct.unpack_from('<III', d, off)
        if fh != COUNT:
            self.warn.append('list without Count entry at %s' % self.cur)
            return None
        vals = []
        for k in range(self.u32(d, coff)):
            ih, _, ioff = struct.unpack_from('<III', d, off + 12 + 12 * k)
            if ih != ITEM:
                self.warn.append('bad list item entry at %s' % self.cur)
                break
            v = self.value(d, a, ioff, item_type)
            if v is not None:
                vals.append(v)
        return ' '.join(vals) if vals else None

    # ---- complex values ------------------------------------------------------------------
    def table(self, d, a, toff, ctype, elem, own_only=False):
        if not own_only:
            base, _ = self.S.members(ctype)
            if base in self.S.complex and toff + 8 <= len(d):
                nb, bh = struct.unpack_from('<II', d, toff)
                if nb == 1 and bh == sage_hash(base):
                    self.block(d, a, toff, ctype, elem)
                    return
        flds = self.fields(ctype)
        i = toff
        while True:
            fh, th, off = struct.unpack_from('<III', d, i)
            i += 12
            if fh == 0 and th == 0 and off == 0:
                return
            f = flds.get(fh)
            if f is None:
                if fh != HIDDEN:
                    self.warn.append('%s: unknown field %08x (type %08x)' % (ctype, fh, th))
                continue
            kind, name, typ, node = f
            if off == 0:
                continue
            self.cur = '%s.%s@%x' % (ctype, name, off)
            if kind == 'attribute':
                v = self.value(d, a, off, typ)
                if v is not None:
                    elem.set(name, v)
            else:
                self.element(d, a, off, name, typ, node, elem)

    def block(self, d, a, p, ctype, elem):
        """[1][base type hash][base block ptr] own-table, for types with a base type; else own table."""
        base, _ = self.S.members(ctype)
        if base in self.S.complex:
            nb, bh, bp = struct.unpack_from('<III', d, p)
            bt = self._type_by_hash.get(bh)
            if nb != 1 or bt is None:
                self.warn.append('%s: unexpected base header %d/%08x' % (ctype, nb, bh))
            else:
                self.block(d, a, bp, bt, elem)
            p += 12
        self.table(d, a, p, ctype, elem, own_only=True)

    def is_descriptor(self, d, off, typ):
        """[small kind][concrete type hash][pointer]; not a base header naming an ancestor of typ"""
        if off + 12 > len(d):
            return False
        k, h, p = struct.unpack_from('<III', d, off)
        t = self._type_by_hash.get(h)
        if not (0 < k < 16 and t is not None and p < len(d)):
            return False
        return t == typ or t not in [n for n, _ in self.S.chain(typ)]

    def polymorphic(self, d, a, off, typ, name, parent):
        _, h, p = struct.unpack_from('<III', d, off)
        ename, etype = self.choice_by_type(typ).get(h, (name, self._type_by_hash.get(h)))
        if etype is None:
            self.warn.append('%s: unknown polymorphic type %08x' % (name, h))
            return
        self.block(d, a, p, etype, ET.SubElement(parent, ename))

    def is_by_value(self, typ, node):
        t = self.S.complex[typ]
        return ('true' in (t.get(XAS + 'byValue'), node.get(XAS + 'byValue'))
                or t.get(XAS + 'tag') in ('VectorHack', 'ColorTag'))

    def element(self, d, a, off, name, typ, node, parent):
        if typ not in self.S.complex:
            if self.u32(d, off) == COUNT:
                self.list(d, a, off, name, typ, parent)
            else:
                v = self.value(d, a, off, typ)
                if v is not None:
                    ET.SubElement(parent, name).text = v
        elif self.u32(d, off) == COUNT:
            self.list(d, a, off, name, typ, parent)
        elif self.is_descriptor(d, off, typ):
            self.polymorphic(d, a, off, typ, name,
                             ET.SubElement(parent, name) if self.has_choice(typ) else parent)
        elif self.is_by_value(typ, node) and self.u32(d, off) not in self.fields(typ):
            self.plain(d, a, off, typ, ET.SubElement(parent, name))
        else:
            self.table(d, a, off, typ, ET.SubElement(parent, name))

    def list(self, d, a, off, name, typ, parent):
        n = self.u32(d, self.u32(d, off + 8))
        container = self.has_choice(typ)
        cont = ET.SubElement(parent, name) if container else parent
        i = off + 12
        for _ in range(n):
            fh, th, ioff = struct.unpack_from('<III', d, i)
            i += 12
            if fh != ITEM:
                self.warn.append('%s: expected list item, got %08x' % (name, fh))
                return
            if typ not in self.S.complex:
                v = self.value(d, a, ioff, typ)
                if v is not None:
                    ET.SubElement(cont, name).text = v
            elif th == 0 and self.is_descriptor(d, ioff, typ):
                self.polymorphic(d, a, ioff, typ, name, cont)
            elif rule('list_byvalue') and self.S.complex[typ].get(XAS + 'tag') in ('VectorHack', 'ColorTag') \
                    and self.u32(d, ioff) not in self.fields(typ):
                # (CC4: a list of a by-value struct, e.g. WeaponTemplate's TargetOffset Vector3 list, has the
                # plain struct behind each item entry, not a field table)
                self.plain(d, a, ioff, typ, ET.SubElement(cont, name))
            else:
                self.table(d, a, ioff, typ, ET.SubElement(cont, name))

    def plain(self, d, a, off, typ, elem):
        """by-value struct: attributes in declaration order with natural alignment"""
        o = off
        for _, items in self.S.chain(typ):
            for kind, n, t, _ in items:
                if kind != 'attribute':
                    self.warn.append('by-value %s: element %s not supported' % (typ, n))
                    return
                size = SIZES.get(self.T.kind(t)[0])
                if size is None:
                    self.warn.append('by-value %s: field %s not supported' % (typ, n))
                    return
                o = (o + size - 1) // size * size
                v = self.value(d, a, o, t)
                if v is not None:
                    elem.set(n, v)
                o += size

    # ---- entry point ---------------------------------------------------------------------
    def decode(self, asset_name):
        a = self.m.by_name[asset_name]
        d = self.st.instance(a)
        root = ET.Element(a['type'], {'id': a['id']})
        self.table(d, a, 0, a['type'], root)
        return root


TOKENIZED = ('GameObject', 'WeaponTemplate', 'ArmorTemplate')


def load_names(paths):
    """instance-name dictionary from XML files (id="..." and StringHashes Text="...")"""
    names = {}
    for p in paths:
        for m in re.finditer(r'(?:id|Text)="([^"]+)"', open(p, encoding='utf-8', errors='ignore').read()):
            s = m.group(1)
            if not all(ord(c) < 256 for c in s):
                continue   # (CC4's XML has a few ids with broken characters; a hash name is latin-1)
            names.setdefault(sage_hash(s.lower()), s)
            names.setdefault(sage_hash(s), s)  # StringHash fields use the case-sensitive hash
    return names
