// ---------------------------------------------------------------------------
// gfx_texture.cpp -- textures and surfaces on top of vk8_core.
//
// Every texture keeps all of its mip levels in system memory in its own D3D8
// format; that is what LockRect hands out.  UnlockRect uploads the level to
// the Vulkan image, converting to B8G8R8A8 on the way when the format has no
// direct Vulkan equivalent (16-bit, luminance, alpha-only formats, and DXT on
// a GPU without BC support).  A8R8G8B8 and DXT (where supported) upload as is.
//
// Surfaces are either a mip level of a texture or a stand-alone image surface
// (CreateImageSurface), and those are what CopyRects, UpdateTexture and the
// D3DX loaders move pixels between.  All of that is plain CPU work.
// ---------------------------------------------------------------------------
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "gfx_support.h"
#include "gfx.h"

namespace vk8s {

namespace {

// --- formats ------------------------------------------------------------------
bool IsDXT(GFXFORMAT f)
{
    return f == GFXFMT_DXT1 || f == GFXFMT_DXT2 || f == GFXFMT_DXT3 || f == GFXFMT_DXT4 || f == GFXFMT_DXT5;
}

unsigned BlockBytes(GFXFORMAT f) { return f == GFXFMT_DXT1 ? 8u : 16u; }

// Bytes per pixel of an uncompressed format, 0 if unsupported.
unsigned PixelBytes(GFXFORMAT f)
{
    switch (f) {
        case GFXFMT_A8R8G8B8: case GFXFMT_X8R8G8B8:                          return 4;
        case GFXFMT_R8G8B8:                                                  return 3;
        case GFXFMT_R5G6B5: case GFXFMT_X1R5G5B5: case GFXFMT_A1R5G5B5:
        case GFXFMT_A4R4G4B4: case GFXFMT_X4R4G4B4: case GFXFMT_A8R3G3B2:
        case GFXFMT_A8L8:                                                    return 2;
        case GFXFMT_A8: case GFXFMT_L8: case GFXFMT_A4L4: case GFXFMT_R3G3B2: return 1;
        default:                                                             return 0;
    }
}

UINT LevelDim(UINT size, UINT level) { return std::max(1u, size >> level); }

// Row pitch in bytes: a row of pixels, or a row of 4x4 blocks for DXT.
UINT RowPitch(GFXFORMAT f, UINT width)
{
    return IsDXT(f) ? ((width + 3) / 4) * BlockBytes(f) : width * PixelBytes(f);
}

UINT RowCount(GFXFORMAT f, UINT height) { return IsDXT(f) ? (height + 3) / 4 : height; }

size_t LevelSize(GFXFORMAT f, UINT width, UINT height)
{
    return (size_t)RowPitch(f, width) * RowCount(f, height);
}

unsigned Expand5(unsigned v) { return (v << 3) | (v >> 2); }
unsigned Expand6(unsigned v) { return (v << 2) | (v >> 4); }
unsigned Expand4(unsigned v) { return (v << 4) | v; }
unsigned Expand3(unsigned v) { return (v << 5) | (v << 2) | (v >> 1); }
unsigned Expand2(unsigned v) { return (v << 6) | (v << 4) | (v << 2) | v; }

unsigned ARGB(unsigned a, unsigned r, unsigned g, unsigned b) { return (a << 24) | (r << 16) | (g << 8) | b; }

// One pixel of an uncompressed format -> 0xAARRGGBB.
unsigned DecodePixel(GFXFORMAT f, const unsigned char* p)
{
    switch (f) {
        case GFXFMT_A8R8G8B8: { unsigned v; std::memcpy(&v, p, 4); return v; }
        case GFXFMT_X8R8G8B8: { unsigned v; std::memcpy(&v, p, 4); return v | 0xFF000000u; }
        case GFXFMT_R8G8B8:   return ARGB(255, p[2], p[1], p[0]);
        case GFXFMT_R5G6B5:   { unsigned v = p[0] | (p[1] << 8); return ARGB(255, Expand5(v >> 11), Expand6((v >> 5) & 63), Expand5(v & 31)); }
        case GFXFMT_X1R5G5B5: { unsigned v = p[0] | (p[1] << 8); return ARGB(255, Expand5((v >> 10) & 31), Expand5((v >> 5) & 31), Expand5(v & 31)); }
        case GFXFMT_A1R5G5B5: { unsigned v = p[0] | (p[1] << 8); return ARGB((v & 0x8000) ? 255 : 0, Expand5((v >> 10) & 31), Expand5((v >> 5) & 31), Expand5(v & 31)); }
        case GFXFMT_A4R4G4B4: { unsigned v = p[0] | (p[1] << 8); return ARGB(Expand4(v >> 12), Expand4((v >> 8) & 15), Expand4((v >> 4) & 15), Expand4(v & 15)); }
        case GFXFMT_X4R4G4B4: { unsigned v = p[0] | (p[1] << 8); return ARGB(255, Expand4((v >> 8) & 15), Expand4((v >> 4) & 15), Expand4(v & 15)); }
        case GFXFMT_A8R3G3B2: { unsigned v = p[0] | (p[1] << 8); return ARGB(v >> 8, Expand3((v >> 5) & 7), Expand3((v >> 2) & 7), Expand2(v & 3)); }
        case GFXFMT_R3G3B2:   { unsigned v = p[0]; return ARGB(255, Expand3((v >> 5) & 7), Expand3((v >> 2) & 7), Expand2(v & 3)); }
        case GFXFMT_A8:       return ARGB(p[0], 0, 0, 0);
        case GFXFMT_L8:       return ARGB(255, p[0], p[0], p[0]);
        case GFXFMT_A8L8:     return ARGB(p[1], p[0], p[0], p[0]);
        case GFXFMT_A4L4:     { unsigned l = Expand4(p[0] & 15); return ARGB(Expand4(p[0] >> 4), l, l, l); }
        default:              return 0;
    }
}

// 0xAARRGGBB -> one pixel of an uncompressed format.
void EncodePixel(GFXFORMAT f, unsigned c, unsigned char* p)
{
    const unsigned a = c >> 24, r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    unsigned v = 0;
    switch (f) {
        case GFXFMT_A8R8G8B8: std::memcpy(p, &c, 4); return;
        case GFXFMT_X8R8G8B8: c |= 0xFF000000u; std::memcpy(p, &c, 4); return;
        case GFXFMT_R8G8B8:   p[0] = (unsigned char)b; p[1] = (unsigned char)g; p[2] = (unsigned char)r; return;
        case GFXFMT_R5G6B5:   v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3); break;
        case GFXFMT_X1R5G5B5: v = 0x8000 | ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3); break;
        case GFXFMT_A1R5G5B5: v = (a >= 128 ? 0x8000 : 0) | ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3); break;
        case GFXFMT_A4R4G4B4: v = ((a >> 4) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4); break;
        case GFXFMT_X4R4G4B4: v = 0xF000 | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4); break;
        case GFXFMT_A8R3G3B2: v = (a << 8) | ((r >> 5) << 5) | ((g >> 5) << 2) | (b >> 6); break;
        case GFXFMT_R3G3B2:   p[0] = (unsigned char)(((r >> 5) << 5) | ((g >> 5) << 2) | (b >> 6)); return;
        case GFXFMT_A8:       p[0] = (unsigned char)a; return;
        case GFXFMT_L8:       p[0] = (unsigned char)((r * 77 + g * 150 + b * 29) >> 8); return;
        case GFXFMT_A8L8:     p[0] = (unsigned char)((r * 77 + g * 150 + b * 29) >> 8); p[1] = (unsigned char)a; return;
        case GFXFMT_A4L4:     p[0] = (unsigned char)(((a >> 4) << 4) | (((r * 77 + g * 150 + b * 29) >> 8) >> 4)); return;
        default: return;
    }
    p[0] = (unsigned char)(v & 255);
    p[1] = (unsigned char)(v >> 8);
}

// --- DXT ----------------------------------------------------------------------
unsigned From565(unsigned v) { return ARGB(255, Expand5(v >> 11), Expand6((v >> 5) & 63), Expand5(v & 31)); }

unsigned Mix(unsigned c0, unsigned c1, unsigned w0, unsigned w1, unsigned d)
{
    unsigned out = 0;
    for (int s = 0; s < 24; s += 8) {
        const unsigned v = (((c0 >> s) & 255) * w0 + ((c1 >> s) & 255) * w1) / d;
        out |= v << s;
    }
    return out | 0xFF000000u;
}

// Decodes one 8-byte colour block into 16 ARGB values.  `fourColour` forces
// the 4-colour mode, as BC2/BC3 always use it.
void DecodeColorBlock(const unsigned char* b, bool fourColour, unsigned out[16])
{
    const unsigned c0 = b[0] | (b[1] << 8), c1 = b[2] | (b[3] << 8);
    unsigned pal[4];
    pal[0] = From565(c0);
    pal[1] = From565(c1);
    if (fourColour || c0 > c1) {
        pal[2] = Mix(pal[0], pal[1], 2, 1, 3);
        pal[3] = Mix(pal[0], pal[1], 1, 2, 3);
    } else {
        pal[2] = Mix(pal[0], pal[1], 1, 1, 2);
        pal[3] = 0;                                   // transparent black
    }
    const unsigned bits = b[4] | (b[5] << 8) | (b[6] << 16) | ((unsigned)b[7] << 24);
    for (int i = 0; i < 16; ++i) out[i] = pal[(bits >> (2 * i)) & 3];
}

void DecodeDXTBlock(GFXFORMAT f, const unsigned char* b, unsigned out[16])
{
    if (f == GFXFMT_DXT1) { DecodeColorBlock(b, false, out); return; }
    DecodeColorBlock(b + 8, true, out);
    if (f == GFXFMT_DXT2 || f == GFXFMT_DXT3) {
        for (int i = 0; i < 16; ++i) {
            const unsigned a = (b[i / 2] >> ((i & 1) * 4)) & 15;
            out[i] = (out[i] & 0x00FFFFFFu) | (Expand4(a) << 24);
        }
        return;
    }
    // DXT4/DXT5: interpolated alpha.
    unsigned a[8];
    a[0] = b[0]; a[1] = b[1];
    if (a[0] > a[1]) {
        for (int i = 1; i < 7; ++i) a[i + 1] = ((7 - i) * a[0] + i * a[1]) / 7;
    } else {
        for (int i = 1; i < 5; ++i) a[i + 1] = ((5 - i) * a[0] + i * a[1]) / 5;
        a[6] = 0; a[7] = 255;
    }
    unsigned long long bits = 0;
    for (int i = 0; i < 6; ++i) bits |= (unsigned long long)b[2 + i] << (8 * i);
    for (int i = 0; i < 16; ++i) out[i] = (out[i] & 0x00FFFFFFu) | (a[(bits >> (3 * i)) & 7] << 24);
}

unsigned To565(unsigned c) { return (((c >> 19) & 31) << 11) | (((c >> 10) & 63) << 5) | ((c >> 3) & 31); }

// A simple bounding-box block encoder: good enough for textures the engine
// generates or converts at runtime (real art arrives pre-compressed).
void EncodeDXTBlock(GFXFORMAT f, const unsigned px[16], unsigned char* b)
{
    unsigned char* colour = f == GFXFMT_DXT1 ? b : b + 8;
    unsigned minR = 255, minG = 255, minB = 255, maxR = 0, maxG = 0, maxB = 0;
    bool anyTransparent = false;
    for (int i = 0; i < 16; ++i) {
        const unsigned r = (px[i] >> 16) & 255, g = (px[i] >> 8) & 255, bl = px[i] & 255;
        if ((px[i] >> 24) < 128) anyTransparent = true;
        minR = std::min(minR, r); minG = std::min(minG, g); minB = std::min(minB, bl);
        maxR = std::max(maxR, r); maxG = std::max(maxG, g); maxB = std::max(maxB, bl);
    }
    unsigned c0 = To565(ARGB(255, maxR, maxG, maxB)), c1 = To565(ARGB(255, minR, minG, minB));
    const bool punchThrough = f == GFXFMT_DXT1 && anyTransparent;
    if (punchThrough ? c0 > c1 : c0 < c1) std::swap(c0, c1);
    if (!punchThrough && c0 == c1 && c0 > 0) --c1;      // keep 4-colour mode
    colour[0] = (unsigned char)c0; colour[1] = (unsigned char)(c0 >> 8);
    colour[2] = (unsigned char)c1; colour[3] = (unsigned char)(c1 >> 8);

    // The palette the decoder will build from these endpoints, in index order.
    unsigned pal[4];
    const unsigned c0c = From565(c0), c1c = From565(c1);
    pal[0] = c0c;
    pal[1] = c1c;
    if (f != GFXFMT_DXT1 || c0 > c1) { pal[2] = Mix(c0c, c1c, 2, 1, 3); pal[3] = Mix(c0c, c1c, 1, 2, 3); }
    else                             { pal[2] = Mix(c0c, c1c, 1, 1, 2); pal[3] = 0; }
    unsigned bits = 0;
    for (int i = 0; i < 16; ++i) {
        unsigned best = 0, bestErr = 0xFFFFFFFFu;
        if (punchThrough && (px[i] >> 24) < 128) { best = 3; }
        else {
            const int choices = (punchThrough || (f == GFXFMT_DXT1 && c0 <= c1)) ? 3 : 4;
            for (int k = 0; k < choices; ++k) {
                int dr = (int)((px[i] >> 16) & 255) - (int)((pal[k] >> 16) & 255);
                int dg = (int)((px[i] >> 8) & 255) - (int)((pal[k] >> 8) & 255);
                int db = (int)(px[i] & 255) - (int)(pal[k] & 255);
                const unsigned err = (unsigned)(dr * dr + dg * dg + db * db);
                if (err < bestErr) { bestErr = err; best = (unsigned)k; }
            }
        }
        bits |= best << (2 * i);
    }
    colour[4] = (unsigned char)bits; colour[5] = (unsigned char)(bits >> 8);
    colour[6] = (unsigned char)(bits >> 16); colour[7] = (unsigned char)(bits >> 24);

    if (f == GFXFMT_DXT2 || f == GFXFMT_DXT3) {
        for (int i = 0; i < 8; ++i) {
            b[i] = (unsigned char)(((px[2 * i] >> 28) & 15) | (((px[2 * i + 1] >> 28) & 15) << 4));
        }
    } else if (f == GFXFMT_DXT4 || f == GFXFMT_DXT5) {
        unsigned amin = 255, amax = 0;
        for (int i = 0; i < 16; ++i) { amin = std::min(amin, px[i] >> 24); amax = std::max(amax, px[i] >> 24); }
        b[0] = (unsigned char)amax; b[1] = (unsigned char)amin;
        unsigned a[8];
        a[0] = amax; a[1] = amin;
        if (amax > amin) for (int i = 1; i < 7; ++i) a[i + 1] = ((7 - i) * a[0] + i * a[1]) / 7;
        else for (int i = 2; i < 8; ++i) a[i] = amax;
        unsigned long long abits = 0;
        for (int i = 0; i < 16; ++i) {
            unsigned best = 0, bestErr = 1000;
            for (unsigned k = 0; k < 8; ++k) {
                const unsigned err = (unsigned)std::abs((int)(px[i] >> 24) - (int)a[k]);
                if (err < bestErr) { bestErr = err; best = k; }
            }
            abits |= (unsigned long long)best << (3 * i);
        }
        for (int i = 0; i < 6; ++i) b[2 + i] = (unsigned char)(abits >> (8 * i));
    }
}

// --- whole-level conversion ----------------------------------------------------------
// Decodes a level (any supported format) into width*height ARGB values.
void DecodeLevel(GFXFORMAT f, const unsigned char* src, UINT w, UINT h, unsigned* out)
{
    if (IsDXT(f)) {
        const UINT pitch = RowPitch(f, w), bb = BlockBytes(f);
        unsigned block[16];
        for (UINT by = 0; by < (h + 3) / 4; ++by) {
            for (UINT bx = 0; bx < (w + 3) / 4; ++bx) {
                DecodeDXTBlock(f, src + by * pitch + bx * bb, block);
                for (UINT y = 0; y < 4; ++y) {
                    for (UINT x = 0; x < 4; ++x) {
                        const UINT px = bx * 4 + x, py = by * 4 + y;
                        if (px < w && py < h) out[(size_t)py * w + px] = block[y * 4 + x];
                    }
                }
            }
        }
        return;
    }
    const UINT bpp = PixelBytes(f), pitch = RowPitch(f, w);
    for (UINT y = 0; y < h; ++y) {
        for (UINT x = 0; x < w; ++x) out[(size_t)y * w + x] = DecodePixel(f, src + (size_t)y * pitch + x * bpp);
    }
}

void EncodeLevel(GFXFORMAT f, const unsigned* in, UINT w, UINT h, unsigned char* dst)
{
    if (IsDXT(f)) {
        const UINT pitch = RowPitch(f, w), bb = BlockBytes(f);
        unsigned block[16];
        for (UINT by = 0; by < (h + 3) / 4; ++by) {
            for (UINT bx = 0; bx < (w + 3) / 4; ++bx) {
                for (UINT y = 0; y < 4; ++y) {
                    for (UINT x = 0; x < 4; ++x) {
                        const UINT px = std::min(bx * 4 + x, w - 1), py = std::min(by * 4 + y, h - 1);
                        block[y * 4 + x] = in[(size_t)py * w + px];
                    }
                }
                EncodeDXTBlock(f, block, dst + by * pitch + bx * bb);
            }
        }
        return;
    }
    const UINT bpp = PixelBytes(f), pitch = RowPitch(f, w);
    for (UINT y = 0; y < h; ++y) {
        for (UINT x = 0; x < w; ++x) EncodePixel(f, in[(size_t)y * w + x], dst + (size_t)y * pitch + x * bpp);
    }
}

// How a D3D format is stored on the GPU.
unsigned VulkanFormat(GFXFORMAT f)
{
    if (IsDXT(f) && VK8_SupportsBC()) {
        return f == GFXFMT_DXT1 ? VK8_TEXFMT_BC1 : (f == GFXFMT_DXT2 || f == GFXFMT_DXT3) ? VK8_TEXFMT_BC2 : VK8_TEXFMT_BC3;
    }
    return VK8_TEXFMT_BGRA8;
}

// Diagnostics: VK8_DUMP_TEXTURES=<format number> (e.g. 26 for A4R4G4B4) writes
// the first uploads of level 0 of textures in that format as raw ARGB files
// "vk8_tex_NNN_<w>x<h>.raw" into VK8_DUMP_DIR.  Off unless the variable is set.
void DumpUpload(const TextureData& t, UINT level, UINT w, UINT h, const unsigned* argb)
{
    static int s_format = -1;
    static char s_dir[MAX_PATH] = ".";
    static unsigned s_count = 0;
    if (s_format == -1) {
        char buf[32] = {};
        s_format = GetEnvironmentVariableA("VK8_DUMP_TEXTURES", buf, sizeof(buf)) > 0 ? atoi(buf) : 0;
        if (GetEnvironmentVariableA("VK8_DUMP_DIR", s_dir, sizeof(s_dir)) == 0) std::strcpy(s_dir, ".");
    }
    if (s_format <= 0 || level != 0 || (int)t.format != s_format || s_count >= 200) return;
    char path[MAX_PATH + 64];
    std::snprintf(path, sizeof(path), "%s\\vk8_tex_%03u_%ux%u.raw", s_dir, s_count++, w, h);
    if (FILE* f = std::fopen(path, "wb")) {
        std::fwrite(argb, 4, (size_t)w * h, f);
        std::fclose(f);
    }
}

// Pushes one mip level from the CPU copy to the Vulkan image.
void UploadLevel(TextureData& t, UINT level)
{
    if (!t.vk || level >= t.levels) return;
    if (t.usage & (GFXUSAGE_RENDERTARGET | GFXUSAGE_DEPTHSTENCIL)) return;   // (drawn on the GPU)
    const UINT w = LevelDim(t.width, level), h = LevelDim(t.height, level);
    const std::vector<unsigned char>& data = t.mips[level];
    const bool direct = t.format == GFXFMT_A8R8G8B8 || (IsDXT(t.format) && VK8_SupportsBC());
    if (direct) {
        VK8_UploadTexture(t.vk, level, data.data(), data.size());
        return;
    }
    std::vector<unsigned> argb((size_t)w * h);
    DecodeLevel(t.format, data.data(), w, h, argb.data());   // ARGB in memory == BGRA bytes
    DumpUpload(t, level, w, h, argb.data());
    VK8_UploadTexture(t.vk, level, argb.data(), argb.size() * 4u);
}

bool InitTextureData(TextureData& t, UINT width, UINT height, UINT levels, DWORD usage, GFXFORMAT format, GFXPOOL pool)
{
    UINT maxLevels = 1;
    for (UINT w = width, h = height; w > 1 || h > 1; w = std::max(1u, w >> 1), h = std::max(1u, h >> 1)) ++maxLevels;
    if (levels == 0 || levels > maxLevels) levels = maxLevels;

    t.format = format; t.width = width; t.height = height; t.levels = levels;
    t.usage = usage; t.pool = pool;
    try {
        t.mips.resize(levels);
        for (UINT i = 0; i < levels; ++i) t.mips[i].assign(LevelSize(format, LevelDim(width, i), LevelDim(height, i)), 0);
        t.lockFlags.assign(levels, 0);
    } catch (...) {
        return false;
    }
    return true;
}

// Resolves a surface interface to its data (all surfaces come from this module).
SurfaceData* DataOf(GfxSurface* s)
{
    return s ? &static_cast<GfxSurface*>(s)->surf_ : nullptr;
}

TextureData* TextureOf(GfxBaseTexture* t)
{
    if (!t || t->GetType() != GFXRTYPE_TEXTURE) return nullptr;
    return &static_cast<GfxTexture*>(static_cast<GfxTexture*>(t))->tex_;
}

// Pixels of a surface as (data, pitch, width, height, format); false if it has none.
bool SurfacePixels(SurfaceData& s, unsigned char** data, UINT* pitch, UINT* w, UINT* h, GFXFORMAT* f)
{
    if (!s.tex || s.level >= s.tex->levels) return false;
    *f = s.tex->format;
    *w = LevelDim(s.tex->width, s.level);
    *h = LevelDim(s.tex->height, s.level);
    *pitch = RowPitch(*f, *w);
    *data = s.tex->mips[s.level].data();
    return true;
}

void SurfaceChanged(SurfaceData& s)
{
    if (s.tex) UploadLevel(*s.tex, s.level);
}

bool g_renderToBackBuffer = true;

} // namespace

// ---------------------------------------------------------------------------
// formats
// ---------------------------------------------------------------------------
static bool IsRenderTargetFormat(GFXFORMAT format)
{
    switch (format) {
        case GFXFMT_A8R8G8B8: case GFXFMT_X8R8G8B8: case GFXFMT_R5G6B5:
        case GFXFMT_X1R5G5B5: case GFXFMT_A1R5G5B5: case GFXFMT_A4R4G4B4:
            return true;
        default:
            return false;
    }
}

static bool IsDepthFormat(GFXFORMAT format)
{
    switch (format) {
        case GFXFMT_D16: case GFXFMT_D24S8: case GFXFMT_D24X8: case GFXFMT_D32:
        case GFXFMT_D15S1: case GFXFMT_D24X4S4:
            return true;
        default:
            return false;
    }
}

bool TextureFormatSupported(GFXFORMAT format)
{
    return PixelBytes(format) != 0 || IsDXT(format);
}

HRESULT CheckDeviceFormat(DWORD usage, GFXRESOURCETYPE type, GFXFORMAT format)
{
    if (usage & GFXUSAGE_DEPTHSTENCIL) {
        switch (format) {
            case GFXFMT_D16: case GFXFMT_D24S8: case GFXFMT_D24X8: case GFXFMT_D32:
            case GFXFMT_D15S1: case GFXFMT_D24X4S4:
                return GFX_OK;
            default:
                return GFXERR_NOTAVAILABLE;
        }
    }
    // Render to texture: drawn into in the scene's colour format whatever the
    // D3D8 format says (what samples it sees the same colours).
    if (usage & GFXUSAGE_RENDERTARGET) return IsRenderTargetFormat(format) && type == GFXRTYPE_TEXTURE ? GFX_OK : GFXERR_NOTAVAILABLE;
    if (type != GFXRTYPE_TEXTURE && type != GFXRTYPE_SURFACE) return GFXERR_NOTAVAILABLE;
    return TextureFormatSupported(format) ? GFX_OK : GFXERR_NOTAVAILABLE;
}

// ---------------------------------------------------------------------------
// textures
// ---------------------------------------------------------------------------
HRESULT CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, GFXFORMAT format,
                      GFXPOOL pool, GfxTexture** out)
{
    if (!out) return GFXERR_INVALIDCALL;
    *out = nullptr;
    if (usage & (GFXUSAGE_RENDERTARGET | GFXUSAGE_DEPTHSTENCIL)) {
        // Render to texture: one level, drawn on the GPU (no system memory copy is
        // uploaded); a depth texture is a depth buffer for drawing into textures.
        const bool depth = (usage & GFXUSAGE_DEPTHSTENCIL) != 0;
        if (width == 0 || height == 0 || !(depth ? IsDepthFormat(format) : IsRenderTargetFormat(format)))
            return GFXERR_NOTAVAILABLE;
        if (!VK8_IsReady()) return GFXERR_NOTAVAILABLE;
        GfxTexture* t = new (std::nothrow) GfxTexture();
        if (!t) return E_OUTOFMEMORY;
        if (!InitTextureData(t->tex_, width, height, 1, usage, format, GFXPOOL_DEFAULT)) {
            t->Release();
            return E_OUTOFMEMORY;
        }
        t->tex_.vk = depth ? VK8_CreateDepthTarget(width, height) : VK8_CreateRenderTarget(width, height);
        if (!t->tex_.vk) {
            t->Release();
            return GFXERR_OUTOFVIDEOMEMORY;
        }
        *out = t;
        return GFX_OK;
    }
    if (width == 0 || height == 0 || !TextureFormatSupported(format)) return GFXERR_INVALIDCALL;

    GfxTexture* t = new (std::nothrow) GfxTexture();
    if (!t) return E_OUTOFMEMORY;
    if (!InitTextureData(t->tex_, width, height, levels, usage, format, pool)) {
        t->Release();
        return E_OUTOFMEMORY;
    }
    // System-memory textures only feed UpdateTexture; everything else is drawable.
    if (pool != GFXPOOL_SYSTEMMEM && pool != GFXPOOL_SCRATCH && VK8_IsReady()) {
        t->tex_.vk = VK8_CreateTexture(width, height, t->tex_.levels, VulkanFormat(format));
    }
    *out = t;
    return GFX_OK;
}

HRESULT GetLevelDesc(const TextureData& tex, UINT level, GFXSURFACE_DESC* out)
{
    if (!out || level >= tex.levels) return GFXERR_INVALIDCALL;
    out->Format = tex.format;
    out->Type   = GFXRTYPE_SURFACE;
    out->Usage  = tex.usage;
    out->Pool   = tex.pool;
    out->MultiSampleType = GFXMULTISAMPLE_NONE;
    out->Width  = LevelDim(tex.width, level);
    out->Height = LevelDim(tex.height, level);
    out->Size   = (UINT)tex.mips[level].size();
    return GFX_OK;
}

HRESULT GetSurfaceLevel(GfxTexture* self, TextureData& tex, UINT level, GfxSurface** out)
{
    if (!out) return GFXERR_INVALIDCALL;
    *out = nullptr;
    if (level >= tex.levels) return GFXERR_INVALIDCALL;
    GfxSurface* s = new (std::nothrow) GfxSurface();
    if (!s) return E_OUTOFMEMORY;
    s->surf_.kind      = SurfaceData::TextureLevel;
    s->surf_.container = self;
    s->surf_.tex       = &tex;
    s->surf_.level     = level;
    self->AddRef();   // the level keeps its texture alive
    *out = s;
    return GFX_OK;
}

HRESULT LockTextureLevel(TextureData& tex, UINT level, GFXLOCKED_RECT* out, const RECT* rect, DWORD flags)
{
    if (!out || level >= tex.levels) return GFXERR_INVALIDCALL;
    const UINT w = LevelDim(tex.width, level), h = LevelDim(tex.height, level);
    const UINT pitch = RowPitch(tex.format, w);
    size_t offset = 0;
    if (rect) {
        if (rect->left < 0 || rect->top < 0 || (UINT)rect->right > w || (UINT)rect->bottom > h ||
            rect->left >= rect->right || rect->top >= rect->bottom) {
            return GFXERR_INVALIDCALL;
        }
        if (IsDXT(tex.format)) offset = (size_t)(rect->top / 4) * pitch + (size_t)(rect->left / 4) * BlockBytes(tex.format);
        else                   offset = (size_t)rect->top * pitch + (size_t)rect->left * PixelBytes(tex.format);
    }
    out->pBits = tex.mips[level].data() + offset;
    out->Pitch = (INT)pitch;
    tex.lockFlags[level] = flags | 0x80000000u;   // high bit: locked
    return GFX_OK;
}

HRESULT UnlockTextureLevel(TextureData& tex, UINT level)
{
    if (level >= tex.levels) return GFXERR_INVALIDCALL;
    const DWORD flags = tex.lockFlags[level];
    tex.lockFlags[level] = 0;
    if ((flags & 0x80000000u) && !(flags & GFXLOCK_READONLY)) UploadLevel(tex, level);
    return GFX_OK;
}

void ReleaseTexture(TextureData& tex)
{
    if (tex.vk) VK8_DestroyTexture(tex.vk);
    tex.vk = 0;
}

VK8_Texture VulkanHandle(GfxBaseTexture* texture)
{
    TextureData* t = TextureOf(texture);
    return t ? t->vk : 0;
}

// ---------------------------------------------------------------------------
// surfaces
// ---------------------------------------------------------------------------
HRESULT CreateImageSurface(UINT width, UINT height, GFXFORMAT format, GfxSurface** out)
{
    if (!out) return GFXERR_INVALIDCALL;
    *out = nullptr;
    if (width == 0 || height == 0 || !TextureFormatSupported(format)) return GFXERR_INVALIDCALL;
    GfxSurface* s = new (std::nothrow) GfxSurface();
    if (!s) return E_OUTOFMEMORY;
    if (!InitTextureData(s->surf_.own, width, height, 1, 0, format, GFXPOOL_SYSTEMMEM)) {
        s->Release();
        return E_OUTOFMEMORY;
    }
    s->surf_.kind = SurfaceData::Image;
    s->surf_.tex  = &s->surf_.own;
    *out = s;
    return GFX_OK;
}

HRESULT GetSurfaceDesc(const SurfaceData& surf, GFXSURFACE_DESC* out)
{
    if (!out) return GFXERR_INVALIDCALL;
    if (surf.tex) return GetLevelDesc(*surf.tex, surf.level, out);
    std::memset(out, 0, sizeof(*out));
    VK8_DisplayInfo disp = {};
    VK8_GetDisplayInfo(&disp);
    out->Type   = GFXRTYPE_SURFACE;
    out->Pool   = GFXPOOL_DEFAULT;
    out->Width  = disp.width;
    out->Height = disp.height;
    if (surf.kind == SurfaceData::DepthStencil) { out->Format = GFXFMT_D24S8; out->Usage = GFXUSAGE_DEPTHSTENCIL; }
    else                                        { out->Format = GFXFMT_X8R8G8B8; out->Usage = GFXUSAGE_RENDERTARGET; }
    return GFX_OK;
}

HRESULT LockSurface(SurfaceData& surf, GFXLOCKED_RECT* out, const RECT* rect, DWORD flags)
{
    // The back buffer and depth buffer live on the GPU only.
    if (!surf.tex) return GFXERR_INVALIDCALL;
    return LockTextureLevel(*surf.tex, surf.level, out, rect, flags);
}

HRESULT UnlockSurface(SurfaceData& surf)
{
    if (!surf.tex) return GFXERR_INVALIDCALL;
    return UnlockTextureLevel(*surf.tex, surf.level);
}

HRESULT GetSurfaceContainer(SurfaceData& surf, void** out)
{
    if (!out) return GFXERR_INVALIDCALL;
    *out = surf.container;
    if (!surf.container) return E_NOINTERFACE;
    surf.container->AddRef();
    return GFX_OK;
}

void ReleaseSurface(SurfaceData& surf)
{
    if (surf.container) surf.container->Release();
    surf.container = nullptr;
    surf.tex = nullptr;
}

HRESULT GetBackBufferSurface(GfxSurface** out)
{
    if (!out) return GFXERR_INVALIDCALL;
    GfxSurface* s = new (std::nothrow) GfxSurface();
    if (!s) return E_OUTOFMEMORY;
    s->surf_.kind = SurfaceData::BackBuffer;
    *out = s;
    return GFX_OK;
}

HRESULT GetDepthStencilSurface(GfxSurface** out)
{
    if (!out) return GFXERR_INVALIDCALL;
    GfxSurface* s = new (std::nothrow) GfxSurface();
    if (!s) return E_OUTOFMEMORY;
    s->surf_.kind = SurfaceData::DepthStencil;
    *out = s;
    return GFX_OK;
}

HRESULT SetRenderTarget(GfxSurface* target, GfxSurface* depth)
{
    // The back buffer, or a texture made as a render target (its top level).
    // Anything else (a stand-alone render target surface, a level below the top)
    // cannot be drawn into: its draws are dropped so they cannot scribble over
    // the screen.
    SurfaceData* s = DataOf(target);
    if (!s || s->kind == SurfaceData::BackBuffer) {
        if (VK8_IsReady()) VK8_SetRenderTarget(0, 0);
        g_renderToBackBuffer = true;
        ResetViewport(0, 0);
        return GFX_OK;
    }
    const bool texture = s->tex && s->tex->vk && (s->tex->usage & GFXUSAGE_RENDERTARGET) && s->level == 0;
    if (!texture || !VK8_IsReady()) {
        VK8_SetRenderTarget(0, 0);
        g_renderToBackBuffer = false;
        return texture ? GFX_OK : GFXERR_INVALIDCALL;
    }
    // depth: a depth texture; the device's depth buffer (shared, as D3D8 does,
    // when the sizes match); none (then one of the target's size)
    SurfaceData* d = DataOf(depth);
    VK8_Texture z = 0;
    if (d && d->tex && d->tex->vk && (d->tex->usage & GFXUSAGE_DEPTHSTENCIL)) z = d->tex->vk;
    else if (d && d->kind == SurfaceData::DepthStencil) z = VK8_MAIN_DEPTH;
    g_renderToBackBuffer = VK8_SetRenderTarget(s->tex->vk, z) != 0;
    if (!g_renderToBackBuffer) return GFXERR_INVALIDCALL;
    ResetViewport(s->tex->width, s->tex->height);
    return GFX_OK;
}

// Draws go somewhere they can be drawn: the back buffer or a render target texture.
bool DrawingToBackBuffer() { return g_renderToBackBuffer; }

// ---------------------------------------------------------------------------
// copies
// ---------------------------------------------------------------------------
HRESULT UpdateTexture(GfxBaseTexture* src, GfxBaseTexture* dst)
{
    TextureData* s = TextureOf(src);
    TextureData* d = TextureOf(dst);
    if (!s || !d || s->format != d->format) return GFXERR_INVALIDCALL;
    // The source may carry extra top levels: match levels by size.
    UINT skip = 0;
    while (skip < s->levels && LevelDim(s->width, skip) > d->width) ++skip;
    for (UINT i = 0; i < d->levels && skip + i < s->levels; ++i) {
        if (s->mips[skip + i].size() != d->mips[i].size()) return GFXERR_INVALIDCALL;
        d->mips[i] = s->mips[skip + i];
        UploadLevel(*d, i);
    }
    return GFX_OK;
}

HRESULT CopyRects(GfxSurface* src, const RECT* srcRects, UINT count,
                  GfxSurface* dst, const POINT* dstPoints)
{
    SurfaceData* s = DataOf(src);
    SurfaceData* d = DataOf(dst);
    unsigned char *sp, *dp;
    UINT spitch, dpitch, sw, sh, dw, dh;
    GFXFORMAT sf, df;
    if (!s || !d || !SurfacePixels(*s, &sp, &spitch, &sw, &sh, &sf) || !SurfacePixels(*d, &dp, &dpitch, &dw, &dh, &df)) {
        return GFXERR_INVALIDCALL;
    }
    if (sf != df) return GFXERR_INVALIDCALL;   // D3D8: CopyRects never converts

    const RECT whole = { 0, 0, (LONG)sw, (LONG)sh };
    const POINT origin = { 0, 0 };
    if (count == 0) { srcRects = &whole; count = 1; dstPoints = &origin; }
    const bool dxt = IsDXT(sf);
    const UINT unit = dxt ? BlockBytes(sf) : PixelBytes(sf);
    for (UINT i = 0; i < count; ++i) {
        const RECT& r = srcRects ? srcRects[i] : whole;
        const POINT& p = dstPoints ? dstPoints[i] : POINT{ r.left, r.top };
        if (r.left < 0 || r.top < 0 || (UINT)r.right > sw || (UINT)r.bottom > sh || r.left >= r.right || r.top >= r.bottom ||
            p.x < 0 || p.y < 0 || (UINT)(p.x + r.right - r.left) > dw || (UINT)(p.y + r.bottom - r.top) > dh) {
            return GFXERR_INVALIDCALL;
        }
        // DXT copies move whole 4x4 blocks.
        const UINT div = dxt ? 4u : 1u;
        const UINT cols = ((UINT)(r.right - r.left) + div - 1) / div, rows = ((UINT)(r.bottom - r.top) + div - 1) / div;
        for (UINT y = 0; y < rows; ++y) {
            std::memcpy(dp + (size_t)(p.y / div + y) * dpitch + (size_t)(p.x / div) * unit,
                        sp + (size_t)(r.top / div + y) * spitch + (size_t)(r.left / div) * unit,
                        (size_t)cols * unit);
        }
    }
    SurfaceChanged(*d);
    return GFX_OK;
}

// ---------------------------------------------------------------------------
// gfxx.cpp helpers (surface copies with filtering, mip generation)
//
// They touch the textures only through the resource interface (GetDesc /
// LockRect / UnlockRect), so UnlockRect does the upload as for any other write.
// ---------------------------------------------------------------------------
namespace {

// A locked level copied into tight rows (DecodeLevel's layout), and back.
std::vector<unsigned> ReadLocked(const GFXLOCKED_RECT& lr, GFXFORMAT f, UINT w, UINT h)
{
    const UINT rowBytes = RowPitch(f, w), rows = RowCount(f, h);
    std::vector<unsigned char> tight((size_t)rowBytes * rows);
    for (UINT y = 0; y < rows; ++y) {
        std::memcpy(tight.data() + (size_t)y * rowBytes, static_cast<const unsigned char*>(lr.pBits) + (size_t)y * lr.Pitch, rowBytes);
    }
    std::vector<unsigned> argb((size_t)w * h);
    DecodeLevel(f, tight.data(), w, h, argb.data());
    return argb;
}

void WriteLocked(const GFXLOCKED_RECT& lr, GFXFORMAT f, UINT w, UINT h, const unsigned* argb)
{
    const UINT rowBytes = RowPitch(f, w), rows = RowCount(f, h);
    std::vector<unsigned char> tight((size_t)rowBytes * rows);
    EncodeLevel(f, argb, w, h, tight.data());
    for (UINT y = 0; y < rows; ++y) {
        std::memcpy(static_cast<unsigned char*>(lr.pBits) + (size_t)y * lr.Pitch, tight.data() + (size_t)y * rowBytes, rowBytes);
    }
}

// 2x2 box filter from one level to the next (odd sizes clamp at the edge).
std::vector<unsigned> HalveLevel(const std::vector<unsigned>& cur, UINT w, UINT h, UINT nw, UINT nh)
{
    std::vector<unsigned> next((size_t)nw * nh);
    for (UINT y = 0; y < nh; ++y) {
        for (UINT x = 0; x < nw; ++x) {
            unsigned acc[4] = {};
            for (UINT dy = 0; dy < 2; ++dy) {
                for (UINT dx = 0; dx < 2; ++dx) {
                    const UINT sx = std::min(x * 2 + dx, w - 1), sy = std::min(y * 2 + dy, h - 1);
                    const unsigned c = cur[(size_t)sy * w + sx];
                    acc[0] += c >> 24; acc[1] += (c >> 16) & 255; acc[2] += (c >> 8) & 255; acc[3] += c & 255;
                }
            }
            next[(size_t)y * nw + x] = ARGB(acc[0] / 4, acc[1] / 4, acc[2] / 4, acc[3] / 4);
        }
    }
    return next;
}

} // namespace

HRESULT LoadSurfaceFromSurface(GfxSurface* dst, const RECT* dstRect,
                               GfxSurface* src, const RECT* srcRect, DWORD filter)
{
    (void)filter;   // a box filter when shrinking, point sampling when growing
    if (!dst || !src) return GFXERR_INVALIDCALL;
    GFXSURFACE_DESC sd = {}, dd = {};
    if (FAILED(src->GetDesc(&sd)) || FAILED(dst->GetDesc(&dd))) return GFXERR_INVALIDCALL;
    const UINT sw = sd.Width, sh = sd.Height, dw = dd.Width, dh = dd.Height;
    const RECT sr = srcRect ? *srcRect : RECT{ 0, 0, (LONG)sw, (LONG)sh };
    const RECT dr = dstRect ? *dstRect : RECT{ 0, 0, (LONG)dw, (LONG)dh };
    if (sr.left < 0 || sr.top < 0 || (UINT)sr.right > sw || (UINT)sr.bottom > sh || sr.left >= sr.right || sr.top >= sr.bottom ||
        dr.left < 0 || dr.top < 0 || (UINT)dr.right > dw || (UINT)dr.bottom > dh || dr.left >= dr.right || dr.top >= dr.bottom) {
        return GFXERR_INVALIDCALL;
    }
    if (!TextureFormatSupported(sd.Format) || !TextureFormatSupported(dd.Format)) return GFXERR_INVALIDCALL;

    GFXLOCKED_RECT sl = {}, dl = {};
    if (FAILED(src->LockRect(&sl, nullptr, GFXLOCK_READONLY))) return GFXERR_INVALIDCALL;
    if (src == dst) { src->UnlockRect(); return GFXERR_INVALIDCALL; }
    if (FAILED(dst->LockRect(&dl, nullptr, 0))) { src->UnlockRect(); return GFXERR_INVALIDCALL; }

    // Same format, same size, whole surfaces: a straight copy (keeps DXT exact).
    if (sd.Format == dd.Format && !srcRect && !dstRect && sw == dw && sh == dh) {
        const UINT rowBytes = RowPitch(sd.Format, sw), rows = RowCount(sd.Format, sh);
        for (UINT y = 0; y < rows; ++y) {
            std::memcpy(static_cast<unsigned char*>(dl.pBits) + (size_t)y * dl.Pitch,
                        static_cast<const unsigned char*>(sl.pBits) + (size_t)y * sl.Pitch, rowBytes);
        }
    } else {
        // General case: decode both, resample the rectangle, re-encode the destination.
        const std::vector<unsigned> sArgb = ReadLocked(sl, sd.Format, sw, sh);
        std::vector<unsigned> dArgb = ReadLocked(dl, dd.Format, dw, dh);
        const UINT srw = (UINT)(sr.right - sr.left), srh = (UINT)(sr.bottom - sr.top);
        const UINT drw = (UINT)(dr.right - dr.left), drh = (UINT)(dr.bottom - dr.top);
        for (UINT y = 0; y < drh; ++y) {
            const UINT y0 = (UINT)sr.top + (UINT)((unsigned long long)y * srh / drh);
            const UINT y1 = std::max(y0 + 1, (UINT)sr.top + (UINT)((unsigned long long)(y + 1) * srh / drh));
            for (UINT x = 0; x < drw; ++x) {
                const UINT x0 = (UINT)sr.left + (UINT)((unsigned long long)x * srw / drw);
                const UINT x1 = std::max(x0 + 1, (UINT)sr.left + (UINT)((unsigned long long)(x + 1) * srw / drw));
                unsigned long long acc[4] = {};
                unsigned n = 0;
                for (UINT yy = y0; yy < y1; ++yy) {
                    for (UINT xx = x0; xx < x1; ++xx, ++n) {
                        const unsigned c = sArgb[(size_t)yy * sw + xx];
                        acc[0] += c >> 24; acc[1] += (c >> 16) & 255; acc[2] += (c >> 8) & 255; acc[3] += c & 255;
                    }
                }
                dArgb[(size_t)(dr.top + y) * dw + dr.left + x] =
                    ARGB((unsigned)(acc[0] / n), (unsigned)(acc[1] / n), (unsigned)(acc[2] / n), (unsigned)(acc[3] / n));
            }
        }
        WriteLocked(dl, dd.Format, dw, dh, dArgb.data());
    }
    src->UnlockRect();
    dst->UnlockRect();   // uploads the destination
    return GFX_OK;
}

HRESULT FilterTexture(GfxBaseTexture* texture, UINT srcLevel)
{
    if (!texture || texture->GetType() != GFXRTYPE_TEXTURE) return GFXERR_INVALIDCALL;
    GfxTexture* t = static_cast<GfxTexture*>(texture);
    const UINT levels = t->GetLevelCount();
    if (srcLevel == 0xFFFFFFFFu) srcLevel = 0;   // GFX_DEFAULT
    if (srcLevel >= levels) return GFXERR_INVALIDCALL;

    GFXSURFACE_DESC desc = {};
    if (FAILED(t->GetLevelDesc(srcLevel, &desc)) || !TextureFormatSupported(desc.Format)) return GFXERR_INVALIDCALL;
    const GFXFORMAT f = desc.Format;
    UINT w = desc.Width, h = desc.Height;

    GFXLOCKED_RECT lr = {};
    if (FAILED(t->LockRect(srcLevel, &lr, nullptr, GFXLOCK_READONLY))) return GFXERR_INVALIDCALL;
    std::vector<unsigned> cur = ReadLocked(lr, f, w, h);
    t->UnlockRect(srcLevel);

    for (UINT level = srcLevel + 1; level < levels; ++level) {
        if (FAILED(t->GetLevelDesc(level, &desc))) return GFXERR_INVALIDCALL;
        const UINT nw = desc.Width, nh = desc.Height;
        std::vector<unsigned> next = HalveLevel(cur, w, h, nw, nh);
        if (FAILED(t->LockRect(level, &lr, nullptr, 0))) return GFXERR_INVALIDCALL;
        WriteLocked(lr, f, nw, nh, next.data());
        t->UnlockRect(level);   // uploads this level
        cur.swap(next);
        w = nw;
        h = nh;
    }
    return GFX_OK;
}

} // namespace vk8s
