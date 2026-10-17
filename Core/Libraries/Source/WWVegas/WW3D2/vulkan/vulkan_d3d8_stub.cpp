// AUTO-GENERATED D3D8 COM-interface stub (Vulkan-backed). Do not edit by hand.
//
// Reference-counted COM objects whose interesting methods delegate to the
// hand-written D3D8 -> Vulkan translation layer in vulkan_d3d8_support.cpp.
// The Vulkan device itself lives in vk8_core.cpp.
#include "vulkan_d3d8_stub.h"

#include "vk8_core.h"

static inline HRESULT hr_ok() { return 0; } // D3D_OK == 0

HRESULT STDMETHODCALLTYPE VulkanIDirect3D8Stub::QueryInterface(REFIID riid, void** ppvObj) {
    if (ppvObj) { *ppvObj = this; ++refs_; }
    return hr_ok();
}

ULONG STDMETHODCALLTYPE VulkanIDirect3D8Stub::AddRef(void) {
    return (ULONG)++refs_;
}

ULONG STDMETHODCALLTYPE VulkanIDirect3D8Stub::Release(void) {
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        vk8s::OnD3D8Released();
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3D8Stub::RegisterSoftwareDevice(void* pInitializeFunction) {
    return hr_ok();
}

UINT STDMETHODCALLTYPE VulkanIDirect3D8Stub::GetAdapterCount(void) {
    return 1;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3D8Stub::GetAdapterIdentifier(UINT Adapter,DWORD Flags,D3DADAPTER_IDENTIFIER8* pIdentifier) {
    return vk8s::FillAdapterIdentifier(pIdentifier);
}

UINT STDMETHODCALLTYPE VulkanIDirect3D8Stub::GetAdapterModeCount(UINT Adapter) {
    return 1;   // mode 0 == this adapter's current mode
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3D8Stub::EnumAdapterModes(UINT Adapter,UINT Mode,D3DDISPLAYMODE* pMode) {
    return vk8s::FillAdapterMode(Mode, pMode);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3D8Stub::GetAdapterDisplayMode(UINT Adapter,D3DDISPLAYMODE* pMode) {
    return vk8s::FillAdapterDisplayMode(pMode);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3D8Stub::CheckDeviceType(UINT Adapter,D3DDEVTYPE CheckType,D3DFORMAT DisplayFormat,D3DFORMAT BackBufferFormat,BOOL Windowed) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3D8Stub::CheckDeviceFormat(UINT Adapter,D3DDEVTYPE DeviceType,D3DFORMAT AdapterFormat,DWORD Usage,D3DRESOURCETYPE RType,D3DFORMAT CheckFormat) {
    return vk8s::CheckDeviceFormat(Usage, RType, CheckFormat);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3D8Stub::CheckDeviceMultiSampleType(UINT Adapter,D3DDEVTYPE DeviceType,D3DFORMAT SurfaceFormat,BOOL Windowed,D3DMULTISAMPLE_TYPE MultiSampleType) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3D8Stub::CheckDepthStencilMatch(UINT Adapter,D3DDEVTYPE DeviceType,D3DFORMAT AdapterFormat,D3DFORMAT RenderTargetFormat,D3DFORMAT DepthStencilFormat) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3D8Stub::GetDeviceCaps(UINT Adapter,D3DDEVTYPE DeviceType,D3DCAPS8* pCaps) {
    return vk8s::FillCaps(pCaps);
}

HMONITOR STDMETHODCALLTYPE VulkanIDirect3D8Stub::GetAdapterMonitor(UINT Adapter) {
    return vk8s::AdapterMonitor();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3D8Stub::CreateDevice(UINT Adapter,D3DDEVTYPE DeviceType,HWND hFocusWindow,DWORD BehaviorFlags,D3DPRESENT_PARAMETERS* pPresentationParameters,IDirect3DDevice8** ppReturnedDeviceInterface) {
    // Boot the Vulkan backend from the D3D8 presentation parameters.
    vk8s::CreateDeviceFromPresentParams(pPresentationParameters);
    if (ppReturnedDeviceInterface) *ppReturnedDeviceInterface = new VulkanIDirect3DDevice8Stub();
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::QueryInterface(REFIID riid, void** ppvObj) {
    if (ppvObj) { *ppvObj = this; ++refs_; }
    return hr_ok();
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::AddRef(void) {
    return (ULONG)++refs_;
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::Release(void) {
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        vk8s::OnDeviceReleased();
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::TestCooperativeLevel(void) {
    return hr_ok();
}

UINT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetAvailableTextureMem(void) {
    return vk8s::AvailableTextureMem();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::ResourceManagerDiscardBytes(DWORD Bytes) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetDirect3D(IDirect3D8** ppD3D8) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetDeviceCaps(D3DCAPS8* pCaps) {
    return vk8s::FillCaps(pCaps);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetDisplayMode(D3DDISPLAYMODE* pMode) {
    return vk8s::FillAdapterDisplayMode(pMode);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *pParameters) {
    return vk8s::FillCreationParameters(pParameters);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetCursorProperties(UINT XHotSpot,UINT YHotSpot,IDirect3DSurface8* pCursorBitmap) {
    return hr_ok();
}

void STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetCursorPosition(UINT XScreenSpace,UINT YScreenSpace,DWORD Flags) {
    return;
}

BOOL STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::ShowCursor(BOOL bShow) {
    return TRUE;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS* pPresentationParameters,IDirect3DSwapChain8** pSwapChain) {
    if (pSwapChain) *pSwapChain = new VulkanIDirect3DSwapChain8Stub();
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::Reset(D3DPRESENT_PARAMETERS* pPresentationParameters) {
    return vk8s::ResetFromPresentParams(pPresentationParameters);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::Present(CONST RECT* pSourceRect,CONST RECT* pDestRect,HWND hDestWindowOverride,CONST RGNDATA* pDirtyRegion) {
    return vk8s::Present();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetBackBuffer(UINT BackBuffer,D3DBACKBUFFER_TYPE Type,IDirect3DSurface8** ppBackBuffer) {
    return vk8s::GetBackBufferSurface(ppBackBuffer);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetRasterStatus(D3DRASTER_STATUS* pRasterStatus) {
    return vk8s::FillRasterStatus(pRasterStatus);
}

void STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetGammaRamp(DWORD Flags,CONST D3DGAMMARAMP* pRamp) {
    return;
}

void STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetGammaRamp(D3DGAMMARAMP* pRamp) {
    vk8s::FillGammaRamp(pRamp);
    return;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CreateTexture(UINT Width,UINT Height,UINT Levels,DWORD Usage,D3DFORMAT Format,D3DPOOL Pool,IDirect3DTexture8** ppTexture) {
    return vk8s::CreateTexture(Width, Height, Levels, Usage, Format, Pool, ppTexture);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CreateVolumeTexture(UINT Width,UINT Height,UINT Depth,UINT Levels,DWORD Usage,D3DFORMAT Format,D3DPOOL Pool,IDirect3DVolumeTexture8** ppVolumeTexture) {
    if (ppVolumeTexture) *ppVolumeTexture = new VulkanIDirect3DVolumeTexture8Stub();
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CreateCubeTexture(UINT EdgeLength,UINT Levels,DWORD Usage,D3DFORMAT Format,D3DPOOL Pool,IDirect3DCubeTexture8** ppCubeTexture) {
    if (ppCubeTexture) *ppCubeTexture = new VulkanIDirect3DCubeTexture8Stub();
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CreateVertexBuffer(UINT Length,DWORD Usage,DWORD FVF,D3DPOOL Pool,IDirect3DVertexBuffer8** ppVertexBuffer) {
    return vk8s::CreateVertexBuffer(Length, Usage, FVF, Pool, ppVertexBuffer);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CreateIndexBuffer(UINT Length,DWORD Usage,D3DFORMAT Format,D3DPOOL Pool,IDirect3DIndexBuffer8** ppIndexBuffer) {
    return vk8s::CreateIndexBuffer(Length, Usage, Format, Pool, ppIndexBuffer);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CreateRenderTarget(UINT Width,UINT Height,D3DFORMAT Format,D3DMULTISAMPLE_TYPE MultiSample,BOOL Lockable,IDirect3DSurface8** ppSurface) {
    if (ppSurface) *ppSurface = new VulkanIDirect3DSurface8Stub();
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CreateDepthStencilSurface(UINT Width,UINT Height,D3DFORMAT Format,D3DMULTISAMPLE_TYPE MultiSample,IDirect3DSurface8** ppSurface) {
    if (ppSurface) *ppSurface = new VulkanIDirect3DSurface8Stub();
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CreateImageSurface(UINT Width,UINT Height,D3DFORMAT Format,IDirect3DSurface8** ppSurface) {
    return vk8s::CreateImageSurface(Width, Height, Format, ppSurface);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CopyRects(IDirect3DSurface8* pSourceSurface,CONST RECT* pSourceRectsArray,UINT cRects,IDirect3DSurface8* pDestinationSurface,CONST POINT* pDestPointsArray) {
    return vk8s::CopyRects(pSourceSurface, pSourceRectsArray, cRects, pDestinationSurface, pDestPointsArray);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::UpdateTexture(IDirect3DBaseTexture8* pSourceTexture,IDirect3DBaseTexture8* pDestinationTexture) {
    return vk8s::UpdateTexture(pSourceTexture, pDestinationTexture);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetFrontBuffer(IDirect3DSurface8* pDestSurface) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetRenderTarget(IDirect3DSurface8* pRenderTarget,IDirect3DSurface8* pNewZStencil) {
    return vk8s::SetRenderTarget(pRenderTarget, pNewZStencil);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetRenderTarget(IDirect3DSurface8** ppRenderTarget) {
    return vk8s::GetBackBufferSurface(ppRenderTarget);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetDepthStencilSurface(IDirect3DSurface8** ppZStencilSurface) {
    return vk8s::GetDepthStencilSurface(ppZStencilSurface);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::BeginScene(void) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::EndScene(void) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::Clear(DWORD Count,CONST D3DRECT* pRects,DWORD Flags,D3DCOLOR Color,float Z,DWORD Stencil) {
    return vk8s::Clear(Count, pRects, Flags, Color, Z, Stencil);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetTransform(D3DTRANSFORMSTATETYPE State,CONST D3DMATRIX* pMatrix) {
    return vk8s::SetTransform(State, pMatrix);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetTransform(D3DTRANSFORMSTATETYPE State,D3DMATRIX* pMatrix) {
    return vk8s::GetTransform(State, pMatrix);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::MultiplyTransform(D3DTRANSFORMSTATETYPE State,CONST D3DMATRIX* pMatrix) {
    return vk8s::MultiplyTransform(State, pMatrix);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetViewport(CONST D3DVIEWPORT8* pViewport) {
    return vk8s::SetViewport(pViewport);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetViewport(D3DVIEWPORT8* pViewport) {
    return vk8s::GetViewport(pViewport);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetMaterial(CONST D3DMATERIAL8* pMaterial) {
    return vk8s::SetMaterial(pMaterial);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetMaterial(D3DMATERIAL8* pMaterial) {
    return vk8s::GetMaterial(pMaterial);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetLight(DWORD Index,CONST D3DLIGHT8* pLight) {
    return vk8s::SetLight(Index, pLight);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetLight(DWORD Index,D3DLIGHT8* pLight) {
    return vk8s::GetLight(Index, pLight);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::LightEnable(DWORD Index,BOOL Enable) {
    return vk8s::LightEnable(Index, Enable);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetLightEnable(DWORD Index,BOOL* pEnable) {
    return vk8s::GetLightEnable(Index, pEnable);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetClipPlane(DWORD Index,CONST float* pPlane) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetClipPlane(DWORD Index,float* pPlane) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetRenderState(D3DRENDERSTATETYPE State,DWORD Value) {
    return vk8s::SetRenderState(State, Value);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetRenderState(D3DRENDERSTATETYPE State,DWORD* pValue) {
    return vk8s::GetRenderState(State, pValue);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::BeginStateBlock(void) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::EndStateBlock(DWORD* pToken) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::ApplyStateBlock(DWORD Token) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CaptureStateBlock(DWORD Token) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::DeleteStateBlock(DWORD Token) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CreateStateBlock(D3DSTATEBLOCKTYPE Type,DWORD* pToken) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetClipStatus(CONST D3DCLIPSTATUS8* pClipStatus) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetClipStatus(D3DCLIPSTATUS8* pClipStatus) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetTexture(DWORD Stage,IDirect3DBaseTexture8** ppTexture) {
    return vk8s::GetTexture(Stage, ppTexture);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetTexture(DWORD Stage,IDirect3DBaseTexture8* pTexture) {
    return vk8s::SetTexture(Stage, pTexture);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetTextureStageState(DWORD Stage,D3DTEXTURESTAGESTATETYPE Type,DWORD* pValue) {
    return vk8s::GetTextureStageState(Stage, Type, pValue);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetTextureStageState(DWORD Stage,D3DTEXTURESTAGESTATETYPE Type,DWORD Value) {
    return vk8s::SetTextureStageState(Stage, Type, Value);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::ValidateDevice(DWORD* pNumPasses) {
    if (pNumPasses) *pNumPasses = 1;
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetInfo(DWORD DevInfoID,void* pDevInfoStruct,DWORD DevInfoStructSize) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetPaletteEntries(UINT PaletteNumber,CONST PALETTEENTRY* pEntries) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetPaletteEntries(UINT PaletteNumber,PALETTEENTRY* pEntries) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetCurrentTexturePalette(UINT PaletteNumber) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetCurrentTexturePalette(UINT *PaletteNumber) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::DrawPrimitive(D3DPRIMITIVETYPE PrimitiveType,UINT StartVertex,UINT PrimitiveCount) {
    return vk8s::DrawPrimitive(PrimitiveType, StartVertex, PrimitiveCount);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::DrawIndexedPrimitive(D3DPRIMITIVETYPE PrimitiveType,UINT minIndex,UINT NumVertices,UINT startIndex,UINT primCount) {
    return vk8s::DrawIndexedPrimitive(PrimitiveType, minIndex, NumVertices, startIndex, primCount);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::DrawPrimitiveUP(D3DPRIMITIVETYPE PrimitiveType,UINT PrimitiveCount,CONST void* pVertexStreamZeroData,UINT VertexStreamZeroStride) {
    return vk8s::DrawPrimitiveUP(PrimitiveType, PrimitiveCount, pVertexStreamZeroData, VertexStreamZeroStride);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE PrimitiveType,UINT MinVertexIndex,UINT NumVertexIndices,UINT PrimitiveCount,CONST void* pIndexData,D3DFORMAT IndexDataFormat,CONST void* pVertexStreamZeroData,UINT VertexStreamZeroStride) {
    return vk8s::DrawIndexedPrimitiveUP(PrimitiveType, MinVertexIndex, NumVertexIndices, PrimitiveCount,
                                        pIndexData, IndexDataFormat, pVertexStreamZeroData, VertexStreamZeroStride);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::ProcessVertices(UINT SrcStartIndex,UINT DestIndex,UINT VertexCount,IDirect3DVertexBuffer8* pDestBuffer,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CreateVertexShader(CONST DWORD* pDeclaration,CONST DWORD* pFunction,DWORD* pHandle,DWORD Usage) {
    if (pHandle) *pHandle = 0;
    return D3DERR_INVALIDCALL;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetVertexShader(DWORD Handle) {
    return vk8s::SetVertexShader(Handle);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetVertexShader(DWORD* pHandle) {
    return vk8s::GetVertexShader(pHandle);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::DeleteVertexShader(DWORD Handle) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetVertexShaderConstant(DWORD Register,CONST void* pConstantData,DWORD ConstantCount) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetVertexShaderConstant(DWORD Register,void* pConstantData,DWORD ConstantCount) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetVertexShaderDeclaration(DWORD Handle,void* pData,DWORD* pSizeOfData) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetVertexShaderFunction(DWORD Handle,void* pData,DWORD* pSizeOfData) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetStreamSource(UINT StreamNumber,IDirect3DVertexBuffer8* pStreamData,UINT Stride) {
    return vk8s::SetStreamSource(StreamNumber, pStreamData, Stride);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetStreamSource(UINT StreamNumber,IDirect3DVertexBuffer8** ppStreamData,UINT* pStride) {
    return vk8s::GetStreamSource(StreamNumber, ppStreamData, pStride);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetIndices(IDirect3DIndexBuffer8* pIndexData,UINT BaseVertexIndex) {
    return vk8s::SetIndices(pIndexData, BaseVertexIndex);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetIndices(IDirect3DIndexBuffer8** ppIndexData,UINT* pBaseVertexIndex) {
    return vk8s::GetIndices(ppIndexData, pBaseVertexIndex);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::CreatePixelShader(CONST DWORD* pFunction,DWORD* pHandle) {
    if (pHandle) *pHandle = 0;
    return D3DERR_INVALIDCALL;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetPixelShader(DWORD Handle) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetPixelShader(DWORD* pHandle) {
    if (pHandle) *pHandle = 0;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::DeletePixelShader(DWORD Handle) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::SetPixelShaderConstant(DWORD Register,CONST void* pConstantData,DWORD ConstantCount) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetPixelShaderConstant(DWORD Register,void* pConstantData,DWORD ConstantCount) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::GetPixelShaderFunction(DWORD Handle,void* pData,DWORD* pSizeOfData) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::DrawRectPatch(UINT Handle,CONST float* pNumSegs,CONST D3DRECTPATCH_INFO* pRectPatchInfo) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::DrawTriPatch(UINT Handle,CONST float* pNumSegs,CONST D3DTRIPATCH_INFO* pTriPatchInfo) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DDevice8Stub::DeletePatch(UINT Handle) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DSwapChain8Stub::QueryInterface(REFIID riid, void** ppvObj) {
    if (ppvObj) { *ppvObj = this; ++refs_; }
    return hr_ok();
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DSwapChain8Stub::AddRef(void) {
    return (ULONG)++refs_;
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DSwapChain8Stub::Release(void) {
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DSwapChain8Stub::Present(CONST RECT* pSourceRect,CONST RECT* pDestRect,HWND hDestWindowOverride,CONST RGNDATA* pDirtyRegion) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DSwapChain8Stub::GetBackBuffer(UINT BackBuffer,D3DBACKBUFFER_TYPE Type,IDirect3DSurface8** ppBackBuffer) {
    if (ppBackBuffer) *ppBackBuffer = new VulkanIDirect3DSurface8Stub();
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DResource8Stub::QueryInterface(REFIID riid, void** ppvObj) {
    if (ppvObj) { *ppvObj = this; ++refs_; }
    return hr_ok();
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DResource8Stub::AddRef(void) {
    return (ULONG)++refs_;
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DResource8Stub::Release(void) {
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DResource8Stub::GetDevice(IDirect3DDevice8** ppDevice) {
    if (ppDevice) *ppDevice = nullptr;
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DResource8Stub::SetPrivateData(REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DResource8Stub::GetPrivateData(REFGUID refguid,void* pData,DWORD* pSizeOfData) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DResource8Stub::FreePrivateData(REFGUID refguid) {
    return hr_ok();
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DResource8Stub::SetPriority(DWORD PriorityNew) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DResource8Stub::GetPriority(void) {
    return (DWORD)0;
}

void STDMETHODCALLTYPE VulkanIDirect3DResource8Stub::PreLoad(void) {
    return;
}

D3DRESOURCETYPE STDMETHODCALLTYPE VulkanIDirect3DResource8Stub::GetType(void) {
    return (D3DRESOURCETYPE)0;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::QueryInterface(REFIID riid, void** ppvObj) {
    if (ppvObj) { *ppvObj = this; ++refs_; }
    return hr_ok();
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::AddRef(void) {
    return (ULONG)++refs_;
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::Release(void) {
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::GetDevice(IDirect3DDevice8** ppDevice) {
    if (ppDevice) *ppDevice = nullptr;
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::SetPrivateData(REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::GetPrivateData(REFGUID refguid,void* pData,DWORD* pSizeOfData) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::FreePrivateData(REFGUID refguid) {
    return hr_ok();
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::SetPriority(DWORD PriorityNew) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::GetPriority(void) {
    return (DWORD)0;
}

void STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::PreLoad(void) {
    return;
}

D3DRESOURCETYPE STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::GetType(void) {
    return (D3DRESOURCETYPE)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::SetLOD(DWORD LODNew) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::GetLOD(void) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DBaseTexture8Stub::GetLevelCount(void) {
    return (DWORD)0;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::QueryInterface(REFIID riid, void** ppvObj) {
    if (ppvObj) { *ppvObj = this; ++refs_; }
    return hr_ok();
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::AddRef(void) {
    return (ULONG)++refs_;
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::Release(void) {
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        vk8s::ReleaseTexture(tex_);
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::GetDevice(IDirect3DDevice8** ppDevice) {
    if (ppDevice) *ppDevice = nullptr;
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::SetPrivateData(REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::GetPrivateData(REFGUID refguid,void* pData,DWORD* pSizeOfData) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::FreePrivateData(REFGUID refguid) {
    return hr_ok();
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::SetPriority(DWORD PriorityNew) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::GetPriority(void) {
    return (DWORD)0;
}

void STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::PreLoad(void) {
    return;
}

D3DRESOURCETYPE STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::GetType(void) {
    return D3DRTYPE_TEXTURE;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::SetLOD(DWORD LODNew) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::GetLOD(void) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::GetLevelCount(void) {
    return tex_.levels;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::GetLevelDesc(UINT Level,D3DSURFACE_DESC *pDesc) {
    return vk8s::GetLevelDesc(tex_, Level, pDesc);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::GetSurfaceLevel(UINT Level,IDirect3DSurface8** ppSurfaceLevel) {
    return vk8s::GetSurfaceLevel(this, tex_, Level, ppSurfaceLevel);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::LockRect(UINT Level,D3DLOCKED_RECT* pLockedRect,CONST RECT* pRect,DWORD Flags) {
    return vk8s::LockTextureLevel(tex_, Level, pLockedRect, pRect, Flags);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::UnlockRect(UINT Level) {
    return vk8s::UnlockTextureLevel(tex_, Level);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DTexture8Stub::AddDirtyRect(CONST RECT* pDirtyRect) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::QueryInterface(REFIID riid, void** ppvObj) {
    if (ppvObj) { *ppvObj = this; ++refs_; }
    return hr_ok();
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::AddRef(void) {
    return (ULONG)++refs_;
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::Release(void) {
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::GetDevice(IDirect3DDevice8** ppDevice) {
    if (ppDevice) *ppDevice = nullptr;
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::SetPrivateData(REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::GetPrivateData(REFGUID refguid,void* pData,DWORD* pSizeOfData) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::FreePrivateData(REFGUID refguid) {
    return hr_ok();
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::SetPriority(DWORD PriorityNew) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::GetPriority(void) {
    return (DWORD)0;
}

void STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::PreLoad(void) {
    return;
}

D3DRESOURCETYPE STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::GetType(void) {
    return D3DRTYPE_VOLUMETEXTURE;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::SetLOD(DWORD LODNew) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::GetLOD(void) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::GetLevelCount(void) {
    return (DWORD)0;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::GetLevelDesc(UINT Level,D3DVOLUME_DESC *pDesc) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::GetVolumeLevel(UINT Level,IDirect3DVolume8** ppVolumeLevel) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::LockBox(UINT Level,D3DLOCKED_BOX* pLockedVolume,CONST D3DBOX* pBox,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::UnlockBox(UINT Level) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolumeTexture8Stub::AddDirtyBox(CONST D3DBOX* pDirtyBox) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::QueryInterface(REFIID riid, void** ppvObj) {
    if (ppvObj) { *ppvObj = this; ++refs_; }
    return hr_ok();
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::AddRef(void) {
    return (ULONG)++refs_;
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::Release(void) {
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::GetDevice(IDirect3DDevice8** ppDevice) {
    if (ppDevice) *ppDevice = nullptr;
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::SetPrivateData(REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::GetPrivateData(REFGUID refguid,void* pData,DWORD* pSizeOfData) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::FreePrivateData(REFGUID refguid) {
    return hr_ok();
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::SetPriority(DWORD PriorityNew) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::GetPriority(void) {
    return (DWORD)0;
}

void STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::PreLoad(void) {
    return;
}

D3DRESOURCETYPE STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::GetType(void) {
    return D3DRTYPE_CUBETEXTURE;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::SetLOD(DWORD LODNew) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::GetLOD(void) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::GetLevelCount(void) {
    return (DWORD)0;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::GetLevelDesc(UINT Level,D3DSURFACE_DESC *pDesc) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::GetCubeMapSurface(D3DCUBEMAP_FACES FaceType,UINT Level,IDirect3DSurface8** ppCubeMapSurface) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::LockRect(D3DCUBEMAP_FACES FaceType,UINT Level,D3DLOCKED_RECT* pLockedRect,CONST RECT* pRect,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::UnlockRect(D3DCUBEMAP_FACES FaceType,UINT Level) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DCubeTexture8Stub::AddDirtyRect(D3DCUBEMAP_FACES FaceType,CONST RECT* pDirtyRect) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::QueryInterface(REFIID riid, void** ppvObj) {
    if (ppvObj) { *ppvObj = this; ++refs_; }
    return hr_ok();
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::AddRef(void) {
    return (ULONG)++refs_;
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::Release(void) {
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::GetDevice(IDirect3DDevice8** ppDevice) {
    if (ppDevice) *ppDevice = nullptr;
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::SetPrivateData(REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::GetPrivateData(REFGUID refguid,void* pData,DWORD* pSizeOfData) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::FreePrivateData(REFGUID refguid) {
    return hr_ok();
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::SetPriority(DWORD PriorityNew) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::GetPriority(void) {
    return (DWORD)0;
}

void STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::PreLoad(void) {
    return;
}

D3DRESOURCETYPE STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::GetType(void) {
    return D3DRTYPE_VERTEXBUFFER;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::Lock(UINT OffsetToLock,UINT SizeToLock,BYTE** ppbData,DWORD Flags) {
    return vk8s::LockBuffer(buf_, OffsetToLock, SizeToLock, ppbData, Flags);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::Unlock(void) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVertexBuffer8Stub::GetDesc(D3DVERTEXBUFFER_DESC *pDesc) {
    return vk8s::FillVertexBufferDesc(buf_, pDesc);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::QueryInterface(REFIID riid, void** ppvObj) {
    if (ppvObj) { *ppvObj = this; ++refs_; }
    return hr_ok();
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::AddRef(void) {
    return (ULONG)++refs_;
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::Release(void) {
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::GetDevice(IDirect3DDevice8** ppDevice) {
    if (ppDevice) *ppDevice = nullptr;
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::SetPrivateData(REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::GetPrivateData(REFGUID refguid,void* pData,DWORD* pSizeOfData) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::FreePrivateData(REFGUID refguid) {
    return hr_ok();
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::SetPriority(DWORD PriorityNew) {
    return (DWORD)0;
}

DWORD STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::GetPriority(void) {
    return (DWORD)0;
}

void STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::PreLoad(void) {
    return;
}

D3DRESOURCETYPE STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::GetType(void) {
    return D3DRTYPE_INDEXBUFFER;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::Lock(UINT OffsetToLock,UINT SizeToLock,BYTE** ppbData,DWORD Flags) {
    return vk8s::LockBuffer(buf_, OffsetToLock, SizeToLock, ppbData, Flags);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::Unlock(void) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DIndexBuffer8Stub::GetDesc(D3DINDEXBUFFER_DESC *pDesc) {
    return vk8s::FillIndexBufferDesc(buf_, pDesc);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DSurface8Stub::QueryInterface(REFIID riid, void** ppvObj) {
    if (ppvObj) { *ppvObj = this; ++refs_; }
    return hr_ok();
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DSurface8Stub::AddRef(void) {
    return (ULONG)++refs_;
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DSurface8Stub::Release(void) {
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        vk8s::ReleaseSurface(surf_);
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DSurface8Stub::GetDevice(IDirect3DDevice8** ppDevice) {
    if (ppDevice) *ppDevice = nullptr;
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DSurface8Stub::SetPrivateData(REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DSurface8Stub::GetPrivateData(REFGUID refguid,void* pData,DWORD* pSizeOfData) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DSurface8Stub::FreePrivateData(REFGUID refguid) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DSurface8Stub::GetContainer(REFIID riid,void** ppContainer) {
    return vk8s::GetSurfaceContainer(surf_, ppContainer);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DSurface8Stub::GetDesc(D3DSURFACE_DESC *pDesc) {
    return vk8s::GetSurfaceDesc(surf_, pDesc);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DSurface8Stub::LockRect(D3DLOCKED_RECT* pLockedRect,CONST RECT* pRect,DWORD Flags) {
    return vk8s::LockSurface(surf_, pLockedRect, pRect, Flags);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DSurface8Stub::UnlockRect(void) {
    return vk8s::UnlockSurface(surf_);
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolume8Stub::QueryInterface(REFIID riid, void** ppvObj) {
    if (ppvObj) { *ppvObj = this; ++refs_; }
    return hr_ok();
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DVolume8Stub::AddRef(void) {
    return (ULONG)++refs_;
}

ULONG STDMETHODCALLTYPE VulkanIDirect3DVolume8Stub::Release(void) {
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolume8Stub::GetDevice(IDirect3DDevice8** ppDevice) {
    if (ppDevice) *ppDevice = nullptr;
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolume8Stub::SetPrivateData(REFGUID refguid,CONST void* pData,DWORD SizeOfData,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolume8Stub::GetPrivateData(REFGUID refguid,void* pData,DWORD* pSizeOfData) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolume8Stub::FreePrivateData(REFGUID refguid) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolume8Stub::GetContainer(REFIID riid,void** ppContainer) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolume8Stub::GetDesc(D3DVOLUME_DESC *pDesc) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolume8Stub::LockBox(D3DLOCKED_BOX * pLockedVolume,CONST D3DBOX* pBox,DWORD Flags) {
    return hr_ok();
}

HRESULT STDMETHODCALLTYPE VulkanIDirect3DVolume8Stub::UnlockBox(void) {
    return hr_ok();
}
