"""Generate gfx/gfxtypes.h: the constants and structures of the engine's render device.

  python tools/gfx/gen_gfxtypes.py --sdk Dependencies/x64-deps/min-dx8-sdk/d3d8-reference \\
         --out EngineCore/Libraries/Source/WWVegas/WW3D2/gfx/gfxtypes.h  SOURCE_DIR...

The device keeps Direct3D 8's state model, so its enums and structures have
D3D8's layout and values.  This script scans SOURCE_DIRs for the GFX* names the
engine actually uses, looks up their D3D8 definitions (values, members, fields)
in the SDK headers, and writes only those, under the engine names
(rename_d3d.py: D3DRS_ZENABLE -> GFXRS_ZENABLE, D3DCAPS8 -> GFXCAPS, ...).
Values are written as evaluated numbers.  Rerun it when code starts using a
name that is not declared yet.
"""
import argparse
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rename_d3d import rename  # noqa: E402

# Defined by hand in gfx.h / gfxx.h, or plain Windows names.
SKIP = {'GFXIMAGE_INFO', 'GFXIMAGE_FILEFORMAT', 'GFX_DEFAULT', 'GFX_PI', 'GFX_SUBDET'}
IDENT = re.compile(r'\b[A-Za-z_][A-Za-z0-9_]*\b')


def split_top(text):
    """Splits at commas outside parentheses (enum member values may be MAKEFOURCC(...))."""
    parts, depth, cur = [], 0, ''
    for ch in text:
        if ch == '(':
            depth += 1
        elif ch == ')':
            depth -= 1
        if ch == ',' and depth == 0:
            parts.append(cur)
            cur = ''
        else:
            cur += ch
    parts.append(cur)
    return parts


def strip_comments(text):
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


class Defs:
    def __init__(self):
        self.order = []          # (kind, name) in header order
        self.macros = {}         # name -> (params or None, body)
        self.enums = {}          # name -> [(member, expr or None)]
        self.member_of = {}      # enum member -> enum name
        self.structs = {}        # name -> body
        self.typedefs = {}       # name -> declaration text
        self.alias_of = {}       # LPD3DXXX / struct tag -> type name

    def parse(self, text):
        text = strip_comments(text).replace('\\\n', ' ')
        pos = 0
        rx = re.compile(r'#define[ \t]+(\w+)(\([^)]*\))?[ \t]*([^\n]*)'
                        r'|typedef\s+enum\s+(\w+)?\s*\{(.*?)\}\s*(\w+)\s*;'
                        r'|typedef\s+struct\s+(\w+)?\s*\{(.*?)\}\s*([\w\s,*]+);'
                        r'|typedef\s+(?!enum|struct)([\w\s*]+?)\s+(\*?\s*\w+)\s*;', re.S)
        for m in rx.finditer(text):
            if m.group(1):
                name, params, body = m.group(1), m.group(2), m.group(3).strip()
                if name.startswith('_') or name in ('DIRECT3D_VERSION',):
                    continue
                if name not in self.macros:
                    self.macros[name] = (params, body)
                    self.order.append(('macro', name))
            elif m.group(5) is not None:
                name = m.group(6)
                members = []
                for part in split_top(m.group(5)):
                    part = part.strip()
                    if not part:
                        continue
                    if '=' in part:
                        k, v = part.split('=', 1)
                        members.append((k.strip(), v.strip()))
                    else:
                        members.append((part, None))
                self.enums[name] = members
                for k, _ in members:
                    self.member_of[k] = name
                if m.group(4):
                    self.alias_of[m.group(4)] = name
                self.order.append(('enum', name))
            elif m.group(8) is not None:
                names = [n.strip() for n in m.group(9).split(',')]
                name = names[0]
                self.structs[name] = m.group(8)
                for n in names[1:]:
                    n = n.lstrip('*').strip()
                    self.alias_of[n] = name
                if m.group(7):
                    self.alias_of[m.group(7)] = name
                self.order.append(('struct', name))
            elif m.group(10):
                base, name = m.group(10).strip(), m.group(11).replace(' ', '')
                if name.startswith('*'):
                    continue
                if name not in self.typedefs:
                    self.typedefs[name] = base
                    self.order.append(('typedef', name))


def evaluate(expr, macros, enums_value, depth=0):
    """Evaluates a C integer/float constant expression; None if it is not one."""
    if depth > 20:
        return None
    e = expr.strip()
    e = re.sub(r'\(\s*(DWORD|UINT|ULONG|LONG|HRESULT|int|unsigned|D3DCOLOR|BYTE)\s*\)', '', e)
    e = re.sub(r'(\d+)[uUlL]+\b', r'\1', e)
    e = re.sub(r"'(.)'", lambda m: str(ord(m.group(1))), e)

    def mfc(m):
        a, b, c, d = [x.strip().strip("'") for x in m.group(1).split(',')]
        return str(ord(a) | (ord(b) << 8) | (ord(c) << 16) | (ord(d) << 24))
    e = re.sub(r"MAKEFOURCC\s*\(([^)]*)\)", mfc, e)
    e = re.sub(r'MAKE_D3DHRESULT\s*\(\s*(\d+)\s*\)', lambda m: str(0x88760000 | int(m.group(1))), e)
    e = re.sub(r'MAKE_D3DSTATUS\s*\(\s*(\d+)\s*\)', lambda m: str(0x08760000 | int(m.group(1))), e)

    def ident(m):
        n = m.group(0)
        if n in enums_value:
            return str(enums_value[n])
        if n in macros and macros[n][0] is None:
            v = evaluate(macros[n][1], macros, enums_value, depth + 1)
            return str(v) if v is not None else n
        return n
    e = IDENT.sub(ident, e)
    if re.search(r'[A-Za-z_]', re.sub(r'0[xX][0-9a-fA-F]+', '0', e)):
        return None
    try:
        v = eval(e.replace('/', '//'), {}, {})
    except Exception:
        return None
    return v


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--sdk', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--cxx', default='x86_64-w64-mingw32-g++',
                    help='a compiler with Windows headers, to resolve the SDK headers\' #if blocks')
    ap.add_argument('sources', nargs='+')
    args = ap.parse_args()

    # Preprocess (keeping the #defines) so conditional blocks resolve as on Win64.
    pp = subprocess.run([args.cxx, '-x', 'c++', '-E', '-dD', '-P', '-I', args.sdk, '-'],
                        input='#include <windows.h>\n#include <d3d8.h>\n', capture_output=True, text=True)
    if pp.returncode != 0:
        sys.exit('preprocessing the SDK headers failed:\n' + pp.stderr)
    d = Defs()
    d.parse(pp.stdout)

    # D3D name for every engine name.
    back = {}
    for name in list(d.macros) + list(d.enums) + list(d.structs) + list(d.typedefs) + list(d.member_of) + list(d.alias_of):
        back.setdefault(rename(name), name)

    # GFX names used by the engine.
    used = set()
    for src in args.sources:
        for root, _, files in os.walk(src):
            for f in files:
                if f.endswith(('.cpp', '.h', '.inl', '.c')) and f != 'gfxtypes.h':
                    text = open(os.path.join(root, f), 'rb').read().decode('latin-1')
                    used.update(t for t in IDENT.findall(text) if t.startswith('GFX'))
    used -= SKIP
    want = set(back[u] for u in used if u in back)
    missing = sorted(u for u in used if u not in back)

    # Closure over what the wanted definitions refer to.
    def refs(name):
        if name in d.macros:
            return IDENT.findall(d.macros[name][1])
        if name in d.member_of:
            return [d.member_of[name]]
        if name in d.enums:
            return [t for _, v in d.enums[name] if v for t in IDENT.findall(v)]
        if name in d.structs:
            return IDENT.findall(d.structs[name])
        if name in d.typedefs:
            return IDENT.findall(d.typedefs[name])
        if name in d.alias_of:
            return [d.alias_of[name]]
        return []
    todo = list(want)
    while todo:
        n = todo.pop()
        for r in refs(n):
            if r not in want and (r in d.macros or r in d.enums or r in d.structs or r in d.typedefs
                                  or r in d.member_of or r in d.alias_of) and r.startswith(('D3D', '_D3D', 'LPD3D')):
                want.add(r)
                todo.append(r)
    enums_needed = set(d.member_of[n] for n in want if n in d.member_of) | (want & set(d.enums))
    structs_needed = set(d.alias_of.get(n, n) for n in want if d.alias_of.get(n, n) in d.structs)

    # Enum values.
    enum_value = {}
    for en, members in d.enums.items():
        cur = -1
        for k, v in members:
            if v is None:
                cur += 1
            else:
                val = evaluate(v, d.macros, enum_value)
                cur = val if val is not None else cur + 1
            enum_value[k] = cur

    def ren(text):
        return IDENT.sub(lambda m: rename(m.group(0)), text)

    def num(v):
        if isinstance(v, float):
            return repr(v) + 'f'
        if v < 0:
            return str(v)
        return '0x%08x' % v if v > 0xffff else str(v)

    out = ['// GENERATED by tools/gfx/gen_gfxtypes.py. Do not edit; rerun the script.',
           '//',
           '// Constants and structures of the engine\'s render device (gfx.h).  Their values',
           '// and layouts are the ones the renderer was written for (Direct3D 8\'s); only the',
           '// names the engine uses are declared.',
           '#pragma once',
           '#include <windows.h>',
           '',
           'typedef DWORD GFXCOLOR;',
           '']
    seen = {'D3DCOLOR'}
    for kind, name in d.order:
        if kind == 'typedef' and name in want and name not in seen:
            seen.add(name)
            out.append('typedef %s %s;' % (ren(d.typedefs[name]), rename(name)))
        elif kind == 'enum' and name in enums_needed and name not in seen:
            seen.add(name)
            out.append('enum %s {' % rename(name))
            for k, _ in d.enums[name]:
                out.append('    %s = %s,' % (rename(k), num(enum_value[k])))
            out.append('};')
            out.append('')
        elif kind == 'struct' and name in structs_needed and name not in seen:
            seen.add(name)
            body = ' '.join(d.structs[name].split())
            body = re.sub(r'\s*;\s*', ';\n    ', body).rstrip()
            body = re.sub(r'\{\s*', '{\n    ', body)
            body = re.sub(r'\s*\}', '\n    }', body)
            out.append('struct %s {' % rename(name))
            out.append('    ' + ren(body).rstrip().rstrip(' '))
            out.append('};')
            out.append('')
        elif kind == 'macro' and name in want and name not in seen:
            seen.add(name)
            params, body = d.macros[name]
            if params is None:
                v = evaluate(body, d.macros, enum_value)
                if v is not None and re.search(r'MAKE_D3D(HRESULT|STATUS)', body):
                    out.append('#define %s ((HRESULT)0x%08xL)' % (rename(name), v))
                else:
                    out.append('#define %s %s' % (rename(name), num(v) if v is not None else ren(body)))
            else:
                out.append('#define %s%s %s' % (rename(name), params, ren(body)))
    for a, t in sorted(d.alias_of.items()):
        if a in want and a.startswith('LP'):
            out.append('typedef %s* %s;' % (rename(t), rename(a)))
    out.append('')
    text = '\n'.join(out)
    text = re.sub(r'\n    \n', '\n', text)
    with open(args.out, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    print('wrote %s (%d names used, %d not found in the SDK)' % (args.out, len(used), len(missing)))
    if missing:
        print('not found:', ' '.join(missing))


if __name__ == '__main__':
    main()
