// ---------------------------------------------------------------------------
// vulkan_d3d8_support.cpp -- see vulkan_d3d8_support.h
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

#include "vulkan_d3d8_support.h"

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
VK8_FormatHint HintFromD3DFormat(D3DFORMAT fmt)
{
    switch (fmt) {
        case D3DFMT_A8R8G8B8:
        case D3DFMT_X8R8G8B8:
            return VK8_FORMAT_BGRA8;   // D3D8 32-bit formats are BGRA in memory
        default:
            return VK8_FORMAT_AUTO;
    }
}

// VkFormat reported by the surface -> closest D3D8 format.
D3DFORMAT D3DFormatFromVkFormat(unsigned vkFormat)
{
    switch (vkFormat) {
        case 44:  return D3DFMT_A8R8G8B8;   // VK_FORMAT_B8G8R8A8_UNORM
        case 50:  return D3DFMT_A8R8G8B8;   // VK_FORMAT_B8G8R8A8_SRGB
        case 37:  return D3DFMT_A8R8G8B8;   // VK_FORMAT_R8G8B8A8_UNORM
        case 43:  return D3DFMT_A8R8G8B8;   // VK_FORMAT_R8G8B8A8_SRGB
        default:  return D3DFMT_X8R8G8B8;
    }
}

void FillDesktopMode(D3DDISPLAYMODE* out)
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
    out->Format      = D3DFMT_X8R8G8B8;
}

} // namespace

// ---------------------------------------------------------------------------
// adapter / display emulation
// ---------------------------------------------------------------------------
HRESULT FillAdapterIdentifier(D3DADAPTER_IDENTIFIER8* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    std::memset(out, 0, sizeof(*out));

    VK8_DeviceInfo info = DeviceInfo();
    if (!info.deviceName[0]) {
        // Nothing at all to describe: no Vulkan device and the probe could not
        // reach an ICD either.  Report the loader so the strings are not empty.
        CopyStr(out->Driver, MAX_DEVICE_IDENTIFIER_STRING, "vulkan-1.dll");
        CopyStr(out->Description, MAX_DEVICE_IDENTIFIER_STRING, "Vulkan backend (no device yet)");
        out->WHQLLevel = 0;
        return D3D_OK;
    }

    CopyStr(out->Driver, MAX_DEVICE_IDENTIFIER_STRING, info.driverName[0] ? info.driverName : "vulkan");
    CopyStr(out->Description, MAX_DEVICE_IDENTIFIER_STRING, info.deviceName);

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

    return D3D_OK;
}

HRESULT FillAdapterDisplayMode(D3DDISPLAYMODE* out)
{
    if (!out) return D3DERR_INVALIDCALL;

    VK8_DisplayInfo disp = {};
    if (VK8_GetDisplayInfo(&disp) && disp.width && disp.height) {
        out->Width       = disp.width;
        out->Height      = disp.height;
        out->RefreshRate = disp.refreshHz ? disp.refreshHz : 60;
        out->Format      = D3DFormatFromVkFormat(disp.surfaceFormat);
        return D3D_OK;
    }

    // Before the swapchain exists there is no surface format; the desktop mode
    // is the correct D3D8 answer for a windowed adapter.
    FillDesktopMode(out);
    return D3D_OK;
}

HRESULT FillAdapterMode(UINT mode, D3DDISPLAYMODE* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    // Mode 0 == the current/desktop mode, matching real d3d8 behaviour.
    if (mode != 0) return D3DERR_INVALIDCALL;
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
HRESULT FillCaps(D3DCAPS8* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    std::memset(out, 0, sizeof(*out));

    VK8_DeviceInfo info = DeviceInfo();

    out->DeviceType     = D3DDEVTYPE_HAL;
    out->AdapterOrdinal = 0;

    out->Caps  = 8;      // D3D8 caps version marker
    out->Caps2 = D3DCAPS2_CANRENDERWINDOWED | D3DCAPS2_FULLSCREENGAMMA | D3DCAPS2_NO2DDURING3DSCENE;

    out->Caps3 = 0;

    out->PresentationIntervals = D3DPRESENT_INTERVAL_IMMEDIATE
                               | D3DPRESENT_INTERVAL_ONE
                               | D3DPRESENT_INTERVAL_DEFAULT;

    out->CursorCaps = D3DCURSORCAPS_COLOR | D3DCURSORCAPS_LOWRES;

    out->DevCaps = D3DDEVCAPS_HWTRANSFORMANDLIGHT
                 | D3DDEVCAPS_HWRASTERIZATION
                 | D3DDEVCAPS_DRAWPRIMTLVERTEX
                 | D3DDEVCAPS_CANRENDERAFTERFLIP
                 | D3DDEVCAPS_TEXTUREVIDEOMEMORY
                 | D3DDEVCAPS_TLVERTEXSYSTEMMEMORY
                 | D3DDEVCAPS_EXECUTESYSTEMMEMORY
                 | D3DDEVCAPS_NPATCHES;

    out->PrimitiveMiscCaps = D3DPMISCCAPS_MASKZ
                           | D3DPMISCCAPS_CULLNONE
                           | D3DPMISCCAPS_CULLCW
                           | D3DPMISCCAPS_CULLCCW
                           | D3DPMISCCAPS_COLORWRITEENABLE
                           | D3DPMISCCAPS_CLIPTLVERTS
                           | D3DPMISCCAPS_CLIPPLANESCALEDPOINTS
                           | D3DPMISCCAPS_BLENDOP;

    out->RasterCaps = D3DPRASTERCAPS_DITHER
                    | D3DPRASTERCAPS_ZTEST
                    | D3DPRASTERCAPS_FOGVERTEX
                    | D3DPRASTERCAPS_FOGRANGE
                    | D3DPRASTERCAPS_ZBIAS
                    | D3DPRASTERCAPS_MIPMAPLODBIAS
                    | D3DPRASTERCAPS_ANISOTROPY;

    out->ZCmpCaps = D3DPCMPCAPS_NEVER | D3DPCMPCAPS_LESS | D3DPCMPCAPS_EQUAL | D3DPCMPCAPS_LESSEQUAL
                  | D3DPCMPCAPS_GREATER | D3DPCMPCAPS_NOTEQUAL | D3DPCMPCAPS_GREATEREQUAL | D3DPCMPCAPS_ALWAYS;

    out->AlphaCmpCaps = out->ZCmpCaps;

    out->SrcBlendCaps = D3DPBLENDCAPS_ZERO | D3DPBLENDCAPS_ONE | D3DPBLENDCAPS_SRCALPHA
                      | D3DPBLENDCAPS_INVSRCALPHA | D3DPBLENDCAPS_SRCCOLOR | D3DPBLENDCAPS_INVSRCCOLOR
                      | D3DPBLENDCAPS_DESTALPHA | D3DPBLENDCAPS_INVDESTALPHA
                      | D3DPBLENDCAPS_DESTCOLOR | D3DPBLENDCAPS_INVDESTCOLOR
                      | D3DPBLENDCAPS_SRCALPHASAT | D3DPBLENDCAPS_BOTHSRCALPHA | D3DPBLENDCAPS_BOTHINVSRCALPHA;

    out->DestBlendCaps = out->SrcBlendCaps;

    out->ShadeCaps = D3DPSHADECAPS_COLORGOURAUDRGB
                   | D3DPSHADECAPS_SPECULARGOURAUDRGB
                   | D3DPSHADECAPS_ALPHAGOURAUDBLEND
                   | D3DPSHADECAPS_FOGGOURAUD;

    // Cube and volume textures are not implemented yet: not advertising them
    // makes the engine pick its fallbacks instead of drawing them wrongly.
    out->TextureCaps = D3DPTEXTURECAPS_ALPHA
                     | D3DPTEXTURECAPS_PERSPECTIVE
                     | D3DPTEXTURECAPS_MIPMAP;

    out->TextureFilterCaps = D3DPTFILTERCAPS_MAGFLINEAR | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MIPFLINEAR
                           | D3DPTFILTERCAPS_MAGFANISOTROPIC | D3DPTFILTERCAPS_MINFANISOTROPIC;

    out->CubeTextureFilterCaps   = out->TextureFilterCaps;
    out->VolumeTextureFilterCaps = out->TextureFilterCaps;

    out->TextureAddressCaps = D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_MIRROR
                            | D3DPTADDRESSCAPS_CLAMP | D3DPTADDRESSCAPS_BORDER
                            | D3DPTADDRESSCAPS_INDEPENDENTUV;

    out->VolumeTextureAddressCaps = out->TextureAddressCaps;

    out->LineCaps = D3DLINECAPS_TEXTURE | D3DLINECAPS_ZTEST | D3DLINECAPS_BLEND | D3DLINECAPS_ALPHACMP;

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

    out->StencilCaps = D3DSTENCILCAPS_KEEP | D3DSTENCILCAPS_ZERO | D3DSTENCILCAPS_REPLACE
                     | D3DSTENCILCAPS_INCRSAT | D3DSTENCILCAPS_DECRSAT
                     | D3DSTENCILCAPS_INVERT | D3DSTENCILCAPS_INCR | D3DSTENCILCAPS_DECR;

    out->FVFCaps = 8 /* D3DFVF_TEXCOUNT=8 */ | D3DFVFCAPS_DONOTSTRIPELEMENTS | D3DFVFCAPS_PSIZE;

    out->TextureOpCaps = D3DTEXOPCAPS_DISABLE | D3DTEXOPCAPS_SELECTARG1 | D3DTEXOPCAPS_SELECTARG2
                       | D3DTEXOPCAPS_MODULATE | D3DTEXOPCAPS_MODULATE2X | D3DTEXOPCAPS_MODULATE4X
                       | D3DTEXOPCAPS_ADD | D3DTEXOPCAPS_ADDSIGNED | D3DTEXOPCAPS_ADDSIGNED2X
                       | D3DTEXOPCAPS_SUBTRACT | D3DTEXOPCAPS_ADDSMOOTH
                       | D3DTEXOPCAPS_BLENDDIFFUSEALPHA | D3DTEXOPCAPS_BLENDTEXTUREALPHA
                       | D3DTEXOPCAPS_BLENDFACTORALPHA | D3DTEXOPCAPS_BLENDCURRENTALPHA
                       | D3DTEXOPCAPS_DOTPRODUCT3 | D3DTEXOPCAPS_MULTIPLYADD | D3DTEXOPCAPS_LERP
                       | D3DTEXOPCAPS_BLENDTEXTUREALPHAPM
                       | D3DTEXOPCAPS_MODULATEALPHA_ADDCOLOR | D3DTEXOPCAPS_MODULATECOLOR_ADDALPHA
                       | D3DTEXOPCAPS_MODULATEINVALPHA_ADDCOLOR | D3DTEXOPCAPS_MODULATEINVCOLOR_ADDALPHA;

    // The fixed-function shader runs VK8_MAX_STAGES texture stages.  The engine
    // divides work by this value, so it must never be zero.
    unsigned stages = info.limitsValid ? MinU(info.maxPerStageDescriptorSamplers, (unsigned)VK8_MAX_STAGES)
                                       : (unsigned)VK8_MAX_STAGES;
    if (stages == 0) stages = 1;
    out->MaxTextureBlendStages   = stages;
    out->MaxSimultaneousTextures = stages;

    out->VertexProcessingCaps = D3DVTXPCAPS_TEXGEN
                              | D3DVTXPCAPS_DIRECTIONALLIGHTS
                              | D3DVTXPCAPS_POSITIONALLIGHTS
                              | D3DVTXPCAPS_LOCALVIEWER;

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

    return D3D_OK;
}

// ---------------------------------------------------------------------------
// device lifecycle
// ---------------------------------------------------------------------------
HRESULT CreateDeviceFromPresentParams(D3DPRESENT_PARAMETERS* pp)
{
    if (!pp) return D3DERR_INVALIDCALL;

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
    return D3D_OK;
}

HRESULT ResetFromPresentParams(D3DPRESENT_PARAMETERS* pp)
{
    if (!pp) return D3DERR_INVALIDCALL;
    // D3D8's Reset returns every render state, transform and binding to its default.
    ResetDeviceState();
    if (VK8_IsReady()) {
        VK8_Resize(pp->BackBufferWidth, pp->BackBufferHeight);
    } else {
        CreateDeviceFromPresentParams(pp);
    }
    return D3D_OK;
}

HRESULT Present()
{
    if (!VK8_IsReady()) return D3D_OK;   // headless: pretend the frame went out
    return VK8_Present() ? D3D_OK : D3DERR_DEVICELOST;
}

void OnDeviceReleased()
{
    ReleaseDeviceState();
    VK8_Shutdown();
}

void OnD3D8Released()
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

HRESULT FillGammaRamp(D3DGAMMARAMP* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    for (int i = 0; i < 256; ++i) {
        const WORD v = (WORD)(i << 8);
        out->red[i] = v;
        out->green[i] = v;
        out->blue[i] = v;
    }
    return D3D_OK;
}

HRESULT FillRasterStatus(D3DRASTER_STATUS* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    out->InVBlank = FALSE;
    out->ScanLine = 0;
    return D3D_OK;
}

HRESULT FillCreationParameters(D3DDEVICE_CREATION_PARAMETERS* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    out->AdapterOrdinal = 0;
    out->DeviceType     = D3DDEVTYPE_HAL;
    out->hFocusWindow   = GetActiveWindow();
    out->BehaviorFlags  = D3DCREATE_HARDWARE_VERTEXPROCESSING;
    return D3D_OK;
}

const char* DescribeBackend()
{
    return VK8_Diagnostics();
}

} // namespace vk8s
