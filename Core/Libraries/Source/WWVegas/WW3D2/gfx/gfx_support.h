#pragma once
// ---------------------------------------------------------------------------
// gfx_support -- the device's implementation on top of the Vulkan core.
//
// The classes in gfx.h are thin; every call that does real work forwards into
// this module: format mapping, caps synthesis, adapter identity, the present
// path (gfx_support.cpp), buffers, state and draws (gfx_draw.cpp), textures
// and surfaces (gfx_texture.cpp).  The state model is the one the renderer was
// written for (Direct3D 8 style fixed function), translated to vk8_core.
// ---------------------------------------------------------------------------
#include "gfxtypes.h"

class GfxBaseTexture;
class GfxTexture;
class GfxVertexBuffer;
class GfxIndexBuffer;
class GfxSurface;

#include <vector>

#include "vk8_core.h"

namespace vk8s {

// CPU-side storage behind a D3D8 vertex or index buffer.  Lock() hands out a
// pointer into `bytes`; draws copy the range they use into the Vulkan upload
// ring, so the engine may rewrite a buffer the moment a draw call returns.
struct BufferData {
    std::vector<unsigned char> bytes;
    DWORD     usage  = 0;
    DWORD     fvf    = 0;                  // vertex buffers
    GFXFORMAT format = GFXFMT_UNKNOWN;     // index buffers: GFXFMT_INDEX16 / INDEX32
    GFXPOOL   pool   = GFXPOOL_DEFAULT;

    // Buffers created without GFXUSAGE_DYNAMIC get a copy in GPU memory, uploaded
    // when first drawn after a write lock (see GpuBufferFor in gfx_draw.cpp).
    // A buffer that keeps being rewritten goes back to per-draw copies.
    VK8_Buffer         gpu = 0;
    bool               gpuDirty = true;
    bool               streaming = false;  // rewritten too often: never GPU-resident
    unsigned           rewrites = 0;       // uploads after the first, within kRewriteWindow frames
    unsigned long long lastDrawSerial = 0;
    unsigned long long lastUploadSerial = 0;

    BufferData() = default;
    BufferData(const BufferData&) = delete;
    BufferData& operator=(const BufferData&) = delete;
    ~BufferData();
};

// CPU-side storage behind a D3D8 texture: every mip level in the texture's own
// D3D format.  LockRect hands out pointers into `mips`; UnlockRect converts the
// level if needed and uploads it to the Vulkan image (`vk`).  Textures in the
// SYSTEMMEM/SCRATCH pools have no Vulkan image: they only feed UpdateTexture.
struct TextureData {
    GFXFORMAT format = GFXFMT_UNKNOWN;
    UINT      width = 0, height = 0, levels = 0;
    DWORD     usage = 0;
    GFXPOOL   pool  = GFXPOOL_MANAGED;
    std::vector<std::vector<unsigned char>> mips;
    std::vector<DWORD> lockFlags;           // per level, while locked
    VK8_Texture vk = 0;
};

// A D3D8 surface is either one mip level of a texture (`container` set,
// referenced while the surface lives), a stand-alone image surface (`own`),
// or a stand-in for the back buffer / depth buffer, which cannot be locked.
struct SurfaceData {
    enum Kind { Image, TextureLevel, BackBuffer, DepthStencil };
    Kind               kind = Image;
    GfxTexture* container = nullptr;
    TextureData*       tex = nullptr;       // container's data, or &own
    UINT               level = 0;
    TextureData        own;
};

// --- adapter / display emulation -------------------------------------------
HRESULT  FillAdapterIdentifier(GFXADAPTER_IDENTIFIER* out);
HRESULT  FillAdapterDisplayMode(GFXDISPLAYMODE* out);
HRESULT  FillAdapterMode(UINT mode, GFXDISPLAYMODE* out);
HMONITOR AdapterMonitor();
HRESULT  FillCaps(GFXCAPS* out);

// --- device lifecycle -----------------------------------------------------
// Boots the Vulkan backend from the D3D8 presentation parameters.  Returns
// GFX_OK even when Vulkan is unavailable, so the game still starts headless.
HRESULT  CreateDeviceFromPresentParams(GFXPRESENT_PARAMETERS* pp);
HRESULT  ResetFromPresentParams(GFXPRESENT_PARAMETERS* pp);
HRESULT  Present();
void     OnDeviceReleased();
void     OnAdapterReleased();

// --- resources (gfx_draw.cpp) ----------------------------------------
HRESULT CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, GFXPOOL pool, GfxVertexBuffer** out);
HRESULT CreateIndexBuffer(UINT length, DWORD usage, GFXFORMAT format, GFXPOOL pool, GfxIndexBuffer** out);
HRESULT LockBuffer(BufferData& buffer, UINT offset, UINT size, BYTE** out, DWORD flags);
HRESULT FillVertexBufferDesc(const BufferData& buffer, GFXVERTEXBUFFER_DESC* out);
HRESULT FillIndexBufferDesc(const BufferData& buffer, GFXINDEXBUFFER_DESC* out);

// --- device state (gfx_draw.cpp) -------------------------------------
HRESULT SetStreamSource(UINT stream, GfxVertexBuffer* vb, UINT stride);
HRESULT GetStreamSource(UINT stream, GfxVertexBuffer** vb, UINT* stride);
HRESULT SetIndices(GfxIndexBuffer* ib, UINT baseVertexIndex);
HRESULT GetIndices(GfxIndexBuffer** ib, UINT* baseVertexIndex);
HRESULT SetVertexShader(DWORD handle);
HRESULT GetVertexShader(DWORD* handle);
HRESULT SetTransform(GFXTRANSFORMSTATETYPE state, const GFXMATRIX* m);
HRESULT GetTransform(GFXTRANSFORMSTATETYPE state, GFXMATRIX* m);
HRESULT MultiplyTransform(GFXTRANSFORMSTATETYPE state, const GFXMATRIX* m);
HRESULT SetVertexBlendMatrixCount(UINT count);
HRESULT SetPreviousWorld(const GFXMATRIX* m);
HRESULT SetPreviousBlendMatrices(const GFXMATRIX* m, UINT count);
HRESULT SetRenderState(GFXRENDERSTATETYPE state, DWORD value);
HRESULT GetRenderState(GFXRENDERSTATETYPE state, DWORD* value);
HRESULT SetViewport(const GFXVIEWPORT* vp);
HRESULT SetMaterial(const GFXMATERIAL* material);
HRESULT GetMaterial(GFXMATERIAL* material);
HRESULT SetLight(DWORD index, const GFXLIGHT* light);
HRESULT GetLight(DWORD index, GFXLIGHT* light);
HRESULT LightEnable(DWORD index, BOOL enable);
HRESULT GetLightEnable(DWORD index, BOOL* enable);
HRESULT GetViewport(GFXVIEWPORT* vp);
void    ResetDeviceState();             // CreateDevice / Reset: D3D8 defaults
void    ReleaseDeviceState();           // device release: drop held references

// --- drawing (gfx_draw.cpp) -------------------------------------------
HRESULT Clear(DWORD count, const GFXRECT* rects, DWORD flags, GFXCOLOR color, float z, DWORD stencil);
HRESULT DrawPrimitive(GFXPRIMITIVETYPE type, UINT startVertex, UINT primitiveCount);
HRESULT DrawIndexedPrimitive(GFXPRIMITIVETYPE type, UINT minIndex, UINT numVertices,
                             UINT startIndex, UINT primitiveCount);
HRESULT DrawPrimitiveUP(GFXPRIMITIVETYPE type, UINT primitiveCount, const void* vertices, UINT stride);
HRESULT DrawIndexedPrimitiveUP(GFXPRIMITIVETYPE type, UINT minVertexIndex, UINT numVertices,
                               UINT primitiveCount, const void* indices, GFXFORMAT indexFormat,
                               const void* vertices, UINT stride);

// --- textures (gfx_texture.cpp) ----------------------------------------
bool    TextureFormatSupported(GFXFORMAT format);
HRESULT CheckDeviceFormat(DWORD usage, GFXRESOURCETYPE type, GFXFORMAT format);
HRESULT CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, GFXFORMAT format,
                      GFXPOOL pool, GfxTexture** out);
HRESULT CreateImageSurface(UINT width, UINT height, GFXFORMAT format, GfxSurface** out);
HRESULT GetLevelDesc(const TextureData& tex, UINT level, GFXSURFACE_DESC* out);
HRESULT GetSurfaceLevel(GfxTexture* self, TextureData& tex, UINT level, GfxSurface** out);
HRESULT LockTextureLevel(TextureData& tex, UINT level, GFXLOCKED_RECT* out, const RECT* rect, DWORD flags);
HRESULT UnlockTextureLevel(TextureData& tex, UINT level);
HRESULT GetSurfaceDesc(const SurfaceData& surf, GFXSURFACE_DESC* out);
HRESULT LockSurface(SurfaceData& surf, GFXLOCKED_RECT* out, const RECT* rect, DWORD flags);
HRESULT UnlockSurface(SurfaceData& surf);
HRESULT GetSurfaceContainer(SurfaceData& surf, void** out);
void    ReleaseTexture(TextureData& tex);
void    ReleaseSurface(SurfaceData& surf);
HRESULT UpdateTexture(GfxBaseTexture* src, GfxBaseTexture* dst);
HRESULT CopyRects(GfxSurface* src, const RECT* srcRects, UINT count,
                  GfxSurface* dst, const POINT* dstPoints);
HRESULT GetBackBufferSurface(GfxSurface** out);
HRESULT GetDepthStencilSurface(GfxSurface** out);
HRESULT SetRenderTarget(GfxSurface* target, GfxSurface* depth);
bool    DrawingToBackBuffer();
void    ResetViewport(UINT width, UINT height);     // gfx_draw.cpp
// gfxx.cpp helpers forward here
HRESULT LoadSurfaceFromSurface(GfxSurface* dst, const RECT* dstRect,
                               GfxSurface* src, const RECT* srcRect, DWORD filter);
HRESULT FilterTexture(GfxBaseTexture* texture, UINT srcLevel);
// The handle to bind for a texture, 0 if it has no Vulkan image.
VK8_Texture VulkanHandle(GfxBaseTexture* texture);

// --- texture stages (gfx_draw.cpp) --------------------------------------
HRESULT SetTexture(DWORD stage, GfxBaseTexture* texture);
HRESULT GetTexture(DWORD stage, GfxBaseTexture** texture);
HRESULT SetTextureStageState(DWORD stage, GFXTEXTURESTAGESTATETYPE type, DWORD value);
HRESULT GetTextureStageState(DWORD stage, GFXTEXTURESTAGESTATETYPE type, DWORD* value);

// --- misc -----------------------------------------------------------------
UINT    AvailableTextureMem();
HRESULT FillGammaRamp(GFXGAMMARAMP* out);
HRESULT FillRasterStatus(GFXRASTER_STATUS* out);
HRESULT FillCreationParameters(GFXDEVICE_CREATION_PARAMETERS* out);

// Diagnostics helper for the smoke test / logs.
const char* DescribeBackend();

} // namespace vk8s
