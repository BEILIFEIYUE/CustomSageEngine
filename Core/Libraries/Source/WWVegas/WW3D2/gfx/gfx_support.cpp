// ---------------------------------------------------------------------------
// gfx_support.cpp -- see gfx_support.h
//
// Philosophy: the D3D8 surface is emulated *from* the real Vulkan device, not
// hard-coded.  Anything Vulkan can tell us (device name, vendor id, maximum
// texture size, anisotropy, supported sample counts) is taken from the driver
// and mapped onto the corresponding D3D8 capability, so the engine's existing
// DX8Caps logic reasons about the actual hardware.
// ---------------------------------------------------------------------------
#define NOMINMAX
#include <windows.h>

#include <cstring>

#include "gfx_support.h"

namespace vk8s {

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------
namespace {

// D3D8 lets callers ask for caps both before and after the device exists, and
// WW3D2 relies on that: DX8Wrapper::Create_Device() calls GetDeviceCaps *before*
// CreateDevice, and CreateDevice is what triggers VK8_Init.  VK8_GetDeviceInfo
// has nothing to report until then, so fall back to the device-less probe
// instead of silently handing back defaults - that is what keeps MaxAnisotropy
// and the texture-size limits honest for that first query.
VK8_DeviceInfo DeviceInfo()
{
    VK8_DeviceInfo info = {};
    if (VK8_GetDeviceInfo(&info) && info.limitsValid) return info;

    VK8_DeviceInfo probe = {};
    if (VK8_ProbeDeviceInfo(&probe) && probe.limitsValid) return probe;

    return info;
}

unsigned MinU(unsigned a, unsigned b) { return a < b ? a : b; }

// Bounded copy for the fixed-size char arrays in the D3D8 structs.
void CopyStr(char* dst, size_t cap, const char* src)
{
    if (!dst || cap == 0) return;
    size_t i = 0;
    for (; src && src[i] && i + 1 < cap; ++i) dst[i] = src[i];
    dst[i] = '\0';
}

// D3D8 backbuffer format -> the hint the Vulkan core understands.
VK8_FormatHint HintFromD3DFormat(GFXFORMAT fmt)
{
    switch (fmt) {
        case GFXFMT_A8R8G8B8:
        case GFXFMT_X8R8G8B8:
            return VK8_FORMAT_BGRA8;   // D3D8 32-bit formats are BGRA in memory
        default:
            return VK8_FORMAT_AUTO;
    }
}

// VkFormat reported by the surface -> closest D3D8 format.
GFXFORMAT D3DFormatFromVkFormat(unsigned vkFormat)
{
    switch (vkFormat) {
        case 44:  return GFXFMT_A8R8G8B8;   // VK_FORMAT_B8G8R8A8_UNORM
        case 50:  return GFXFMT_A8R8G8B8;   // VK_FORMAT_B8G8R8A8_SRGB
        case 37:  return GFXFMT_A8R8G8B8;   // VK_FORMAT_R8G8B8A8_UNORM
        case 43:  return GFXFMT_A8R8G8B8;   // VK_FORMAT_R8G8B8A8_SRGB
        default:  return GFXFMT_X8R8G8B8;
    }
}

void FillDesktopMode(GFXDISPLAYMODE* out)
{
    if (!out) return;
    out->Width       = (UINT)GetSystemMetrics(SM_CXSCREEN);
    out->Height      = (UINT)GetSystemMetrics(SM_CYSCREEN);
    out->RefreshRate = 60;
    // The current desktop setting, not a hardcoded 60: mode selection compares
    // refresh rates, and modern panels commonly run above 60 Hz.
    DEVMODEA dm = {};
    dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1) {
        out->RefreshRate = (UINT)dm.dmDisplayFrequency;
    }
    out->Format      = GFXFMT_X8R8G8B8;
}

} // namespace

// ---------------------------------------------------------------------------
// adapter / display emulation
// ---------------------------------------------------------------------------
HRESULT FillAdapterIdentifier(GFXADAPTER_IDENTIFIER* out)
{
    if (!out) return GFXERR_INVALIDCALL;
    std::memset(out, 0, sizeof(*out));

    VK8_DeviceInfo info = DeviceInfo();
    if (!info.deviceName[0]) {
        // Nothing at all to describe: no Vulkan device and the probe could not
        // reach an ICD either.  Report the loader so the strings are not empty.
        CopyStr(out->Driver, sizeof(out->Driver), "vulkan-1.dll");
        CopyStr(out->Description, sizeof(out->Description), "Vulkan backend (no device yet)");
        out->WHQLLevel = 0;
        return GFX_OK;
    }

    CopyStr(out->Driver, sizeof(out->Driver), info.driverName[0] ? info.driverName : "vulkan");
    CopyStr(out->Description, sizeof(out->Description), info.deviceName);

    out->DriverVersion.LowPart  = info.driverVersion;
    out->DriverVersion.HighPart = 0;

    out->VendorId  = info.vendorID;
    out->DeviceId  = info.deviceID;
    out->SubSysId  = 0;
    out->Revision  = 0;

    // Build a stable synthetic GUID from vendor/device id so anything that
    // compares adapter identities sees a consistent value.
    out->DeviceIdentifier.Data1 = 0x8A7C0000u | (info.vendorID & 0xFFFFu);
    out->DeviceIdentifier.Data2 = (unsigned short)(info.deviceID & 0xFFFFu);
    out->DeviceIdentifier.Data3 = (unsigned short)((info.deviceID >> 16) & 0xFFFFu);
    for (int i = 0; i < 8; ++i) {
        out->DeviceIdentifier.Data4[i] = (unsigned char)((info.vendorID >> (i % 4) * 8) ^ (info.deviceID >> ((i + 1) % 4) * 8));
    }

    out->WHQLLevel = 1;   // passes WHQL-equivalent test

    return GFX_OK;
}

HRESULT FillAdapterDisplayMode(GFXDISPLAYMODE* out)
{
    if (!out) return GFXERR_INVALIDCALL;

    VK8_DisplayInfo disp = {};
    if (VK8_GetDisplayInfo(&disp) && disp.width && disp.height) {
        out->Width       = disp.width;
        out->Height      = disp.height;
        out->RefreshRate = disp.refreshHz ? disp.refreshHz : 60;
        out->Format      = D3DFormatFromVkFormat(disp.surfaceFormat);
        return GFX_OK;
    }

    // Before the swapchain exists there is no surface format; the desktop mode
    // is the correct D3D8 answer for a windowed adapter.
    FillDesktopMode(out);
    return GFX_OK;
}

HRESULT FillAdapterMode(UINT mode, GFXDISPLAYMODE* out)
{
    if (!out) return GFXERR_INVALIDCALL;
    // Mode 0 == the current/desktop mode, matching real d3d8 behaviour.
    if (mode != 0) return GFXERR_INVALIDCALL;
    return FillAdapterDisplayMode(out);
}

HMONITOR AdapterMonitor()
{
    return MonitorFromWindow(GetDesktopWindow(), MONITOR_DEFAULTTOPRIMARY);
}

// ---------------------------------------------------------------------------
// caps synthesis
//
// Every value below is either taken from the Vulkan device or is a capability
// that is universally present on any Vulkan 1.0 implementation.  Nothing is
// advertised that the backend cannot honour at the API level.
// ---------------------------------------------------------------------------
HRESULT FillCaps(GFXCAPS* out)
{
    if (!out) return GFXERR_INVALIDCALL;
    std::memset(out, 0, sizeof(*out));

    VK8_DeviceInfo info = DeviceInfo();

    out->DeviceType     = GFXDEVTYPE_HAL;
    out->AdapterOrdinal = 0;

    out->Caps  = 8;      // D3D8 caps version marker
    out->Caps2 = GFXCAPS2_CANRENDERWINDOWED | GFXCAPS2_FULLSCREENGAMMA | GFXCAPS2_NO2DDURING3DSCENE;

    out->Caps3 = 0;

    out->PresentationIntervals = GFXPRESENT_INTERVAL_IMMEDIATE
                               | GFXPRESENT_INTERVAL_ONE
                               | GFXPRESENT_INTERVAL_DEFAULT;

    out->CursorCaps = GFXCURSORCAPS_COLOR | GFXCURSORCAPS_LOWRES;

    out->DevCaps = GFXDEVCAPS_HWTRANSFORMANDLIGHT
                 | GFXDEVCAPS_HWRASTERIZATION
                 | GFXDEVCAPS_DRAWPRIMTLVERTEX
                 | GFXDEVCAPS_CANRENDERAFTERFLIP
                 | GFXDEVCAPS_TEXTUREVIDEOMEMORY
                 | GFXDEVCAPS_TLVERTEXSYSTEMMEMORY
                 | GFXDEVCAPS_EXECUTESYSTEMMEMORY
                 | GFXDEVCAPS_NPATCHES;

    out->PrimitiveMiscCaps = GFXPMISCCAPS_MASKZ
                           | GFXPMISCCAPS_CULLNONE
                           | GFXPMISCCAPS_CULLCW
                           | GFXPMISCCAPS_CULLCCW
                           | GFXPMISCCAPS_COLORWRITEENABLE
                           | GFXPMISCCAPS_CLIPTLVERTS
                           | GFXPMISCCAPS_CLIPPLANESCALEDPOINTS
                           | GFXPMISCCAPS_BLENDOP;

    out->RasterCaps = GFXPRASTERCAPS_DITHER
                    | GFXPRASTERCAPS_ZTEST
                    | GFXPRASTERCAPS_FOGVERTEX
                    | GFXPRASTERCAPS_FOGRANGE
                    | GFXPRASTERCAPS_ZBIAS
                    | GFXPRASTERCAPS_MIPMAPLODBIAS
                    | GFXPRASTERCAPS_ANISOTROPY;

    out->ZCmpCaps = GFXPCMPCAPS_NEVER | GFXPCMPCAPS_LESS | GFXPCMPCAPS_EQUAL | GFXPCMPCAPS_LESSEQUAL
                  | GFXPCMPCAPS_GREATER | GFXPCMPCAPS_NOTEQUAL | GFXPCMPCAPS_GREATEREQUAL | GFXPCMPCAPS_ALWAYS;

    out->AlphaCmpCaps = out->ZCmpCaps;

    out->SrcBlendCaps = GFXPBLENDCAPS_ZERO | GFXPBLENDCAPS_ONE | GFXPBLENDCAPS_SRCALPHA
                      | GFXPBLENDCAPS_INVSRCALPHA | GFXPBLENDCAPS_SRCCOLOR | GFXPBLENDCAPS_INVSRCCOLOR
                      | GFXPBLENDCAPS_DESTALPHA | GFXPBLENDCAPS_INVDESTALPHA
                      | GFXPBLENDCAPS_DESTCOLOR | GFXPBLENDCAPS_INVDESTCOLOR
                      | GFXPBLENDCAPS_SRCALPHASAT | GFXPBLENDCAPS_BOTHSRCALPHA | GFXPBLENDCAPS_BOTHINVSRCALPHA;

    out->DestBlendCaps = out->SrcBlendCaps;

    out->ShadeCaps = GFXPSHADECAPS_COLORGOURAUDRGB
                   | GFXPSHADECAPS_SPECULARGOURAUDRGB
                   | GFXPSHADECAPS_ALPHAGOURAUDBLEND
                   | GFXPSHADECAPS_FOGGOURAUD;

    // Cube and volume textures are not implemented yet: not advertising them
    // makes the engine pick its fallbacks instead of drawing them wrongly.
    out->TextureCaps = GFXPTEXTURECAPS_ALPHA
                     | GFXPTEXTURECAPS_PERSPECTIVE
                     | GFXPTEXTURECAPS_MIPMAP;

    out->TextureFilterCaps = GFXPTFILTERCAPS_MAGFLINEAR | GFXPTFILTERCAPS_MINFLINEAR | GFXPTFILTERCAPS_MIPFLINEAR
                           | GFXPTFILTERCAPS_MAGFANISOTROPIC | GFXPTFILTERCAPS_MINFANISOTROPIC;

    out->CubeTextureFilterCaps   = out->TextureFilterCaps;
    out->VolumeTextureFilterCaps = out->TextureFilterCaps;

    out->TextureAddressCaps = GFXPTADDRESSCAPS_WRAP | GFXPTADDRESSCAPS_MIRROR
                            | GFXPTADDRESSCAPS_CLAMP | GFXPTADDRESSCAPS_BORDER
                            | GFXPTADDRESSCAPS_INDEPENDENTUV;

    out->VolumeTextureAddressCaps = out->TextureAddressCaps;

    out->LineCaps = GFXLINECAPS_TEXTURE | GFXLINECAPS_ZTEST | GFXLINECAPS_BLEND | GFXLINECAPS_ALPHACMP;

    // --- sizes, all taken from the Vulkan device --------------------------
    const unsigned maxTex = info.limitsValid && info.maxImageDimension2D ? info.maxImageDimension2D : 4096u;
    out->MaxTextureWidth  = maxTex;
    out->MaxTextureHeight = maxTex;
    out->MaxVolumeExtent  = info.limitsValid && info.maxImageDimension3D ? info.maxImageDimension3D : 256u;
    out->MaxTextureRepeat = 8192;
    out->MaxTextureAspectRatio = maxTex;
    out->MaxAnisotropy = info.limitsValid && info.maxSamplerAnisotropy >= 1.0f
                       ? (DWORD)info.maxSamplerAnisotropy : 1u;
    out->MaxVertexW    = 1.0e10f;

    out->GuardBandLeft   = -1.0e9f;
    out->GuardBandTop    = -1.0e9f;
    out->GuardBandRight  =  1.0e9f;
    out->GuardBandBottom =  1.0e9f;
    out->ExtentsAdjust   = 0.0f;

    out->StencilCaps = GFXSTENCILCAPS_KEEP | GFXSTENCILCAPS_ZERO | GFXSTENCILCAPS_REPLACE
                     | GFXSTENCILCAPS_INCRSAT | GFXSTENCILCAPS_DECRSAT
                     | GFXSTENCILCAPS_INVERT | GFXSTENCILCAPS_INCR | GFXSTENCILCAPS_DECR;

    out->FVFCaps = 8 /* GFXFVF_TEXCOUNT=8 */ | GFXFVFCAPS_DONOTSTRIPELEMENTS | GFXFVFCAPS_PSIZE;

    out->TextureOpCaps = GFXTEXOPCAPS_DISABLE | GFXTEXOPCAPS_SELECTARG1 | GFXTEXOPCAPS_SELECTARG2
                       | GFXTEXOPCAPS_MODULATE | GFXTEXOPCAPS_MODULATE2X | GFXTEXOPCAPS_MODULATE4X
                       | GFXTEXOPCAPS_ADD | GFXTEXOPCAPS_ADDSIGNED | GFXTEXOPCAPS_ADDSIGNED2X
                       | GFXTEXOPCAPS_SUBTRACT | GFXTEXOPCAPS_ADDSMOOTH
                       | GFXTEXOPCAPS_BLENDDIFFUSEALPHA | GFXTEXOPCAPS_BLENDTEXTUREALPHA
                       | GFXTEXOPCAPS_BLENDFACTORALPHA | GFXTEXOPCAPS_BLENDCURRENTALPHA
                       | GFXTEXOPCAPS_DOTPRODUCT3 | GFXTEXOPCAPS_MULTIPLYADD | GFXTEXOPCAPS_LERP
                       | GFXTEXOPCAPS_BLENDTEXTUREALPHAPM
                       | GFXTEXOPCAPS_MODULATEALPHA_ADDCOLOR | GFXTEXOPCAPS_MODULATECOLOR_ADDALPHA
                       | GFXTEXOPCAPS_MODULATEINVALPHA_ADDCOLOR | GFXTEXOPCAPS_MODULATEINVCOLOR_ADDALPHA;

    // The fixed-function shader runs VK8_MAX_STAGES texture stages.  The engine
    // divides work by this value, so it must never be zero.
    unsigned stages = info.limitsValid ? MinU(info.maxPerStageDescriptorSamplers, (unsigned)VK8_MAX_STAGES)
                                       : (unsigned)VK8_MAX_STAGES;
    if (stages == 0) stages = 1;
    out->MaxTextureBlendStages   = stages;
    out->MaxSimultaneousTextures = stages;

    out->VertexProcessingCaps = GFXVTXPCAPS_TEXGEN
                              | GFXVTXPCAPS_DIRECTIONALLIGHTS
                              | GFXVTXPCAPS_POSITIONALLIGHTS
                              | GFXVTXPCAPS_LOCALVIEWER;

    out->MaxActiveLights            = 8;
    out->MaxUserClipPlanes          = 6;
    out->MaxVertexBlendMatrices     = 4;
    out->MaxVertexBlendMatrixIndex  = 255;
    out->MaxPointSize               = info.limitsValid && info.maxPointSize > 1.0f ? info.maxPointSize : 64.0f;

    out->MaxPrimitiveCount = 0x000FFFFFu;
    out->MaxVertexIndex    = 0x00FFFFFFu;

    unsigned streams = info.limitsValid && info.maxVertexInputBindings ? info.maxVertexInputBindings : 16u;
    out->MaxStreams      = streams;
    out->MaxStreamStride = info.limitsValid && info.maxVertexInputBindingStride ? info.maxVertexInputBindingStride : 255u;

    // Programmable shaders are not translated yet; version 0 sends the engine
    // down its fixed-function paths.
    out->VertexShaderVersion  = 0;
    out->MaxVertexShaderConst = 0;
    out->PixelShaderVersion   = 0;
    out->MaxPixelShaderValue  = 1.0f;

    return GFX_OK;
}

// ---------------------------------------------------------------------------
// device lifecycle
// ---------------------------------------------------------------------------
HRESULT CreateDeviceFromPresentParams(GFXPRESENT_PARAMETERS* pp)
{
    if (!pp) return GFXERR_INVALIDCALL;

    unsigned width  = pp->BackBufferWidth;
    unsigned height = pp->BackBufferHeight;

    if (!width || !height) {
        HWND hwnd = pp->hDeviceWindow;
        if (hwnd) {
            RECT rc = { 0, 0, 0, 0 };
            if (GetClientRect(hwnd, &rc)) {
                width  = (unsigned)(rc.right - rc.left);
                height = (unsigned)(rc.bottom - rc.top);
            }
        }
    }
    if (!width || !height) {
        width  = (unsigned)GetSystemMetrics(SM_CXSCREEN);
        height = (unsigned)GetSystemMetrics(SM_CYSCREEN);
    }

    ResetDeviceState();

    // A failure here is reported through VK8_LastError(); the game keeps going
    // without a Vulkan device instead of dying at start-up.
    VK8_Init(pp->hDeviceWindow, width, height, HintFromD3DFormat(pp->BackBufferFormat));
    return GFX_OK;
}

HRESULT ResetFromPresentParams(GFXPRESENT_PARAMETERS* pp)
{
    if (!pp) return GFXERR_INVALIDCALL;
    // D3D8's Reset returns every render state, transform and binding to its default.
    ResetDeviceState();
    if (VK8_IsReady()) {
        VK8_Resize(pp->BackBufferWidth, pp->BackBufferHeight);
    } else {
        CreateDeviceFromPresentParams(pp);
    }
    return GFX_OK;
}

HRESULT Present()
{
    if (!VK8_IsReady()) return GFX_OK;   // headless: pretend the frame went out
    return VK8_Present() ? GFX_OK : GFXERR_DEVICELOST;
}

void OnDeviceReleased()
{
    ReleaseDeviceState();
    VK8_Shutdown();
}

void OnAdapterReleased()
{
    VK8_Shutdown();
}

// ---------------------------------------------------------------------------
// misc
// ---------------------------------------------------------------------------
UINT AvailableTextureMem()
{
    // D3D8 reports free texture memory.  We do not track Vulkan heaps, so
    // report a conservative figure that keeps the engine's budgeter sane.
    return VK8_IsReady() ? (UINT)(512u * 1024u * 1024u) : 0u;
}

HRESULT FillGammaRamp(GFXGAMMARAMP* out)
{
    if (!out) return GFXERR_INVALIDCALL;
    for (int i = 0; i < 256; ++i) {
        const WORD v = (WORD)(i << 8);
        out->red[i] = v;
        out->green[i] = v;
        out->blue[i] = v;
    }
    return GFX_OK;
}

HRESULT FillRasterStatus(GFXRASTER_STATUS* out)
{
    if (!out) return GFXERR_INVALIDCALL;
    out->InVBlank = FALSE;
    out->ScanLine = 0;
    return GFX_OK;
}

HRESULT FillCreationParameters(GFXDEVICE_CREATION_PARAMETERS* out)
{
    if (!out) return GFXERR_INVALIDCALL;
    out->AdapterOrdinal = 0;
    out->DeviceType     = GFXDEVTYPE_HAL;
    out->hFocusWindow   = GetActiveWindow();
    out->BehaviorFlags  = GFXCREATE_HARDWARE_VERTEXPROCESSING;
    return GFX_OK;
}

const char* DescribeBackend()
{
    return VK8_Diagnostics();
}

} // namespace vk8s
