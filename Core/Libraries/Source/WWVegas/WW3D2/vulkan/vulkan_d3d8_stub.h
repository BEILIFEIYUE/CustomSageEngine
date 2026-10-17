#pragma once
// AUTO-GENERATED D3D8 COM-interface stub (Vulkan-backed). Do not edit by hand.
//
// One class per D3D8 COM interface.  Each object owns a reference count and
// forwards the calls the engine depends on into vk8s:: (see
// vulkan_d3d8_support.h).  Regenerate with scripts/win64/gen_dx8stub.py.
#include "d3d8.h"
#include <cstring>

#include "vulkan_d3d8_support.h"

class VulkanIDirect3D8Stub final : public IDirect3D8 {
public:
    VulkanIDirect3D8Stub() = default;
    STDMETHOD_(HRESULT, QueryInterface)(THIS_ REFIID riid, void** ppvObj) override;
    STDMETHOD_(ULONG, AddRef)(THIS) override;
    STDMETHOD_(ULONG, Release)(THIS) override;
    STDMETHOD_(HRESULT, RegisterSoftwareDevice)(THIS_ void* pInitializeFunction) override;
    STDMETHOD_(UINT, GetAdapterCount)(THIS) override;
    STDMETHOD_(HRESULT, GetAdapterIdentifier)(THIS_ UINT Adapter,DWORD Flags,D3DADAPTER_IDENTIFIER8* pIdentifier) override;
    STDMETHOD_(UINT, GetAdapterModeCount)(THIS_ UINT Adapter) override;
    STDMETHOD_(HRESULT, EnumAdapterModes)(THIS_ UINT Adapter,UINT Mode,D3DDISPLAYMODE* pMode) override;
    STDMETHOD_(HRESULT, GetAdapterDisplayMode)(THIS_ UINT Adapter,D3DDISPLAYMODE* pMode) override;
    STDMETHOD_(HRESULT, CheckDeviceType)(THIS_ UINT Adapter,D3DDEVTYPE CheckType,D3DFORMAT DisplayFormat,D3DFORMAT BackBufferFormat,BOOL Windowed) override;
    STDMETHOD_(HRESULT, CheckDeviceFormat)(THIS_ UINT Adapter,D3DDEVTYPE DeviceType,D3DFORMAT AdapterFormat,DWORD Usage,D3DRESOURCETYPE RType,D3DFORMAT CheckFormat) override;
    STDMETHOD_(HRESULT, CheckDeviceMultiSampleType)(THIS_ UINT Adapter,D3DDEVTYPE DeviceType,D3DFORMAT SurfaceFormat,BOOL Windowed,D3DMULTISAMPLE_TYPE MultiSampleType) override;
    STDMETHOD_(HRESULT, CheckDepthStencilMatch)(THIS_ UINT Adapter,D3DDEVTYPE DeviceType,D3DFORMAT AdapterFormat,D3DFORMAT RenderTargetFormat,D3DFORMAT DepthStencilFormat) override;
    STDMETHOD_(HRESULT, GetDeviceCaps)(THIS_ UINT Adapter,D3DDEVTYPE DeviceType,D3DCAPS8* pCaps) override;
    STDMETHOD_(HMONITOR, GetAdapterMonitor)(THIS_ UINT Adapter) override;
    STDMETHOD_(HRESULT, CreateDevice)(THIS_ UINT Adapter,D3DDEVTYPE DeviceType,HWND hFocusWindow,DWORD BehaviorFlags,D3DPRESENT_PARAMETERS* pPresentationParameters,IDirect3DDevice8** ppReturnedDeviceInterface) override;

    // COM lifetime. The D3D8 layer hands these out as raw
    // interface pointers, so the count has to be real.
    long refs_ = 1;
};

class VulkanIDirect3DDevice8Stub final : public IDirect3DDevice8 {
public:
    VulkanIDirect3DDevice8Stub() = default;
    STDMETHOD_(HRESULT, QueryInterface)(THIS_ REFIID riid, void** ppvObj) override;
    STDMETHOD_(ULONG, AddRef)(THIS) override;
    STDMETHOD_(ULONG, Release)(THIS) override;
    STDMETHOD_(HRESULT, TestCooperativeLevel)(THIS) override;
    STDMETHOD_(UINT, GetAvailableTextureMem)(THIS) override;
    STDMETHOD_(HRESULT, ResourceManagerDiscardBytes)(THIS_ DWORD Bytes) override;
    STDMETHOD_(HRESULT, GetDirect3D)(THIS_ IDirect3D8** ppD3D8) override;
    STDMETHOD_(HRESULT, GetDeviceCaps)(THIS_ D3DCAPS8* pCaps) override;
    STDMETHOD_(HRESULT, GetDisplayMode)(THIS_ D3DDISPLAYMODE* pMode) override;
    STDMETHOD_(HRESULT, GetCreationParameters)(THIS_ D3DDEVICE_CREATION_PARAMETERS *pParameters) override;
    STDMETHOD_(HRESULT, SetCursorProperties)(THIS_ UINT XHotSpot,UINT YHotSpot,IDirect3DSurface8* pCursorBitmap) override;
    STDMETHOD_(void, SetCursorPosition)(THIS_ UINT XScreenSpace,UINT YScreenSpace,DWORD Flags) override;
    STDMETHOD_(BOOL, ShowCursor)(THIS_ BOOL bShow) override;
    STDMETHOD_(HRESULT, CreateAdditionalSwapChain)(THIS_ D3DPRESENT_PARAMETERS* pPresentationParameters,IDirect3DSwapChain8** pSwapChain) override;
    STDMETHOD_(HRESULT, Reset)(THIS_ D3DPRESENT_PARAMETERS* pPresentationParameters) override;
    STDMETHOD_(HRESULT, Present)(THIS_ CONST RECT* pSourceRect,CONST RECT* pDestRect,HWND hDestWindowOverride,CONST RGNDATA* pDirtyRegion) override;
    STDMETHOD_(HRESULT, GetBackBuffer)(THIS_ UINT BackBuffer,D3DBACKBUFFER_TYPE Type,IDirect3DSurface8** ppBackBuffer) override;
    STDMETHOD_(HRESULT, GetRasterStatus)(THIS_ D3DRASTER_STATUS* pRasterStatus) override;
    STDMETHOD_(void, SetGammaRamp)(THIS_ DWORD Flags,CONST D3DGAMMARAMP* pRamp) override;
    STDMETHOD_(void, GetGammaRamp)(THIS_ D3DGAMMARAMP* pRamp) override;
    STDMETHOD_(HRESULT, CreateTexture)(THIS_ UINT Width,UINT Height,UINT Levels,DWORD Usage,D3DFORMAT Format,D3DPOOL Pool,IDirect3DTexture8** ppTexture) override;
    STDMETHOD_(HRESULT, CreateVolumeTexture)(THIS_ UINT Width,UINT Height,UINT Depth,UINT Levels,DWORD Usage,D3DFORMAT Format,D3DPOOL Pool,IDirect3DVolumeTexture8** ppVolumeTexture) override;
    STDMETHOD_(HRESULT, CreateCubeTexture)(THIS_ UINT EdgeLength,UINT Levels,DWORD Usage,D3DFORMAT Format,D3DPOOL Pool,IDirect3DCubeTexture8** ppCubeTexture) override;
    STDMETHOD_(HRESULT, CreateVertexBuffer)(THIS_ UINT Length,DWORD Usage,DWORD FVF,D3DPOOL Pool,IDirect3DVertexBuffer8** ppVertexBuffer) override;
    STDMETHOD_(HRESULT, CreateIndexBuffer)(THIS_ UINT Length,DWORD Usage,D3DFORMAT Format,D3DPOOL Pool,IDirect3DIndexBuffer8** ppIndexBuffer) override;
    STDMETHOD_(HRESULT, CreateRenderTarget)(THIS_ UINT Width,UINT Height,D3DFORMAT Format,D3DMULTISAMPLE_TYPE MultiSample,BOOL Lockable,IDirect3DSurface8** ppSurface) override;
    STDMETHOD_(HRESULT, CreateDepthStencilSurface)(THIS_ UINT Width,UINT Height,D3DFORMAT Format,D3DMULTISAMPLE_TYPE MultiSample,IDirect3DSurface8** ppSurface) override;
    STDMETHOD_(HRESULT, CreateImageSurface)(THIS_ UINT Width,UINT Height,D3DFORMAT Format,IDirect3DSurface8** ppSurface) override;
    STDMETHOD_(HRESULT, CopyRects)(THIS_ IDirect3DSurface8* pSourceSurface,CONST RECT* pSourceRectsArray,UINT cRects,IDirect3DSurface8* pDestinationSurface,CONST POINT* pDestPointsArray) override;
    STDMETHOD_(HRESULT, UpdateTexture)(THIS_ IDirect3DBaseTexture8* pSourceTexture,IDirect3DBaseTexture8* pDestinationTexture) override;
    STDMETHOD_(HRESULT, GetFrontBuffer)(THIS_ IDirect3DSurface8* pDestSurface) override;
    STDMETHOD_(HRESULT, SetRenderTarget)(THIS_ IDirect3DSurface8* pRenderTarget,IDirect3DSurface8* pNewZStencil) override;
    STDMETHOD_(HRESULT, GetRenderTarget)(THIS_ IDirect3DSurface8** ppRenderTarget) override;
    STDMETHOD_(HRESULT, GetDepthStencilSurface)(THIS_ IDirect3DSurface8** ppZStencilSurface) override;
    STDMETHOD_(HRESULT, BeginScene)(THIS) override;
    STDMETHOD_(HRESULT, EndScene)(THIS) override;
    STDMETHOD_(HRESULT, Clear)(THIS_ DWORD Count,CONST D3DRECT* pRects,DWORD Flags,D3DCOLOR Color,float Z,DWORD Stencil) override;
    STDMETHOD_(HRESULT, SetTransform)(THIS_ D3DTRANSFORMSTATETYPE State,CONST D3DMATRIX* pMatrix) override;
    STDMETHOD_(HRESULT, GetTransform)(THIS_ D3DTRANSFORMSTATETYPE State,D3DMATRIX* pMatrix) override;
    STDMETHOD_(HRESULT, MultiplyTransform)(THIS_ D3DTRANSFORMSTATETYPE State,CONST D3DMATRIX* pMatrix) override;
    STDMETHOD_(HRESULT, SetViewport)(THIS_ CONST D3DVIEWPORT8* pViewport) override;
    STDMETHOD_(HRESULT, GetViewport)(THIS_ D3DVIEWPORT8* pViewport) override;
    STDMETHOD_(HRESULT, SetMaterial)(THIS_ CONST D3DMATERIAL8* pMaterial) override;
    STDMETHOD_(HRESULT, GetMaterial)(THIS_ D3DMATERIAL8* pMaterial) override;
    STDMETHOD_(HRESULT, SetLight)(THIS_ DWORD Index,CONST D3DLIGHT8* pLight) override;
    STDMETHOD_(HRESULT, GetLight)(THIS_ DWORD Index,D3DLIGHT8* pLight) override;
    STDMETHOD_(HRESULT, LightEnable)(THIS_ DWORD Index,BOOL Enable) override;
    STDMETHOD_(HRESULT, GetLightEnable)(THIS_ DWORD Index,BOOL* pEnable) override;
    STDMETHOD_(HRESULT, SetClipPlane)(THIS_ DWORD Index,CONST float* pPlane) override;
    STDMETHOD_(HRESULT, GetClipPlane)(THIS_ DWORD Index,float* pPlane) override;
    STDMETHOD_(HRESULT, SetRenderState)(THIS_ D3DRENDERSTATETYPE State,DWORD Value) override;
    STDMETHOD_(HRESULT, GetRenderState)(THIS_ D3DRENDERSTATETYPE State,DWORD* pValue) override;
    STDMETHOD_(HRESULT, BeginStateBlock)(THIS) override;
    STDMETHOD_(HRESULT, EndStateBlock)(THIS_ DWORD* pToken) override;
    STDMETHOD_(HRESULT, ApplyStateBlock)(THIS_ DWORD Token) override;
    STDMETHOD_(HRESULT, CaptureStateBlock)(THIS_ DWORD Token) override;
    STDMETHOD_(HRESULT, DeleteStateBlock)(THIS_ DWORD Token) override;
    STDMETHOD_(HRESULT, CreateStateBlock)(THIS_ D3DSTATEBLOCKTYPE Type,DWORD* pToken) override;
    STDMETHOD_(HRESULT, SetClipStatus)(THIS_ CONST D3DCLIPSTATUS8* pClipStatus) override;
    STDMETHOD_(HRESULT, GetClipStatus)(THIS_ D3DCLIPSTATUS8* pClipStatus) override;
    STDMETHOD_(HRESULT, GetTexture)(THIS_ DWORD Stage,IDirect3DBaseTexture8** ppTexture) override;
    STDMETHOD_(HRESULT, SetTexture)(THIS_ DWORD Stage,IDirect3DBaseTexture8* pTexture) override;
    STDMETHOD_(HRESULT, GetTextureStageState)(THIS_ DWORD Stage,D3DTEXTURESTAGESTATETYPE Type,DWORD* pValue) override;
    STDMETHOD_(HRESULT, SetTextureStageState)(THIS_ DWORD Stage,D3DTEXTURESTAGESTATETYPE Type,DWORD Value) override;
    STDMETHOD_(HRESULT, ValidateDevice)(THIS_ DWORD* pNumPasses) override;
    STDMETHOD_(HRESULT, GetInfo)(THIS_ DWORD DevInfoID,void* pDevInfoStruct,DWORD DevInfoStructSize) override;
    STDMETHOD_(HRESULT, SetPaletteEntries)(THIS_ UINT PaletteNumber,CONST PALETTEENTRY* pEntries) override;
    STDMETHOD_(HRESULT, GetPaletteEntries)(THIS_ UINT PaletteNumber,PALETTEENTRY* pEntries) override;
    STDMETHOD_(HRESULT, SetCurrentTexturePalette)(THIS_ UINT PaletteNumber) override;
    STDMETHOD_(HRESULT, GetCurrentTexturePalette)(THIS_ UINT *PaletteNumber) override;
    STDMETHOD_(HRESULT, DrawPrimitive)(THIS_ D3DPRIMITIVETYPE PrimitiveType,UINT StartVertex,UINT PrimitiveCount) override;
    STDMETHOD_(HRESULT, DrawIndexedPrimitive)(THIS_ D3DPRIMITIVETYPE PrimitiveType,UINT minIndex,UINT NumVertices,UINT startIndex,UINT primCount) override;
    STDMETHOD_(HRESULT, DrawPrimitiveUP)(THIS_ D3DPRIMITIVETYPE PrimitiveType,UINT PrimitiveCount,CONST void* pVertexStreamZeroData,UINT VertexStreamZeroStride) override;
    STDMETHOD_(HRESULT, DrawIndexedPrimitiveUP)(THIS_ D3DPRIMITIVETYPE PrimitiveType,UINT MinVertexIndex,UINT NumVertexIndices,UINT PrimitiveCount,CONST void* pIndexData,D3DFORMAT IndexDataFormat,CONST void* pVertexStreamZeroData,UINT VertexStreamZeroStride) override;
    STDMETHOD_(HRESULT, ProcessVertices)(THIS_ UINT SrcStartIndex,UINT DestIndex,UINT VertexCount,IDirect3DVertexBuffer8* pDestBuffer,DWORD Flags) override;
    STDMETHOD_(HRESULT, CreateVertexShader)(THIS_ CONST DWORD* pDeclaration,CONST DWORD* pFunction,DWORD* pHandle,DWORD Usage) override;
    STDMETHOD_(HRESULT, SetVertexShader)(THIS_ DWORD Handle) override;
    STDMETHOD_(HRESULT, GetVertexShader)(THIS_ DWORD* pHandle) override;
    STDMETHOD_(HRESULT, DeleteVertexShader)(THIS_ DWORD Handle) override;
    STDMETHOD_(HRESULT, SetVertexShaderConstant)(THIS_ DWORD Register,CONST void* pConstantData,DWORD ConstantCount) override;
    STDMETHOD_(HRESULT, GetVertexShaderConstant)(THIS_ DWORD Register,void* pConstantData,DWORD ConstantCount) override;
    STDMETHOD_(HRESULT, GetVertexShaderDeclaration)(THIS_ DWORD Handle,void* pData,DWORD* pSizeOfData) override;
    STDMETHOD_(HRESULT, GetVertexShaderFunction)(THIS_ DWORD Handle,void* pData,DWORD* pSizeOfData) override;
    STDMETHOD_(HRESULT, SetStreamSource)(THIS_ UINT StreamNumber,IDirect3DVertexBuffer8* pStreamData,UINT Stride) override;
    STDMETHOD_(HRESULT, GetStreamSource)(THIS_ UINT StreamNumber,IDirect3DVertexBuffer8** ppStreamData,UINT* pStride) override;
    STDMETHOD_(HRESULT, SetIndices)(THIS_ IDirect3DIndexBuffer8* pIndexData,UINT BaseVertexIndex) override;
    STDMETHOD_(HRESULT, GetIndices)(THIS_ IDirect3DIndexBuffer8** ppIndexData,UINT* pBaseVertexIndex) override;
    STDMETHOD_(HRESULT, CreatePixelShader)(THIS_ CONST DWORD* pFunction,DWORD* pHandle) override;
    STDMETHOD_(HRESULT, SetPixelShader)(THIS_ DWORD Handle) override;
    STDMETHOD_(HRESULT, GetPixelShader)(THIS_ DWORD* pHandle) override;
    STDMETHOD_(HRESULT, DeletePixelShader)(THIS_ DWORD Handle) override;
    STDMETHOD_(HRESULT, SetPixelShaderConstant)(THIS_ DWORD Register,CONST void* pConstantData,DWORD ConstantCount) override;
    STDMETHOD_(HRESULT, GetPixelShaderConstant)(THIS_ DWORD Register,void* pConstantData,DWORD ConstantCount) override;
    STDMETHOD_(HRESULT, GetPixelShaderFunction)(THIS_ DWORD Handle,void* pData,DWORD* pSizeOfData) override;
    STDMETHOD_(HRESULT, DrawRectPatch)(THIS_ UINT Handle,CONST float* pNumSegs,CONST D3DRECTPATCH_INFO* pRectPatchInfo) override;
    STDMETHOD_(HRESULT, DrawTriPatch)(THIS_ UINT Handle,CONST float* pNumSegs,CONST D3DTRIPATCH_INFO* pTriPatchInfo) override;
    STDMETHOD_(HRESULT, DeletePatch)(THIS_ UINT Handle) override;

    // COM lifetime. The D3D8 layer hands these out as raw
    // interface pointers, so the count has to be real.
    long refs_ = 1;
};

class VulkanIDirect3DSwapChain8Stub final : public IDirect3DSwapChain8 {
public:
    VulkanIDirect3DSwapChain8Stub() = default;
    STDMETHOD_(HRESULT, QueryInterface)(THIS_ REFIID riid, void** ppvObj) override;
    STDMETHOD_(ULONG, AddRef)(THIS) override;
    STDMETHOD_(ULONG, Release)(THIS) override;
    STDMETHOD_(HRESULT, Present)(THIS_ CONST RECT* pSourceRect,CONST RECT* pDestRect,HWND hDestWindowOverride,CONST RGNDATA* pDirtyRegion) override;
    STDMETHOD_(HRESULT, GetBackBuffer)(THIS_ UINT BackBuffer,D3DBACKBUFFER_TYPE Type,IDirect3DSurface8** ppBackBuffer) override;

    // COM lifetime. The D3D8 layer hands these out as raw
    // interface pointers, so the count has to be real.
    long refs_ = 1;
};

class VulkanIDirect3DResource8Stub final : public IDirect3DResource8 {
public:
    VulkanIDirect3DResource8Stub() = default;
    STDMETHOD_(HRESULT, QueryInterface)(THIS_ REFIID riid, void** ppvObj) override;
    STDMETHOD_(ULONG, AddRef)(THIS) override;
    STDMETHOD_(ULONG, Release)(THIS) override;
    STDMETHOD_(HRESULT, GetDevice)(THIS_ IDirect3DDevice8** ppDevice) override;
    STDMETHOD_(HRESULT, SetPrivateData)(THIS_ REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) override;
    STDMETHOD_(HRESULT, GetPrivateData)(THIS_ REFGUID refguid,void* pData,DWORD* pSizeOfData) override;
    STDMETHOD_(HRESULT, FreePrivateData)(THIS_ REFGUID refguid) override;
    STDMETHOD_(DWORD, SetPriority)(THIS_ DWORD PriorityNew) override;
    STDMETHOD_(DWORD, GetPriority)(THIS) override;
    STDMETHOD_(void, PreLoad)(THIS) override;
    STDMETHOD_(D3DRESOURCETYPE, GetType)(THIS) override;

    // COM lifetime. The D3D8 layer hands these out as raw
    // interface pointers, so the count has to be real.
    long refs_ = 1;
};

class VulkanIDirect3DBaseTexture8Stub final : public IDirect3DBaseTexture8 {
public:
    VulkanIDirect3DBaseTexture8Stub() = default;
    STDMETHOD_(HRESULT, QueryInterface)(THIS_ REFIID riid, void** ppvObj) override;
    STDMETHOD_(ULONG, AddRef)(THIS) override;
    STDMETHOD_(ULONG, Release)(THIS) override;
    STDMETHOD_(HRESULT, GetDevice)(THIS_ IDirect3DDevice8** ppDevice) override;
    STDMETHOD_(HRESULT, SetPrivateData)(THIS_ REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) override;
    STDMETHOD_(HRESULT, GetPrivateData)(THIS_ REFGUID refguid,void* pData,DWORD* pSizeOfData) override;
    STDMETHOD_(HRESULT, FreePrivateData)(THIS_ REFGUID refguid) override;
    STDMETHOD_(DWORD, SetPriority)(THIS_ DWORD PriorityNew) override;
    STDMETHOD_(DWORD, GetPriority)(THIS) override;
    STDMETHOD_(void, PreLoad)(THIS) override;
    STDMETHOD_(D3DRESOURCETYPE, GetType)(THIS) override;
    STDMETHOD_(DWORD, SetLOD)(THIS_ DWORD LODNew) override;
    STDMETHOD_(DWORD, GetLOD)(THIS) override;
    STDMETHOD_(DWORD, GetLevelCount)(THIS) override;

    // COM lifetime. The D3D8 layer hands these out as raw
    // interface pointers, so the count has to be real.
    long refs_ = 1;
};

class VulkanIDirect3DTexture8Stub final : public IDirect3DTexture8 {
public:
    VulkanIDirect3DTexture8Stub() = default;
    STDMETHOD_(HRESULT, QueryInterface)(THIS_ REFIID riid, void** ppvObj) override;
    STDMETHOD_(ULONG, AddRef)(THIS) override;
    STDMETHOD_(ULONG, Release)(THIS) override;
    STDMETHOD_(HRESULT, GetDevice)(THIS_ IDirect3DDevice8** ppDevice) override;
    STDMETHOD_(HRESULT, SetPrivateData)(THIS_ REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) override;
    STDMETHOD_(HRESULT, GetPrivateData)(THIS_ REFGUID refguid,void* pData,DWORD* pSizeOfData) override;
    STDMETHOD_(HRESULT, FreePrivateData)(THIS_ REFGUID refguid) override;
    STDMETHOD_(DWORD, SetPriority)(THIS_ DWORD PriorityNew) override;
    STDMETHOD_(DWORD, GetPriority)(THIS) override;
    STDMETHOD_(void, PreLoad)(THIS) override;
    STDMETHOD_(D3DRESOURCETYPE, GetType)(THIS) override;
    STDMETHOD_(DWORD, SetLOD)(THIS_ DWORD LODNew) override;
    STDMETHOD_(DWORD, GetLOD)(THIS) override;
    STDMETHOD_(DWORD, GetLevelCount)(THIS) override;
    STDMETHOD_(HRESULT, GetLevelDesc)(THIS_ UINT Level,D3DSURFACE_DESC *pDesc) override;
    STDMETHOD_(HRESULT, GetSurfaceLevel)(THIS_ UINT Level,IDirect3DSurface8** ppSurfaceLevel) override;
    STDMETHOD_(HRESULT, LockRect)(THIS_ UINT Level,D3DLOCKED_RECT* pLockedRect,CONST RECT* pRect,DWORD Flags) override;
    STDMETHOD_(HRESULT, UnlockRect)(THIS_ UINT Level) override;
    STDMETHOD_(HRESULT, AddDirtyRect)(THIS_ CONST RECT* pDirtyRect) override;

    // COM lifetime. The D3D8 layer hands these out as raw
    // interface pointers, so the count has to be real.
    long refs_ = 1;

    vk8s::TextureData tex_;
};

class VulkanIDirect3DVolumeTexture8Stub final : public IDirect3DVolumeTexture8 {
public:
    VulkanIDirect3DVolumeTexture8Stub() = default;
    STDMETHOD_(HRESULT, QueryInterface)(THIS_ REFIID riid, void** ppvObj) override;
    STDMETHOD_(ULONG, AddRef)(THIS) override;
    STDMETHOD_(ULONG, Release)(THIS) override;
    STDMETHOD_(HRESULT, GetDevice)(THIS_ IDirect3DDevice8** ppDevice) override;
    STDMETHOD_(HRESULT, SetPrivateData)(THIS_ REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) override;
    STDMETHOD_(HRESULT, GetPrivateData)(THIS_ REFGUID refguid,void* pData,DWORD* pSizeOfData) override;
    STDMETHOD_(HRESULT, FreePrivateData)(THIS_ REFGUID refguid) override;
    STDMETHOD_(DWORD, SetPriority)(THIS_ DWORD PriorityNew) override;
    STDMETHOD_(DWORD, GetPriority)(THIS) override;
    STDMETHOD_(void, PreLoad)(THIS) override;
    STDMETHOD_(D3DRESOURCETYPE, GetType)(THIS) override;
    STDMETHOD_(DWORD, SetLOD)(THIS_ DWORD LODNew) override;
    STDMETHOD_(DWORD, GetLOD)(THIS) override;
    STDMETHOD_(DWORD, GetLevelCount)(THIS) override;
    STDMETHOD_(HRESULT, GetLevelDesc)(THIS_ UINT Level,D3DVOLUME_DESC *pDesc) override;
    STDMETHOD_(HRESULT, GetVolumeLevel)(THIS_ UINT Level,IDirect3DVolume8** ppVolumeLevel) override;
    STDMETHOD_(HRESULT, LockBox)(THIS_ UINT Level,D3DLOCKED_BOX* pLockedVolume,CONST D3DBOX* pBox,DWORD Flags) override;
    STDMETHOD_(HRESULT, UnlockBox)(THIS_ UINT Level) override;
    STDMETHOD_(HRESULT, AddDirtyBox)(THIS_ CONST D3DBOX* pDirtyBox) override;

    // COM lifetime. The D3D8 layer hands these out as raw
    // interface pointers, so the count has to be real.
    long refs_ = 1;
};

class VulkanIDirect3DCubeTexture8Stub final : public IDirect3DCubeTexture8 {
public:
    VulkanIDirect3DCubeTexture8Stub() = default;
    STDMETHOD_(HRESULT, QueryInterface)(THIS_ REFIID riid, void** ppvObj) override;
    STDMETHOD_(ULONG, AddRef)(THIS) override;
    STDMETHOD_(ULONG, Release)(THIS) override;
    STDMETHOD_(HRESULT, GetDevice)(THIS_ IDirect3DDevice8** ppDevice) override;
    STDMETHOD_(HRESULT, SetPrivateData)(THIS_ REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) override;
    STDMETHOD_(HRESULT, GetPrivateData)(THIS_ REFGUID refguid,void* pData,DWORD* pSizeOfData) override;
    STDMETHOD_(HRESULT, FreePrivateData)(THIS_ REFGUID refguid) override;
    STDMETHOD_(DWORD, SetPriority)(THIS_ DWORD PriorityNew) override;
    STDMETHOD_(DWORD, GetPriority)(THIS) override;
    STDMETHOD_(void, PreLoad)(THIS) override;
    STDMETHOD_(D3DRESOURCETYPE, GetType)(THIS) override;
    STDMETHOD_(DWORD, SetLOD)(THIS_ DWORD LODNew) override;
    STDMETHOD_(DWORD, GetLOD)(THIS) override;
    STDMETHOD_(DWORD, GetLevelCount)(THIS) override;
    STDMETHOD_(HRESULT, GetLevelDesc)(THIS_ UINT Level,D3DSURFACE_DESC *pDesc) override;
    STDMETHOD_(HRESULT, GetCubeMapSurface)(THIS_ D3DCUBEMAP_FACES FaceType,UINT Level,IDirect3DSurface8** ppCubeMapSurface) override;
    STDMETHOD_(HRESULT, LockRect)(THIS_ D3DCUBEMAP_FACES FaceType,UINT Level,D3DLOCKED_RECT* pLockedRect,CONST RECT* pRect,DWORD Flags) override;
    STDMETHOD_(HRESULT, UnlockRect)(THIS_ D3DCUBEMAP_FACES FaceType,UINT Level) override;
    STDMETHOD_(HRESULT, AddDirtyRect)(THIS_ D3DCUBEMAP_FACES FaceType,CONST RECT* pDirtyRect) override;

    // COM lifetime. The D3D8 layer hands these out as raw
    // interface pointers, so the count has to be real.
    long refs_ = 1;
};

class VulkanIDirect3DVertexBuffer8Stub final : public IDirect3DVertexBuffer8 {
public:
    VulkanIDirect3DVertexBuffer8Stub() = default;
    STDMETHOD_(HRESULT, QueryInterface)(THIS_ REFIID riid, void** ppvObj) override;
    STDMETHOD_(ULONG, AddRef)(THIS) override;
    STDMETHOD_(ULONG, Release)(THIS) override;
    STDMETHOD_(HRESULT, GetDevice)(THIS_ IDirect3DDevice8** ppDevice) override;
    STDMETHOD_(HRESULT, SetPrivateData)(THIS_ REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) override;
    STDMETHOD_(HRESULT, GetPrivateData)(THIS_ REFGUID refguid,void* pData,DWORD* pSizeOfData) override;
    STDMETHOD_(HRESULT, FreePrivateData)(THIS_ REFGUID refguid) override;
    STDMETHOD_(DWORD, SetPriority)(THIS_ DWORD PriorityNew) override;
    STDMETHOD_(DWORD, GetPriority)(THIS) override;
    STDMETHOD_(void, PreLoad)(THIS) override;
    STDMETHOD_(D3DRESOURCETYPE, GetType)(THIS) override;
    STDMETHOD_(HRESULT, Lock)(THIS_ UINT OffsetToLock,UINT SizeToLock,BYTE** ppbData,DWORD Flags) override;
    STDMETHOD_(HRESULT, Unlock)(THIS) override;
    STDMETHOD_(HRESULT, GetDesc)(THIS_ D3DVERTEXBUFFER_DESC *pDesc) override;

    // COM lifetime. The D3D8 layer hands these out as raw
    // interface pointers, so the count has to be real.
    long refs_ = 1;

    vk8s::BufferData buf_;
};

class VulkanIDirect3DIndexBuffer8Stub final : public IDirect3DIndexBuffer8 {
public:
    VulkanIDirect3DIndexBuffer8Stub() = default;
    STDMETHOD_(HRESULT, QueryInterface)(THIS_ REFIID riid, void** ppvObj) override;
    STDMETHOD_(ULONG, AddRef)(THIS) override;
    STDMETHOD_(ULONG, Release)(THIS) override;
    STDMETHOD_(HRESULT, GetDevice)(THIS_ IDirect3DDevice8** ppDevice) override;
    STDMETHOD_(HRESULT, SetPrivateData)(THIS_ REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) override;
    STDMETHOD_(HRESULT, GetPrivateData)(THIS_ REFGUID refguid,void* pData,DWORD* pSizeOfData) override;
    STDMETHOD_(HRESULT, FreePrivateData)(THIS_ REFGUID refguid) override;
    STDMETHOD_(DWORD, SetPriority)(THIS_ DWORD PriorityNew) override;
    STDMETHOD_(DWORD, GetPriority)(THIS) override;
    STDMETHOD_(void, PreLoad)(THIS) override;
    STDMETHOD_(D3DRESOURCETYPE, GetType)(THIS) override;
    STDMETHOD_(HRESULT, Lock)(THIS_ UINT OffsetToLock,UINT SizeToLock,BYTE** ppbData,DWORD Flags) override;
    STDMETHOD_(HRESULT, Unlock)(THIS) override;
    STDMETHOD_(HRESULT, GetDesc)(THIS_ D3DINDEXBUFFER_DESC *pDesc) override;

    // COM lifetime. The D3D8 layer hands these out as raw
    // interface pointers, so the count has to be real.
    long refs_ = 1;

    vk8s::BufferData buf_;
};

class VulkanIDirect3DSurface8Stub final : public IDirect3DSurface8 {
public:
    VulkanIDirect3DSurface8Stub() = default;
    STDMETHOD_(HRESULT, QueryInterface)(THIS_ REFIID riid, void** ppvObj) override;
    STDMETHOD_(ULONG, AddRef)(THIS) override;
    STDMETHOD_(ULONG, Release)(THIS) override;
    STDMETHOD_(HRESULT, GetDevice)(THIS_ IDirect3DDevice8** ppDevice) override;
    STDMETHOD_(HRESULT, SetPrivateData)(THIS_ REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) override;
    STDMETHOD_(HRESULT, GetPrivateData)(THIS_ REFGUID refguid,void* pData,DWORD* pSizeOfData) override;
    STDMETHOD_(HRESULT, FreePrivateData)(THIS_ REFGUID refguid) override;
    STDMETHOD_(HRESULT, GetContainer)(THIS_ REFIID riid,void** ppContainer) override;
    STDMETHOD_(HRESULT, GetDesc)(THIS_ D3DSURFACE_DESC *pDesc) override;
    STDMETHOD_(HRESULT, LockRect)(THIS_ D3DLOCKED_RECT* pLockedRect,CONST RECT* pRect,DWORD Flags) override;
    STDMETHOD_(HRESULT, UnlockRect)(THIS) override;

    // COM lifetime. The D3D8 layer hands these out as raw
    // interface pointers, so the count has to be real.
    long refs_ = 1;

    vk8s::SurfaceData surf_;
};

class VulkanIDirect3DVolume8Stub final : public IDirect3DVolume8 {
public:
    VulkanIDirect3DVolume8Stub() = default;
    STDMETHOD_(HRESULT, QueryInterface)(THIS_ REFIID riid, void** ppvObj) override;
    STDMETHOD_(ULONG, AddRef)(THIS) override;
    STDMETHOD_(ULONG, Release)(THIS) override;
    STDMETHOD_(HRESULT, GetDevice)(THIS_ IDirect3DDevice8** ppDevice) override;
    STDMETHOD_(HRESULT, SetPrivateData)(THIS_ REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) override;
    STDMETHOD_(HRESULT, GetPrivateData)(THIS_ REFGUID refguid,void* pData,DWORD* pSizeOfData) override;
    STDMETHOD_(HRESULT, FreePrivateData)(THIS_ REFGUID refguid) override;
    STDMETHOD_(HRESULT, GetContainer)(THIS_ REFIID riid,void** ppContainer) override;
    STDMETHOD_(HRESULT, GetDesc)(THIS_ D3DVOLUME_DESC *pDesc) override;
    STDMETHOD_(HRESULT, LockBox)(THIS_ D3DLOCKED_BOX * pLockedVolume,CONST D3DBOX* pBox,DWORD Flags) override;
    STDMETHOD_(HRESULT, UnlockBox)(THIS) override;

    // COM lifetime. The D3D8 layer hands these out as raw
    // interface pointers, so the count has to be real.
    long refs_ = 1;
};
