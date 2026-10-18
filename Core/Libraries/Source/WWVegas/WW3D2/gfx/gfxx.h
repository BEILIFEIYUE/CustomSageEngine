#pragma once
// ---------------------------------------------------------------------------
// gfxx.h -- math and resource helpers for the renderer (gfxx.cpp).
//
// What used to come from D3DX 8: a 4x4 matrix and small vectors with the same
// conventions (row-major, row vectors: v' = v * M), the matrix/vector functions
// the engine calls, and texture/font/buffer helpers on top of gfx.h.
// ---------------------------------------------------------------------------
#include "gfx.h"

#include <climits>
#include <cmath>
#include <cstring>

#define GFX_DEFAULT          ULONG_MAX
#define GFX_PI               ((FLOAT)3.141592654f)

// Image filters (texture creation / mip generation)
#define GFX_FILTER_NONE      (1 << 0)
#define GFX_FILTER_POINT     (2 << 0)
#define GFX_FILTER_LINEAR    (3 << 0)
#define GFX_FILTER_TRIANGLE  (4 << 0)
#define GFX_FILTER_BOX       (5 << 0)

enum GFXIMAGE_FILEFORMAT {
    GFXIFF_BMP = 0,
    GFXIFF_JPG = 1,
    GFXIFF_TGA = 2,
    GFXIFF_PNG = 3,
    GFXIFF_DDS = 4,
    GFXIFF_PPM = 5,
    GFXIFF_DIB = 6,
    GFXIFF_FORCE_DWORD = 0x7fffffff
};

struct GFXIMAGE_INFO {
    UINT                Width;
    UINT                Height;
    UINT                Depth;
    UINT                MipLevels;
    GFXFORMAT           Format;
    GFXRESOURCETYPE     ResourceType;
    GFXIMAGE_FILEFORMAT ImageFileFormat;
};

// --- vectors and matrix ------------------------------------------------------------
struct GfxVector2 {
    FLOAT x, y;
    GfxVector2() = default;
    GfxVector2(FLOAT fx, FLOAT fy) : x(fx), y(fy) {}
    operator FLOAT*() { return &x; }
    operator const FLOAT*() const { return &x; }
};

struct GfxVector3 : public GFXVECTOR {
    GfxVector3() = default;
    GfxVector3(FLOAT fx, FLOAT fy, FLOAT fz) { x = fx; y = fy; z = fz; }
    GfxVector3(const GFXVECTOR& v) { x = v.x; y = v.y; z = v.z; }
    operator FLOAT*() { return &x; }
    operator const FLOAT*() const { return &x; }
    GfxVector3 operator+(const GfxVector3& v) const { return GfxVector3(x + v.x, y + v.y, z + v.z); }
    GfxVector3 operator-(const GfxVector3& v) const { return GfxVector3(x - v.x, y - v.y, z - v.z); }
    GfxVector3 operator*(FLOAT f) const { return GfxVector3(x * f, y * f, z * f); }
};

struct GfxVector4 {
    FLOAT x, y, z, w;
    GfxVector4() = default;
    GfxVector4(FLOAT fx, FLOAT fy, FLOAT fz, FLOAT fw) : x(fx), y(fy), z(fz), w(fw) {}
    operator FLOAT*() { return &x; }
    operator const FLOAT*() const { return &x; }
    GfxVector4 operator+(const GfxVector4& v) const { return GfxVector4(x + v.x, y + v.y, z + v.z, w + v.w); }
    GfxVector4 operator-(const GfxVector4& v) const { return GfxVector4(x - v.x, y - v.y, z - v.z, w - v.w); }
    GfxVector4 operator*(FLOAT f) const { return GfxVector4(x * f, y * f, z * f, w * f); }
};

struct GfxMatrix4;
extern "C" GfxMatrix4* WINAPI GfxMatrixMultiply(GfxMatrix4* out, const GfxMatrix4* a, const GfxMatrix4* b);

struct GfxMatrix4 : public GFXMATRIX {
    GfxMatrix4() = default;
    GfxMatrix4(const GFXMATRIX& m) { std::memcpy(&_11, &m, sizeof(GFXMATRIX)); }
    explicit GfxMatrix4(const FLOAT* f) { std::memcpy(&_11, f, sizeof(GFXMATRIX)); }
    GfxMatrix4(FLOAT f11, FLOAT f12, FLOAT f13, FLOAT f14,
               FLOAT f21, FLOAT f22, FLOAT f23, FLOAT f24,
               FLOAT f31, FLOAT f32, FLOAT f33, FLOAT f34,
               FLOAT f41, FLOAT f42, FLOAT f43, FLOAT f44)
    {
        _11 = f11; _12 = f12; _13 = f13; _14 = f14;
        _21 = f21; _22 = f22; _23 = f23; _24 = f24;
        _31 = f31; _32 = f32; _33 = f33; _34 = f34;
        _41 = f41; _42 = f42; _43 = f43; _44 = f44;
    }
    FLOAT& operator()(UINT row, UINT col) { return m[row][col]; }
    FLOAT  operator()(UINT row, UINT col) const { return m[row][col]; }
    operator FLOAT*() { return &_11; }
    operator const FLOAT*() const { return &_11; }

    GfxMatrix4& operator*=(const GfxMatrix4& b) { GfxMatrixMultiply(this, this, &b); return *this; }
    GfxMatrix4  operator*(const GfxMatrix4& b) const { GfxMatrix4 r; GfxMatrixMultiply(&r, this, &b); return r; }
    GfxMatrix4  operator*(FLOAT f) const
    {
        GfxMatrix4 r;
        for (int i = 0; i < 16; ++i) (&r._11)[i] = (&_11)[i] * f;
        return r;
    }
    GfxMatrix4  operator+(const GfxMatrix4& b) const
    {
        GfxMatrix4 r;
        for (int i = 0; i < 16; ++i) (&r._11)[i] = (&_11)[i] + (&b._11)[i];
        return r;
    }
    GfxMatrix4  operator-(const GfxMatrix4& b) const
    {
        GfxMatrix4 r;
        for (int i = 0; i < 16; ++i) (&r._11)[i] = (&_11)[i] - (&b._11)[i];
        return r;
    }
    bool operator==(const GfxMatrix4& b) const { return std::memcmp(&_11, &b._11, sizeof(GFXMATRIX)) == 0; }
    bool operator!=(const GfxMatrix4& b) const { return !(*this == b); }
};

inline GfxMatrix4* GfxMatrixIdentity(GfxMatrix4* out)
{
    out->_12 = out->_13 = out->_14 = out->_21 = out->_23 = out->_24 = 0.0f;
    out->_31 = out->_32 = out->_34 = out->_41 = out->_42 = out->_43 = 0.0f;
    out->_11 = out->_22 = out->_33 = out->_44 = 1.0f;
    return out;
}

inline FLOAT GfxVec3Length(const GfxVector3* v)
{
    return sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
}

inline FLOAT GfxVec4Dot(const GfxVector4* a, const GfxVector4* b)
{
    return a->x * b->x + a->y * b->y + a->z * b->z + a->w * b->w;
}

// --- buffer and font ------------------------------------------------------------------
// A block of bytes (what shader assembly returns).
class GfxBuffer {
public:
    explicit GfxBuffer(size_t size);
    ULONG  AddRef() { return (ULONG)++refs_; }
    ULONG  Release();
    LPVOID GetBufferPointer() { return data_; }
    DWORD  GetBufferSize() { return (DWORD)size_; }

private:
    ~GfxBuffer();
    long   refs_ = 1;
    size_t size_ = 0;
    void*  data_ = nullptr;
};

// A font for drawing text into the 3D view (the tools).  Glyphs are not drawn yet:
// DrawText reports that nothing was drawn, so callers fall back to GDI.
class GfxFont {
public:
    GfxFont(GfxDevice* device, const LOGFONT& logFont);
    ULONG   AddRef() { return (ULONG)++refs_; }
    ULONG   Release();
    HRESULT GetDevice(GfxDevice** device);
    HRESULT GetLogFont(LOGFONT* logFont) { if (!logFont) return GFXERR_INVALIDCALL; *logFont = logFont_; return GFX_OK; }
    HRESULT Begin() { return GFX_OK; }
    INT     DrawTextA(LPCSTR, INT, LPRECT, DWORD, GFXCOLOR) { return 0; }
    INT     DrawTextW(LPCWSTR, INT, LPRECT, DWORD, GFXCOLOR) { return 0; }
    HRESULT End() { return GFX_OK; }
    HRESULT OnLostDevice() { return GFX_OK; }
    HRESULT OnResetDevice() { return GFX_OK; }

private:
    ~GfxFont();
    long       refs_ = 1;
    GfxDevice* device_ = nullptr;
    LOGFONT    logFont_;
};

// --- functions (gfxx.cpp) ----------------------------------------------------------------
extern "C" {
GfxMatrix4* WINAPI GfxMatrixTranspose(GfxMatrix4* out, const GfxMatrix4* m);
GfxMatrix4* WINAPI GfxMatrixScaling(GfxMatrix4* out, FLOAT sx, FLOAT sy, FLOAT sz);
GfxMatrix4* WINAPI GfxMatrixTranslation(GfxMatrix4* out, FLOAT x, FLOAT y, FLOAT z);
GfxMatrix4* WINAPI GfxMatrixRotationX(GfxMatrix4* out, FLOAT angle);
GfxMatrix4* WINAPI GfxMatrixRotationY(GfxMatrix4* out, FLOAT angle);
GfxMatrix4* WINAPI GfxMatrixRotationZ(GfxMatrix4* out, FLOAT angle);
GfxMatrix4* WINAPI GfxMatrixRotationAxis(GfxMatrix4* out, const GfxVector3* axis, FLOAT angle);
GfxMatrix4* WINAPI GfxMatrixInverse(GfxMatrix4* out, FLOAT* determinant, const GfxMatrix4* m);
GfxVector3* WINAPI GfxVec3Normalize(GfxVector3* out, const GfxVector3* v);
GfxVector4* WINAPI GfxVec3Transform(GfxVector4* out, const GfxVector3* v, const GfxMatrix4* m);
GfxVector4* WINAPI GfxVec4Transform(GfxVector4* out, const GfxVector4* v, const GfxMatrix4* m);

UINT    WINAPI GfxGetFVFVertexSize(DWORD fvf);
HRESULT WINAPI GfxLoadSurfaceFromSurface(GfxSurface* dst, const PALETTEENTRY* dstPalette, const RECT* dstRect,
                                         GfxSurface* src, const PALETTEENTRY* srcPalette, const RECT* srcRect,
                                         DWORD filter, DWORD colorKey);
HRESULT WINAPI GfxFilterTexture(GfxBaseTexture* texture, const PALETTEENTRY* palette, UINT srcLevel, DWORD filter);
HRESULT WINAPI GfxCreateTexture(GfxDevice* device, UINT width, UINT height, UINT levels, DWORD usage,
                                GFXFORMAT format, GFXPOOL pool, GfxTexture** texture);
HRESULT WINAPI GfxCreateCubeTexture(GfxDevice* device, UINT size, UINT levels, DWORD usage,
                                    GFXFORMAT format, GFXPOOL pool, GfxCubeTexture** texture);
HRESULT WINAPI GfxCreateVolumeTexture(GfxDevice* device, UINT width, UINT height, UINT depth, UINT levels,
                                      DWORD usage, GFXFORMAT format, GFXPOOL pool, GfxVolumeTexture** texture);
HRESULT WINAPI GfxCreateTextureFromFileExA(GfxDevice* device, LPCSTR file, UINT width, UINT height, UINT levels,
                                           DWORD usage, GFXFORMAT format, GFXPOOL pool, DWORD filter,
                                           DWORD mipFilter, GFXCOLOR colorKey, GFXIMAGE_INFO* info,
                                           PALETTEENTRY* palette, GfxTexture** texture);
HRESULT WINAPI GfxGetErrorStringA(HRESULT hr, LPSTR buffer, UINT length);
HRESULT WINAPI GfxAssembleShader(LPCVOID source, UINT length, DWORD flags,
                                 GfxBuffer** constants, GfxBuffer** compiled, GfxBuffer** errors);
HRESULT WINAPI GfxCreateFont(GfxDevice* device, HFONT font, GfxFont** out);
HRESULT WINAPI GfxCreateFontIndirect(GfxDevice* device, const LOGFONT* logFont, GfxFont** out);
}
