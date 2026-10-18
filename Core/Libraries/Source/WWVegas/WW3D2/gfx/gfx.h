#pragma once
// ---------------------------------------------------------------------------
// gfx.h -- the engine's rendering device and resources.
//
// WW3D2 was written against Direct3D 8.  The 64-bit build runs on Vulkan
// (vulkan/vk8_core.*), and these classes are what the engine draws with: the
// device, textures, surfaces and vertex/index buffers.  They keep the calls and
// the semantics the renderer was written for (render states, texture stages,
// lockable resources), with engine-owned names; the constants and structures
// they use are in gfxtypes.h.
//
// Lifetime is reference counted (AddRef/Release), as the engine expects.  The
// real work happens in vk8s:: (gfx_support.h, gfx_draw.cpp, gfx_texture.cpp).
// ---------------------------------------------------------------------------
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>   // COM/OLE types (LPDISPATCH, ...) that code including this header expects

#include "gfxtypes.h"

class GfxAdapter;
class GfxDevice;
class GfxVolume;

#include "gfx_support.h"

// --- resources -------------------------------------------------------------------
class GfxResource {
public:
    ULONG AddRef() { return (ULONG)++refs_; }
    ULONG Release()
    {
        if (refs_ <= 0) return 0;
        if (--refs_ == 0) { delete this; return 0; }
        return (ULONG)refs_;
    }
    DWORD SetPriority(DWORD) { return 0; }
    DWORD GetPriority() { return 0; }
    void  PreLoad() {}
    virtual GFXRESOURCETYPE GetType() = 0;

protected:
    GfxResource() = default;
    virtual ~GfxResource() = default;
    GfxResource(const GfxResource&) = delete;
    GfxResource& operator=(const GfxResource&) = delete;

    long refs_ = 1;
};

class GfxBaseTexture : public GfxResource {
public:
    DWORD SetLOD(DWORD) { return 0; }
    DWORD GetLOD() { return 0; }
    virtual DWORD GetLevelCount() = 0;
};

class GfxTexture final : public GfxBaseTexture {
public:
    GfxTexture() = default;
    GFXRESOURCETYPE GetType() override { return GFXRTYPE_TEXTURE; }
    DWORD   GetLevelCount() override { return tex_.levels; }
    HRESULT GetLevelDesc(UINT level, GFXSURFACE_DESC* desc);
    HRESULT GetSurfaceLevel(UINT level, GfxSurface** surface);
    HRESULT LockRect(UINT level, GFXLOCKED_RECT* locked, const RECT* rect, DWORD flags);
    HRESULT UnlockRect(UINT level);
    HRESULT AddDirtyRect(const RECT*) { return GFX_OK; }

    vk8s::TextureData tex_;

private:
    ~GfxTexture() override;
};

// Cube and volume textures can be created and bound, but have no contents yet.
class GfxCubeTexture final : public GfxBaseTexture {
public:
    GFXRESOURCETYPE GetType() override { return GFXRTYPE_CUBETEXTURE; }
    DWORD   GetLevelCount() override { return 0; }
    HRESULT GetLevelDesc(UINT, GFXSURFACE_DESC*) { return GFX_OK; }
    HRESULT GetCubeMapSurface(GFXCUBEMAP_FACES, UINT, GfxSurface** surface) { if (surface) *surface = nullptr; return GFXERR_INVALIDCALL; }
    HRESULT LockRect(GFXCUBEMAP_FACES, UINT, GFXLOCKED_RECT*, const RECT*, DWORD) { return GFXERR_INVALIDCALL; }
    HRESULT UnlockRect(GFXCUBEMAP_FACES, UINT) { return GFX_OK; }
};

class GfxVolumeTexture final : public GfxBaseTexture {
public:
    GFXRESOURCETYPE GetType() override { return GFXRTYPE_VOLUMETEXTURE; }
    DWORD   GetLevelCount() override { return 0; }
    HRESULT GetLevelDesc(UINT, GFXVOLUME_DESC*) { return GFX_OK; }
    HRESULT GetVolumeLevel(UINT, GfxVolume** volume) { if (volume) *volume = nullptr; return GFXERR_INVALIDCALL; }
    HRESULT LockBox(UINT, GFXLOCKED_BOX*, const GFXBOX*, DWORD) { return GFXERR_INVALIDCALL; }
    HRESULT UnlockBox(UINT) { return GFX_OK; }
};

class GfxVolume final : public GfxResource {
public:
    GFXRESOURCETYPE GetType() override { return GFXRTYPE_VOLUME; }
    HRESULT GetDesc(GFXVOLUME_DESC*) { return GFX_OK; }
    HRESULT LockBox(GFXLOCKED_BOX*, const GFXBOX*, DWORD) { return GFXERR_INVALIDCALL; }
    HRESULT UnlockBox() { return GFX_OK; }
};

class GfxVertexBuffer final : public GfxResource {
public:
    GFXRESOURCETYPE GetType() override { return GFXRTYPE_VERTEXBUFFER; }
    HRESULT Lock(UINT offset, UINT size, BYTE** data, DWORD flags) { return vk8s::LockBuffer(buf_, offset, size, data, flags); }
    HRESULT Unlock() { return GFX_OK; }
    HRESULT GetDesc(GFXVERTEXBUFFER_DESC* desc) { return vk8s::FillVertexBufferDesc(buf_, desc); }

    vk8s::BufferData buf_;
};

class GfxIndexBuffer final : public GfxResource {
public:
    GFXRESOURCETYPE GetType() override { return GFXRTYPE_INDEXBUFFER; }
    HRESULT Lock(UINT offset, UINT size, BYTE** data, DWORD flags) { return vk8s::LockBuffer(buf_, offset, size, data, flags); }
    HRESULT Unlock() { return GFX_OK; }
    HRESULT GetDesc(GFXINDEXBUFFER_DESC* desc) { return vk8s::FillIndexBufferDesc(buf_, desc); }

    vk8s::BufferData buf_;
};

class GfxSurface final : public GfxResource {
public:
    GfxSurface() = default;
    GFXRESOURCETYPE GetType() override { return GFXRTYPE_SURFACE; }
    HRESULT GetContainer(REFIID, void** container) { return vk8s::GetSurfaceContainer(surf_, container); }
    HRESULT GetDesc(GFXSURFACE_DESC* desc) { return vk8s::GetSurfaceDesc(surf_, desc); }
    HRESULT LockRect(GFXLOCKED_RECT* locked, const RECT* rect, DWORD flags) { return vk8s::LockSurface(surf_, locked, rect, flags); }
    HRESULT UnlockRect() { return vk8s::UnlockSurface(surf_); }

    vk8s::SurfaceData surf_;

private:
    ~GfxSurface() override;
};

// An additional swap chain (used by the tools for extra views); presenting it is a no-op.
class GfxSwapChain final : public GfxResource {
public:
    GFXRESOURCETYPE GetType() override { return (GFXRESOURCETYPE)0; }
    HRESULT Present(const RECT*, const RECT*, HWND, const RGNDATA*) { return GFX_OK; }
    HRESULT GetBackBuffer(UINT, GFXBACKBUFFER_TYPE, GfxSurface** surface);
};

// --- device ------------------------------------------------------------------------
class GfxDevice final {
public:
    ULONG AddRef() { return (ULONG)++refs_; }
    ULONG Release();

    HRESULT TestCooperativeLevel() { return GFX_OK; }
    UINT    GetAvailableTextureMem() { return vk8s::AvailableTextureMem(); }
    HRESULT ResourceManagerDiscardBytes(DWORD) { return GFX_OK; }
    HRESULT GetDeviceCaps(GFXCAPS* caps) { return vk8s::FillCaps(caps); }
    HRESULT GetDisplayMode(GFXDISPLAYMODE* mode) { return vk8s::FillAdapterDisplayMode(mode); }
    HRESULT GetCreationParameters(GFXDEVICE_CREATION_PARAMETERS* p) { return vk8s::FillCreationParameters(p); }
    HRESULT SetCursorProperties(UINT, UINT, GfxSurface*) { return GFX_OK; }
    void    SetCursorPosition(UINT, UINT, DWORD) {}
    BOOL    ShowCursor(BOOL) { return TRUE; }
    HRESULT CreateAdditionalSwapChain(GFXPRESENT_PARAMETERS*, GfxSwapChain** swapChain);
    HRESULT Reset(GFXPRESENT_PARAMETERS* pp) { return vk8s::ResetFromPresentParams(pp); }
    HRESULT Present(const RECT*, const RECT*, HWND, const RGNDATA*) { return vk8s::Present(); }
    HRESULT GetBackBuffer(UINT, GFXBACKBUFFER_TYPE, GfxSurface** surface) { return vk8s::GetBackBufferSurface(surface); }
    HRESULT GetRasterStatus(GFXRASTER_STATUS* status) { return vk8s::FillRasterStatus(status); }
    void    SetGammaRamp(DWORD, const GFXGAMMARAMP*) {}
    void    GetGammaRamp(GFXGAMMARAMP* ramp) { vk8s::FillGammaRamp(ramp); }

    HRESULT CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, GFXFORMAT format, GFXPOOL pool, GfxTexture** texture)
        { return vk8s::CreateTexture(width, height, levels, usage, format, pool, texture); }
    HRESULT CreateVolumeTexture(UINT, UINT, UINT, UINT, DWORD, GFXFORMAT, GFXPOOL, GfxVolumeTexture** texture);
    HRESULT CreateCubeTexture(UINT, UINT, DWORD, GFXFORMAT, GFXPOOL, GfxCubeTexture** texture);
    HRESULT CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, GFXPOOL pool, GfxVertexBuffer** vb)
        { return vk8s::CreateVertexBuffer(length, usage, fvf, pool, vb); }
    HRESULT CreateIndexBuffer(UINT length, DWORD usage, GFXFORMAT format, GFXPOOL pool, GfxIndexBuffer** ib)
        { return vk8s::CreateIndexBuffer(length, usage, format, pool, ib); }
    HRESULT CreateRenderTarget(UINT, UINT, GFXFORMAT, GFXMULTISAMPLE_TYPE, BOOL, GfxSurface** surface);
    HRESULT CreateDepthStencilSurface(UINT, UINT, GFXFORMAT, GFXMULTISAMPLE_TYPE, GfxSurface** surface);
    HRESULT CreateImageSurface(UINT width, UINT height, GFXFORMAT format, GfxSurface** surface)
        { return vk8s::CreateImageSurface(width, height, format, surface); }
    HRESULT CopyRects(GfxSurface* src, const RECT* srcRects, UINT count, GfxSurface* dst, const POINT* dstPoints)
        { return vk8s::CopyRects(src, srcRects, count, dst, dstPoints); }
    HRESULT UpdateTexture(GfxBaseTexture* src, GfxBaseTexture* dst) { return vk8s::UpdateTexture(src, dst); }
    HRESULT GetFrontBuffer(GfxSurface*) { return GFX_OK; }
    HRESULT SetRenderTarget(GfxSurface* target, GfxSurface* depth) { return vk8s::SetRenderTarget(target, depth); }
    HRESULT GetRenderTarget(GfxSurface** target) { return vk8s::GetBackBufferSurface(target); }
    HRESULT GetDepthStencilSurface(GfxSurface** depth) { return vk8s::GetDepthStencilSurface(depth); }

    HRESULT BeginScene() { return GFX_OK; }
    HRESULT EndScene() { return GFX_OK; }
    HRESULT Clear(DWORD count, const GFXRECT* rects, DWORD flags, GFXCOLOR color, float z, DWORD stencil)
        { return vk8s::Clear(count, rects, flags, color, z, stencil); }

    HRESULT SetTransform(GFXTRANSFORMSTATETYPE state, const GFXMATRIX* m) { return vk8s::SetTransform(state, m); }
    HRESULT GetTransform(GFXTRANSFORMSTATETYPE state, GFXMATRIX* m) { return vk8s::GetTransform(state, m); }
    HRESULT MultiplyTransform(GFXTRANSFORMSTATETYPE state, const GFXMATRIX* m) { return vk8s::MultiplyTransform(state, m); }
    // Engine extension: how many of GFXTS_WORLDMATRIX(0..) indexed vertex blending
    // may use (D3D8 always offers 256).  0 turns blending off.
    HRESULT SetVertexBlendMatrixCount(UINT count) { return vk8s::SetVertexBlendMatrixCount(count); }
    // Engine extension (temporal anti-aliasing): the previous frame's world matrix
    // of the object about to be drawn (null: unknown / did not move), and the
    // previous frame's blend matrices of a skin (same layout as WORLDMATRIX(0..)).
    // Setting the world matrix / any blend matrix forgets them.
    HRESULT SetPreviousWorld(const GFXMATRIX* m) { return vk8s::SetPreviousWorld(m); }
    HRESULT SetPreviousBlendMatrices(const GFXMATRIX* m, UINT count) { return vk8s::SetPreviousBlendMatrices(m, count); }
    HRESULT SetViewport(const GFXVIEWPORT* vp) { return vk8s::SetViewport(vp); }
    HRESULT GetViewport(GFXVIEWPORT* vp) { return vk8s::GetViewport(vp); }
    HRESULT SetMaterial(const GFXMATERIAL* m) { return vk8s::SetMaterial(m); }
    HRESULT GetMaterial(GFXMATERIAL* m) { return vk8s::GetMaterial(m); }
    HRESULT SetLight(DWORD index, const GFXLIGHT* light) { return vk8s::SetLight(index, light); }
    HRESULT GetLight(DWORD index, GFXLIGHT* light) { return vk8s::GetLight(index, light); }
    HRESULT LightEnable(DWORD index, BOOL enable) { return vk8s::LightEnable(index, enable); }
    HRESULT GetLightEnable(DWORD index, BOOL* enable) { return vk8s::GetLightEnable(index, enable); }
    HRESULT SetClipPlane(DWORD, const float*) { return GFX_OK; }
    HRESULT SetRenderState(GFXRENDERSTATETYPE state, DWORD value) { return vk8s::SetRenderState(state, value); }
    HRESULT GetRenderState(GFXRENDERSTATETYPE state, DWORD* value) { return vk8s::GetRenderState(state, value); }

    HRESULT GetTexture(DWORD stage, GfxBaseTexture** texture) { return vk8s::GetTexture(stage, texture); }
    HRESULT SetTexture(DWORD stage, GfxBaseTexture* texture) { return vk8s::SetTexture(stage, texture); }
    HRESULT GetTextureStageState(DWORD stage, GFXTEXTURESTAGESTATETYPE type, DWORD* value) { return vk8s::GetTextureStageState(stage, type, value); }
    HRESULT SetTextureStageState(DWORD stage, GFXTEXTURESTAGESTATETYPE type, DWORD value) { return vk8s::SetTextureStageState(stage, type, value); }
    HRESULT ValidateDevice(DWORD* passes) { if (passes) *passes = 1; return GFX_OK; }

    HRESULT DrawPrimitive(GFXPRIMITIVETYPE type, UINT startVertex, UINT count)
        { return vk8s::DrawPrimitive(type, startVertex, count); }
    HRESULT DrawIndexedPrimitive(GFXPRIMITIVETYPE type, UINT minIndex, UINT numVertices, UINT startIndex, UINT count)
        { return vk8s::DrawIndexedPrimitive(type, minIndex, numVertices, startIndex, count); }
    HRESULT DrawPrimitiveUP(GFXPRIMITIVETYPE type, UINT count, const void* vertices, UINT stride)
        { return vk8s::DrawPrimitiveUP(type, count, vertices, stride); }
    HRESULT DrawIndexedPrimitiveUP(GFXPRIMITIVETYPE type, UINT minVertex, UINT numVertices, UINT count,
                                   const void* indices, GFXFORMAT indexFormat, const void* vertices, UINT stride)
        { return vk8s::DrawIndexedPrimitiveUP(type, minVertex, numVertices, count, indices, indexFormat, vertices, stride); }
    HRESULT ProcessVertices(UINT, UINT, UINT, GfxVertexBuffer*, DWORD) { return GFX_OK; }

    // Programmable shaders: there are none (assembly shaders are not supported).
    // Creation fails, so the engine takes its fixed-function paths.
    HRESULT CreateVertexShader(const DWORD*, const DWORD*, DWORD* handle, DWORD) { if (handle) *handle = 0; return GFXERR_INVALIDCALL; }
    HRESULT SetVertexShader(DWORD handle) { return vk8s::SetVertexShader(handle); }
    HRESULT GetVertexShader(DWORD* handle) { return vk8s::GetVertexShader(handle); }
    HRESULT DeleteVertexShader(DWORD) { return GFX_OK; }
    HRESULT SetVertexShaderConstant(DWORD, const void*, DWORD) { return GFX_OK; }
    HRESULT CreatePixelShader(const DWORD*, DWORD* handle) { if (handle) *handle = 0; return GFXERR_INVALIDCALL; }
    HRESULT SetPixelShader(DWORD) { return GFX_OK; }
    HRESULT GetPixelShader(DWORD* handle) { if (handle) *handle = 0; return GFX_OK; }
    HRESULT DeletePixelShader(DWORD) { return GFX_OK; }
    HRESULT SetPixelShaderConstant(DWORD, const void*, DWORD) { return GFX_OK; }

    HRESULT SetStreamSource(UINT stream, GfxVertexBuffer* vb, UINT stride) { return vk8s::SetStreamSource(stream, vb, stride); }
    HRESULT GetStreamSource(UINT stream, GfxVertexBuffer** vb, UINT* stride) { return vk8s::GetStreamSource(stream, vb, stride); }
    HRESULT SetIndices(GfxIndexBuffer* ib, UINT baseVertex) { return vk8s::SetIndices(ib, baseVertex); }
    HRESULT GetIndices(GfxIndexBuffer** ib, UINT* baseVertex) { return vk8s::GetIndices(ib, baseVertex); }

private:
    friend class GfxAdapter;
    GfxDevice() = default;
    ~GfxDevice() = default;
    long refs_ = 1;
};

// --- adapter -----------------------------------------------------------------------
// The one display adapter: the Vulkan device vk8_core picks.  Create it with
// GfxCreateAdapter(); CreateDevice brings the Vulkan backend up.
class GfxAdapter final {
public:
    ULONG AddRef() { return (ULONG)++refs_; }
    ULONG Release();

    UINT     GetAdapterCount() { return 1; }
    HRESULT  GetAdapterIdentifier(UINT, DWORD, GFXADAPTER_IDENTIFIER* id) { return vk8s::FillAdapterIdentifier(id); }
    UINT     GetAdapterModeCount(UINT) { return 1; }   // mode 0 == the current mode
    HRESULT  EnumAdapterModes(UINT, UINT mode, GFXDISPLAYMODE* out) { return vk8s::FillAdapterMode(mode, out); }
    HRESULT  GetAdapterDisplayMode(UINT, GFXDISPLAYMODE* out) { return vk8s::FillAdapterDisplayMode(out); }
    HRESULT  CheckDeviceType(UINT, GFXDEVTYPE, GFXFORMAT, GFXFORMAT, BOOL) { return GFX_OK; }
    HRESULT  CheckDeviceFormat(UINT, GFXDEVTYPE, GFXFORMAT, DWORD usage, GFXRESOURCETYPE type, GFXFORMAT format)
        { return vk8s::CheckDeviceFormat(usage, type, format); }
    HRESULT  CheckDeviceMultiSampleType(UINT, GFXDEVTYPE, GFXFORMAT, BOOL, GFXMULTISAMPLE_TYPE) { return GFX_OK; }
    HRESULT  CheckDepthStencilMatch(UINT, GFXDEVTYPE, GFXFORMAT, GFXFORMAT, GFXFORMAT) { return GFX_OK; }
    HRESULT  GetDeviceCaps(UINT, GFXDEVTYPE, GFXCAPS* caps) { return vk8s::FillCaps(caps); }
    HMONITOR GetAdapterMonitor(UINT) { return vk8s::AdapterMonitor(); }
    HRESULT  CreateDevice(UINT, GFXDEVTYPE, HWND, DWORD, GFXPRESENT_PARAMETERS* pp, GfxDevice** device);

private:
    friend GfxAdapter* GfxCreateAdapter();
    GfxAdapter() = default;
    ~GfxAdapter() = default;
    long refs_ = 1;
};

// The adapter.  It is returned even when Vulkan is unavailable: the device then
// runs headless (see vk8s::CreateDeviceFromPresentParams).
GfxAdapter* GfxCreateAdapter();
