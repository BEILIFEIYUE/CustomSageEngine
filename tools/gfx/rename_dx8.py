"""Rename the remaining DX8 / D3D wording in engine identifiers to Gfx.

  python tools/gfx/rename_dx8.py [--check] [--report]   (operates on EngineCore/)

After rename_d3d.py replaced the Direct3D 8 API names, the engine's own names
still said DX8 or D3D (DX8Wrapper, DX8VertexBufferClass, Set_DX8_Render_State,
Peek_D3D_Texture, ...).  They name the engine's renderer, which no longer has
anything to do with DirectX, so:

  DX8 inside an identifier -> GFX in an all-caps name, Gfx otherwise
                              (DX8Wrapper -> GfxWrapper, DX8_FVF_XYZ -> GFX_FVF_XYZ)
  D3D inside an identifier -> the same, where D3D starts a word part
                              (Peek_D3D_Texture -> Peek_Gfx_Texture, m_vertexBufferD3D
                              -> m_vertexBufferGfx; COORD3D / Coord3D are untouched)
  plus the explicit names in OVERRIDES (members that would collide with a type).

Names already starting with GFX (gfxtypes.h, generated) and the bare words DX8,
D3D, D3D8, D3D9, D3DX are left alone.  Also renames the dx8*.cpp/.h files and the
#includes that name them (FILES), and the class names in the memory pool table
(EngineCore/GameEngine/Include/Common/GgcPoolTable.inl), which must match the C++ class names.  Run it on upstream code before merging it.
"""
import os
import re
import subprocess
import sys

OVERRIDES = {
    '_Get_D3D_Device8': '_Get_Gfx_Device',
    '_Get_D3D8': '_Get_Gfx_Adapter',
    'D3DDevice': 'Gfx_Device',
    'D3DInterface': 'Gfx_Adapter',
    'D3DTexture': 'Gfx_Texture',
    'D3DSurface': 'Gfx_Surface',
    'D3DVolumeTexture': 'Gfx_Volume_Texture',
    'D3DCubeTexture': 'Gfx_Cube_Texture',
    'To_D3DMATRIX': 'To_GFXMATRIX',
    'To_D3DXMATRIX': 'To_GfxMatrix4',
    'DynD3DMATERIAL8': 'DynGFXMATERIAL',
    'DX8Device': 'Gfx_Device',
    'DX8CALL_D3D': 'GFXCALL_ADAPTER',
    'D3DMatrixIdentity': 'GfxMatrixSetIdentity',
    'D3DTS_TEXTUREn': 'GFXTS_TEXTUREn',
    'D3DTTFF_COUNTn': 'GFXTTFF_COUNTn',
}
KEEP = {'DX8', 'D3D', 'D3D8', 'D3D9', 'D3DX',
        'D3DRender', 'D3DUpdate',                  # methods of the external browser engine (COM typelib)
        'D3DSound', 'DRIVER3D_D3DSOUND'}           # DirectSound3D (audio)
# Files speaking about RA3's Direct3D 9 data keep their wording.
SKIP_DIRS = ('/RA3/',)

FILES = {  # EngineCore/Libraries/Source/WWVegas/WW3D2/<old> -> <new>
    'dx8caps': 'gfxcaps',
    'dx8fvf': 'gfxfvf',
    'dx8indexbuffer': 'gfxindexbuffer',
    'dx8list': 'gfxlist',
    'dx8polygonrenderer': 'gfxpolygonrenderer',
    'dx8renderer': 'gfxrenderer',
    'dx8rendererdebugger': 'gfxrendererdebugger',
    'dx8texman': 'gfxtexman',
    'dx8vertexbuffer': 'gfxvertexbuffer',
    'dx8webbrowser': 'gfxwebbrowser',
    'dx8wrapper': 'gfxwrapper',
}
FILE_DIR = 'EngineCore/Libraries/Source/WWVegas/WW3D2'

TOKEN = re.compile(r'\b[A-Za-z_][A-Za-z0-9_]*\b')
# D3D starting a word part: at the start, after '_', after a lower-case letter or digit.
D3D_PART = re.compile(r'(?:(?<=^)|(?<=_)|(?<=[a-z0-9]))D3D')


def rename(tok):
    if tok in KEEP or tok.startswith(('GFX', 'Gfx')):
        return tok
    if tok in OVERRIDES:
        return OVERRIDES[tok]
    caps = tok == tok.upper()
    rep = 'GFX' if caps else 'Gfx'
    new = tok.replace('DX8', rep) if 'DX8' in tok else tok
    new = D3D_PART.sub(rep, new)
    return new


# String and character literals are copied unchanged (they hold data keys such as
# "ERROR:D3DFailurePrompt" and log text); everything else is renamed token by token.
LITERAL = re.compile(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'')


def convert(text):
    out, pos = [], 0
    for m in LITERAL.finditer(text):
        out.append(TOKEN.sub(lambda t: rename(t.group(0)), text[pos:m.start()]))
        out.append(m.group(0))
        pos = m.end()
    out.append(TOKEN.sub(lambda t: rename(t.group(0)), text[pos:]))
    text = ''.join(out)
    for old, new in FILES.items():
        text = re.sub(r'(#\s*include\s*[<"](?:[\w/]*/)?)' + old + r'\.h([>"])', r'\g<1>' + new + r'.h\2', text)
    return text


def sources():
    for root in ('EngineCore',):
        for d, _, fs in os.walk(root):
            for f in fs:
                p = os.path.join(d, f)
                if f.endswith(('.cpp', '.h', '.inl', '.c')) and not any(x in p.replace(os.sep, '/') for x in SKIP_DIRS):
                    yield p


def read(path):
    raw = open(path, 'rb').read()
    try:
        return raw.decode('utf-8'), 'utf-8'
    except UnicodeDecodeError:
        return raw.decode('latin-1'), 'latin-1'


def main():
    check = '--check' in sys.argv
    if '--report' in sys.argv:
        existing, mapped = set(), {}
        for p in sources():
            for t in TOKEN.findall(read(p)[0]):
                existing.add(t)
                n = rename(t)
                if n != t:
                    mapped[t] = n
        for t, n in sorted(mapped.items()):
            clash = ' <-- CLASHES with an existing name' if n in existing else ''
            print('%-45s %s%s' % (t, n, clash))
        return
    changed = 0
    for p in sources():
        text, enc = read(p)
        new = convert(text)
        if new != text:
            changed += 1
            if not check:
                open(p, 'wb').write(new.encode(enc))
    print('%d file(s) %s' % (changed, 'would change' if check else 'changed'), file=sys.stderr)
    # The memory pool table names pooled classes by string.
    table = 'EngineCore/GameEngine/Include/Common/GgcPoolTable.inl'
    if os.path.exists(table):
        text, enc = read(table)
        new = re.sub(r'"(\w+)"', lambda m: '"%s"' % rename(m.group(1)), text)
        if new != text:
            print('%s: pool names renamed' % table, file=sys.stderr)
            if not check:
                open(table, 'wb').write(new.encode(enc))
    if not check:
        for old, new in FILES.items():
            for ext in ('.h', '.cpp'):
                src = os.path.join(FILE_DIR, old + ext)
                if os.path.exists(src):
                    subprocess.run(['git', 'mv', src, os.path.join(FILE_DIR, new + ext)], check=True)


if __name__ == '__main__':
    main()
