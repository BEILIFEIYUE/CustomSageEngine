// gfx.cpp -- out-of-line parts of the device and resource classes (gfx.h).
#include "gfx.h"
#include "gfxprogram.h"

#include <new>

#include "vk8_core.h"

// --- resources -----------------------------------------------------------------------
GfxTexture::~GfxTexture()
{
    vk8s::ReleaseTexture(tex_);
}

HRESULT GfxTexture::GetLevelDesc(UINT level, GFXSURFACE_DESC* desc)
{
    return vk8s::GetLevelDesc(tex_, level, desc);
}

HRESULT GfxTexture::GetSurfaceLevel(UINT level, GfxSurface** surface)
{
    return vk8s::GetSurfaceLevel(this, tex_, level, surface);
}

HRESULT GfxTexture::LockRect(UINT level, GFXLOCKED_RECT* locked, const RECT* rect, DWORD flags)
{
    return vk8s::LockTextureLevel(tex_, level, locked, rect, flags);
}

HRESULT GfxTexture::UnlockRect(UINT level)
{
    return vk8s::UnlockTextureLevel(tex_, level);
}

GfxSurface::~GfxSurface()
{
    vk8s::ReleaseSurface(surf_);
}

HRESULT GfxSwapChain::GetBackBuffer(UINT, GFXBACKBUFFER_TYPE, GfxSurface** surface)
{
    if (!surface) return GFXERR_INVALIDCALL;
    *surface = new (std::nothrow) GfxSurface();
    return *surface ? GFX_OK : GFXERR_OUTOFVIDEOMEMORY;
}

// --- device ---------------------------------------------------------------------------
ULONG GfxDevice::Release()
{
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        vk8s::OnDeviceReleased();
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT GfxDevice::CreateAdditionalSwapChain(GFXPRESENT_PARAMETERS*, GfxSwapChain** swapChain)
{
    if (!swapChain) return GFXERR_INVALIDCALL;
    *swapChain = new (std::nothrow) GfxSwapChain();
    return *swapChain ? GFX_OK : GFXERR_OUTOFVIDEOMEMORY;
}

HRESULT GfxDevice::CreateVolumeTexture(UINT, UINT, UINT, UINT, DWORD, GFXFORMAT, GFXPOOL, GfxVolumeTexture** texture)
{
    if (!texture) return GFXERR_INVALIDCALL;
    *texture = new (std::nothrow) GfxVolumeTexture();
    return *texture ? GFX_OK : GFXERR_OUTOFVIDEOMEMORY;
}

HRESULT GfxDevice::CreateCubeTexture(UINT, UINT, DWORD, GFXFORMAT, GFXPOOL, GfxCubeTexture** texture)
{
    if (!texture) return GFXERR_INVALIDCALL;
    *texture = new (std::nothrow) GfxCubeTexture();
    return *texture ? GFX_OK : GFXERR_OUTOFVIDEOMEMORY;
}

// Off-screen render targets and depth buffers are placeholders: drawing goes to
// the back buffer (see vk8s::SetRenderTarget).
HRESULT GfxDevice::CreateRenderTarget(UINT, UINT, GFXFORMAT, GFXMULTISAMPLE_TYPE, BOOL, GfxSurface** surface)
{
    if (!surface) return GFXERR_INVALIDCALL;
    *surface = new (std::nothrow) GfxSurface();
    return *surface ? GFX_OK : GFXERR_OUTOFVIDEOMEMORY;
}

HRESULT GfxDevice::CreateDepthStencilSurface(UINT, UINT, GFXFORMAT, GFXMULTISAMPLE_TYPE, GfxSurface** surface)
{
    if (!surface) return GFXERR_INVALIDCALL;
    *surface = new (std::nothrow) GfxSurface();
    return *surface ? GFX_OK : GFXERR_OUTOFVIDEOMEMORY;
}

// --- adapter -----------------------------------------------------------------------------
ULONG GfxAdapter::Release()
{
    if (refs_ <= 0) return 0;
    if (--refs_ == 0) {
        vk8s::OnAdapterReleased();
        delete this;
        return 0;
    }
    return (ULONG)refs_;
}

HRESULT GfxAdapter::CreateDevice(UINT, GFXDEVTYPE, HWND, DWORD, GFXPRESENT_PARAMETERS* pp, GfxDevice** device)
{
    // Boots the Vulkan backend from the presentation parameters.
    vk8s::CreateDeviceFromPresentParams(pp);
    if (device) *device = new GfxDevice();
    return GFX_OK;
}

GfxAdapter* GfxCreateAdapter()
{
    // Probes the loader; a missing Vulkan is not fatal (the game then runs headless).
    VK8_Available();
    return new GfxAdapter();
}

// --- programs (gfxprogram.h) -------------------------------------------------------------

const GfxProgramApi *GfxGetProgramApi()
{
    return VK8_GetProgramApi();
}

bool GfxDrawingToBackBuffer()
{
    return vk8s::DrawingToBackBuffer();
}

void GfxEndScene()
{
    VK8_EndScene();
}

void GfxSetHdrScene(bool on)
{
    VK8_SetHdrScene(on ? 1 : 0);
}

void GfxSetAntiAliasing(int mode)
{
    VK8_SetAntiAliasing(mode);
}

int GfxGetAntiAliasing()
{
    return VK8_GetAntiAliasing();
}

bool GfxAntiAliasingAvailable(int mode)
{
    return VK8_AntiAliasingAvailable(mode) != 0;
}

void GfxSetRenderScale(float scale)
{
    VK8_SetRenderScale(scale);
}

float GfxGetRenderScale()
{
    return VK8_GetRenderScale();
}

void GfxSetUpscaler(int upscaler)
{
    VK8_SetUpscaler(upscaler);
}

int GfxGetUpscaler()
{
    return VK8_GetUpscaler();
}

bool GfxUpscalerAvailable(int upscaler)
{
    return VK8_UpscalerAvailable(upscaler) != 0;
}

void GfxSetFrameGeneration(int mode)
{
    VK8_SetFrameGeneration(mode);
}

int GfxGetFrameGeneration()
{
    return VK8_GetFrameGeneration();
}

bool GfxFrameGenerationAvailable(int mode)
{
    return VK8_FrameGenerationAvailable(mode) != 0;
}

void GfxFrameMarker(int marker)
{
    VK8_SetFrameMarker(marker);
}

void GfxSetLowLatency(int mode)
{
    VK8_SetLowLatency(mode);
}

int GfxGetLowLatency()
{
    return VK8_GetLowLatency();
}

bool GfxLowLatencyAvailable(int mode)
{
    return VK8_LowLatencyAvailable(mode) != 0;
}

const char* GfxLowLatencyTechnique()
{
    return VK8_LowLatencyTechnique();
}

bool GfxStreamlineAfterRestart()
{
    return VK8_StreamlineAfterRestart() != 0;
}

void GfxSetSceneCamera(const float view[16], const float projection[16], int x, int y, int width, int height)
{
    VK8_SetSceneCamera(view, projection, x, y, width, height);
}

bool GfxWantsMotion()
{
    return VK8_WantsMotion() != 0;
}
