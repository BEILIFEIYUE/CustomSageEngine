// ---------------------------------------------------------------------------
// vk8_fsr.cpp -- AMD FSR 3.1 upscaling and FSR 3 frame generation through the
// FidelityFX API.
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
//
// Frame generation (second half of the file): FSR's swapchain replaces ours --
// it hands out its own images to draw into, and on present makes up a frame
// between the last one and this one and presents both, paced, from queues of
// its own (g.fgPresentQueue / g.fgAcquireQueue, made with the device).  Every
// frame with the 3D scene records a "prepare" pass (depth and motion vectors)
// after the upscaler; before the present, frame generation is switched on for
// that frame -- with the picture as it was before the interface was drawn
// (hudless), so the interface is not smeared -- or off.
// ---------------------------------------------------------------------------
#include <cmath>
#include <cstdio>
#include <cstring>

#include "vk8_internal.h"

#include <ffx_api/ffx_api.h>
#include <ffx_api/ffx_upscale.h>
#include <ffx_api/ffx_framegeneration.h>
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

bool vk8::FsrDllPresent()
{
    return LoadDll();
}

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

bool vk8::FsrDispatch(VkCommandBuffer cmd, const UpscaleInput& in, const UpscaleImage& output)
{
    if (!EnsureContext()) return false;

    // Every resource is readable by shaders (SHADER_READ_ONLY_OPTIMAL) and goes
    // back to that layout when FSR is done with it.
    const uint32_t read = FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ;
    ffxDispatchDescUpscale d = {};
    d.header.type   = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
    d.commandList   = (void*)cmd;
    d.color         = Resource(in.color.image, in.color.format, in.color.usage, read);
    d.depth         = Resource(in.depth.image, in.depth.format, in.depth.usage, read);
    d.motionVectors = Resource(in.velocity.image, in.velocity.format, in.velocity.usage, read);
    d.output        = Resource(output.image, output.format, output.usage, read);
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

// ===========================================================================
// FSR 3 frame generation
// ===========================================================================
namespace {

struct FgState {
    bool       failed = false;              // a frame generation call failed: not used again
    ffxContext swapchainContext = nullptr;  // FSR's swapchain (ours is replaced while it exists)
    bool       swapchainMade = false;       // the context has a swapchain now (it can be destroyed and made again)
    ffxContext context = nullptr;           // frame generation itself
    VkExtent2D contextExtent = { 0, 0 };
    VkFormat   contextFormat = VK_FORMAT_UNDEFINED;
    ffxQueryDescSwapchainReplacementFunctionsVK fns = {};
    PFN_vkGetSwapchainImagesKHR loaderGetImages = nullptr;   // g_api's before the replacement
    PFN_vkAcquireNextImageKHR   loaderAcquire = nullptr;
    PFN_vkQueuePresentKHR       loaderPresent = nullptr;
    uint64_t   preparedFrame = 0;           // the frame FgPrepare last ran for
    bool       lastOn = false;
    unsigned   onFrames = 0, offFrames = 0; // statistics
    uint64_t   presentsAtStart = 0;
    LARGE_INTEGER statStart = {};           // rates over the last statistics interval
    unsigned   statFrames = 0, statPresents = 0;
};
FgState fg;

// FSR's swapchain asks for the made-up frame with this when it presents.
ffxReturnCode_t FgGenerate(ffxDispatchDescFrameGeneration* params, void* context)
{
    ffxReturnCode_t rc = FFX_API_RETURN_ERROR;
    VK8_SEH_TRY {
        rc = f.fn.Dispatch(reinterpret_cast<ffxContext*>(context), &params->header);
    }
    VK8_SEH_EXCEPT("FSR frame generation") {
        rc = FFX_API_RETURN_ERROR;
        fg.failed = true;
    }
    return rc;
}

// Presents FSR's swapchain still has queued (its threads pace them).
void WaitForPresents()
{
    if (!fg.swapchainContext || !fg.swapchainMade) return;   // (it would wait on a swapchain that is gone)
    ffxDispatchDescFrameGenerationSwapChainWaitForPresentsVK wait = {};
    wait.header.type = FFX_API_DISPATCH_DESC_TYPE_FGSWAPCHAIN_WAIT_FOR_PRESENTS_VK;
    GuardedDispatch(&fg.swapchainContext, &wait.header);
}

ffxReturnCode_t Configure(bool on, const UpscaleImage* hudless, uint64_t frameID)
{
    ffxConfigureDescFrameGeneration c = {};
    c.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
    c.swapChain   = (void*)g.swapchain;
    c.presentCallback = nullptr;                      // the interface is in the picture (hudless below)
    c.frameGenerationCallback = FgGenerate;
    c.frameGenerationCallbackUserContext = &fg.context;
    c.frameGenerationEnabled = on;
    c.allowAsyncWorkloads    = false;                 // on our queue: the hudless image needs no second copy
    if (on && hudless)
        c.HUDLessColor = Resource(hudless->image, hudless->format, hudless->usage, FFX_API_RESOURCE_STATE_COMPUTE_READ);
    char b[4] = {};
    if (GetEnvironmentVariableA("VK8_FG_DEBUG", b, sizeof(b)) > 0 && b[0] == '1')
        c.flags = FFX_FRAMEGENERATION_FLAG_DRAW_DEBUG_TEAR_LINES | FFX_FRAMEGENERATION_FLAG_DRAW_DEBUG_RESET_INDICATORS;
    c.onlyPresentGenerated = false;
    c.generationRect.left   = 0;
    c.generationRect.top    = 0;
    c.generationRect.width  = (int)g.extent.width;
    c.generationRect.height = (int)g.extent.height;
    c.frameID = frameID;
    ffxReturnCode_t rc = FFX_API_RETURN_ERROR;
    VK8_SEH_TRY {
        rc = f.fn.Configure(&fg.context, &c.header);
    }
    VK8_SEH_EXCEPT("FSR frame generation configure") {
        rc = FFX_API_RETURN_ERROR;
    }
    return rc;
}

void DestroyFgContext()
{
    if (!fg.context) return;
    WaitForPresents();
    Configure(false, nullptr, 0);   // the swapchain lets go of it
    f.fn.DestroyContext(&fg.context, nullptr);
    fg.context = nullptr;
    fg.contextExtent = { 0, 0 };
    fg.preparedFrame = 0;
}

// The frame generation context for the window's size and the swapchain's format.
bool EnsureFgContext()
{
    if (fg.failed || !fg.swapchainContext) return false;
    if (fg.context && fg.contextExtent.width == g.extent.width && fg.contextExtent.height == g.extent.height &&
        fg.contextFormat == g.swapchainFormat) return true;
    DestroyFgContext();

    ffxCreateBackendVKDesc backend = {};
    backend.header.type      = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK;
    backend.vkDevice         = g.device;
    backend.vkPhysicalDevice = g.physicalDevice;
    backend.vkDeviceProcAddr = FfxDeviceProcAddr;

    ffxCreateContextDescFrameGeneration desc = {};
    desc.header.type  = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION;
    desc.header.pNext = &backend.header;
    desc.flags = 0;   // the picture as the display shows it, depth 0 near .. 1 far
    char b[4] = {};
    if (GetEnvironmentVariableA("VK8_FSR_DEBUG", b, sizeof(b)) > 0 && b[0] == '1') desc.flags |= FFX_FRAMEGENERATION_ENABLE_DEBUG_CHECKING;
    desc.displaySize.width    = g.extent.width;
    desc.displaySize.height   = g.extent.height;
    desc.maxRenderSize.width  = g.extent.width;
    desc.maxRenderSize.height = g.extent.height;
    desc.backBufferFormat     = ffxApiGetSurfaceFormatVK(g.swapchainFormat);

    const ffxReturnCode_t rc = GuardedCreate(&fg.context, &desc.header);
    if (rc != FFX_API_RETURN_OK || !fg.context) {
        Trace("  FSR frame generation: creating the context failed (%u); off", (unsigned)rc);
        fg.context = nullptr;
        fg.failed = true;
        return false;
    }
    fg.contextExtent = g.extent;
    fg.contextFormat = g.swapchainFormat;
    Trace("  FSR 3 frame generation context %ux%u", g.extent.width, g.extent.height);
    return true;
}

} // namespace

bool vk8::FgAvailable()
{
    return !fg.failed && g.fgQueues && !g.streamline && LoadDll();
}

void vk8::FgWaitIdle()
{
    WaitForPresents();
}

bool vk8::FgSwapchainWanted()
{
    // FSR's swapchain presents with the loader's functions, out of Streamline's
    // sight: not together with DLSS.
    return g.frameGen == VK8_FRAMEGEN_FSR && FgAvailable();
}

bool vk8::FgSwapchainActive()
{
    return fg.swapchainContext != nullptr;
}

VkResult vk8::FgCreateSwapchain(const VkSwapchainCreateInfoKHR& info, VkSwapchainKHR* swapchain)
{
    VkSwapchainCreateInfoKHR ci = info;
    ci.oldSwapchain = VK_NULL_HANDLE;   // the old one is gone already (FSR's swapchain cannot take it over)
    if (fg.swapchainContext) {
        VkResult vr = VK_ERROR_INITIALIZATION_FAILED;
        VK8_SEH_TRY {
            vr = fg.fns.pOutCreateSwapchainFFXAPI(g.device, &ci, nullptr, swapchain, fg.swapchainContext);
        }
        VK8_SEH_EXCEPT("FSR swapchain") {
            vr = VK_ERROR_INITIALIZATION_FAILED;
        }
        fg.swapchainMade = vr == VK_SUCCESS;
        return vr;
    }

    ffxCreateContextDescFrameGenerationSwapChainVK d = {};
    d.header.type    = FFX_API_CREATE_CONTEXT_DESC_TYPE_FGSWAPCHAIN_VK;
    VkSwapchainKHR made = VK_NULL_HANDLE;
    d.physicalDevice = g.physicalDevice;
    d.device         = g.device;
    d.swapchain      = &made;
    d.allocator      = nullptr;
    d.createInfo     = ci;
    d.gameQueue         = { g.queue, g.queueFamily, nullptr };
    d.asyncComputeQueue = { g.fgComputeQueue, g.fgComputeFamily, nullptr };
    d.presentQueue      = { g.fgPresentQueue, g.fgPresentFamily, nullptr };
    d.imageAcquireQueue = { g.fgAcquireQueue, g.fgAcquireFamily, nullptr };
    const ffxReturnCode_t rc = GuardedCreate(&fg.swapchainContext, &d.header);
    if (rc != FFX_API_RETURN_OK || !fg.swapchainContext || made == VK_NULL_HANDLE) {
        Trace("  FSR frame generation: creating its swapchain failed (%u); our own swapchain, no frame generation", (unsigned)rc);
        fg.swapchainContext = nullptr;
        fg.failed = true;
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    fg.fns = {};
    fg.fns.header.type = FFX_API_QUERY_DESC_TYPE_FGSWAPCHAIN_FUNCTIONS_VK;
    if (f.fn.Query(&fg.swapchainContext, &fg.fns.header) != FFX_API_RETURN_OK ||
        !fg.fns.pOutCreateSwapchainFFXAPI || !fg.fns.pOutDestroySwapchainFFXAPI || !fg.fns.pOutGetSwapchainImagesKHR ||
        !fg.fns.pOutAcquireNextImageKHR || !fg.fns.pOutQueuePresentKHR) {
        Trace("  FSR frame generation: its swapchain functions are missing; off");
        f.fn.DestroyContext(&fg.swapchainContext, nullptr);   // (destroys the swapchain too)
        fg.swapchainContext = nullptr;
        fg.failed = true;
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    // From here on the swapchain's images, acquire and present are FSR's.
    fg.loaderGetImages = g_api.GetSwapchainImagesKHR;
    fg.loaderAcquire   = g_api.AcquireNextImageKHR;
    fg.loaderPresent   = g_api.QueuePresentKHR;
    g_api.GetSwapchainImagesKHR = fg.fns.pOutGetSwapchainImagesKHR;
    g_api.AcquireNextImageKHR   = fg.fns.pOutAcquireNextImageKHR;
    g_api.QueuePresentKHR       = fg.fns.pOutQueuePresentKHR;
    *swapchain = made;
    fg.swapchainMade = true;
    fg.presentsAtStart = 0;
    Trace("  FSR frame generation swapchain (queues: present %u, acquire %u, compute %s)",
          g.fgPresentFamily, g.fgAcquireFamily, g.fgComputeQueue ? "yes" : "none");
    return VK_SUCCESS;
}

void vk8::FgDestroySwapchain(VkSwapchainKHR swapchain)
{
    if (!fg.swapchainContext || swapchain == VK_NULL_HANDLE) return;
    DestroyFgContext();   // made for the old size (waits for the presents)
    VK8_SEH_TRY {
        fg.fns.pOutDestroySwapchainFFXAPI(g.device, swapchain, nullptr, fg.swapchainContext);
    }
    VK8_SEH_EXCEPT("FSR swapchain destroy") {
    }
    fg.swapchainMade = false;
}

void vk8::FgShutdown()
{
    if (!fg.swapchainContext) return;
    DestroyFgContext();
    WaitForPresents();   // (only while it still has a swapchain)
    VK8_SEH_TRY {
        f.fn.DestroyContext(&fg.swapchainContext, nullptr);   // and its swapchain, if any is left
    }
    VK8_SEH_EXCEPT("FSR swapchain context destroy") {
    }
    fg.swapchainContext = nullptr;
    fg.swapchainMade = false;
    g_api.GetSwapchainImagesKHR = fg.loaderGetImages;
    g_api.AcquireNextImageKHR   = fg.loaderAcquire;
    g_api.QueuePresentKHR       = fg.loaderPresent;
}

bool vk8::FgActive()
{
    return fg.swapchainContext && !fg.failed && g.frameGen == VK8_FRAMEGEN_FSR;
}

bool vk8::FgPrepare(VkCommandBuffer cmd, const UpscaleInput& in, uint64_t frameID)
{
    if (!FgActive() || !EnsureFgContext()) return false;
    const uint32_t read = FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ;
    ffxDispatchDescFrameGenerationPrepare d = {};
    d.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE;
    ffxDispatchDescFrameGenerationPrepareCameraInfo camera = {};
    camera.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_CAMERAINFO;
    for (int k = 0; k < 3; ++k) {
        camera.cameraPosition[k] = in.cameraPos[k];
        camera.cameraUp[k]       = in.cameraUp[k];
        camera.cameraRight[k]    = in.cameraRight[k];
        camera.cameraForward[k]  = in.cameraFwd[k];
    }
    d.header.pNext = &camera.header;
    d.frameID      = frameID;
    d.flags        = 0;
    d.commandList  = (void*)cmd;
    d.renderSize.width  = in.render.width;
    d.renderSize.height = in.render.height;
    d.jitterOffset.x = in.jitter[0];   // as for the upscaler
    d.jitterOffset.y = in.jitter[1];
    d.motionVectorScale.x = (float)in.render.width;
    d.motionVectorScale.y = (float)in.render.height;
    d.frameTimeDelta = in.frameMs;
    d.cameraNear = in.cameraNear;
    d.cameraFar  = in.cameraFar;
    d.cameraFovAngleVertical  = in.fovY;
    d.viewSpaceToMetersFactor = 1.0f;
    d.depth         = Resource(in.depth.image, in.depth.format, in.depth.usage, read);
    d.motionVectors = Resource(in.velocity.image, in.velocity.format, in.velocity.usage, read);
    if (GuardedDispatch(&fg.context, &d.header) != FFX_API_RETURN_OK) {
        Trace("  FSR frame generation: the prepare pass failed; off");
        fg.failed = true;
        return false;
    }
    fg.preparedFrame = frameID;
    return true;
}

void vk8::FgBeforePresent(uint64_t frameID, const UpscaleImage* hudless)
{
    if (!fg.swapchainContext || !fg.context) return;
    // On only for a frame with its prepare pass, and the one before it too
    // (FSR resets itself when the frame numbers do not follow on).
    const bool on = FgActive() && fg.preparedFrame == frameID && hudless && hudless->image != VK_NULL_HANDLE;
    if (Configure(on, hudless, frameID) != FFX_API_RETURN_OK) {
        if (!fg.failed) Trace("  FSR frame generation: configuring failed; off");
        fg.failed = true;
        Configure(false, nullptr, frameID);
        return;
    }
    if (on) ++fg.onFrames; else ++fg.offFrames;
    if (on != fg.lastOn) {
        Trace("  FSR frame generation %s (frame %llu)", on ? "on" : "off", (unsigned long long)frameID);
        fg.lastOn = on;
    }
    if ((fg.onFrames + fg.offFrames) % 600 == 0) {
        LARGE_INTEGER now, freq;
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&freq);
        const unsigned frames = fg.onFrames + fg.offFrames, presents = FgDisplayedFrames();
        const double secs = fg.statStart.QuadPart ? (double)(now.QuadPart - fg.statStart.QuadPart) / (double)freq.QuadPart : 0.0;
        if (secs > 0.0)
            Trace("  FSR frame generation: %u frames with it, %u without; %u presents (last %.1f s: %.1f frames/s drawn, %.1f shown)",
                  fg.onFrames, fg.offFrames, presents, secs, (frames - fg.statFrames) / secs, (presents - fg.statPresents) / secs);
        else
            Trace("  FSR frame generation: %u frames with it, %u without; %u presents", fg.onFrames, fg.offFrames, presents);
        fg.statStart = now;
        fg.statFrames = frames;
        fg.statPresents = presents;
    }
}

unsigned vk8::FgDisplayedFrames()
{
    if (!fg.swapchainContext || !fg.fns.pOutGetLastPresentCountFFXAPI || g.swapchain == VK_NULL_HANDLE) return 0;
    return (unsigned)fg.fns.pOutGetLastPresentCountFFXAPI(g.swapchain);
}
