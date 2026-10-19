// ---------------------------------------------------------------------------
// vk8_fsr.cpp -- AMD FSR 3.1 upscaling through the FidelityFX API.
//
// The FidelityFX API DLL (amd_fidelityfx_vk.dll, FidelityFX SDK v1.1.4, MIT;
// fetched by scripts/win64/fetch-upscalers.py and copied next to the game) is
// loaded at run time: without it FSR is simply not available.  The headers are
// in Dependencies/x64-deps/fidelityfx/include.
//
// FSR takes the scene at the render resolution -- colour, depth and the full
// motion vectors (vk8_post.cpp) -- with this frame's jitter, and writes the
// upscaled picture into a window-sized storage image, which vk8_post.cpp then
// puts on the screen.  It records compute work into our command buffer and
// returns every resource to the state (layout) it was given in.
// ---------------------------------------------------------------------------
#include <cmath>
#include <cstdio>
#include <cstring>

#include "vk8_internal.h"

#include <ffx_api/ffx_api.h>
#include <ffx_api/ffx_upscale.h>
#include <ffx_api/vk/ffx_api_vk.h>
#include <ffx_api/ffx_api_loader.h>

using namespace vk8;

namespace {

struct FsrState {
    bool         tried = false;        // the DLL was looked for
    HMODULE      module = nullptr;
    ffxFunctions fn = {};
    ffxContext   context = nullptr;
    VkExtent2D   contextExtent = { 0, 0 };   // the maximum render / upscale size it was made for
    bool         failed = false;       // creating or dispatching failed: not used again
    unsigned     dispatches = 0;
    unsigned     resets = 0;           // dispatches with the history thrown away (statistics)
};
FsrState f;

void FfxMessage(uint32_t type, const wchar_t* message)
{
    char text[512] = {};
    if (message) std::snprintf(text, sizeof(text), "%ls", message);
    Trace("  FSR %s: %s", type == FFX_API_MESSAGE_TYPE_ERROR ? "error" : "warning", text);
}

bool LoadDll()
{
    if (f.tried) return f.module != nullptr;
    f.tried = true;
    f.module = LoadLibraryA("amd_fidelityfx_vk.dll");
    if (!f.module) {
        Trace("  FSR: amd_fidelityfx_vk.dll not found (scripts/win64/fetch-upscalers.py); FSR unavailable");
        return false;
    }
    ffxLoadFunctions(&f.fn, f.module);
    if (!f.fn.CreateContext || !f.fn.DestroyContext || !f.fn.Dispatch || !f.fn.Query) {
        Trace("  FSR: amd_fidelityfx_vk.dll lacks the FidelityFX API entry points; FSR unavailable");
        FreeLibrary(f.module);
        f.module = nullptr;
        return false;
    }
    Trace("  FSR: amd_fidelityfx_vk.dll loaded");
    return true;
}

// The FidelityFX backend looks some functions up by their extension names
// (vkGetBufferMemoryRequirements2KHR) whenever the device merely lists the
// extension, and calls them without checking.  Those names resolve only when
// the extension is enabled; Vulkan 1.3 has the same functions in core under the
// plain names, which is what they are given here.
PFN_vkVoidFunction VKAPI_CALL FfxDeviceProcAddr(VkDevice device, const char* name)
{
    PFN_vkVoidFunction fn = g_api.gdpa(device, name);
    if (fn || !name) return fn;
    const size_t n = std::strlen(name);
    char core[128];
    if (n > 3 && n < sizeof(core) && std::strcmp(name + n - 3, "KHR") == 0) {
        std::memcpy(core, name, n - 3);
        core[n - 3] = 0;
        fn = g_api.gdpa(device, core);
    }
    return fn;
}

// The DLL is third-party code running in our frame: a fault in it turns FSR
// off (the frame falls back to TAA) instead of costing the frame.
ffxReturnCode_t GuardedCreate(ffxContext* context, ffxCreateContextDescHeader* desc)
{
    ffxReturnCode_t rc = FFX_API_RETURN_ERROR;
    VK8_SEH_TRY {
        rc = f.fn.CreateContext(context, desc, nullptr);
    }
    VK8_SEH_EXCEPT("FSR context creation") {
        rc = FFX_API_RETURN_ERROR;
        *context = nullptr;
    }
    return rc;
}

ffxReturnCode_t GuardedDispatch(ffxContext* context, const ffxDispatchDescHeader* desc)
{
    ffxReturnCode_t rc = FFX_API_RETURN_ERROR;
    VK8_SEH_TRY {
        rc = f.fn.Dispatch(context, desc);
    }
    VK8_SEH_EXCEPT("FSR dispatch") {
        rc = FFX_API_RETURN_ERROR;
    }
    return rc;
}

void DestroyContext()
{
    if (f.context && f.fn.DestroyContext) f.fn.DestroyContext(&f.context, nullptr);
    f.context = nullptr;
    f.contextExtent = { 0, 0 };
}

// The upscaling context for images of the window's size (render and output).
// Recreated when the window's size changes; the caller made sure no frame of
// ours is on the GPU.
bool EnsureContext()
{
    if (f.failed || !LoadDll()) return false;
    if (f.context && f.contextExtent.width == g.extent.width && f.contextExtent.height == g.extent.height) return true;
    DestroyContext();

    ffxCreateBackendVKDesc backend = {};
    backend.header.type      = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK;
    backend.vkDevice         = g.device;
    backend.vkPhysicalDevice = g.physicalDevice;
    backend.vkDeviceProcAddr = FfxDeviceProcAddr;

    ffxCreateContextDescUpscale desc = {};
    desc.header.type  = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    desc.header.pNext = &backend.header;
    // The scene's colours are as the display shows them (the game has no linear
    // lighting): perceptual, not HDR.
    desc.flags = FFX_UPSCALE_ENABLE_NON_LINEAR_COLORSPACE | FFX_UPSCALE_ENABLE_DYNAMIC_RESOLUTION;
    char b[4] = {};
    if (GetEnvironmentVariableA("VK8_FSR_DEBUG", b, sizeof(b)) > 0 && b[0] == '1') desc.flags |= FFX_UPSCALE_ENABLE_DEBUG_CHECKING;
    desc.maxRenderSize.width   = g.extent.width;
    desc.maxRenderSize.height  = g.extent.height;
    desc.maxUpscaleSize.width  = g.extent.width;
    desc.maxUpscaleSize.height = g.extent.height;
    desc.fpMessage = FfxMessage;

    const ffxReturnCode_t rc = GuardedCreate(&f.context, &desc.header);
    if (rc != FFX_API_RETURN_OK || !f.context) {
        Trace("  FSR: creating the upscaling context failed (%u); FSR unavailable", (unsigned)rc);
        f.context = nullptr;
        f.failed = true;
        return false;
    }
    f.contextExtent = g.extent;
    Trace("  FSR 3.1 upscaling context %ux%u", g.extent.width, g.extent.height);
    return true;
}

FfxApiResource Resource(VkImage image, VkFormat format, VkImageUsageFlags usage, uint32_t state)
{
    VkImageCreateInfo ci = {};
    ci.sType       = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ci.imageType   = VK_IMAGE_TYPE_2D;
    ci.format      = format;
    ci.extent      = { g.extent.width, g.extent.height, 1 };
    ci.mipLevels   = 1;
    ci.arrayLayers = 1;
    ci.samples     = VK_SAMPLE_COUNT_1_BIT;
    ci.usage       = usage;
    return ffxApiGetResourceVK((void*)image, ffxApiGetImageResourceDescriptionVK(image, ci, 0), state);
}

} // namespace

bool vk8::FsrAvailable()
{
    return !f.failed && LoadDll() && g.device != VK_NULL_HANDLE;
}

bool vk8::FsrPrepare()
{
    return EnsureContext();
}

int vk8::FsrJitterPhases(unsigned renderWidth, unsigned displayWidth)
{
    int32_t phases = 0;
    if (!LoadDll()) return 0;
    ffxQueryDescUpscaleGetJitterPhaseCount q = {};
    q.header.type    = FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTERPHASECOUNT;
    q.renderWidth    = renderWidth;
    q.displayWidth   = displayWidth;
    q.pOutPhaseCount = &phases;
    if (f.fn.Query(f.context ? &f.context : nullptr, &q.header) != FFX_API_RETURN_OK) return 0;
    return phases;
}

bool vk8::FsrJitterOffset(int index, int phases, float* x, float* y)
{
    if (!LoadDll()) return false;
    ffxQueryDescUpscaleGetJitterOffset q = {};
    q.header.type = FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTEROFFSET;
    q.index       = index;
    q.phaseCount  = phases;
    q.pOutX       = x;
    q.pOutY       = y;
    return f.fn.Query(f.context ? &f.context : nullptr, &q.header) == FFX_API_RETURN_OK;
}

bool vk8::FsrDispatch(VkCommandBuffer cmd, const UpscaleInput& in, VkImage output, VkFormat outputFormat)
{
    if (!EnsureContext()) return false;

    // Every resource is readable by shaders (SHADER_READ_ONLY_OPTIMAL) and goes
    // back to that layout when FSR is done with it.
    const uint32_t read = FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ;
    ffxDispatchDescUpscale d = {};
    d.header.type   = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
    d.commandList   = (void*)cmd;
    d.color         = Resource(in.color, in.colorFormat, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, read);
    d.depth         = Resource(in.depth, in.depthFormat, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, read);
    d.motionVectors = Resource(in.velocity, in.velocityFormat, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, read);
    d.output        = Resource(output, outputFormat, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT, read);
    // Our jitter moves the picture by that many scene pixels (right, down), as
    // FSR's jitter offset does.
    d.jitterOffset.x = in.jitter[0];
    d.jitterOffset.y = in.jitter[1];
    // The motion vectors are in UV units of the window = of the scene's part.
    d.motionVectorScale.x = (float)in.render.width;
    d.motionVectorScale.y = (float)in.render.height;
    d.renderSize.width    = in.render.width;
    d.renderSize.height   = in.render.height;
    d.upscaleSize.width   = g.extent.width;
    d.upscaleSize.height  = g.extent.height;
    d.enableSharpening = in.sharpness > 0.0f;
    d.sharpness        = in.sharpness;
    d.frameTimeDelta   = in.frameMs;
    d.preExposure      = 1.0f;
    d.reset            = in.reset;
    d.cameraNear       = in.cameraNear;
    d.cameraFar        = in.cameraFar;
    d.cameraFovAngleVertical  = in.fovY;
    d.viewSpaceToMetersFactor = 1.0f;
    d.flags = FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_SRGB;

    const ffxReturnCode_t rc = GuardedDispatch(&f.context, &d.header);
    if (rc != FFX_API_RETURN_OK) {
        Trace("  FSR: dispatch failed (%u); FSR off", (unsigned)rc);
        f.failed = true;
        return false;
    }
    if (in.reset) ++f.resets;
    if (f.dispatches % 600 == 599) Trace("  FSR 3.1: %u frames upscaled, %u with the history reset", f.dispatches + 1, f.resets);
    if (++f.dispatches == 1) Trace("  FSR 3.1: first frame upscaled (%ux%u -> %ux%u, near %.3g far %.4g fov %.3g)",
                                   in.render.width, in.render.height, g.extent.width, g.extent.height,
                                   in.cameraNear, in.cameraFar, in.fovY);
    return true;
}

void vk8::FsrDestroy()
{
    DestroyContext();
}
