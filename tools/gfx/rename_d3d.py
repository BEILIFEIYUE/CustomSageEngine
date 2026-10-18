"""Rename the Direct3D 8 vocabulary in the engine sources to the engine's own Gfx names.

  python tools/gfx/rename_d3d.py [--check] FILE...

The renderer used to talk to an emulated D3D8 device.  With the COM layer gone the
same types, constants and functions belong to the engine (gfx/gfx.h, gfx/gfxtypes.h),
so their names change, their values do not:

  IDirect3DTexture8, LPDIRECT3DTEXTURE8  -> GfxTexture, GfxTexture*      (table INTERFACES)
  D3DRS_ZENABLE, D3DFMT_A8R8G8B8, D3D_OK -> GFXRS_ZENABLE, GFXFMT_..., GFX_OK
  D3DCAPS8, D3DLIGHT8, ...               -> GFXCAPS, GFXLIGHT, ...        (table TYPES8)
  D3DXMATRIX, D3DXVECTOR4                -> GfxMatrix4, GfxVector4        (table D3DX_TYPES)
  D3DXMatrixInverse, D3DXCreateTexture   -> GfxMatrixInverse, GfxCreateTexture
  D3DX_DEFAULT, D3DXIFF_BMP              -> GFX_DEFAULT, GFXIFF_BMP
  _D3DMATRIX (struct tag)                -> GFXMATRIX

Only whole identifiers are touched.  Mixed-case names that merely contain "D3D"
(DX8Wrapper::_Get_D3D_Device8, a member called D3DDevice) and the bare words
D3D, D3D8, D3D9 and D3DX (prose in comments; RA3 data is D3D9's) are left alone.
"""
import re
import sys

INTERFACES = {
    'IDirect3D8': 'GfxAdapter',
    'IDirect3DDevice8': 'GfxDevice',
    'IDirect3DSwapChain8': 'GfxSwapChain',
    'IDirect3DResource8': 'GfxResource',
    'IDirect3DBaseTexture8': 'GfxBaseTexture',
    'IDirect3DTexture8': 'GfxTexture',
    'IDirect3DVolumeTexture8': 'GfxVolumeTexture',
    'IDirect3DCubeTexture8': 'GfxCubeTexture',
    'IDirect3DVertexBuffer8': 'GfxVertexBuffer',
    'IDirect3DIndexBuffer8': 'GfxIndexBuffer',
    'IDirect3DSurface8': 'GfxSurface',
    'IDirect3DVolume8': 'GfxVolume',
    'ID3DXBuffer': 'GfxBuffer',
    'ID3DXFont': 'GfxFont',
}
POINTERS = {
    'LPDIRECT3D8': 'GfxAdapter*',
    'LPDIRECT3DDEVICE8': 'GfxDevice*',
    'LPDIRECT3DSWAPCHAIN8': 'GfxSwapChain*',
    'LPDIRECT3DRESOURCE8': 'GfxResource*',
    'LPDIRECT3DBASETEXTURE8': 'GfxBaseTexture*',
    'LPDIRECT3DTEXTURE8': 'GfxTexture*',
    'LPDIRECT3DVOLUMETEXTURE8': 'GfxVolumeTexture*',
    'LPDIRECT3DCUBETEXTURE8': 'GfxCubeTexture*',
    'LPDIRECT3DVERTEXBUFFER8': 'GfxVertexBuffer*',
    'LPDIRECT3DINDEXBUFFER8': 'GfxIndexBuffer*',
    'LPDIRECT3DSURFACE8': 'GfxSurface*',
    'LPDIRECT3DVOLUME8': 'GfxVolume*',
    'LPD3DXBUFFER': 'GfxBuffer*',
    'LPD3DXFONT': 'GfxFont*',
}
TYPES8 = {
    'D3DCAPS8': 'GFXCAPS',
    'D3DLIGHT8': 'GFXLIGHT',
    'D3DMATERIAL8': 'GFXMATERIAL',
    'D3DVIEWPORT8': 'GFXVIEWPORT',
    'D3DADAPTER_IDENTIFIER8': 'GFXADAPTER_IDENTIFIER',
    'D3DCLIPSTATUS8': 'GFXCLIPSTATUS',
}
D3DX_TYPES = {
    'D3DXMATRIX': 'GfxMatrix4',
    'D3DXVECTOR2': 'GfxVector2',
    'D3DXVECTOR3': 'GfxVector3',
    'D3DXVECTOR4': 'GfxVector4',
    'D3DXIMAGE_INFO': 'GFXIMAGE_INFO',
    'LPD3DXIMAGE_INFO': 'GFXIMAGE_INFO*',
}
KEEP = {'D3D', 'D3D8', 'D3D9', 'D3DX'}

TOKEN = re.compile(r'\b[A-Za-z_][A-Za-z0-9_]*\b')


def rename(tok):
    if tok in KEEP:
        return tok
    for table in (INTERFACES, POINTERS, TYPES8, D3DX_TYPES):
        if tok in table:
            return table[tok]
    if tok.startswith('_D3D') and tok[1:] == tok[1:].upper():
        return rename(tok[1:])                      # struct tag: _D3DMATRIX
    if tok.startswith('D3DX'):
        rest = tok[4:]
        if rest[:1] == '_' or (rest and rest == rest.upper()):
            return 'GFX' + rest                     # D3DX_DEFAULT, D3DXIFF_BMP
        if rest[:1].isupper():
            return 'Gfx' + rest                     # D3DXMatrixInverse
        return tok
    if tok.startswith('D3D') and tok == tok.upper():
        return 'GFX' + tok[3:]                      # D3DRS_ZENABLE, D3D_OK, D3DFORMAT
    return tok


def convert(text):
    return TOKEN.sub(lambda m: rename(m.group(0)), text)


def main():
    check = '--check' in sys.argv
    files = [a for a in sys.argv[1:] if a != '--check']
    changed = 0
    for path in files:
        raw = open(path, 'rb').read()
        try:
            text = raw.decode('utf-8')
            enc = 'utf-8'
        except UnicodeDecodeError:
            text = raw.decode('latin-1')
            enc = 'latin-1'
        new = convert(text)
        if new != text:
            changed += 1
            if not check:
                open(path, 'wb').write(new.encode(enc))
            print(path)
    print('%d file(s) %s' % (changed, 'would change' if check else 'changed'), file=sys.stderr)


if __name__ == '__main__':
    main()
