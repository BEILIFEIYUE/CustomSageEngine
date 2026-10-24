"""Minimal reader for the SAGE asset schemas (the SDK's Schemas folder, *.xsd)."""
import glob
import os
import sys
import xml.etree.ElementTree as ET

XS = '{http://www.w3.org/2001/XMLSchema}'
XAS = '{uri:ea.com:eala:asset:schema}'


def local(qname):
    """'xs:string' -> 'string'"""
    return qname.strip().split(':')[-1] if qname else qname


class Schema:
    """Every type of every .xsd file under root. A few types are defined twice, in a file the others include and in
    a stale copy nobody includes (CC3's Includes/CrowdResponse.xsd, Includes/LargeGroupAudioKeyList.xsd; every
    game's Modules/UpdateModule.xsd): the included file's definition is the one the game was compiled with, whatever
    order the files are found in."""

    def __init__(self, root):
        self.complex = {}
        self.simple = {}
        files = glob.glob(os.path.join(root, '**', '*.xsd'), recursive=True)
        if not files:
            raise FileNotFoundError('no .xsd files under %s' % root)
        tops = []
        included = set()
        for f in files:
            try:
                top = ET.parse(f).getroot()
            except ET.ParseError as e:
                print('warning: %s: %s' % (f, e), file=sys.stderr)
                continue
            tops.append((f, top))
            for c in top:
                if c.tag in (XS + 'include', XS + 'import') and c.get('schemaLocation'):
                    included.add(os.path.basename(c.get('schemaLocation').replace('\\', '/')).lower())
        from_included = {}
        for f, top in tops:
            inc = os.path.basename(f).lower() in included
            for c in top:
                if c.tag not in (XS + 'complexType', XS + 'simpleType'):
                    continue
                table = self.complex if c.tag == XS + 'complexType' else self.simple
                key = (c.tag, c.get('name'))
                if key in from_included and from_included[key] and not inc:
                    continue    # (an included file's definition is not replaced by a stale copy's)
                table[c.get('name')] = c
                from_included[key] = inc
        self._members = {}

    def members(self, name):
        """-> (base type name or None, [(kind, name, type, node)]) with kind attribute/element/group
        (choice/all groups are returned whole as kind 'group')."""
        if name in self._members:
            return self._members[name]
        base = None
        items = []

        def walk(n):
            nonlocal base
            for ch in n:
                tag = ch.tag.replace(XS, '')
                if tag in ('complexContent', 'simpleContent'):
                    walk(ch)
                elif tag in ('extension', 'restriction'):
                    base = local(ch.get('base'))
                    walk(ch)
                elif tag == 'sequence':
                    walk(ch)
                elif tag in ('choice', 'all'):
                    items.append(('group', tag, None, ch))
                elif tag == 'element':
                    ename = ch.get('name') or local(ch.get('ref'))
                    etype = local(ch.get('type'))
                    if etype is None:
                        # anonymous type defined inline: register it as "<parent>.<element>"
                        inline = ch.find(XS + 'complexType')
                        if inline is not None:
                            etype = '%s.%s' % (name, ename)
                            self.complex[etype] = inline
                        elif ch.find(XS + 'simpleType') is not None:
                            etype = '%s.%s' % (name, ename)
                            self.simple[etype] = ch.find(XS + 'simpleType')
                    items.append(('element', ename, etype, ch))
                elif tag == 'attribute':
                    atype = local(ch.get('type'))
                    if atype is None and ch.find(XS + 'simpleType') is not None:
                        atype = '%s.%s' % (name, ch.get('name'))
                        self.simple[atype] = ch.find(XS + 'simpleType')
                    items.append(('attribute', ch.get('name'), atype, ch))

        walk(self.complex[name])
        self._members[name] = (base, items)
        return base, items

    def chain(self, name):
        """[(type, items)] from the root base type down to name"""
        out = []
        while name in self.complex:
            base, items = self.members(name)
            out.insert(0, (name, items))
            name = base
        return out
