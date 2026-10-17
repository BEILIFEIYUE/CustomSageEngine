#pragma once
// ---------------------------------------------------------------------------
// vulkan_d3d8_support -- the D3D8 <-> Vulkan translation helpers.
//
// The COM stub classes in vulkan_d3d8_stub.* are auto-generated vtable
// plumbing; they forward every interesting call into this module.  That keeps
// the generated file mechanical while the real translation logic (format
// mapping, caps synthesis, adapter identity, present path) lives in readable,
// hand-maintained code.
// ---------------------------------------------------------------------------
#include "d3d8.h"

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
    D3DFORMAT format = D3DFMT_UNKNOWN;     // index buffers: D3DFMT_INDEX16 / INDEX32
    D3DPOOL   pool   = D3DPOOL_DEFAULT;
};

// CPU-side storage behind a D3D8 texture: every mip level in the texture's own
// D3D format.  LockRect hands out pointers into `mips`; UnlockRect converts the
// level if needed and uploads it to the Vulkan image (`vk`).  Textures in the
// SYSTEMMEM/SCRATCH pools have no Vulkan image: they only feed UpdateTexture.
struct TextureData {
    D3DFORMAT format = D3DFMT_UNKNOWN;
    UINT      width = 0, height = 0, levels = 0;
    DWORD     usage = 0;
    D3DPOOL   pool  = D3DPOOL_MANAGED;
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
    IDirect3DTexture8* container = nullptr;
    TextureData*       tex = nullptr;       // container's data, or &own
    UINT               level = 0;
    TextureData        own;
};

// --- adapter / display emulation -------------------------------------------
HRESULT  FillAdapterIdentifier(D3DADAPTER_IDENTIFIER8* out);
HRESULT  FillAdapterDisplayMode(D3DDISPLAYMODE* out);
HRESULT  FillAdapterMode(UINT mode, D3DDISPLAYMODE* out);
HMONITOR AdapterMonitor();
HRESULT  FillCaps(D3DCAPS8* out);

// --- device lifecycle -----------------------------------------------------
// Boots the Vulkan backend from the D3D8 presentation parameters.  Returns
// D3D_OK even when Vulkan is unavailable, so the game still starts headless.
HRESULT  CreateDeviceFromPresentParams(D3DPRESENT_PARAMETERS* pp);
HRESULT  ResetFromPresentParams(D3DPRESENT_PARAMETERS* pp);
HRESULT  Present();
void     OnDeviceReleased();
void     OnD3D8Released();

// --- resources (vulkan_d3d8_draw.cpp) ----------------------------------------
HRESULT CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer8** out);
HRESULT CreateIndexBuffer(UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer8** out);
HRESULT LockBuffer(BufferData& buffer, UINT offset, UINT size, BYTE** out, DWORD flags);
HRESULT FillVertexBufferDesc(const BufferData& buffer, D3DVERTEXBUFFER_DESC* out);
HRESULT FillIndexBufferDesc(const BufferData& buffer, D3DINDEXBUFFER_DESC* out);

// --- device state (vulkan_d3d8_draw.cpp) -------------------------------------
HRESULT SetStreamSource(UINT stream, IDirect3DVertexBuffer8* vb, UINT stride);
HRESULT GetStreamSource(UINT stream, IDirect3DVertexBuffer8** vb, UINT* stride);
HRESULT SetIndices(IDirect3DIndexBuffer8* ib, UINT baseVertexIndex);
HRESULT GetIndices(IDirect3DIndexBuffer8** ib, UINT* baseVertexIndex);
HRESULT SetVertexShader(DWORD handle);
HRESULT GetVertexShader(DWORD* handle);
HRESULT SetTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* m);
HRESULT GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX* m);
HRESULT MultiplyTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* m);
HRESULT SetRenderState(D3DRENDERSTATETYPE state, DWORD value);
HRESULT GetRenderState(D3DRENDERSTATETYPE state, DWORD* value);
HRESULT SetViewport(const D3DVIEWPORT8* vp);
HRESULT SetMaterial(const D3DMATERIAL8* material);
HRESULT GetMaterial(D3DMATERIAL8* material);
HRESULT SetLight(DWORD index, const D3DLIGHT8* light);
HRESULT GetLight(DWORD index, D3DLIGHT8* light);
HRESULT LightEnable(DWORD index, BOOL enable);
HRESULT GetLightEnable(DWORD index, BOOL* enable);
HRESULT GetViewport(D3DVIEWPORT8* vp);
void    ResetDeviceState();             // CreateDevice / Reset: D3D8 defaults
void    ReleaseDeviceState();           // device release: drop held references

// --- drawing (vulkan_d3d8_draw.cpp) -------------------------------------------
HRESULT Clear(DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil);
HRESULT DrawPrimitive(D3DPRIMITIVETYPE type, UINT startVertex, UINT primitiveCount);
HRESULT DrawIndexedPrimitive(D3DPRIMITIVETYPE type, UINT minIndex, UINT numVertices,
                             UINT startIndex, UINT primitiveCount);
HRESULT DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT primitiveCount, const void* vertices, UINT stride);
HRESULT DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT minVertexIndex, UINT numVertices,
                               UINT primitiveCount, const void* indices, D3DFORMAT indexFormat,
                               const void* vertices, UINT stride);

// --- textures (vulkan_d3d8_texture.cpp) ----------------------------------------
bool    TextureFormatSupported(D3DFORMAT format);
HRESULT CheckDeviceFormat(DWORD usage, D3DRESOURCETYPE type, D3DFORMAT format);
HRESULT CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format,
                      D3DPOOL pool, IDirect3DTexture8** out);
HRESULT CreateImageSurface(UINT width, UINT height, D3DFORMAT format, IDirect3DSurface8** out);
HRESULT GetLevelDesc(const TextureData& tex, UINT level, D3DSURFACE_DESC* out);
HRESULT GetSurfaceLevel(IDirect3DTexture8* self, TextureData& tex, UINT level, IDirect3DSurface8** out);
HRESULT LockTextureLevel(TextureData& tex, UINT level, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags);
HRESULT UnlockTextureLevel(TextureData& tex, UINT level);
HRESULT GetSurfaceDesc(const SurfaceData& surf, D3DSURFACE_DESC* out);
HRESULT LockSurface(SurfaceData& surf, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags);
HRESULT UnlockSurface(SurfaceData& surf);
HRESULT GetSurfaceContainer(SurfaceData& surf, void** out);
void    ReleaseTexture(TextureData& tex);
void    ReleaseSurface(SurfaceData& surf);
HRESULT UpdateTexture(IDirect3DBaseTexture8* src, IDirect3DBaseTexture8* dst);
HRESULT CopyRects(IDirect3DSurface8* src, const RECT* srcRects, UINT count,
                  IDirect3DSurface8* dst, const POINT* dstPoints);
HRESULT GetBackBufferSurface(IDirect3DSurface8** out);
HRESULT GetDepthStencilSurface(IDirect3DSurface8** out);
HRESULT SetRenderTarget(IDirect3DSurface8* target, IDirect3DSurface8* depth);
bool    DrawingToBackBuffer();
// D3DX helpers (d3dx8_compat.cpp forwards here)
HRESULT LoadSurfaceFromSurface(IDirect3DSurface8* dst, const RECT* dstRect,
                               IDirect3DSurface8* src, const RECT* srcRect, DWORD filter);
HRESULT FilterTexture(IDirect3DBaseTexture8* texture, UINT srcLevel);
// The handle to bind for a texture, 0 if it has no Vulkan image.
VK8_Texture VulkanHandle(IDirect3DBaseTexture8* texture);

// --- texture stages (vulkan_d3d8_draw.cpp) --------------------------------------
HRESULT SetTexture(DWORD stage, IDirect3DBaseTexture8* texture);
HRESULT GetTexture(DWORD stage, IDirect3DBaseTexture8** texture);
HRESULT SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value);
HRESULT GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value);

// --- misc -----------------------------------------------------------------
UINT    AvailableTextureMem();
HRESULT FillGammaRamp(D3DGAMMARAMP* out);
HRESULT FillRasterStatus(D3DRASTER_STATUS* out);
HRESULT FillCreationParameters(D3DDEVICE_CREATION_PARAMETERS* out);

// Diagnostics helper for the smoke test / logs.
const char* DescribeBackend();

} // namespace vk8s
