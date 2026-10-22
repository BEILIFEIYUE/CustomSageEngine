"""Convert Red Alert 3 (SAGE) D3D9 effect files (.fx) into Vulkan SPIR-V.

RA3's shaders are D3D9 effects: HLSL for shader model 2/3 plus the effect framework
(texture/sampler_state declarations, annotations, shader arrays, technique/pass blocks).
Neither DXC nor glslang understands the effect framework or the D3D9 sampler syntax, so
this tool:

  1. preprocesses the .fx (DXC -P, or a C preprocessor for development),
  2. parses the top level: structs, functions, global parameters, textures/samplers,
     shader arrays, techniques and passes,
  3. rewrites the code into modern HLSL:
       - every global parameter lives in one uniform buffer of float4 "registers" (_c[]),
         laid out the way D3D9 laid them out (explicit register(cN) bindings are kept),
         and is copied into a static variable at the start of each entry point;
       - each sampler becomes a combined image sampler; sampler2D/tex2D etc. are
         emulated with small structs and helper functions;
       - vertex inputs and stage outputs get fixed locations derived from their
         D3D9 semantics, so any vertex shader matches any pixel shader;
       - a wrapper entry point binds the "uniform" arguments of "compile vs_3_0 F(...)",
  4. compiles every shader used by a pass with DXC to SPIR-V,
  5. writes a description of the effect (parameters with their registers and default
     values, samplers with bindings and states, techniques/passes with render states and
     how the shader arrays are indexed) as JSON.

Usage:
  python fx2spirv.py <file.fx> --include <Shaders dir> --out <dir> [--dxc dxc.exe] [--emit-only]
  (--cpp "cpp -P -undef -nostdinc -x c" preprocesses with a C preprocessor instead of DXC)

The engine side (register upload, sampler binding, pass selection) reads the JSON.
"""
import argparse
import itertools
import json
import os
import re
import subprocess
import sys
import tempfile

# ---------------------------------------------------------------------------
# lexer
# ---------------------------------------------------------------------------
TOKEN_RE = re.compile(r'''
    (?P<ws>\s+)
  | (?P<comment>//[^\n]*|/\*.*?\*/)
  | (?P<string>"(?:[^"\\]|\\.)*")
  | (?P<number>(?:\d+\.\d*|\.\d+|\d+)(?:[eE][+-]?\d+)?[fFhHlLuU]?|0[xX][0-9a-fA-F]+[uUlL]*)
  | (?P<ident>[A-Za-z_][A-Za-z0-9_]*)
  | (?P<op><<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||\+\+|--|\+=|-=|\*=|/=|%=|&=|\|=|\^=|::|[{}()\[\];,.<>=+\-*/%!~&|^?:#])
''', re.S | re.X)


class Tok:
    __slots__ = ('kind', 'text', 'start', 'end')

    def __init__(self, kind, text, start, end):
        self.kind, self.text, self.start, self.end = kind, text, start, end

    def __repr__(self):
        return 'Tok(%s %r)' % (self.kind, self.text)


def lex(text):
    toks = []
    pos = 0
    while pos < len(text):
        m = TOKEN_RE.match(text, pos)
        if not m:
            raise SyntaxError('cannot tokenize near %r' % text[pos:pos + 40])
        kind = m.lastgroup
        if kind not in ('ws', 'comment'):
            toks.append(Tok(kind, m.group(), m.start(), m.end()))
        pos = m.end()
    return toks


def match_close(toks, i, open_='(', close=')'):
    """index of the token closing the bracket at toks[i]"""
    depth = 0
    for j in range(i, len(toks)):
        if toks[j].text == open_:
            depth += 1
        elif toks[j].text == close:
            depth -= 1
            if depth == 0:
                return j
    raise SyntaxError('unbalanced %s' % open_)


def split_commas(toks):
    """split a token list at top-level commas"""
    parts, cur, depth = [], [], 0
    for t in toks:
        if t.text in '([{':
            depth += 1
        elif t.text in ')]}':
            depth -= 1
        if t.text == ',' and depth == 0:
            parts.append(cur)
            cur = []
        else:
            cur.append(t)
    if cur:
        parts.append(cur)
    return parts


def text_of(src, toks):
    return src[toks[0].start:toks[-1].end] if toks else ''


# ---------------------------------------------------------------------------
# types
# ---------------------------------------------------------------------------
SCALARS = {'float': 'float', 'half': 'float', 'double': 'float', 'int': 'int', 'uint': 'uint',
           'bool': 'bool', 'dword': 'uint', 'DWORD': 'uint'}
TYPE_RE = re.compile(r'^(float|half|double|int|uint|bool|dword|DWORD)([1-4])?(?:x([1-4]))?$')
SAMPLER_TYPES = {'sampler': '2D', 'sampler1D': '2D', 'sampler2D': '2D', 'samplerCUBE': 'CUBE', 'sampler3D': '3D'}


def parse_type(name):
    """(base, rows, cols) for scalar/vector/matrix types, None otherwise"""
    m = TYPE_RE.match(name)
    if not m:
        return None
    base = SCALARS[m.group(1)]
    if m.group(3):
        return base, int(m.group(2)), int(m.group(3))
    return base, 1, int(m.group(2) or 1)


# ---------------------------------------------------------------------------
# effect parser
# ---------------------------------------------------------------------------
class Decl:
    """a global variable declaration"""

    def __init__(self):
        self.mods = []          # static, const, shared, uniform, row_major, ...
        self.type = None
        self.name = None
        self.array = None       # token list of the array size expression
        self.semantic = None
        self.register = None    # e.g. 'c5', 'vs,c128'
        self.annotations = {}
        self.init = None        # token list
        self.init_text = None


class Effect:
    def __init__(self, src):
        self.src = src
        self.toks = lex(src)
        self.items = []         # (kind, data) in source order
        self.structs = {}       # name -> [(type, name, arraysize_tokens, semantic, mods)]
        self.functions = {}     # name -> [function dicts]
        self.globals = []       # Decl
        self.textures = {}      # texture name -> annotations
        self.samplers = []      # dicts
        self.shader_arrays = {} # name -> (kind, [compile tokens])
        self.techniques = []
        self.static_ints = {}
        self.parse()

    # -- helpers ------------------------------------------------------------
    def annotations(self, toks):
        """parse '< type name = value; ... >' into a dict"""
        out = {}
        for stmt in self._split(toks, ';'):
            if len(stmt) >= 4 and stmt[2].text == '=':
                val = text_of(self.src, stmt[3:])
                if val.startswith('"'):
                    val = json.loads(val)
                out[stmt[1].text] = val
        return out

    @staticmethod
    def _split(toks, sep):
        parts, cur, depth = [], [], 0
        for t in toks:
            if t.text in '([{':
                depth += 1
            elif t.text in ')]}':
                depth -= 1
            if t.text == sep and depth == 0:
                parts.append(cur)
                cur = []
            else:
                cur.append(t)
        if cur:
            parts.append(cur)
        return parts

    # -- top level ----------------------------------------------------------
    def parse(self):
        toks = self.toks
        i = 0
        while i < len(toks):
            t = toks[i]
            if t.text == '#':  # leftover #pragma / #line
                line_end = self.src.find('\n', t.start)
                while i < len(toks) and toks[i].start < line_end:
                    i += 1
                continue
            if t.text == ';':
                i += 1
                continue
            if t.text == 'struct' and i + 2 < len(toks) and toks[i + 2].text == '{':
                i = self.parse_struct(i)
                continue
            if t.text in ('technique', 'technique9', 'technique10'):
                i = self.parse_technique(i)
                continue
            # a statement: up to ';' at depth 0, or a function body
            j = i
            depth = 0
            in_ann = False
            seen_paren = False
            seen_eq = False
            while j < len(toks):
                x = toks[j].text
                if in_ann:
                    if x == '>':
                        in_ann = False
                elif x in '([{':
                    if x == '{' and depth == 0 and seen_paren and not seen_eq:
                        break  # function body
                    if x == '(' and depth == 0:
                        seen_paren = True
                    depth += 1
                elif x in ')]}':
                    depth -= 1
                elif depth == 0 and x == '<':
                    in_ann = True
                elif depth == 0 and x == '=':
                    seen_eq = True
                elif depth == 0 and x == ';':
                    break
                j += 1
            if j < len(toks) and toks[j].text == '{':
                end = match_close(toks, j, '{', '}')
                self.parse_function(toks[i:j], toks[j:end + 1])
                i = end + 1
            else:
                self.parse_statement(toks[i:j])
                i = j + 1

    def parse_struct(self, i):
        toks = self.toks
        name = toks[i + 1].text
        end = match_close(toks, i + 2, '{', '}')
        members = []
        for stmt in self._split(toks[i + 3:end], ';'):
            if not stmt:
                continue
            mods = []
            k = 0
            while stmt[k].text in ('row_major', 'column_major', 'linear', 'centroid', 'nointerpolation',
                                   'noperspective', 'sample', 'const'):
                mods.append(stmt[k].text)
                k += 1
            mtype = stmt[k].text
            mname = stmt[k + 1].text
            k += 2
            arr = None
            if k < len(stmt) and stmt[k].text == '[':
                e = match_close(stmt, k, '[', ']')
                arr = stmt[k + 1:e]
                k = e + 1
            sem = None
            if k < len(stmt) and stmt[k].text == ':':
                sem = stmt[k + 1].text
            members.append({'type': mtype, 'name': mname, 'array': arr, 'semantic': sem, 'mods': mods})
        self.structs[name] = members
        self.items.append(('struct', name))
        e = end + 1
        if e < len(toks) and toks[e].text == ';':
            e += 1
        return e

    def parse_function(self, head, body):
        # head: [mods] rettype name ( params ) [: semantic]
        p = next(k for k, t in enumerate(head) if t.text == '(')
        q = match_close(head, p)
        name = head[p - 1].text
        rettype = head[p - 2].text if p >= 2 else 'void'
        mods = [t.text for t in head[:p - 2]]
        sem = head[q + 2].text if q + 2 < len(head) and head[q + 1].text == ':' else None
        params = []
        for ptoks in split_commas(head[p + 1:q]):
            if len(ptoks) == 1 and ptoks[0].text == 'void':     # "f(void)"
                continue
            params.append(self.parse_param(ptoks))
        f = {'name': name, 'ret': rettype, 'mods': mods, 'semantic': sem, 'params': params,
             'head': head, 'body': body, 'start': head[0].start, 'end': body[-1].end}
        self.functions.setdefault(name, []).append(f)
        self.items.append(('function', f))

    def parse_param(self, ptoks):
        mods = []
        k = 0
        while ptoks[k].text in ('in', 'out', 'inout', 'uniform', 'const', 'centroid', 'linear',
                                'nointerpolation', 'noperspective', 'row_major', 'column_major'):
            mods.append(ptoks[k].text)
            k += 1
        ptype = ptoks[k].text
        pname = ptoks[k + 1].text
        k += 2
        arr = None
        if k < len(ptoks) and ptoks[k].text == '[':
            e = match_close(ptoks, k, '[', ']')
            arr = text_of(self.src, ptoks[k + 1:e])
            k = e + 1
        sem = None
        if k < len(ptoks) and ptoks[k].text == ':':
            sem = ptoks[k + 1].text
            k += 2
        init = text_of(self.src, ptoks[k + 1:]) if k < len(ptoks) and ptoks[k].text == '=' else None
        return {'mods': mods, 'type': ptype, 'name': pname, 'array': arr, 'semantic': sem, 'init': init,
                'tokens': ptoks}

    def parse_statement(self, st):
        if not st:
            return
        first = st[0].text
        if first in ('vertexshader', 'pixelshader', 'VertexShader', 'PixelShader'):
            # vertexshader Name[N] = { compile ..., ... }
            name = st[1].text
            eq = next(k for k, t in enumerate(st) if t.text == '=')
            lb = eq + 1
            rb = match_close(st, lb, '{', '}')
            entries = [e for e in split_commas(st[lb + 1:rb]) if e]
            self.shader_arrays[name] = ('vs' if first.lower().startswith('vertex') else 'ps', entries)
            return
        if first == 'string':
            return
        # a declaration (or a function prototype)
        if any(t.text == '(' for t in st[:4]) and not any(t.text == '=' for t in st):
            self.items.append(('prototype', st))
            return
        d = Decl()
        k = 0
        while st[k].text in ('static', 'const', 'shared', 'uniform', 'extern', 'volatile', 'row_major',
                             'column_major', 'groupshared'):
            d.mods.append(st[k].text)
            k += 1
        d.type = st[k].text
        d.name = st[k + 1].text
        k += 2
        if k < len(st) and st[k].text == '[':
            e = match_close(st, k, '[', ']')
            d.array = st[k + 1:e]
            k = e + 1
        while k < len(st) and st[k].text == ':':
            if st[k + 1].text == 'register':
                e = match_close(st, k + 2)
                d.register = ''.join(t.text for t in st[k + 3:e])
                k = e + 1
            else:
                d.semantic = st[k + 1].text
                k += 2
        if k < len(st) and st[k].text == '<':
            e = next(m for m in range(k, len(st)) if st[m].text == '>')
            d.annotations = self.annotations(st[k + 1:e])
            k = e + 1
        if k < len(st) and st[k].text == '=':
            d.init = st[k + 1:]
            d.init_text = text_of(self.src, d.init)
        if d.type == 'texture' or d.type.startswith('texture'):
            self.textures[d.name] = d.annotations
            return
        if d.type in SAMPLER_TYPES:
            states = {}
            texture = None
            if d.init and d.init[0].text == 'sampler_state':
                body = d.init[2:-1]
                for s in self._split(body, ';'):
                    if len(s) >= 3 and s[1].text == '=':
                        key = s[0].text
                        if key.lower() == 'texture':
                            texture = s[3].text if s[2].text in ('<', '(') else s[2].text
                        else:
                            states[key] = text_of(self.src, s[2:])
            elif d.init:  # static const sampler2D X = OtherSampler;
                self.items.append(('sampler_alias', (d.name, d.init[0].text)))
                return
            self.samplers.append({'name': d.name, 'kind': SAMPLER_TYPES[d.type], 'texture': texture,
                                  'states': states, 'annotations': d.annotations})
            return
        if 'static' in d.mods:
            if d.type == 'int' and 'const' in d.mods and d.init and not d.array:
                self.static_ints[d.name] = d.init_text
            self.items.append(('static', d))
            return
        self.globals.append(d)
        self.items.append(('global', d))

    def parse_technique(self, i):
        toks = self.toks
        name = toks[i + 1].text
        j = i + 2
        ann = {}
        if toks[j].text == '<':
            e = next(m for m in range(j, len(toks)) if toks[m].text == '>')
            ann = self.annotations(toks[j + 1:e])
            j = e + 1
        end = match_close(toks, j, '{', '}')
        passes = []
        k = j + 1
        while k < end:
            if toks[k].text != 'pass':
                k += 1
                continue
            pname = toks[k + 1].text
            m = k + 2
            pann = {}
            if toks[m].text == '<':
                e = next(x for x in range(m, end) if toks[x].text == '>')
                pann = self.annotations(toks[m + 1:e])
                m = e + 1
            pend = match_close(toks, m, '{', '}')
            states = []
            for s in self._split(toks[m + 1:pend], ';'):
                if len(s) >= 3 and s[1].text == '=':
                    states.append((s[0].text, s[2:]))
            passes.append({'name': pname, 'annotations': pann, 'states': states})
            k = pend + 1
        self.techniques.append({'name': name, 'annotations': ann, 'passes': passes})
        return end + 1


# ---------------------------------------------------------------------------
# constant evaluation (static ints, array indices, default values)
# ---------------------------------------------------------------------------
class _ExprParser:
    """evaluates HLSL constant expressions (numbers, names, calls, ?:, logic, arithmetic, {lists})"""
    BINARY = [('||',), ('&&',), ('==', '!='), ('<', '>', '<=', '>='), ('+', '-'), ('*', '/', '%')]

    def __init__(self, text, env):
        self.toks = [t.text for t in lex(text)]
        self.k = 0
        self.env = env

    def peek(self):
        return self.toks[self.k] if self.k < len(self.toks) else None

    def take(self, expect=None):
        t = self.peek()
        if expect is not None and t != expect:
            raise SyntaxError('expected %s, got %s' % (expect, t))
        self.k += 1
        return t

    def parse(self):
        v = self.ternary()
        if self.peek() is not None:
            raise SyntaxError('unexpected %s' % self.peek())
        return v

    def ternary(self):
        c = self.binary(0)
        if self.peek() == '?':
            self.take()
            a = self.ternary()
            self.take(':')
            b = self.ternary()
            return a if _truth(c) else b
        return c

    def binary(self, level):
        if level == len(self.BINARY):
            return self.unary()
        v = self.binary(level + 1)
        while self.peek() in self.BINARY[level]:
            op = self.take()
            w = self.binary(level + 1)
            v = _binop(op, v, w)
        return v

    def unary(self):
        t = self.peek()
        if t == '-':
            self.take()
            return _binop('*', -1.0, self.unary())
        if t == '+':
            self.take()
            return self.unary()
        if t == '!':
            self.take()
            return not _truth(self.unary())
        if t == '(':
            # cast "(int)x" or parenthesis
            if self.k + 2 < len(self.toks) and self.toks[self.k + 2] == ')' and \
                    self.toks[self.k + 1] in ('int', 'float', 'bool', 'uint', 'half'):
                self.take()
                cast = self.take()
                self.take(')')
                v = self.unary()
                return {'int': int, 'uint': int, 'bool': _truth}.get(cast, float)(v)
            self.take()
            v = self.ternary()
            self.take(')')
            return self.postfix(v)
        return self.postfix(self.primary())

    def primary(self):
        t = self.take()
        if t == '{':
            items = []
            while self.peek() != '}':
                items.append(self.ternary())
                if self.peek() == ',':
                    self.take()
            self.take('}')
            return items
        if re.match(r'^(0[xX][0-9a-fA-F]+|[0-9.])', t):
            t2 = t.rstrip('fFhHlLuU') if not t.lower().startswith('0x') else t.rstrip('uUlL')
            if t2.lower().startswith('0x'):
                return int(t2, 16)
            return float(t2) if ('.' in t2 or 'e' in t2.lower()) else int(t2)
        if t in ('true', 'false'):
            return t == 'true'
        if self.peek() == '(':
            self.take()
            args = []
            while self.peek() != ')':
                args.append(self.ternary())
                if self.peek() == ',':
                    self.take()
            self.take(')')
            if t not in self.env:
                raise NameError(t)
            return self.env[t](*args)
        if t not in self.env:
            raise NameError(t)
        return self.env[t]

    def postfix(self, v):
        while self.peek() in ('.', '['):
            if self.take() == '.':
                name = self.take()
                v = getattr(v, name) if not isinstance(v, list) else \
                    [v['xyzw'.index(c)] if c in 'xyzw' else v['rgba'.index(c)] for c in name]
                if isinstance(v, list) and len(v) == 1:
                    v = v[0]
            else:
                i = self.ternary()
                self.take(']')
                v = v[int(i)]
        return v


class _Members:
    """a struct parameter's members in index expressions"""


def _truth(v):
    return bool(v) if not isinstance(v, list) else any(v)


def _binop(op, a, b):
    if isinstance(a, list) or isinstance(b, list):
        n = len(a) if isinstance(a, list) else len(b)
        aa = a if isinstance(a, list) else [a] * n
        bb = b if isinstance(b, list) else [b] * n
        return [_binop(op, x, y) for x, y in zip(aa, bb)]
    if op == '||':
        return _truth(a) or _truth(b)
    if op == '&&':
        return _truth(a) and _truth(b)
    if op == '/' and isinstance(a, int) and isinstance(b, int) and not isinstance(a, bool):
        return int(a / b)
    return {'==': lambda: a == b, '!=': lambda: a != b, '<': lambda: a < b, '>': lambda: a > b,
            '<=': lambda: a <= b, '>=': lambda: a >= b, '+': lambda: a + b, '-': lambda: a - b,
            '*': lambda: a * b, '/': lambda: a / b, '%': lambda: a % b}[op]()


def _vec(n):
    def make(*args):
        out = []
        for a in args:
            out += a if isinstance(a, list) else [a]
        if len(out) == 1:
            out = out * n
        return [float(x) for x in out]
    return make


def _elementwise(fn):
    def f(a, *b):
        if isinstance(a, list):
            return [fn(x, *[(y[i] if isinstance(y, list) else y) for y in b]) for i, x in enumerate(a)]
        return fn(a, *b)
    return f


EVAL_ENV = {'pow': _elementwise(lambda a, b: a ** b), 'min': min, 'max': max,
            'clamp': _elementwise(lambda x, a, b: max(a, min(b, x))),
            'abs': abs, 'int': int, 'float': float, 'bool': bool,
            'float1': _vec(1), 'float2': _vec(2), 'float3': _vec(3), 'float4': _vec(4),
            'int2': _vec(2), 'int3': _vec(3), 'int4': _vec(4), 'half3': _vec(3), 'half4': _vec(4)}


def evaluate(text, names=None):
    env = dict(EVAL_ENV)
    env.update(names or {})
    return _ExprParser(text, env).parse()


# ---------------------------------------------------------------------------
# register layout (D3D9 rules: every scalar/vector/struct member starts a register;
# matrices take one register per column (column_major) or per row (row_major))
# ---------------------------------------------------------------------------
class Layout:
    def __init__(self, effect):
        self.e = effect
        self.consts = {}

    def array_len(self, toks):
        if toks is None:
            return None
        return int(evaluate(text_of(self.e.src, toks), self.consts))

    def regs(self, typename, mods=()):
        t = parse_type(typename)
        if t:
            base, rows, cols = t
            if rows > 1 or ('row_major' in mods and cols > 1 and False):
                return rows if 'row_major' in mods else cols
            return 1
        if typename in self.e.structs:
            total = 0
            for m in self.e.structs[typename]:
                n = self.array_len(m['array']) or 1
                total += n * self.regs(m['type'], m['mods'])
            return total
        raise ValueError('unknown type %s' % typename)

    def load_code(self, typename, mods, reg, lhs, out):
        """emit statements copying registers into lhs"""
        t = parse_type(typename)
        if t:
            base, rows, cols = t
            sw = 'xyzw'
            if rows > 1:  # matrix
                if 'row_major' in mods:
                    rows_src = ['_c[%d].%s' % (reg + r, sw[:cols]) for r in range(rows)]
                    out.append('%s = %s(%s);' % (lhs, typename, ', '.join(rows_src)))
                else:
                    cols_src = ['_c[%d].%s' % (reg + c, sw[:rows]) for c in range(cols)]
                    out.append('%s = transpose(float%dx%d(%s));' % (lhs, cols, rows, ', '.join(cols_src)))
                return
            v = '_c[%d].%s' % (reg, sw[:cols])
            if base == 'float':
                out.append('%s = %s;' % (lhs, v))
            elif base == 'bool':
                out.append('%s = (%s != 0);' % (lhs, v))
            else:
                out.append('%s = (%s)%s;' % (lhs, typename, v))
            return
        r = reg
        for m in self.e.structs[typename]:
            n = self.array_len(m['array'])
            per = self.regs(m['type'], m['mods'])
            if n is None:
                self.load_code(m['type'], m['mods'], r, '%s.%s' % (lhs, m['name']), out)
                r += per
            else:
                for k in range(n):
                    self.load_code(m['type'], m['mods'], r, '%s.%s[%d]' % (lhs, m['name'], k), out)
                    r += per

    def flatten_default(self, typename, mods, value, reg, out):
        """value (python) -> {(register, component): float}"""
        t = parse_type(typename)
        if t:
            base, rows, cols = t
            vals = value if isinstance(value, list) else [value]
            vals = [float(v) for v in _flatten(vals)]
            if rows > 1:
                for r in range(rows):
                    for c in range(cols):
                        k = r * cols + c
                        if k < len(vals):
                            if 'row_major' in mods:
                                out[(reg + r, c)] = vals[k]
                            else:
                                out[(reg + c, r)] = vals[k]
                return
            if len(vals) == 1 and cols > 1:
                vals = vals * cols
            for c in range(min(cols, len(vals))):
                out[(reg, c)] = vals[c]
            return
        r = reg
        values = value if isinstance(value, list) else [value]
        for idx, m in enumerate(self.e.structs[typename]):
            n = self.array_len(m['array'])
            per = self.regs(m['type'], m['mods'])
            v = values[idx] if idx < len(values) else 0.0
            if n is None:
                self.flatten_default(m['type'], m['mods'], v, r, out)
                r += per
            else:
                for k in range(n):
                    self.flatten_default(m['type'], m['mods'], v[k] if isinstance(v, list) else v, r, out)
                    r += per


def _flatten(x):
    for v in x:
        if isinstance(v, list):
            yield from _flatten(v)
        else:
            yield v


# ---------------------------------------------------------------------------
# semantics -> Vulkan locations
# ---------------------------------------------------------------------------
# Fixed vertex attribute locations. Arrayed inputs ("float3 Position[2] : POSITION" uses POSITION0 and
# POSITION1) need consecutive locations, hence the pairs.
VERTEX_INPUT_LOCATIONS = {'POSITION0': 0, 'POSITION1': 1, 'NORMAL0': 2, 'NORMAL1': 3, 'TANGENT0': 4, 'BINORMAL0': 5,
                          'COLOR0': 6, 'COLOR1': 7, 'BLENDINDICES0': 8, 'BLENDWEIGHT0': 9,
                          'PSIZE0': 18, 'FOG0': 19}
for _n in range(8):
    VERTEX_INPUT_LOCATIONS['TEXCOORD%d' % _n] = 10 + _n


def split_semantic(sem):
    centroid = sem.lower().endswith('_centroid')
    if centroid:
        sem = sem[:-len('_centroid')]
    m = re.match(r'^([A-Za-z_]+?)(\d*)$', sem)
    name, idx = m.group(1).upper(), int(m.group(2) or 0)
    return name, idx, centroid


# varyings with other semantics: name -> (first location, count), after TEXCOORD 0-15, COLOR 16-17, FOG 18
VARYING_EXTRA_LOCATIONS = {'NORMAL': (20, 4), 'TANGENT': (24, 2), 'BINORMAL': (26, 2)}


def stage_io(sem, stage, role, rows=1):
    """(new semantic text, location or None, extra modifiers) for a varying"""
    name, idx, centroid = split_semantic(sem)
    mods = ['centroid'] if centroid else []
    if stage == 'vs' and role == 'in':
        key = '%s%d' % (name, idx)
        if key not in VERTEX_INPUT_LOCATIONS:
            raise ValueError('vertex input semantic %s has no location' % sem)
        return '%s%d' % (name, idx), VERTEX_INPUT_LOCATIONS[key], mods
    if name in ('POSITION', 'SV_POSITION') and (stage == 'vs' and role == 'out' or stage == 'ps' and role == 'in'):
        return 'SV_Position', None, []
    if stage == 'ps' and role == 'out':
        if name == 'COLOR':
            return 'SV_Target%d' % idx, None, []
        if name == 'DEPTH':
            return 'SV_Depth', None, []
    if name == 'TEXCOORD':
        return 'TEXCOORD%d' % idx, idx, mods
    if name == 'COLOR':
        return 'COLOR%d' % idx, 16 + idx, mods
    if name == 'FOG':
        return 'FOG', 18, mods
    if name == 'PSIZE' and stage == 'vs' and role == 'out':
        return 'PSIZE', None, []
    # SM3 lets any semantic carry a varying (CC4 terrain depth/normal passes: NORMAL, BINORMAL, TANGENT)
    if name in VARYING_EXTRA_LOCATIONS and idx < VARYING_EXTRA_LOCATIONS[name][1]:
        return '%s%d' % (name, idx), VARYING_EXTRA_LOCATIONS[name][0] + idx, mods
    raise ValueError('unsupported %s %s semantic %s' % (stage, role, sem))


# ---------------------------------------------------------------------------
# HLSL generation
# ---------------------------------------------------------------------------
PRELUDE = r'''
// ---- generated by tools/ra3shaders/fx2spirv.py: D3D9 sampler emulation ----
struct _sampler2D { Texture2D t; SamplerState s; };
struct _samplerCUBE { TextureCube t; SamplerState s; };
struct _sampler3D { Texture3D t; SamplerState s; };
float4 tex2D(_sampler2D s, float2 uv) { return s.t.Sample(s.s, uv); }
float4 tex2D(_sampler2D s, float2 uv, float2 dx, float2 dy) { return s.t.SampleGrad(s.s, uv, dx, dy); }
float4 tex2Dgrad(_sampler2D s, float2 uv, float2 dx, float2 dy) { return s.t.SampleGrad(s.s, uv, dx, dy); }
float4 tex2Dlod(_sampler2D s, float4 uv) { return s.t.SampleLevel(s.s, uv.xy, uv.w); }
float4 tex2Dbias(_sampler2D s, float4 uv) { return s.t.SampleBias(s.s, uv.xy, uv.w); }
float4 tex2Dproj(_sampler2D s, float4 uv) { return s.t.Sample(s.s, uv.xy / uv.w); }
float4 texCUBE(_samplerCUBE s, float3 d) { return s.t.Sample(s.s, d); }
float4 texCUBElod(_samplerCUBE s, float4 d) { return s.t.SampleLevel(s.s, d.xyz, d.w); }
float4 texCUBEbias(_samplerCUBE s, float4 d) { return s.t.SampleBias(s.s, d.xyz, d.w); }
float4 tex3D(_sampler3D s, float3 uv) { return s.t.Sample(s.s, uv); }
float4 tex3Dlod(_sampler3D s, float4 uv) { return s.t.SampleLevel(s.s, uv.xyz, uv.w); }
// lit() as D3D defines it: (1, max(0, n.l), n.l < 0 || n.h < 0 ? 0 : pow(n.h, m), 1). DXC's SPIR-V
// back end gets the specular term wrong (n.h * m), which turns every specular surface white, so the
// effects call this one instead (the ident `lit` is renamed when the source is rewritten)
float4 _lit(float n_dot_l, float n_dot_h, float m)
{
	const float specular = (n_dot_l < 0 || n_dot_h < 0) ? 0 : pow(max(n_dot_h, 0), m);
	return float4(1, max(0, n_dot_l), specular, 1);
}
// FXC truncated vector arguments of scalar intrinsics silently
float4 _lit(float4 n_dot_l, float4 n_dot_h, float m) { return _lit(n_dot_l.x, n_dot_h.x, m); }
'''

# only added when an effect uses tex1D (CC3 postfx depth of field), so the other effects' HLSL stays the same.
# 1D textures are bound as 2D textures of height 1 (SAMPLER_TYPES)
PRELUDE_1D = r'''
float4 tex1D(_sampler2D s, float u) { return s.t.Sample(s.s, float2(u, 0.5)); }
float4 tex1Dlod(_sampler2D s, float4 u) { return s.t.SampleLevel(s.s, float2(u.x, 0.5), u.w); }
'''

TEXTURE_TYPES = {'2D': ('Texture2D', '_sampler2D'), 'CUBE': ('TextureCube', '_samplerCUBE'),
                 '3D': ('Texture3D', '_sampler3D')}

ALPHA_TEST_REGISTER_NAME = '_AlphaTest'  # x = enable, y = reference (0..1), z = compare function, w = output gamma


class Converter:
    def __init__(self, effect, register_defines, global_binds=None):
        self.global_binds = global_binds or {}
        self.e = effect
        self.L = Layout(effect)
        self.regdefs = register_defines
        self.resolve_static_ints()
        self.assign_registers()
        self.assign_samplers()

    # -- constants ----------------------------------------------------------
    def resolve_static_ints(self):
        pending = dict(self.e.static_ints)
        for _ in range(20):
            done = []
            for k, v in pending.items():
                try:
                    self.L.consts[k] = int(evaluate(v, self.L.consts))
                    done.append(k)
                except Exception:
                    pass
            for k in done:
                del pending[k]
            if not pending:
                break
        for name, value in re.findall(r'#define\s+(\w+)\s+(\d+)\b', self.regdefs):
            self.L.consts.setdefault(name, int(value))
        # other static constants (static const bool HasRecolorColors = false; static const WW3DFog Fog = {...})
        # can appear in shader array index expressions
        import types
        self.static_values = {}
        for kind, d in self.e.items:
            if kind != 'static' or not d.init_text or d.array or d.name in self.L.consts:
                continue
            try:
                v = evaluate(d.init_text, self.L.consts)
            except Exception:
                continue
            if d.type in self.e.structs and isinstance(v, list):
                v = types.SimpleNamespace(**{m['name']: v[k] for k, m in enumerate(self.e.structs[d.type])
                                             if k < len(v)})
            self.static_values[d.name] = v

    # -- registers ----------------------------------------------------------
    def explicit_register(self, d):
        if not d.register:
            return None
        r = d.register.split(',')[-1].strip()
        bank = r[0]
        ref = r[1:]
        if not ref.isdigit():
            if ref not in self.L.consts:
                raise ValueError('%s: unknown register %s' % (d.name, r))
            ref = self.L.consts[ref]
        return bank, int(ref)

    def assign_registers(self):
        self.params = []
        used = {}
        auto = []
        for d in self.e.globals:
            n = self.L.array_len(d.array)
            size = (n or 1) * self.L.regs(d.type, d.mods)
            reg = self.explicit_register(d)
            p = {'name': d.name, 'type': d.type, 'array': n, 'registers': size, 'decl': d,
                 'bind': d.annotations.get('SasBindAddress') or self.global_binds.get(d.name),
                 'semantic': d.semantic}
            if reg and reg[0] == 'c':
                p['register'] = reg[1]
                for r in range(reg[1], reg[1] + size):
                    if r in used:
                        raise ValueError('register c%d used by %s and %s' % (r, used[r], d.name))
                    used[r] = d.name
            else:
                auto.append(p)
            self.params.append(p)
        nxt = max([256] + [r + 1 for r in used])
        for p in auto:
            p['register'] = nxt
            nxt += p['registers']
        self.alpha_test_register = nxt
        self.register_count = nxt + 1
        # default values
        for p in self.params:
            d = p['decl']
            vals = {}
            if d.init_text:
                try:
                    v = evaluate(d.init_text, self.L.consts)
                    if p['array']:
                        per = self.L.regs(d.type, d.mods)
                        # {{a, b, c}} -> {a, b, c}: the effect syntax allows extra braces
                        while isinstance(v, list) and len(v) == 1 and isinstance(v[0], list) and p['array'] != 1:
                            v = v[0]
                        for k in range(p['array']):
                            if isinstance(v, list) and k < len(v):
                                self.L.flatten_default(d.type, d.mods, v[k], p['register'] + k * per, vals)
                    else:
                        self.L.flatten_default(d.type, d.mods, v, p['register'], vals)
                except Exception as ex:
                    p['default_error'] = '%s: %s' % (type(ex).__name__, ex)
            p['default'] = vals

    def assign_samplers(self):
        for b, s in enumerate(self.e.samplers):
            s['binding'] = 1 + b

    # -- code ---------------------------------------------------------------
    def rewrite_tokens(self, toks, start, end, stage, struct_roles, in_function=True):
        """source text [start, end) with identifiers rewritten"""
        src = self.e.src
        out = []
        pos = start
        sampler_names = {s['name']: s for s in self.e.samplers}
        aliases = dict(a for k, a in self.e.items if k == 'sampler_alias')
        float4_arrays = {p['name']: p for p in self.params
                         if p['array'] and parse_type(p['type']) and parse_type(p['type'])[1] == 1}
        sel = [t for t in toks if start <= t.start < end]
        k = 0
        while k < len(sel):
            t = sel[k]
            rep = None
            if t.kind == 'ident':
                prev = sel[k - 1].text if k else ''
                if prev == '.':
                    pass
                elif t.text in SAMPLER_TYPES:
                    rep = TEXTURE_TYPES[SAMPLER_TYPES[t.text]][1]
                elif t.text == 'uniform':
                    rep = ''
                elif t.text == 'lit' and k + 1 < len(sel) and sel[k + 1].text == '(':
                    rep = '_lit'   # (see PRELUDE)
                elif t.text in aliases:
                    rep = '_get_%s()' % aliases[t.text]
                elif t.text in sampler_names:
                    rep = '_get_%s()' % t.text
                elif t.text in float4_arrays and k + 1 < len(sel) and sel[k + 1].text == '[':
                    p = float4_arrays[t.text]
                    close = match_close(sel, k + 1, '[', ']')
                    inner_start, inner_end = sel[k + 1].end, sel[close].start
                    inner = self.rewrite_tokens(toks, inner_start, inner_end, stage, struct_roles)
                    base, rows, cols = parse_type(p['type'])
                    sw = '' if cols == 4 else '.' + 'xyzw'[:cols]
                    expr = '_c[%d + (%s)]%s' % (p['register'], inner, sw)
                    if base == 'bool':
                        expr = '(%s != 0)' % expr
                    elif base != 'float':
                        expr = '((%s)%s)' % (p['type'], expr)
                    out.append(src[pos:t.start])
                    out.append(expr)
                    pos = sel[close].end
                    k = close + 1
                    continue
            if rep is not None:
                out.append(src[pos:t.start])
                out.append(rep)
                pos = t.end
            k += 1
        out.append(src[pos:end])
        return ''.join(out)

    def struct_text(self, name, stage, role):
        lines = ['struct %s\n{' % name]
        for m in self.e.structs[name]:
            mods = [x for x in m['mods']]
            arr = '[%s]' % text_of(self.e.src, m['array']) if m['array'] else ''
            sem = ''
            loc = ''
            if m['semantic'] and role:
                rows = 1
                pt = parse_type(m['type'])
                newsem, location, extra = stage_io(m['semantic'], stage, role)
                mods += [x for x in extra if x not in mods]
                sem = ' : ' + newsem
                if location is not None:
                    loc = '[[vk::location(%d)]] ' % location
            elif m['semantic']:
                sem = ''  # struct not used for stage IO in this stage: drop semantics
            lines.append('\t%s%s%s %s%s%s;' % (loc, ' '.join(mods) + (' ' if mods else ''), m['type'],
                                               m['name'], arr, sem))
        lines.append('};')
        return '\n'.join(lines)

    def reachable(self, entry_name):
        """names of the functions the entry point can call (FXC ignored errors in dead code;
        DXC does not, e.g. out-of-range constant indices in the unused two-bone skinning path)"""
        seen = set()
        todo = [entry_name]
        # functions called in the initialisers of static constants (GpuParticlePerpendicularBottom:
        # GEOMETRY_VERTEX_CORNERS[] = { fixup(float3(...)), ... }) are always kept
        for kind, data in self.e.items:
            if kind == 'static' and data.init:
                init = data.init
                for k in range(len(init) - 1):
                    if init[k].kind == 'ident' and init[k + 1].text == '(':
                        todo.append(init[k].text)
        while todo:
            n = todo.pop()
            if n in seen or n not in self.e.functions:
                continue
            seen.add(n)
            for f in self.e.functions[n]:
                body = f['body']
                for k in range(len(body) - 1):
                    if body[k].kind == 'ident' and body[k + 1].text == '(':
                        todo.append(body[k].text)
        return seen

    def program(self, stage, struct_roles, entry_name=None):
        """the converted effect source for one stage (without entry wrapper)"""
        keep = self.reachable(entry_name) if entry_name else None
        out = [PRELUDE]
        if re.search(r'\btex1D', self.e.src):
            out.append(PRELUDE_1D)
        out.append('cbuffer _Registers : register(b0) { float4 _c[%d]; };' % self.register_count)
        for s in self.e.samplers:
            tex_type = TEXTURE_TYPES[s['kind']][0]
            out.append('[[vk::combinedImageSampler]][[vk::binding(%d)]] %s _t_%s;' % (s['binding'], tex_type, s['name']))
            out.append('[[vk::combinedImageSampler]][[vk::binding(%d)]] SamplerState _s_%s;' % (s['binding'], s['name']))
            out.append('%s _get_%s() { %s r; r.t = _t_%s; r.s = _s_%s; return r; }' % (
                TEXTURE_TYPES[s['kind']][1], s['name'], TEXTURE_TYPES[s['kind']][1], s['name'], s['name']))
        float4_arrays = {p['name'] for p in self.params
                         if p['array'] and parse_type(p['type']) and parse_type(p['type'])[1] == 1}
        src = self.e.src
        for kind, data in self.e.items:
            if kind == 'struct':
                out.append(self.struct_text(data, stage, struct_roles.get(data)))
            elif kind == 'function':
                f = data
                if keep is not None and f['name'] not in keep:
                    continue
                out.append(self.rewrite_tokens(self.e.toks, f['start'], f['end'], stage, struct_roles))
            elif kind == 'prototype':
                proto_name = next((data[k - 1].text for k in range(1, len(data)) if data[k].text == '('), None)
                if keep is not None and proto_name not in keep:
                    continue
                out.append(self.rewrite_tokens(self.e.toks, data[0].start, data[-1].end, stage, struct_roles) + ';')
            elif kind == 'static':
                d = data
                mods = ' '.join(m for m in d.mods if m != 'shared')
                arr = '[%s]' % text_of(src, d.array) if d.array else ''
                init = ' = ' + self.rewrite_tokens(self.e.toks, d.init[0].start, d.init[-1].end, stage,
                                                   struct_roles) if d.init else ''
                out.append('%s %s %s%s%s;' % (mods, d.type, d.name, arr, init))
            elif kind == 'global':
                d = data
                if d.name in float4_arrays:
                    continue
                arr = '[%s]' % text_of(src, d.array) if d.array else ''
                mods = ' '.join(m for m in d.mods if m in ('row_major', 'column_major'))
                out.append('static %s %s %s%s;' % (mods, d.type, d.name, arr))
        # uniform loader
        load = []
        for p in self.params:
            if p['name'] in float4_arrays:
                continue
            d = p['decl']
            per = self.L.regs(d.type, d.mods)
            if p['array']:
                for k in range(p['array']):
                    self.L.load_code(d.type, d.mods, p['register'] + k * per, '%s[%d]' % (d.name, k), load)
            else:
                self.L.load_code(d.type, d.mods, p['register'], d.name, load)
        out.append('void _load_registers()\n{\n\t' + '\n\t'.join(load) + '\n}')
        return '\n\n'.join(out) + '\n'

    # -- entry points -------------------------------------------------------
    def find_function(self, name, nargs):
        cands = [f for f in self.e.functions.get(name, [])
                 if sum(1 for p in f['params'] if 'uniform' in p['mods']) == nargs]
        if not cands:
            # trailing uniform parameters with default values (CC3 Terrain: uniform bool isTextureAtlasEnabled = false)
            cands = [f for f in self.e.functions.get(name, [])
                     if sum(1 for p in f['params'] if 'uniform' in p['mods'] and p['init'] is None) <= nargs
                     <= sum(1 for p in f['params'] if 'uniform' in p['mods'])]
        if len(cands) != 1:
            raise ValueError('%s: %d candidates with %d uniform parameters' % (name, len(cands), nargs))
        return cands[0]

    def struct_roles_for(self, stage, f):
        roles = {}
        for p in f['params']:
            if 'uniform' in p['mods'] or p['type'] not in self.e.structs:
                continue
            roles[p['type']] = 'out' if 'out' in p['mods'] else 'in'
        if f['ret'] in self.e.structs:
            roles[f['ret']] = 'out'
        return roles

    def entry(self, stage, f, args):
        """wrapper source calling f with the compile-time arguments"""
        params, call = [], []
        uniforms = iter(args)
        struct_pos = None
        for p in f['params']:
            if 'uniform' in p['mods']:
                value = next(uniforms, None)
                if value is None:
                    value = p['init']
                if p['type'] in ('sampler', 'sampler1D', 'sampler2D', 'sampler3D', 'samplerCUBE'):
                    # a sampler passed at compile time (PS_Default(..., SAMPLER(BaseSamplerClamped), ...)):
                    # the combined image sampler's getter
                    call.append('_get_%s()' % str(value).strip('() '))
                else:
                    call.append('(%s)(%s)' % (p['type'], value))
                continue
            role = 'out' if 'out' in p['mods'] else 'in'
            mods = [m for m in p['mods'] if m in ('out', 'inout', 'in')]
            if p['type'] in self.e.structs:
                params.append('%s %s %s' % (' '.join(mods), p['type'], p['name']))
                call.append(p['name'])
                if stage == 'ps' and role == 'in' and any(
                        split_semantic(m['semantic'])[0] == 'POSITION'
                        for m in self.e.structs[p['type']] if m['semantic']):
                    struct_pos = '%s.%s' % (p['name'], next(m['name'] for m in self.e.structs[p['type']]
                                                            if m['semantic'] and
                                                            split_semantic(m['semantic'])[0] == 'POSITION'))
                continue
            if not p['semantic']:
                raise ValueError('%s: parameter %s has no semantic' % (f['name'], p['name']))
            sname = split_semantic(p['semantic'])[0]
            if stage == 'ps' and sname == 'VPOS':
                call.append(None)  # filled below
                params.append(None)
                continue
            if stage == 'ps' and sname == 'VFACE':
                params.append('bool _frontFacing : SV_IsFrontFace')
                call.append('(_frontFacing ? 1.0 : -1.0)')
                continue
            newsem, loc, extra = stage_io(p['semantic'], stage, role)
            pre = '[[vk::location(%d)]] ' % loc if loc is not None else ''
            arr = '[%s]' % p['array'] if p['array'] else ''
            params.append('%s%s %s %s%s : %s' % (pre, ' '.join(mods + extra), p['type'], p['name'], arr, newsem))
            call.append(p['name'])
        # VPOS: read from the struct's position when there is one, else from SV_Position
        for k, c in enumerate(call):
            if c is None:
                if struct_pos:
                    call[k] = 'float2(%s.xy)' % struct_pos
                else:
                    call[k] = 'float2(_fragCoord.xy)'
        params = [p for p in params if p is not None]
        if None in call:
            pass
        if stage == 'ps' and not struct_pos and any('_fragCoord' in c for c in call):
            params.append('float4 _fragCoord : SV_Position')
        ret_sem = ''
        if f['semantic']:
            newsem, loc, extra = stage_io(f['semantic'], stage, 'out')
            ret_sem = ' : ' + newsem
        ret = f['ret']
        lines = ['%s _main(%s)%s' % (ret, ', '.join(params), ret_sem), '{', '\t_load_registers();']
        body = '%s(%s)' % (f['name'], ', '.join(call))
        if stage == 'ps' and ret != 'void':
            lines.append('\t%s _result = %s;' % (ret, body))
            # D3D9 alpha test (no fixed-function alpha test in Vulkan)
            reg = '_c[%d]' % self.alpha_test_register
            alpha = '_result' + ('' if ret in ('float4', 'half4') else '.%s' % self.color_member(ret))
            if ret in ('float4', 'half4') or self.color_member(ret):
                lines.append('\tif (%s.x != 0 && !_alphaPass(%s.w, %s.y, (int)%s.z)) discard;' % (
                    reg, alpha, reg, reg))
                # w: the render target stores gamma-space colours, convert the linear result
                lines.append('\tif (%s.w != 0) %s.xyz = pow(max(%s.xyz, 0.0), 1.0 / 2.2);' % (reg, alpha, alpha))
            lines.append('\treturn _result;')
        elif ret == 'void':
            lines.append('\t%s;' % body)
        else:
            lines.append('\treturn %s;' % body)
        lines.append('}')
        helper = ''
        if stage == 'ps':
            helper = ('bool _alphaPass(float a, float ref, int func)\n{\n'
                      '\t// D3DCMPFUNC: 1 never 2 less 3 equal 4 lessequal 5 greater 6 notequal 7 greaterequal 8 always\n'
                      '\tif (func == 1) return false;\n\tif (func == 2) return a < ref;\n'
                      '\tif (func == 3) return a == ref;\n\tif (func == 4) return a <= ref;\n'
                      '\tif (func == 5) return a > ref;\n\tif (func == 6) return a != ref;\n'
                      '\tif (func == 7) return a >= ref;\n\treturn true;\n}\n')
        return helper + '\n'.join(lines) + '\n'

    def color_member(self, struct):
        for m in self.e.structs.get(struct, []):
            if m['semantic'] and split_semantic(m['semantic'])[0] == 'COLOR' and \
                    split_semantic(m['semantic'])[1] == 0:
                return m['name']
        return None

    def vertex_inputs(self, f):
        out = []
        for p in f['params']:
            if 'uniform' in p['mods'] or 'out' in p['mods']:
                continue
            if p['type'] in self.e.structs:
                for m in self.e.structs[p['type']]:
                    if m['semantic']:
                        sem, loc, _ = stage_io(m['semantic'], 'vs', 'in')
                        out.append({'semantic': sem, 'location': loc, 'type': m['type']})
            elif p['semantic']:
                sem, loc, _ = stage_io(p['semantic'], 'vs', 'in')
                out.append({'semantic': sem, 'location': loc, 'type': p['type']})
        return out


# ---------------------------------------------------------------------------
# passes -> shader variants
# ---------------------------------------------------------------------------
def parse_compile(src, toks):
    """'compile vs_3_0 F(a, b)' -> (profile, F, [args])"""
    toks = [t for t in toks if t.text not in ('(',)] if False else toks
    while toks and toks[0].text == '(' and match_close(toks, 0) == len(toks) - 1:
        toks = toks[1:-1]
    if not toks or toks[0].text != 'compile':
        return None
    profile = toks[1].text
    name = toks[2].text
    p = 3
    q = match_close(toks, p)
    args = [text_of(src, a) for a in split_commas(toks[p + 1:q])]
    return profile, name, args


def shader_choice(conv, src, toks, stage):
    """a pass's VertexShader/PixelShader value -> (array entries, index expression) """
    e = conv.e
    while toks and toks[0].text == '(' and match_close(toks, 0) == len(toks) - 1:
        toks = toks[1:-1]
    if not toks or toks[0].text in ('NULL', 'null'):
        return None
    if toks[0].text == 'compile':
        return [parse_compile(src, toks)], None
    name = toks[0].text
    if name in e.shader_arrays and toks[1].text == '[':
        close = match_close(toks, 1, '[', ']')
        index = text_of(src, toks[2:close])
        entries = [parse_compile(src, x) for x in e.shader_arrays[name][1]]
        return entries, index
    raise ValueError('cannot understand shader expression %r' % text_of(src, toks))


def index_table(conv, expr):
    """evaluate an array index expression for every value of the parameters it uses"""
    # names and member paths (Draw.ShaderType: a member of a struct parameter is a variable of its own)
    names = sorted(set(re.findall(r'(?<![.\w])[A-Za-z_]\w*(?:\.[A-Za-z_]\w*)*', expr)) - {'min', 'max', 'true', 'false'})
    params = {p['name']: p for p in conv.params}
    variables = []
    for n in names:
        root, _, member = n.partition('.')
        if root in conv.L.consts or root in conv.static_values or root in EVAL_ENV:
            continue
        if root not in params:
            raise ValueError('index expression uses unknown %s' % root)
        if member:
            members = {m['name']: m for m in conv.e.structs.get(params[root]['type'], [])}
            vt = parse_type(params[root]['type'])
            if member not in members and vt and re.match(r'^[xyzw]$', member):
                # a component of a vector parameter (PostFX_Bloom: SourceTextureSize.x / TargetTextureSize.x):
                # sizes, powers of two
                variables.append((n, [1, 2, 4, 8, 16, 32, 64]))
                continue
            if member not in members:
                raise ValueError('index expression uses unknown member %s' % n)
            t = parse_type(members[member]['type'])
            # (ints in member paths are small enumerations, e.g. ParticleDraw.ShaderType 1..5)
            variables.append((n, [0, 1] if t and t[0] == 'bool' else list(range(6))))
            continue
        t = parse_type(params[n]['type'])
        variables.append((n, [0, 1] if t and t[0] == 'bool' else [0, 1, 2]))
    table = []
    for combo in itertools.product(*[v for _, v in variables]):
        env = dict(conv.L.consts)
        env.update(conv.static_values)
        for (n, _), c in zip(variables, combo):
            root, _, member = n.partition('.')
            if member:
                env.setdefault(root, _Members())
                setattr(env[root], member, c)
            else:
                env[n] = c
        table.append(int(evaluate(expr, env)))
    return {'expression': expr, 'variables': [{'name': n, 'values': v} for n, v in variables], 'table': table}


def global_bind_addresses(include_dir):
    """SasBindAddress of the parameters declared with the REGISTER_BIND macros: with indirect constants
    those macros replace the annotations by '< bool unmanaged = true; >'"""
    out = {}
    for name in ('GlobalParameters.fxh', 'Skinning.fxh'):
        path = os.path.join(include_dir, name)
        if not os.path.exists(path):
            continue
        text = open(path, encoding='latin-1').read()
        for m in re.finditer(r'REGISTER_BIND\w*\(\s*\w+\s*,\s*\w+\s*,\s*(\w+)\s*,(?:(?!REGISTER_BIND).)*?SasBindAddress\s*=\s*"([^"]+)"',
                             text, re.S):
            out.setdefault(m.group(1), m.group(2))
    return out


PROFILE_MAP = {'vs': 'vs_6_0', 'ps': 'ps_6_0'}


def convert(fx_path, include_dir, out_dir, preprocess, dxc, emit_only, defines):
    base = os.path.splitext(os.path.basename(fx_path))[0]
    text = preprocess(fx_path, include_dir, defines)
    # RA3 and later pin some parameters to fixed registers in RegisterMap.fxh; CC3 / Kane's Wrath have no such file
    regmap = os.path.join(include_dir, 'RegisterMap.fxh')
    regdefs = open(regmap, encoding='latin-1').read() if os.path.exists(regmap) else ''
    # line markers would end up inside regenerated structs; errors are reported against the generated .hlsl
    text = re.sub(r'^\s*#\s*(line\b|pragma\b|\d)[^\n]*$', '', text, flags=re.M)
    effect = Effect(text)
    conv = Converter(effect, regdefs, global_bind_addresses(include_dir))
    os.makedirs(out_dir, exist_ok=True)

    shaders = {}   # (stage, func, args) -> id
    shader_list = []

    def variant(stage, profile, func, args):
        key = (stage, func, tuple(a.strip() for a in args))
        if key in shaders:
            return shaders[key]
        sid = '%s_%s_%d' % (stage, func, len(shader_list))
        f = conv.find_function(func, len(args))
        roles = conv.struct_roles_for(stage, f)
        # PS inputs are the VS outputs: same struct, used as input here
        code = conv.program(stage, roles, func) + '\n' + conv.entry(stage, f, list(args))
        hlsl = os.path.join(out_dir, base, sid + '.hlsl')
        os.makedirs(os.path.dirname(hlsl), exist_ok=True)
        with open(hlsl, 'w', encoding='utf-8') as fh:
            fh.write(code)
        info = {'id': sid, 'stage': stage, 'function': func, 'arguments': list(args), 'd3d_profile': profile,
                'hlsl': os.path.relpath(hlsl, out_dir).replace('\\', '/'),
                'spirv': os.path.join(base, sid + '.spv').replace('\\', '/')}
        if stage == 'vs':
            info['vertex_inputs'] = conv.vertex_inputs(f)
        shaders[key] = sid
        shader_list.append(info)
        return sid

    techniques = []
    for tech in effect.techniques:
        passes = []
        unsupported = None
        for ps in tech['passes']:
            entry = {'name': ps['name'], 'annotations': ps['annotations'], 'states': {}}
            for key, vtoks in ps['states']:
                if key in ('VertexShader', 'PixelShader'):
                    stage = 'vs' if key == 'VertexShader' else 'ps'
                    if vtoks and vtoks[0].text == 'asm':
                        # D3D shader assembly (ps_1_1 in CC3 / Kane's Wrath low-detail fallbacks): not converted;
                        # the technique is marked so the packer skips it
                        entry[stage] = {'asm': True}
                        unsupported = 'asm'
                        continue
                    choice = shader_choice(conv, effect.src, vtoks, stage)
                    if choice is None:
                        entry[stage] = None
                        continue
                    entries, index = choice
                    ids = [variant(stage, prof, fn, args) for prof, fn, args in entries]
                    entry[stage] = {'shaders': ids}
                    if index is not None:
                        entry[stage]['index'] = index_table(conv, index)
                else:
                    # static constants (BlendMode_Additive ...) are replaced by their values, so the engine
                    # only has to know the effect parameters to evaluate a state expression
                    value = text_of(effect.src, vtoks)
                    def const(m):
                        n = m.group(0)
                        if n in conv.L.consts:
                            return str(conv.L.consts[n])
                        v = conv.static_values.get(n)
                        if isinstance(v, bool):
                            return '1' if v else '0'
                        if isinstance(v, (int, float)):
                            return repr(v)
                        return n
                    entry['states'][key] = re.sub(r'(?<![.\w])[A-Za-z_]\w*', const, value)
            passes.append(entry)
        techniques.append({'name': tech['name'], 'annotations': tech['annotations'], 'passes': passes,
                           **({'unsupported': unsupported} if unsupported else {})})

    params = []
    for p in conv.params:
        d = p['decl']
        params.append({'name': p['name'], 'type': p['type'], 'array': p['array'], 'register': p['register'],
                       'registers': p['registers'], 'bind': p['bind'], 'semantic': p['semantic'],
                       'annotations': d.annotations,
                       'default': [[r, c, v] for (r, c), v in sorted(p['default'].items())],
                       **({'default_error': p['default_error']} if 'default_error' in p else {})})
    samplers = [{'name': s['name'], 'texture': s['texture'], 'kind': s['kind'], 'binding': s['binding'],
                 'states': s['states'], 'annotations': effect.textures.get(s['texture'], s['annotations'])}
                for s in effect.samplers]
    desc = {'effect': base, 'registers': conv.register_count, 'alpha_test_register': conv.alpha_test_register,
            'parameters': params, 'samplers': samplers, 'techniques': techniques, 'shaders': shader_list}
    with open(os.path.join(out_dir, base + '.json'), 'w', encoding='utf-8') as fh:
        json.dump(desc, fh, indent=1)

    failed = 0
    if not emit_only:
        for s in shader_list:
            hlsl = os.path.join(out_dir, s['hlsl'])
            spv = os.path.join(out_dir, s['spirv'])
            # -fvk-invert-y: D3D's clip space has +Y up; the backend draws with a normal viewport
            cmd = [dxc, '-spirv', '-T', PROFILE_MAP[s['stage']], '-E', '_main', '-HV', '2018', '-O3',
                   *(['-fvk-invert-y'] if s['stage'] == 'vs' else []),
                   '-fspv-target-env=vulkan1.0', '-Wno-conversion', '-Wno-parentheses-equality',
                   '-Wno-for-redefinition', '-Wno-unused-value', hlsl, '-Fo', spv]
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode != 0:
                failed += 1
                errors = [l for l in (r.stderr or r.stdout).splitlines() if 'error' in l]
                print('FAILED %s:\n  %s' % (s['id'], '\n  '.join(errors[:8])))
    print('%s: %d techniques, %d shaders, %d parameters (%d registers), %d samplers%s' % (
        base, len(techniques), len(shader_list), len(params), conv.register_count, len(samplers),
        '' if emit_only else ', %d failed' % failed))
    return failed == 0


def make_preprocessor(args):
    def pp(path, include_dir, defines):
        if args.cpp:
            cmd = args.cpp.split() + ['-I', include_dir] + ['-D' + d for d in defines] + [path]
        else:
            fd, out = tempfile.mkstemp(suffix='.i')
            os.close(fd)
            cmd = [args.dxc, '-P', '-Fi', out, '-I', include_dir] + ['-D', ] * 0 + \
                sum([['-D', d] for d in defines], []) + [path]
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode != 0:
                raise RuntimeError('preprocessing %s failed:\n%s' % (path, r.stderr))
            with open(out, encoding='latin-1') as fh:
                text = fh.read()
            os.remove(out)
            return text
        r = subprocess.run(cmd, capture_output=True, text=True, encoding='latin-1')
        if r.returncode != 0:
            raise RuntimeError('preprocessing %s failed:\n%s' % (path, r.stderr))
        return r.stdout
    return pp


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('fx', nargs='+')
    ap.add_argument('--include', required=True, help='RA3 Shaders folder (with the .fxh headers)')
    ap.add_argument('--out', required=True)
    ap.add_argument('--dxc', default='dxc')
    ap.add_argument('--cpp', help='C preprocessor command line instead of "dxc -P"')
    ap.add_argument('--emit-only', action='store_true', help='write HLSL and JSON, do not compile')
    # DISABLE_EXPRESSION_EVALUATORS: the effects then spell out the render states that the game's C++
    # "expression evaluators" computed (CullMode = (CullingEnable ? D3DCULL_CW : D3DCULL_NONE) ...)
    ap.add_argument('-D', dest='defines', action='append',
                    default=['_WW3D_', 'EA_PLATFORM_WINDOWS', 'DISABLE_EXPRESSION_EVALUATORS'])
    args = ap.parse_args()
    pp = make_preprocessor(args)
    ok = True
    for fx in args.fx:
        try:
            ok = convert(fx, args.include, args.out, pp, args.dxc, args.emit_only, args.defines) and ok
        except Exception as ex:
            import traceback
            traceback.print_exc()
            print('%s: FAILED: %s' % (fx, ex))
            ok = False
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
