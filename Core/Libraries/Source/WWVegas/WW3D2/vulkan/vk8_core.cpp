// ---------------------------------------------------------------------------
// vk8_core.cpp -- real Vulkan device/swapchain/present implementation.
//
// This is the actual rendering backend: it creates a Vulkan instance, a
// win32 surface, picks a physical device, creates a logical device + swapchain,
// records the draws the D3D8 layer hands it and presents the frames.  See
// vk8_core.h for the contract.
//
// Design notes
//   * vulkan-1.dll is loaded dynamically, so no Vulkan SDK and no vulkan-1.lib
//     are required to build.  Every entry point is resolved through
//     vkGetInstanceProcAddr / vkGetDeviceProcAddr.
//   * Failures never abort the process: the D3D8 layer above reports the state
//     through VK8_IsReady()/VK8_LastError() and keeps the game alive.
//   * The Vulkan declarations are the official Khronos headers (vendored, see
//     vk8_vulkan.h).  The limits canaries below are kept as a sanity check on
//     what the driver reports.
//   * Frames are opened lazily by the first Clear/Draw and closed by Present.
//     Vertex and index data is copied into a host-visible upload ring at draw
//     time, which gives D3D8's "the data is captured when you draw" semantics
//     for free.  One frame is in flight at a time, so the ring is reused once
//     the previous frame's fence has signalled.
// ---------------------------------------------------------------------------
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdlib>

#include <vector>

#include "vk8_vulkan.h"
#include "vk8_core.h"
#include "vk8_shaders_spv.h"

// Structured exception handling is an MSVC extension.  Other compilers (the
// MinGW-w64 build, which the cloud CI runs under Wine) get plain blocks: driver
// faults are then not contained, but the code paths are otherwise identical.
#if defined(_MSC_VER)
#  define VK8_SEH_TRY            __try
#  define VK8_SEH_EXCEPT(where)  __except (ReportFault(GetExceptionCode(), \
                                     GetExceptionInformation()->ExceptionRecord->ExceptionAddress, where))
#else
#  define VK8_SEH_TRY            if (true)
#  define VK8_SEH_EXCEPT(where)  else
#endif

// ---------------------------------------------------------------------------
// logging
// ---------------------------------------------------------------------------
static char g_trace[4096];
static char g_error[512];

static void TraceClear(void) { g_trace[0] = '\0'; }

// Set VK8_TRACE_STDERR=1 to stream the bring-up log live.  Useful when the
// process dies part-way through init and the buffered trace is never printed.
static bool TraceLive(void)
{
    static int mode = -1;
    if (mode < 0) {
        char buf[8] = {};
        DWORD n = GetEnvironmentVariableA("VK8_TRACE_STDERR", buf, sizeof(buf));
        mode = (n > 0 && buf[0] == '1') ? 1 : 0;
    }
    return mode == 1;
}

static void Trace(const char* fmt, ...)
{
    size_t used = std::strlen(g_trace);
    if (used + 2 >= sizeof(g_trace)) return;

    va_list ap;
    va_start(ap, fmt);
    int n = std::vsnprintf(g_trace + used, sizeof(g_trace) - used - 2, fmt, ap);
    va_end(ap);

    if (n < 0) return;
    size_t len = std::strlen(g_trace);
    if (len + 1 < sizeof(g_trace)) {
        g_trace[len]     = '\n';
        g_trace[len + 1] = '\0';
    }

    if (TraceLive()) {
        std::fputs(g_trace + used, stderr);
        std::fflush(stderr);
    }
}

static void SetError(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(g_error, sizeof(g_error), fmt, ap);
    va_end(ap);
}

// ---------------------------------------------------------------------------
// function table
// ---------------------------------------------------------------------------
// Defined further down, next to the other SEH plumbing; VK8_ProbeDeviceInfo
// (which sits above it, with the device-info code) needs it.
static int ReportFault(unsigned long code, void* address, const char* where);

namespace {

struct Vk8Api {
    HMODULE                       module = nullptr;
    PFN_vkGetInstanceProcAddr                      gipa   = nullptr;
    PFN_vkGetDeviceProcAddr                      gdpa   = nullptr;

    PFN_vkCreateInstance       CreateInstance = nullptr;
    PFN_vkEnumerateInstanceExtensionProperties EnumerateInstanceExtensionProperties = nullptr;

    PFN_vkDestroyInstance      DestroyInstance = nullptr;
    PFN_vkEnumeratePhysicalDevices EnumeratePhysicalDevices = nullptr;
    PFN_vkGetPhysicalDeviceProperties GetPhysicalDeviceProperties = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties GetPhysicalDeviceQueueFamilyProperties = nullptr;
    PFN_vkEnumerateDeviceExtensionProperties EnumerateDeviceExtensionProperties = nullptr;
    PFN_vkCreateDevice         CreateDevice = nullptr;
    PFN_vkCreateWin32SurfaceKHR CreateWin32SurfaceKHR = nullptr;
    PFN_vkDestroySurfaceKHR    DestroySurfaceKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceSupportKHR GetPhysicalDeviceSurfaceSupportKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR GetPhysicalDeviceSurfaceCapabilitiesKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR GetPhysicalDeviceSurfaceFormatsKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfacePresentModesKHR GetPhysicalDeviceSurfacePresentModesKHR = nullptr;
    PFN_vkCreateSwapchainKHR   CreateSwapchainKHR = nullptr;
    PFN_vkDestroySwapchainKHR  DestroySwapchainKHR = nullptr;
    PFN_vkGetSwapchainImagesKHR GetSwapchainImagesKHR = nullptr;
    PFN_vkAcquireNextImageKHR  AcquireNextImageKHR = nullptr;
    PFN_vkQueuePresentKHR      QueuePresentKHR = nullptr;
    PFN_vkDeviceWaitIdle       DeviceWaitIdle = nullptr;

    PFN_vkDestroyDevice        DestroyDevice = nullptr;
    PFN_vkGetDeviceQueue       GetDeviceQueue = nullptr;
    PFN_vkCreateImageView      CreateImageView = nullptr;
    PFN_vkDestroyImageView     DestroyImageView = nullptr;
    PFN_vkCreateRenderPass     CreateRenderPass = nullptr;
    PFN_vkDestroyRenderPass    DestroyRenderPass = nullptr;
    PFN_vkCreateFramebuffer    CreateFramebuffer = nullptr;
    PFN_vkDestroyFramebuffer   DestroyFramebuffer = nullptr;
    PFN_vkCreateCommandPool    CreateCommandPool = nullptr;
    PFN_vkDestroyCommandPool   DestroyCommandPool = nullptr;
    PFN_vkAllocateCommandBuffers AllocateCommandBuffers = nullptr;
    PFN_vkBeginCommandBuffer   BeginCommandBuffer = nullptr;
    PFN_vkEndCommandBuffer     EndCommandBuffer = nullptr;
    PFN_vkCmdBeginRenderPass   CmdBeginRenderPass = nullptr;
    PFN_vkCmdEndRenderPass     CmdEndRenderPass = nullptr;
    PFN_vkCreateSemaphore      CreateSemaphore = nullptr;
    PFN_vkDestroySemaphore     DestroySemaphore = nullptr;
    PFN_vkCreateFence          CreateFence = nullptr;
    PFN_vkDestroyFence         DestroyFence = nullptr;
    PFN_vkWaitForFences        WaitForFences = nullptr;
    PFN_vkResetFences          ResetFences = nullptr;
    PFN_vkQueueSubmit          QueueSubmit = nullptr;
    PFN_vkQueueWaitIdle        QueueWaitIdle = nullptr;
    PFN_vkResetCommandBuffer   ResetCommandBuffer = nullptr;

    // drawing
    PFN_vkGetPhysicalDeviceMemoryProperties GetPhysicalDeviceMemoryProperties = nullptr;
    PFN_vkCreateBuffer               CreateBuffer = nullptr;
    PFN_vkDestroyBuffer              DestroyBuffer = nullptr;
    PFN_vkGetBufferMemoryRequirements GetBufferMemoryRequirements = nullptr;
    PFN_vkAllocateMemory             AllocateMemory = nullptr;
    PFN_vkFreeMemory                 FreeMemory = nullptr;
    PFN_vkBindBufferMemory           BindBufferMemory = nullptr;
    PFN_vkMapMemory                  MapMemory = nullptr;
    PFN_vkUnmapMemory                UnmapMemory = nullptr;
    PFN_vkCreateShaderModule         CreateShaderModule = nullptr;
    PFN_vkDestroyShaderModule        DestroyShaderModule = nullptr;
    PFN_vkCreatePipelineLayout       CreatePipelineLayout = nullptr;
    PFN_vkDestroyPipelineLayout      DestroyPipelineLayout = nullptr;
    PFN_vkCreateGraphicsPipelines    CreateGraphicsPipelines = nullptr;
    PFN_vkDestroyPipeline            DestroyPipeline = nullptr;
    PFN_vkCmdBindPipeline            CmdBindPipeline = nullptr;
    PFN_vkCmdBindVertexBuffers       CmdBindVertexBuffers = nullptr;
    PFN_vkCmdBindIndexBuffer         CmdBindIndexBuffer = nullptr;
    PFN_vkCmdDraw                    CmdDraw = nullptr;
    PFN_vkCmdDrawIndexed             CmdDrawIndexed = nullptr;
    PFN_vkCmdPushConstants           CmdPushConstants = nullptr;
    PFN_vkCmdSetViewport             CmdSetViewport = nullptr;
    PFN_vkCmdSetScissor              CmdSetScissor = nullptr;
    PFN_vkCmdClearAttachments        CmdClearAttachments = nullptr;
    PFN_vkCmdPipelineBarrier         CmdPipelineBarrier = nullptr;
    PFN_vkCmdCopyImageToBuffer       CmdCopyImageToBuffer = nullptr;
};

Vk8Api g_api;

template <typename T>
bool GIP(VkInstance inst, const char* name, T& out)
{
    out = reinterpret_cast<T>(g_api.gipa(inst, name));
    return out != nullptr;
}

template <typename T>
bool GDP(VkDevice dev, const char* name, T& out)
{
    out = reinterpret_cast<T>(g_api.gdpa(dev, name));
    return out != nullptr;
}

const char* const kInstanceExtensions[] = {
    "VK_KHR_surface",
    "VK_KHR_win32_surface",
};
const char* const kDeviceExtensions[] = {
    "VK_KHR_swapchain",
};

// Forward declaration: defined next to the swapchain code below, used by
// CreateLogicalDevice so a missing device entry point fails bring-up early.
bool ResolveDeviceFunctions(VkDevice device);

// Small bounded string copy; avoids the strncpy deprecation warnings without
// pulling in the _s variants.
void CopyStr(char* dst, size_t cap, const char* src)
{
    if (!dst || cap == 0) return;
    size_t i = 0;
    for (; src && src[i] && i + 1 < cap; ++i) dst[i] = src[i];
    dst[i] = '\0';
}

// Load vulkan-1.dll and the three loader-level entry points.  Idempotent: the
// device-less probe in VK8_ProbeDeviceInfo needs it before VK8_Init runs.
bool EnsureLoader(void)
{
    if (g_api.module) return true;

    g_api.module = LoadLibraryA("vulkan-1.dll");
    if (!g_api.module) {
        SetError("vulkan-1.dll not present");
        Trace("FAIL: vulkan-1.dll could not be loaded");
        return false;
    }
    g_api.gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(reinterpret_cast<void*>(GetProcAddress(g_api.module, "vkGetInstanceProcAddr")));
    g_api.gdpa = reinterpret_cast<PFN_vkGetDeviceProcAddr>(reinterpret_cast<void*>(GetProcAddress(g_api.module, "vkGetDeviceProcAddr")));
    g_api.CreateInstance = reinterpret_cast<PFN_vkCreateInstance>(
        reinterpret_cast<void*>(GetProcAddress(g_api.module, "vkCreateInstance")));
    g_api.EnumerateInstanceExtensionProperties = reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(
        reinterpret_cast<void*>(GetProcAddress(g_api.module, "vkEnumerateInstanceExtensionProperties")));

    if (!g_api.gipa || !g_api.gdpa || !g_api.CreateInstance || !g_api.EnumerateInstanceExtensionProperties) {
        SetError("vulkan-1.dll is missing required entry points");
        Trace("FAIL: loader entry points missing");
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// backend state
// ---------------------------------------------------------------------------
struct Vk8State {
    bool ready = false;

    void* hwnd = nullptr;
    unsigned reqWidth = 0;
    unsigned reqHeight = 0;
    VK8_FormatHint formatHint = VK8_FORMAT_AUTO;

    VkInstance       instance = VK_NULL_HANDLE;
    VkSurfaceKHR     surface = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice         device = VK_NULL_HANDLE;
    VkQueue          queue = VK_NULL_HANDLE;
    uint32_t         queueFamily = 0;

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat       swapchainFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D     extent = { 0, 0 };
    uint32_t       imageCount = 0;
    static const unsigned kMaxImages = 8;
    VkImage     images[kMaxImages] = {};
    VkImageView views[kMaxImages] = {};
    VkFramebuffer framebuffers[kMaxImages] = {};
    VkSemaphore   renderFinished[kMaxImages] = {};

    VkRenderPass  renderPass = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffers[kMaxImages] = {};
    unsigned      allocatedCommandBuffers = 0;

    VkSemaphore imageAvailable = VK_NULL_HANDLE;
    VkFence     inFlight = VK_NULL_HANDLE;

    VkClearValue clearValue = {};

    // --- current frame ----------------------------------------------------
    bool            frameOpen = false;
    uint32_t        frameImage = 0;
    VkCommandBuffer frameCmd = VK_NULL_HANDLE;
    bool            frameDrawn = false;      // anything recorded after the pass began
    VkPipeline      boundPipeline = VK_NULL_HANDLE;

    // --- draw resources ---------------------------------------------------
    VkPhysicalDeviceMemoryProperties memProps = {};
    VkShaderModule   vertShader = VK_NULL_HANDLE;
    VkShaderModule   fragShader = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;

    struct PipelineEntry { uint64_t key; VkPipeline pipeline; };
    std::vector<PipelineEntry> pipelines;

    // Host-visible upload ring for per-draw vertex/index data.
    VkBuffer       ring = VK_NULL_HANDLE;
    VkDeviceMemory ringMemory = VK_NULL_HANDLE;
    unsigned char* ringPtr = nullptr;
    VkDeviceSize   ringSize = 0;
    VkDeviceSize   ringUsed = 0;
    VkDeviceSize   ringPeak = 0;

    // --- capture (tests) --------------------------------------------------
    bool           captureRequested = false;
    bool           swapchainCanCopy = false;   // TRANSFER_SRC usage granted
    VkBuffer       captureBuffer = VK_NULL_HANDLE;
    VkDeviceMemory captureMemory = VK_NULL_HANDLE;
    VkDeviceSize   captureBufferSize = 0;
    void*          captureMapped = nullptr;
    std::vector<unsigned> capturePixels;       // 0xAARRGGBB
    unsigned       captureWidth = 0;
    unsigned       captureHeight = 0;

    unsigned presentCount = 0;
    unsigned drawCount = 0;
    unsigned droppedDraws = 0;
    unsigned acquireFails = 0;
    unsigned recreateCount = 0;
    unsigned refreshHz = 60;

    VK8_DeviceInfo deviceInfo = {};
    unsigned maxSampleCount = 1;
    char driverName[64] = {};
};

Vk8State g;

// ---------------------------------------------------------------------------
// small helpers
// ---------------------------------------------------------------------------
unsigned MaxSampleCountFromFlags(VkFlags flags)
{
    unsigned best = 1;
    for (unsigned bit = 0x2u; bit <= 0x40u; bit <<= 1) {
        if (flags & bit) best = bit;
    }
    return best;
}

void D3DColorToFloat(unsigned d3dColor, float out[4])
{
    // D3DCOLOR is 0xAARRGGBB.
    out[0] = ((d3dColor >> 16) & 0xFFu) / 255.0f;
    out[1] = ((d3dColor >> 8) & 0xFFu) / 255.0f;
    out[2] = (d3dColor & 0xFFu) / 255.0f;
    out[3] = ((d3dColor >> 24) & 0xFFu) / 255.0f;
}

void ApplyClearColor(unsigned d3dColor)
{
    D3DColorToFloat(d3dColor, g.clearValue.color.float32);
}

// ---------------------------------------------------------------------------
// limits-layout canaries
//
// The declarations come from the official headers, so these are no longer a
// layout guard; they still catch a driver reporting nonsense, in which case the
// D3D8 caps fall back to safe defaults.
// ---------------------------------------------------------------------------
bool ValidateLimits(const VkPhysicalDeviceProperties& p)
{
    const VkPhysicalDeviceLimits& l = p.limits;
    struct Check { const char* name; bool ok; };
    const Check checks[] = {
        { "maxImageDimension2D 256..65536",      l.maxImageDimension2D >= 256u && l.maxImageDimension2D <= 65536u },
        { "maxImageDimension2D pow2",            (l.maxImageDimension2D & (l.maxImageDimension2D - 1u)) == 0u },
        { "maxImageDimensionCube >= 2D",         l.maxImageDimensionCube >= l.maxImageDimension2D },
        { "maxVertexInputAttributes 1..64",      l.maxVertexInputAttributes >= 1u && l.maxVertexInputAttributes <= 64u },
        { "maxVertexInputBindings 1..64",        l.maxVertexInputBindings >= 1u && l.maxVertexInputBindings <= 64u },
        { "maxFragmentOutputAttachments 1..32",  l.maxFragmentOutputAttachments >= 1u && l.maxFragmentOutputAttachments <= 32u },
        { "maxColorAttachments 1..32",           l.maxColorAttachments >= 1u && l.maxColorAttachments <= 32u },
        { "maxViewportDimensions >= 256",        l.maxViewportDimensions[0] >= 256u && l.maxViewportDimensions[1] >= 256u },
        { "maxSamplerAnisotropy 1..64",          l.maxSamplerAnisotropy >= 1.0f && l.maxSamplerAnisotropy <= 64.0f },
        { "maxPointSize >= 1",                   l.pointSizeRange[1] >= 1.0f && l.pointSizeRange[1] < 1.0e6f },
        { "timestampPeriod sane",                l.timestampPeriod > 0.0f && l.timestampPeriod < 1.0e6f },
        { "maxMemoryAllocationCount > 0",        l.maxMemoryAllocationCount > 0u },
        { "maxBoundDescriptorSets 1..32",        l.maxBoundDescriptorSets >= 1u && l.maxBoundDescriptorSets <= 32u },
        { "minUniformBufferOffsetAlign pow2",    l.minUniformBufferOffsetAlignment != 0ull &&
                                                 (l.minUniformBufferOffsetAlignment & (l.minUniformBufferOffsetAlignment - 1ull)) == 0ull },
    };

    bool all = true;
    for (const Check& c : checks) {
        if (!c.ok) {
            Trace("  [canary FAIL] %s", c.name);
            all = false;
        }
    }
    return all;
}

// ---------------------------------------------------------------------------
// instance / device bring-up
// ---------------------------------------------------------------------------
bool HasInstanceExtension(const char* name)
{
    uint32_t count = 0;
    if (g_api.EnumerateInstanceExtensionProperties(nullptr, &count, nullptr) != VK_SUCCESS) return false;
    if (count == 0) return false;

    VkExtensionProperties* props = static_cast<VkExtensionProperties*>(std::malloc(sizeof(VkExtensionProperties) * count));
    if (!props) return false;

    bool found = false;
    if (g_api.EnumerateInstanceExtensionProperties(nullptr, &count, props) == VK_SUCCESS) {
        for (uint32_t i = 0; i < count; ++i) {
            if (std::strcmp(props[i].extensionName, name) == 0) { found = true; break; }
        }
    }
    std::free(props);
    return found;
}

bool DeviceHasExtension(VkPhysicalDevice dev, const char* name)
{
    uint32_t count = 0;
    if (g_api.EnumerateDeviceExtensionProperties(dev, nullptr, &count, nullptr) != VK_SUCCESS) return false;
    if (count == 0) return false;

    VkExtensionProperties* props = static_cast<VkExtensionProperties*>(std::malloc(sizeof(VkExtensionProperties) * count));
    if (!props) return false;

    bool found = false;
    if (g_api.EnumerateDeviceExtensionProperties(dev, nullptr, &count, props) == VK_SUCCESS) {
        for (uint32_t i = 0; i < count; ++i) {
            if (std::strcmp(props[i].extensionName, name) == 0) { found = true; break; }
        }
    }
    std::free(props);
    return found;
}

bool FindQueueFamily(VkPhysicalDevice dev, uint32_t* outFamily)
{
    uint32_t count = 0;
    g_api.GetPhysicalDeviceQueueFamilyProperties(dev, &count, nullptr);
    if (count == 0) return false;

    VkQueueFamilyProperties* fams = static_cast<VkQueueFamilyProperties*>(std::malloc(sizeof(VkQueueFamilyProperties) * count));
    if (!fams) return false;
    g_api.GetPhysicalDeviceQueueFamilyProperties(dev, &count, fams);

    bool found = false;
    for (uint32_t i = 0; i < count; ++i) {
        const bool graphics = (fams[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
        if (!graphics || fams[i].queueCount == 0) continue;

        VkBool32 presentSupport = VK_FALSE;
        if (g_api.GetPhysicalDeviceSurfaceSupportKHR(dev, i, g.surface, &presentSupport) != VK_SUCCESS) continue;
        if (!presentSupport) continue;

        *outFamily = i;
        found = true;
        break;
    }
    std::free(fams);
    return found;
}

int ScoreDeviceType(VkPhysicalDeviceType t)
{
    switch (t) {
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:   return 1000;  // prefer the real GPU
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return 500;
        case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:    return 300;
        case VK_PHYSICAL_DEVICE_TYPE_CPU:            return 100;
        default:                                     return 50;
    }
}

bool PickPhysicalDevice(void)
{
    uint32_t count = 0;
    if (g_api.EnumeratePhysicalDevices(g.instance, &count, nullptr) != VK_SUCCESS || count == 0) {
        SetError("no Vulkan physical devices");
        return false;
    }

    VkPhysicalDevice* devs = static_cast<VkPhysicalDevice*>(std::malloc(sizeof(VkPhysicalDevice) * count));
    if (!devs) { SetError("out of memory enumerating devices"); return false; }
    if (g_api.EnumeratePhysicalDevices(g.instance, &count, devs) != VK_SUCCESS) {
        std::free(devs);
        SetError("vkEnumeratePhysicalDevices failed");
        return false;
    }

    int bestScore = -1;
    for (uint32_t i = 0; i < count; ++i) {
        VkPhysicalDeviceProperties props = {};
        g_api.GetPhysicalDeviceProperties(devs[i], &props);

        const bool swapchainOk = DeviceHasExtension(devs[i], "VK_KHR_swapchain");

        VkPhysicalDevice save = g.physicalDevice;
        g.physicalDevice = devs[i];
        uint32_t family = 0;
        const bool queueOk = FindQueueFamily(devs[i], &family);
        g.physicalDevice = save;

        Trace("  gpu[%u] \"%s\" type=%d swapchain=%s queue=%s",
              i, props.deviceName, (int)props.deviceType,
              swapchainOk ? "yes" : "no", queueOk ? "yes" : "no");

        if (!swapchainOk || !queueOk) continue;

        int score = ScoreDeviceType(props.deviceType);
        if (score > bestScore) {
            bestScore = score;
            g.physicalDevice = devs[i];
            g.queueFamily = family;
        }
    }
    std::free(devs);
    Trace("  scan complete (best score %d)", bestScore);

    if (g.physicalDevice == VK_NULL_HANDLE) {
        SetError("no usable Vulkan device (needs graphics+present queue and VK_KHR_swapchain)");
        return false;
    }
    return true;
}

// Map the subset of VkPhysicalDeviceLimits we care about into our flat struct.
// Shared by FillDeviceInfo (live device) and ProbeDeviceInfoImpl (no device yet)
// so the two can never disagree about what a limit means.
void FillLimits(VK8_DeviceInfo& d, const VkPhysicalDeviceLimits& l)
{
    d.maxImageDimension2D        = l.maxImageDimension2D;
    d.maxImageDimensionCube      = l.maxImageDimensionCube;
    d.maxImageDimension3D        = l.maxImageDimension3D;
    d.maxVertexInputAttributes   = l.maxVertexInputAttributes;
    d.maxVertexInputBindings     = l.maxVertexInputBindings;
    d.maxVertexInputAttributeOffset = l.maxVertexInputAttributeOffset;
    d.maxVertexInputBindingStride   = l.maxVertexInputBindingStride;
    d.maxFragmentOutputAttachments  = l.maxFragmentOutputAttachments;
    d.maxColorAttachments           = l.maxColorAttachments;
    d.maxViewportWidth              = l.maxViewportDimensions[0];
    d.maxViewportHeight             = l.maxViewportDimensions[1];
    d.maxBoundDescriptorSets        = l.maxBoundDescriptorSets;
    d.maxPerStageDescriptorSamplers = l.maxPerStageDescriptorSamplers;
    d.maxDescriptorSetSamplers      = l.maxDescriptorSetSamplers;
    d.maxComputeWorkGroupInvocations = l.maxComputeWorkGroupInvocations;
    d.maxMemoryAllocationCount      = l.maxMemoryAllocationCount;
    d.minUniformBufferOffsetAlignment  = (unsigned)l.minUniformBufferOffsetAlignment;
    d.minStorageBufferOffsetAlignment  = (unsigned)l.minStorageBufferOffsetAlignment;
    d.framebufferColorSampleCounts  = l.framebufferColorSampleCounts;
    d.sampledImageColorSampleCounts = l.sampledImageColorSampleCounts;
    d.maxSampleCount                = MaxSampleCountFromFlags(l.framebufferColorSampleCounts);
    d.maxSamplerAnisotropy          = l.maxSamplerAnisotropy;
    d.maxSamplerLodBias             = l.maxSamplerLodBias;
    d.maxPointSize                  = l.pointSizeRange[1];
    d.timestampPeriod               = l.timestampPeriod;
    d.valid = 1;
    if (d.maxSampleCount == 0) d.maxSampleCount = 1;
}

void FillDeviceInfo(void)
{
    VkPhysicalDeviceProperties props = {};
    g_api.GetPhysicalDeviceProperties(g.physicalDevice, &props);

    VK8_DeviceInfo& d = g.deviceInfo;
    std::memset(&d, 0, sizeof(d));

    d.apiVersion    = props.apiVersion;
    d.driverVersion = props.driverVersion;
    d.vendorID      = props.vendorID;
    d.deviceID      = props.deviceID;
    d.deviceType    = (unsigned)props.deviceType;

    CopyStr(d.deviceName, sizeof(d.deviceName), props.deviceName);

    CopyStr(g.driverName, sizeof(g.driverName), "Vulkan");
    CopyStr(d.driverName, sizeof(d.driverName), g.driverName);

    d.limitsValid = ValidateLimits(props) ? 1u : 0u;

    FillLimits(d, props.limits);

    g.maxSampleCount = d.maxSampleCount ? d.maxSampleCount : 1u;
}

// ---------------------------------------------------------------------------
// Device info without a device.
//
// DX8Wrapper::Create_Device() calls IDirect3D8::GetDeviceCaps for the caps
// *before* it calls CreateDevice, and CreateDevice is what triggers VK8_Init.
// Reporting limits only once a swapchain exists would make every limits-derived
// capability - MaxAnisotropy, MaxTextureWidth, the texture-stage counts -
// silently fall back to conservative defaults, which is exactly how
// anisotropic filtering ends up disabled.  None of that needs a surface or a
// logical device: a throwaway instance is enough to enumerate physical devices
// and read their properties.
// ---------------------------------------------------------------------------
const unsigned kMaxProbeDevices = 16;

int ProbeDeviceInfoImpl(VK8_DeviceInfo* out)
{
    if (g.deviceInfo.valid) { *out = g.deviceInfo; return 1; }

    static VK8_DeviceInfo cached = {};
    static int cachedOk = 0;
    if (cachedOk) { *out = cached; return 1; }

    if (!EnsureLoader()) return 0;

    VkApplicationInfo app = {};
    app.sType            = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "GeneralsMD Vulkan probe";
    app.apiVersion       = VK_API_VERSION_1_0;

    VkInstanceCreateInfo ici = {};
    ici.sType            = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    // Deliberately no enabled extensions: device enumeration and properties need
    // no surface support.

    VkInstance inst = VK_NULL_HANDLE;
    if (g_api.CreateInstance(&ici, nullptr, &inst) != VK_SUCCESS || !inst) return 0;

    PFN_vkDestroyInstance destroyInstance = nullptr;
    if (!GIP(inst, "vkDestroyInstance", destroyInstance)) return 0;

    PFN_vkEnumeratePhysicalDevices    enumDevs = nullptr;
    PFN_vkGetPhysicalDeviceProperties getProps = nullptr;
    int ok = 0;

    if (GIP(inst, "vkEnumeratePhysicalDevices", enumDevs) &&
        GIP(inst, "vkGetPhysicalDeviceProperties", getProps))
    {
        uint32_t count = 0;
        if (enumDevs(inst, &count, nullptr) == VK_SUCCESS && count) {
            if (count > kMaxProbeDevices) count = kMaxProbeDevices;
            VkPhysicalDevice devs[kMaxProbeDevices] = {};
            uint32_t got = count;
            if (enumDevs(inst, &got, devs) == VK_SUCCESS) {
                // Same preference as PickPhysicalDevice minus the surface test
                // we cannot run here: a discrete GPU wins over an integrated one.
                VkPhysicalDevice best = VK_NULL_HANDLE;
                int bestScore = -1;
                for (uint32_t i = 0; i < got; ++i) {
                    VkPhysicalDeviceProperties p = {};
                    getProps(devs[i], &p);
                    const int score = ScoreDeviceType(p.deviceType);
                    if (score > bestScore) { bestScore = score; best = devs[i]; }
                }
                if (best) {
                    VkPhysicalDeviceProperties p = {};
                    getProps(best, &p);
                    std::memset(&cached, 0, sizeof(cached));
                    cached.apiVersion    = p.apiVersion;
                    cached.driverVersion = p.driverVersion;
                    cached.vendorID      = p.vendorID;
                    cached.deviceID      = p.deviceID;
                    cached.deviceType    = (unsigned)p.deviceType;
                    CopyStr(cached.deviceName, sizeof(cached.deviceName), p.deviceName);
                    CopyStr(cached.driverName, sizeof(cached.driverName), "Vulkan");
                    cached.limitsValid = ValidateLimits(p) ? 1u : 0u;
                    FillLimits(cached, p.limits);
                    cached.valid = 0;   // advisory only: no live device yet
                    ok = 1;
                }
            }
        }
    }

    destroyInstance(inst, nullptr);
    if (!ok) return 0;

    Trace("probe: device info for \"%s\" (%u bytes of limits)", cached.deviceName, (unsigned)sizeof(VkPhysicalDeviceLimits));
    cachedOk = 1;
    *out = cached;
    return 1;
}

} // anonymous namespace

// Leaf wrapper so the __try below needs no object unwinding (C2712).
extern "C" int VK8_ProbeDeviceInfo(VK8_DeviceInfo* out)
{
    if (!out) return 0;
    VK8_SEH_TRY {
        return ProbeDeviceInfoImpl(out);
    }
    VK8_SEH_EXCEPT("VK8_ProbeDeviceInfo") {
        return 0;
    }
}

namespace {

bool CreateLogicalDevice(void)
{
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo qci = {};
    qci.sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = g.queueFamily;
    qci.queueCount       = 1;
    qci.pQueuePriorities = &priority;

    VkDeviceCreateInfo dci = {};
    dci.sType                   = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount    = 1;
    dci.pQueueCreateInfos       = &qci;
    dci.enabledExtensionCount   = (uint32_t)(sizeof(kDeviceExtensions) / sizeof(kDeviceExtensions[0]));
    dci.ppEnabledExtensionNames = kDeviceExtensions;

    if (g_api.CreateDevice(g.physicalDevice, &dci, nullptr, &g.device) != VK_SUCCESS) {
        SetError("vkCreateDevice failed");
        return false;
    }
    Trace("      6.2 vkCreateDevice returned");

    if (!ResolveDeviceFunctions(g.device)) {
        SetError("failed to resolve required device-level entry points");
        return false;
    }
    Trace("      6.3 device entry points resolved");
    return true;
}

// Resolve every device-level entry point we use.  Kept right after the device
// is created so a missing symbol fails the bring-up instead of crashing later.
bool ResolveDeviceFunctions(VkDevice device)
{
    bool ok = true;
    ok &= GDP(device, "vkDestroyDevice",          g_api.DestroyDevice);
    ok &= GDP(device, "vkGetDeviceQueue",         g_api.GetDeviceQueue);
    ok &= GDP(device, "vkCreateImageView",        g_api.CreateImageView);
    ok &= GDP(device, "vkDestroyImageView",       g_api.DestroyImageView);
    ok &= GDP(device, "vkCreateRenderPass",       g_api.CreateRenderPass);
    ok &= GDP(device, "vkDestroyRenderPass",      g_api.DestroyRenderPass);
    ok &= GDP(device, "vkCreateFramebuffer",      g_api.CreateFramebuffer);
    ok &= GDP(device, "vkDestroyFramebuffer",     g_api.DestroyFramebuffer);
    ok &= GDP(device, "vkCreateCommandPool",      g_api.CreateCommandPool);
    ok &= GDP(device, "vkDestroyCommandPool",     g_api.DestroyCommandPool);
    ok &= GDP(device, "vkAllocateCommandBuffers", g_api.AllocateCommandBuffers);
    ok &= GDP(device, "vkBeginCommandBuffer",     g_api.BeginCommandBuffer);
    ok &= GDP(device, "vkEndCommandBuffer",       g_api.EndCommandBuffer);
    ok &= GDP(device, "vkCmdBeginRenderPass",     g_api.CmdBeginRenderPass);
    ok &= GDP(device, "vkCmdEndRenderPass",       g_api.CmdEndRenderPass);
    ok &= GDP(device, "vkCreateSemaphore",        g_api.CreateSemaphore);
    ok &= GDP(device, "vkDestroySemaphore",       g_api.DestroySemaphore);
    ok &= GDP(device, "vkCreateFence",            g_api.CreateFence);
    ok &= GDP(device, "vkDestroyFence",           g_api.DestroyFence);
    ok &= GDP(device, "vkWaitForFences",          g_api.WaitForFences);
    ok &= GDP(device, "vkResetFences",            g_api.ResetFences);
    ok &= GDP(device, "vkQueueSubmit",            g_api.QueueSubmit);
    ok &= GDP(device, "vkQueueWaitIdle",          g_api.QueueWaitIdle);
    ok &= GDP(device, "vkResetCommandBuffer",     g_api.ResetCommandBuffer);
    ok &= GDP(device, "vkCreateBuffer",           g_api.CreateBuffer);
    ok &= GDP(device, "vkDestroyBuffer",          g_api.DestroyBuffer);
    ok &= GDP(device, "vkGetBufferMemoryRequirements", g_api.GetBufferMemoryRequirements);
    ok &= GDP(device, "vkAllocateMemory",         g_api.AllocateMemory);
    ok &= GDP(device, "vkFreeMemory",             g_api.FreeMemory);
    ok &= GDP(device, "vkBindBufferMemory",       g_api.BindBufferMemory);
    ok &= GDP(device, "vkMapMemory",              g_api.MapMemory);
    ok &= GDP(device, "vkUnmapMemory",            g_api.UnmapMemory);
    ok &= GDP(device, "vkCreateShaderModule",     g_api.CreateShaderModule);
    ok &= GDP(device, "vkDestroyShaderModule",    g_api.DestroyShaderModule);
    ok &= GDP(device, "vkCreatePipelineLayout",   g_api.CreatePipelineLayout);
    ok &= GDP(device, "vkDestroyPipelineLayout",  g_api.DestroyPipelineLayout);
    ok &= GDP(device, "vkCreateGraphicsPipelines", g_api.CreateGraphicsPipelines);
    ok &= GDP(device, "vkDestroyPipeline",        g_api.DestroyPipeline);
    ok &= GDP(device, "vkCmdBindPipeline",        g_api.CmdBindPipeline);
    ok &= GDP(device, "vkCmdBindVertexBuffers",   g_api.CmdBindVertexBuffers);
    ok &= GDP(device, "vkCmdBindIndexBuffer",     g_api.CmdBindIndexBuffer);
    ok &= GDP(device, "vkCmdDraw",                g_api.CmdDraw);
    ok &= GDP(device, "vkCmdDrawIndexed",         g_api.CmdDrawIndexed);
    ok &= GDP(device, "vkCmdPushConstants",       g_api.CmdPushConstants);
    ok &= GDP(device, "vkCmdSetViewport",         g_api.CmdSetViewport);
    ok &= GDP(device, "vkCmdSetScissor",          g_api.CmdSetScissor);
    ok &= GDP(device, "vkCmdClearAttachments",    g_api.CmdClearAttachments);
    ok &= GDP(device, "vkCmdPipelineBarrier",     g_api.CmdPipelineBarrier);
    ok &= GDP(device, "vkCmdCopyImageToBuffer",   g_api.CmdCopyImageToBuffer);
    return ok;
}

// ---------------------------------------------------------------------------
// swapchain
// ---------------------------------------------------------------------------
void DestroyPipelines(void);

void DestroySwapchainResources(void)
{
    if (g.device == VK_NULL_HANDLE) return;

    // Pipelines are built against the render pass, which goes away below.
    DestroyPipelines();

    if (g.imageAvailable != VK_NULL_HANDLE) {
        g_api.DestroySemaphore(g.device, g.imageAvailable, nullptr);
        g.imageAvailable = VK_NULL_HANDLE;
    }
    for (unsigned i = 0; i < g.imageCount && i < Vk8State::kMaxImages; ++i) {
        if (g.renderFinished[i] != VK_NULL_HANDLE) {
            g_api.DestroySemaphore(g.device, g.renderFinished[i], nullptr);
            g.renderFinished[i] = VK_NULL_HANDLE;
        }
        if (g.framebuffers[i] != VK_NULL_HANDLE) {
            g_api.DestroyFramebuffer(g.device, g.framebuffers[i], nullptr);
            g.framebuffers[i] = VK_NULL_HANDLE;
        }
        if (g.views[i] != VK_NULL_HANDLE) {
            g_api.DestroyImageView(g.device, g.views[i], nullptr);
            g.views[i] = VK_NULL_HANDLE;
        }
        g.images[i] = VK_NULL_HANDLE;
    }
    if (g.renderPass != VK_NULL_HANDLE) {
        g_api.DestroyRenderPass(g.device, g.renderPass, nullptr);
        g.renderPass = VK_NULL_HANDLE;
    }
    if (g.swapchain != VK_NULL_HANDLE) {
        g_api.DestroySwapchainKHR(g.device, g.swapchain, nullptr);
        g.swapchain = VK_NULL_HANDLE;
    }
    g.imageCount = 0;
}

bool CreateSwapchain(VkSwapchainKHR oldSwapchain)
{
    VkSurfaceCapabilitiesKHR caps = {};
    if (g_api.GetPhysicalDeviceSurfaceCapabilitiesKHR(g.physicalDevice, g.surface, &caps) != VK_SUCCESS) {
        SetError("vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed");
        return false;
    }

    // --- format -----------------------------------------------------------
    uint32_t formatCount = 0;
    VkFormat chosenFormat = g.swapchainFormat;
    if (g_api.GetPhysicalDeviceSurfaceFormatsKHR(g.physicalDevice, g.surface, &formatCount, nullptr) == VK_SUCCESS && formatCount > 0) {
        VkSurfaceFormatKHR* formats = static_cast<VkSurfaceFormatKHR*>(std::malloc(sizeof(VkSurfaceFormatKHR) * formatCount));
        if (formats) {
            if (g_api.GetPhysicalDeviceSurfaceFormatsKHR(g.physicalDevice, g.surface, &formatCount, formats) == VK_SUCCESS) {
                VkFormat wanted[3] = { VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_UNORM };
                if (g.formatHint == VK8_FORMAT_RGBA8)      wanted[0] = VK_FORMAT_R8G8B8A8_UNORM;
                if (g.formatHint == VK8_FORMAT_BGRA8_SRGB) wanted[0] = VK_FORMAT_B8G8R8A8_SRGB;
                if (g.formatHint == VK8_FORMAT_RGBA8_SRGB) wanted[0] = VK_FORMAT_R8G8B8A8_SRGB;

                bool picked = false;
                for (int w = 0; w < 3 && !picked; ++w) {
                    for (uint32_t i = 0; i < formatCount; ++i) {
                        if (formats[i].format == wanted[w]) { chosenFormat = formats[i].format; picked = true; break; }
                    }
                }
                // A single UNDEFINED entry means "any format you like".
                if (!picked && formatCount == 1 && formats[0].format == VK_FORMAT_UNDEFINED) {
                    chosenFormat = VK_FORMAT_B8G8R8A8_UNORM;
                    picked = true;
                }
                if (!picked) chosenFormat = formats[0].format;
            }
            std::free(formats);
        }
    }
    if (chosenFormat == VK_FORMAT_UNDEFINED) chosenFormat = VK_FORMAT_B8G8R8A8_UNORM;
    g.swapchainFormat = chosenFormat;

    // --- present mode -----------------------------------------------------
    VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;   // always supported
    uint32_t modeCount = 0;
    if (g_api.GetPhysicalDeviceSurfacePresentModesKHR(g.physicalDevice, g.surface, &modeCount, nullptr) == VK_SUCCESS && modeCount > 0) {
        VkPresentModeKHR* modes = static_cast<VkPresentModeKHR*>(std::malloc(sizeof(VkPresentModeKHR) * modeCount));
        if (modes) {
            if (g_api.GetPhysicalDeviceSurfacePresentModesKHR(g.physicalDevice, g.surface, &modeCount, modes) == VK_SUCCESS) {
                bool hasFifo = false;
                for (uint32_t i = 0; i < modeCount; ++i) if (modes[i] == VK_PRESENT_MODE_FIFO_KHR) hasFifo = true;
                if (!hasFifo) presentMode = modes[0];
            }
            std::free(modes);
        }
    }

    // --- extent -----------------------------------------------------------
    VkExtent2D extent = { 0, 0 };
    if (caps.currentExtent.width != UINT32_MAX && caps.currentExtent.width != 0) {
        extent = caps.currentExtent;
    } else {
        extent.width  = g.reqWidth  ? g.reqWidth  : 800;
        extent.height = g.reqHeight ? g.reqHeight : 600;
        if (extent.width  < caps.minImageExtent.width)  extent.width  = caps.minImageExtent.width;
        if (extent.height < caps.minImageExtent.height) extent.height = caps.minImageExtent.height;
        if (extent.width  > caps.maxImageExtent.width)  extent.width  = caps.maxImageExtent.width;
        if (extent.height > caps.maxImageExtent.height) extent.height = caps.maxImageExtent.height;
    }

    uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount) imageCount = caps.maxImageCount;
    if (imageCount > Vk8State::kMaxImages) imageCount = Vk8State::kMaxImages;

    // compositeAlpha must be exactly one bit the surface supports.
    VkCompositeAlphaFlagBitsKHR composite = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    const VkCompositeAlphaFlagBitsKHR alphaOrder[] = {
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
    };
    for (VkCompositeAlphaFlagBitsKHR bit : alphaOrder) {
        if (caps.supportedCompositeAlpha & bit) { composite = bit; break; }
    }

    VkSurfaceTransformFlagBitsKHR preTransform = caps.currentTransform
        ? caps.currentTransform : VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;

    VkSwapchainCreateInfoKHR sci = {};
    sci.sType            = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sci.surface          = g.surface;
    sci.minImageCount    = imageCount;
    sci.imageFormat      = chosenFormat;
    sci.imageColorSpace  = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    sci.imageExtent      = extent;
    sci.imageArrayLayers = 1;
    sci.imageUsage       = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    // Readback (frame capture) copies out of the swapchain image; ask for it
    // only where the surface allows it.
    g.swapchainCanCopy = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
    if (g.swapchainCanCopy) sci.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform     = preTransform;
    sci.compositeAlpha   = composite;
    sci.presentMode      = presentMode;
    sci.clipped          = VK_TRUE;
    sci.oldSwapchain     = oldSwapchain;

    if (g_api.CreateSwapchainKHR(g.device, &sci, nullptr, &g.swapchain) != VK_SUCCESS) {
        SetError("vkCreateSwapchainKHR failed (%ux%u fmt=%d)", extent.width, extent.height, (int)chosenFormat);
        g.swapchain = VK_NULL_HANDLE;
        return false;
    }
    g.extent = extent;

    // --- images + views ---------------------------------------------------
    uint32_t count = 0;
    if (g_api.GetSwapchainImagesKHR(g.device, g.swapchain, &count, nullptr) != VK_SUCCESS || count == 0) {
        SetError("vkGetSwapchainImagesKHR failed");
        return false;
    }
    if (count > Vk8State::kMaxImages) count = Vk8State::kMaxImages;
    g.imageCount = count;
    if (g_api.GetSwapchainImagesKHR(g.device, g.swapchain, &count, g.images) != VK_SUCCESS) {
        SetError("vkGetSwapchainImagesKHR (2nd) failed");
        return false;
    }

    for (unsigned i = 0; i < g.imageCount; ++i) {
        VkImageViewCreateInfo vci = {};
        vci.sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vci.image    = g.images[i];
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vci.format   = chosenFormat;
        vci.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
        vci.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
        vci.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
        vci.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
        vci.subresourceRange.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
        vci.subresourceRange.baseMipLevel   = 0;
        vci.subresourceRange.levelCount     = 1;
        vci.subresourceRange.baseArrayLayer = 0;
        vci.subresourceRange.layerCount     = 1;

        if (g_api.CreateImageView(g.device, &vci, nullptr, &g.views[i]) != VK_SUCCESS) {
            SetError("vkCreateImageView failed for image %u", i);
            return false;
        }
    }

    // --- render pass ------------------------------------------------------
    if (g.renderPass == VK_NULL_HANDLE) {
        VkAttachmentDescription color = {};
        color.format         = chosenFormat;
        color.samples        = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp         = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp        = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout  = VK_IMAGE_LAYOUT_UNDEFINED;
        color.finalLayout    = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference colorRef = {};
        colorRef.attachment = 0;
        colorRef.layout     = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        VkSubpassDescription subpass = {};
        subpass.pipelineBindPoint    = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments    = &colorRef;

        VkSubpassDependency deps[2] = {};
        deps[0].srcSubpass      = 0;
        deps[0].dstSubpass      = VK_SUBPASS_EXTERNAL;
        deps[0].srcStageMask    = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[0].dstStageMask    = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
        deps[0].srcAccessMask   = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[0].dstAccessMask   = VK_ACCESS_MEMORY_READ_BIT;
        deps[0].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

        deps[1].srcSubpass      = VK_SUBPASS_EXTERNAL;
        deps[1].dstSubpass      = 0;
        deps[1].srcStageMask    = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[1].dstStageMask    = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[1].srcAccessMask   = 0;
        deps[1].dstAccessMask   = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[1].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

        VkRenderPassCreateInfo rpci = {};
        rpci.sType           = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments    = &color;
        rpci.subpassCount    = 1;
        rpci.pSubpasses      = &subpass;
        rpci.dependencyCount = 2;
        rpci.pDependencies   = deps;

        if (g_api.CreateRenderPass(g.device, &rpci, nullptr, &g.renderPass) != VK_SUCCESS) {
            SetError("vkCreateRenderPass failed");
            return false;
        }
    }

    // --- framebuffers -----------------------------------------------------
    for (unsigned i = 0; i < g.imageCount; ++i) {
        VkFramebufferCreateInfo fci = {};
        fci.sType           = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fci.renderPass      = g.renderPass;
        fci.attachmentCount = 1;
        fci.pAttachments    = &g.views[i];
        fci.width           = extent.width;
        fci.height          = extent.height;
        fci.layers          = 1;

        if (g_api.CreateFramebuffer(g.device, &fci, nullptr, &g.framebuffers[i]) != VK_SUCCESS) {
            SetError("vkCreateFramebuffer failed for image %u", i);
            return false;
        }
    }

    // --- command buffers --------------------------------------------------
    // The pool owns one primary buffer per swapchain image.  If a recreate
    // changed the image count we rebuild the pool so the new count is covered.
    if (g.commandPool == VK_NULL_HANDLE || g.allocatedCommandBuffers < g.imageCount) {
        if (g.commandPool != VK_NULL_HANDLE) {
            g_api.DestroyCommandPool(g.device, g.commandPool, nullptr);
            g.commandPool = VK_NULL_HANDLE;
            for (unsigned i = 0; i < Vk8State::kMaxImages; ++i) g.commandBuffers[i] = VK_NULL_HANDLE;
            g.allocatedCommandBuffers = 0;
        }

        VkCommandPoolCreateInfo pci = {};
        pci.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pci.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pci.queueFamilyIndex = g.queueFamily;
        if (g_api.CreateCommandPool(g.device, &pci, nullptr, &g.commandPool) != VK_SUCCESS) {
            SetError("vkCreateCommandPool failed");
            return false;
        }

        VkCommandBufferAllocateInfo aci = {};
        aci.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        aci.commandPool        = g.commandPool;
        aci.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        aci.commandBufferCount = g.imageCount;
        if (g_api.AllocateCommandBuffers(g.device, &aci, g.commandBuffers) != VK_SUCCESS) {
            SetError("vkAllocateCommandBuffers failed");
            return false;
        }
        g.allocatedCommandBuffers = g.imageCount;
    }

    // --- synchronisation --------------------------------------------------
    if (g.imageAvailable == VK_NULL_HANDLE) {
        VkSemaphoreCreateInfo si = {};
        si.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (g_api.CreateSemaphore(g.device, &si, nullptr, &g.imageAvailable) != VK_SUCCESS) {
            SetError("vkCreateSemaphore(imageAvailable) failed");
            return false;
        }
    }
    for (unsigned i = 0; i < g.imageCount; ++i) {
        if (g.renderFinished[i] != VK_NULL_HANDLE) continue;
        VkSemaphoreCreateInfo si = {};
        si.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (g_api.CreateSemaphore(g.device, &si, nullptr, &g.renderFinished[i]) != VK_SUCCESS) {
            SetError("vkCreateSemaphore(renderFinished %u) failed", i);
            return false;
        }
    }

    Trace("  swapchain: %ux%u fmt=%d presentMode=%d images=%u",
          extent.width, extent.height, (int)chosenFormat, (int)presentMode, g.imageCount);
    return true;
}

bool RecreateSwapchain(void)
{
    if (g.device == VK_NULL_HANDLE) return false;

    g_api.DeviceWaitIdle(g.device);

    VkSwapchainKHR old = g.swapchain;
    g.swapchain = VK_NULL_HANDLE;
    DestroySwapchainResources();

    const bool ok = CreateSwapchain(old);
    if (old != VK_NULL_HANDLE) {
        g_api.DestroySwapchainKHR(g.device, old, nullptr);
    }

    ++g.recreateCount;
    Trace("  swapchain recreated (reason #%u) -> %s", g.recreateCount, ok ? "ok" : "FAILED");
    return ok;
}

// ---------------------------------------------------------------------------
// draw resources: shaders, pipeline layout, pipeline cache, upload ring
// ---------------------------------------------------------------------------
// Must match the push_constant block in shaders/ff_basic.vert.
struct PushConstants {
    float    wvp[16];
    float    viewport[4];   // x, y, 2/width, 2/height
    float    depth[4];      // MinZ, 1/(MaxZ-MinZ)
    uint32_t flags[4];      // pre-transformed, has diffuse
};
static_assert(sizeof(PushConstants) == 112, "push constants must match ff_basic.vert");

// Per-frame upload space for vertex and index data.  One frame is in flight,
// so the whole ring is free again once the previous frame's fence signalled.
const VkDeviceSize kRingSize = 32ull * 1024ull * 1024ull;

VkDeviceSize AlignUp(VkDeviceSize v, VkDeviceSize a) { return (v + a - 1) & ~(a - 1); }

int FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags want)
{
    for (uint32_t i = 0; i < g.memProps.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) && (g.memProps.memoryTypes[i].propertyFlags & want) == want) {
            return (int)i;
        }
    }
    return -1;
}

void DestroyHostBuffer(VkBuffer& buffer, VkDeviceMemory& memory)
{
    // vkFreeMemory implicitly unmaps.
    if (buffer != VK_NULL_HANDLE) { g_api.DestroyBuffer(g.device, buffer, nullptr); buffer = VK_NULL_HANDLE; }
    if (memory != VK_NULL_HANDLE) { g_api.FreeMemory(g.device, memory, nullptr); memory = VK_NULL_HANDLE; }
}

// A buffer in host-visible, host-coherent memory, persistently mapped.
bool CreateHostBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                      VkBuffer* buffer, VkDeviceMemory* memory, void** mapped)
{
    VkBufferCreateInfo bci = {};
    bci.sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size        = size;
    bci.usage       = usage;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (g_api.CreateBuffer(g.device, &bci, nullptr, buffer) != VK_SUCCESS) {
        *buffer = VK_NULL_HANDLE;
        SetError("vkCreateBuffer failed (%llu bytes)", (unsigned long long)size);
        return false;
    }

    VkMemoryRequirements req = {};
    g_api.GetBufferMemoryRequirements(g.device, *buffer, &req);
    const int type = FindMemoryType(req.memoryTypeBits,
                                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (type < 0) {
        SetError("no host-visible coherent memory type for a %llu byte buffer", (unsigned long long)size);
        g_api.DestroyBuffer(g.device, *buffer, nullptr);
        *buffer = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryAllocateInfo mai = {};
    mai.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize  = req.size;
    mai.memoryTypeIndex = (uint32_t)type;
    *memory = VK_NULL_HANDLE;
    if (g_api.AllocateMemory(g.device, &mai, nullptr, memory) != VK_SUCCESS ||
        g_api.BindBufferMemory(g.device, *buffer, *memory, 0) != VK_SUCCESS ||
        g_api.MapMemory(g.device, *memory, 0, VK_WHOLE_SIZE, 0, mapped) != VK_SUCCESS) {
        SetError("allocating/mapping a %llu byte host buffer failed", (unsigned long long)size);
        DestroyHostBuffer(*buffer, *memory);
        return false;
    }
    return true;
}

bool CreateShader(const uint32_t* code, size_t bytes, VkShaderModule* out)
{
    VkShaderModuleCreateInfo smci = {};
    smci.sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smci.codeSize = bytes;
    smci.pCode    = code;
    return g_api.CreateShaderModule(g.device, &smci, nullptr, out) == VK_SUCCESS;
}

void DestroyPipelines(void)
{
    if (g.device != VK_NULL_HANDLE && g_api.DestroyPipeline) {
        for (const Vk8State::PipelineEntry& e : g.pipelines) {
            g_api.DestroyPipeline(g.device, e.pipeline, nullptr);
        }
    }
    g.pipelines.clear();
    g.boundPipeline = VK_NULL_HANDLE;
}

bool InitDrawResources(void)
{
    g_api.GetPhysicalDeviceMemoryProperties(g.physicalDevice, &g.memProps);

    if (!CreateShader(kVk8_ff_basic_vert, sizeof(kVk8_ff_basic_vert), &g.vertShader) ||
        !CreateShader(kVk8_ff_basic_frag, sizeof(kVk8_ff_basic_frag), &g.fragShader)) {
        SetError("vkCreateShaderModule failed");
        return false;
    }

    VkPushConstantRange range = {};
    range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    range.offset     = 0;
    range.size       = sizeof(PushConstants);

    VkPipelineLayoutCreateInfo plci = {};
    plci.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plci.pushConstantRangeCount = 1;
    plci.pPushConstantRanges    = &range;
    if (g_api.CreatePipelineLayout(g.device, &plci, nullptr, &g.pipelineLayout) != VK_SUCCESS) {
        SetError("vkCreatePipelineLayout failed");
        return false;
    }

    void* mapped = nullptr;
    if (!CreateHostBuffer(kRingSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                          &g.ring, &g.ringMemory, &mapped)) {
        return false;
    }
    g.ringPtr  = static_cast<unsigned char*>(mapped);
    g.ringSize = kRingSize;
    g.ringUsed = 0;
    Trace("  draw resources ready (upload ring %u MB)", (unsigned)(kRingSize >> 20));
    return true;
}

void DestroyDrawResources(void)
{
    if (g.device == VK_NULL_HANDLE) return;
    DestroyPipelines();
    if (g.pipelineLayout != VK_NULL_HANDLE && g_api.DestroyPipelineLayout) {
        g_api.DestroyPipelineLayout(g.device, g.pipelineLayout, nullptr);
        g.pipelineLayout = VK_NULL_HANDLE;
    }
    if (g_api.DestroyShaderModule) {
        if (g.vertShader != VK_NULL_HANDLE) { g_api.DestroyShaderModule(g.device, g.vertShader, nullptr); g.vertShader = VK_NULL_HANDLE; }
        if (g.fragShader != VK_NULL_HANDLE) { g_api.DestroyShaderModule(g.device, g.fragShader, nullptr); g.fragShader = VK_NULL_HANDLE; }
    }
    if (g_api.DestroyBuffer && g_api.FreeMemory) {
        DestroyHostBuffer(g.ring, g.ringMemory);
        DestroyHostBuffer(g.captureBuffer, g.captureMemory);
    }
    g.ringPtr = nullptr;
    g.ringSize = g.ringUsed = 0;
    g.captureBufferSize = 0;
    g.captureMapped = nullptr;
}

// Everything that selects a distinct VkPipeline, packed into one integer.
uint64_t PipelineKey(const VK8_DrawCall& c)
{
    const bool diffuse = c.layout.diffuseOffset >= 0;
    uint64_t key = 0;
    key |= (uint64_t)(c.layout.stride & 0xFFFFu);
    key |= (uint64_t)(c.layout.positionType & 1u) << 16;
    key |= (uint64_t)(diffuse ? 1u : 0u) << 17;
    key |= (uint64_t)(diffuse ? ((unsigned)c.layout.diffuseOffset & 0xFFFFu) : 0u) << 18;
    key |= (uint64_t)(c.topology & 7u) << 34;
    key |= (uint64_t)(c.cullMode & 3u) << 37;
    return key;
}

VkPrimitiveTopology ToVkTopology(unsigned t)
{
    switch (t) {
        case VK8_TOPOLOGY_POINT_LIST:     return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
        case VK8_TOPOLOGY_LINE_LIST:      return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
        case VK8_TOPOLOGY_LINE_STRIP:     return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
        case VK8_TOPOLOGY_TRIANGLE_STRIP: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
        case VK8_TOPOLOGY_TRIANGLE_FAN:   return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;
        case VK8_TOPOLOGY_TRIANGLE_LIST:
        default:                          return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    }
}

VkPipeline CreatePipeline(const VK8_DrawCall& c)
{
    const bool rhw     = c.layout.positionType == VK8_POSITION_XYZRHW;
    const bool diffuse = c.layout.diffuseOffset >= 0;

    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = g.vertShader;
    stages[0].pName  = "main";
    stages[1].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = g.fragShader;
    stages[1].pName  = "main";

    VkVertexInputBindingDescription binding = {};
    binding.binding   = 0;
    binding.stride    = c.layout.stride;
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    // The shader always declares both inputs; a vertex format without diffuse
    // feeds location 1 a harmless 4-byte read at offset 0 and the push
    // constants tell the shader to ignore it.
    VkVertexInputAttributeDescription attrs[2] = {};
    attrs[0].location = 0;
    attrs[0].binding  = 0;
    attrs[0].format   = rhw ? VK_FORMAT_R32G32B32A32_SFLOAT : VK_FORMAT_R32G32B32_SFLOAT;
    attrs[0].offset   = 0;
    attrs[1].location = 1;
    attrs[1].binding  = 0;
    attrs[1].format   = diffuse ? VK_FORMAT_B8G8R8A8_UNORM : VK_FORMAT_R32_SFLOAT;
    attrs[1].offset   = diffuse ? (uint32_t)c.layout.diffuseOffset : 0u;

    VkPipelineVertexInputStateCreateInfo vi = {};
    vi.sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi.vertexBindingDescriptionCount   = 1;
    vi.pVertexBindingDescriptions      = &binding;
    vi.vertexAttributeDescriptionCount = 2;
    vi.pVertexAttributeDescriptions    = attrs;

    VkPipelineInputAssemblyStateCreateInfo ia = {};
    ia.sType    = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = ToVkTopology(c.topology);

    VkPipelineViewportStateCreateInfo vps = {};
    vps.sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vps.viewportCount = 1;
    vps.scissorCount  = 1;

    // The vertex shader flips Y so the image lands the way D3D8 draws it, which
    // keeps on-screen winding identical to D3D8's.  D3D8's front face is
    // clockwise; D3DCULL_CCW therefore removes back faces.
    VkPipelineRasterizationStateCreateInfo rs = {};
    rs.sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.frontFace   = VK_FRONT_FACE_CLOCKWISE;
    rs.cullMode    = c.cullMode == VK8_CULL_CCW ? VK_CULL_MODE_BACK_BIT
                   : c.cullMode == VK8_CULL_CW  ? VK_CULL_MODE_FRONT_BIT
                   :                              VK_CULL_MODE_NONE;
    rs.lineWidth   = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms = {};
    ms.sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState blend = {};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT
                         | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    VkPipelineColorBlendStateCreateInfo cb = {};
    cb.sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments    = &blend;

    const VkDynamicState dynamics[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo ds = {};
    ds.sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    ds.dynamicStateCount = 2;
    ds.pDynamicStates    = dynamics;

    VkGraphicsPipelineCreateInfo gpci = {};
    gpci.sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gpci.stageCount          = 2;
    gpci.pStages             = stages;
    gpci.pVertexInputState   = &vi;
    gpci.pInputAssemblyState = &ia;
    gpci.pViewportState      = &vps;
    gpci.pRasterizationState = &rs;
    gpci.pMultisampleState   = &ms;
    gpci.pColorBlendState    = &cb;
    gpci.pDynamicState       = &ds;
    gpci.layout              = g.pipelineLayout;
    gpci.renderPass          = g.renderPass;
    gpci.subpass             = 0;

    VkPipeline pipeline = VK_NULL_HANDLE;
    if (g_api.CreateGraphicsPipelines(g.device, VK_NULL_HANDLE, 1, &gpci, nullptr, &pipeline) != VK_SUCCESS) {
        SetError("vkCreateGraphicsPipelines failed (stride %u rhw %d diffuse %d topology %u)",
                 c.layout.stride, rhw ? 1 : 0, diffuse ? 1 : 0, c.topology);
        return VK_NULL_HANDLE;
    }
    Trace("  pipeline #%u: stride %u rhw %d diffuse@%d topology %u cull %u",
          (unsigned)g.pipelines.size() + 1, c.layout.stride, rhw ? 1 : 0,
          c.layout.diffuseOffset, c.topology, c.cullMode);
    return pipeline;
}

VkPipeline GetPipeline(const VK8_DrawCall& c)
{
    const uint64_t key = PipelineKey(c);
    for (const Vk8State::PipelineEntry& e : g.pipelines) {
        if (e.key == key) return e.pipeline;
    }
    VkPipeline p = CreatePipeline(c);
    if (p != VK_NULL_HANDLE) g.pipelines.push_back({ key, p });
    return p;
}

// ---------------------------------------------------------------------------
// frame
// ---------------------------------------------------------------------------
// Opens the frame if it is not open yet: waits for the previous frame, acquires
// a swapchain image and starts the render pass (whose load op clears to the
// current clear colour).
bool BeginFrame(void)
{
    if (!g.ready) return false;
    if (g.frameOpen) return true;

    VkResult vr = g_api.WaitForFences(g.device, 1, &g.inFlight, VK_TRUE, 1000000000ull /* 1s in ns */);
    if (vr != VK_SUCCESS) {
        SetError("vkWaitForFences -> %d (device lost?)", (int)vr);
        ++g.acquireFails;
        return false;
    }

    uint32_t imageIndex = 0;
    vr = g_api.AcquireNextImageKHR(g.device, g.swapchain, 1000000000ull, g.imageAvailable, VK_NULL_HANDLE, &imageIndex);
    if (vr == VK_ERROR_OUT_OF_DATE_KHR || vr == VK_ERROR_SURFACE_LOST_KHR) {
        ++g.acquireFails;
        RecreateSwapchain();
        return false;
    }
    if (vr != VK_SUCCESS && vr != VK_SUBOPTIMAL_KHR) {
        ++g.acquireFails;
        SetError("vkAcquireNextImageKHR -> %d", (int)vr);
        return false;
    }
    if (imageIndex >= g.imageCount) {
        ++g.acquireFails;
        SetError("acquired image index %u out of range (%u)", imageIndex, g.imageCount);
        return false;
    }

    g_api.ResetFences(g.device, 1, &g.inFlight);

    VkCommandBuffer cmd = g.commandBuffers[imageIndex];
    g_api.ResetCommandBuffer(cmd, 0);

    VkCommandBufferBeginInfo bi = {};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (g_api.BeginCommandBuffer(cmd, &bi) != VK_SUCCESS) {
        SetError("vkBeginCommandBuffer failed");
        return false;
    }

    VkRenderPassBeginInfo rbi = {};
    rbi.sType               = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rbi.renderPass          = g.renderPass;
    rbi.framebuffer         = g.framebuffers[imageIndex];
    rbi.renderArea.offset.x = 0;
    rbi.renderArea.offset.y = 0;
    rbi.renderArea.extent   = g.extent;
    rbi.clearValueCount     = 1;
    rbi.pClearValues        = &g.clearValue;
    g_api.CmdBeginRenderPass(cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);

    g.frameOpen     = true;
    g.frameImage    = imageIndex;
    g.frameCmd      = cmd;
    g.frameDrawn    = false;
    g.boundPipeline = VK_NULL_HANDLE;
    g.ringUsed      = 0;
    return true;
}

// Copies the just-rendered swapchain image into the capture buffer.  Recorded
// after the render pass ended, so the image is in PRESENT_SRC layout.
bool RecordCapture(VkCommandBuffer cmd)
{
    const VkDeviceSize bytes = (VkDeviceSize)g.extent.width * g.extent.height * 4u;
    if (g.captureBufferSize < bytes) {
        DestroyHostBuffer(g.captureBuffer, g.captureMemory);
        g.captureMapped = nullptr;
        if (!CreateHostBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &g.captureBuffer, &g.captureMemory, &g.captureMapped)) {
            g.captureBufferSize = 0;
            return false;
        }
        g.captureBufferSize = bytes;
    }

    VkImageMemoryBarrier toCopy = {};
    toCopy.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    toCopy.srcAccessMask       = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    toCopy.dstAccessMask       = VK_ACCESS_TRANSFER_READ_BIT;
    toCopy.oldLayout           = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    toCopy.newLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    toCopy.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toCopy.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toCopy.image               = g.images[g.frameImage];
    toCopy.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    toCopy.subresourceRange.levelCount = 1;
    toCopy.subresourceRange.layerCount = 1;
    g_api.CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &toCopy);

    VkBufferImageCopy region = {};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent.width  = g.extent.width;
    region.imageExtent.height = g.extent.height;
    region.imageExtent.depth  = 1;
    g_api.CmdCopyImageToBuffer(cmd, g.images[g.frameImage], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               g.captureBuffer, 1, &region);

    VkImageMemoryBarrier toPresent = toCopy;
    toPresent.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    toPresent.dstAccessMask = 0;
    toPresent.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    toPresent.newLayout     = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkMemoryBarrier toHost = {};
    toHost.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;

    g_api.CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT | VK_PIPELINE_STAGE_HOST_BIT,
                             0, 1, &toHost, 0, nullptr, 1, &toPresent);
    return true;
}

// Converts the capture buffer to 0xAARRGGBB after the frame's fence signalled.
void ReadCapture(void)
{
    const unsigned w = g.extent.width, h = g.extent.height;
    const unsigned char* src = static_cast<const unsigned char*>(g.captureMapped);
    if (!src || (VkDeviceSize)w * h * 4u > g.captureBufferSize) return;

    const bool bgra = g.swapchainFormat == VK_FORMAT_B8G8R8A8_UNORM || g.swapchainFormat == VK_FORMAT_B8G8R8A8_SRGB;
    g.capturePixels.resize((size_t)w * h);
    for (size_t i = 0, n = (size_t)w * h; i < n; ++i) {
        const unsigned char* p = src + i * 4u;
        const unsigned r = bgra ? p[2] : p[0];
        const unsigned b = bgra ? p[0] : p[2];
        g.capturePixels[i] = ((unsigned)p[3] << 24) | (r << 16) | ((unsigned)p[1] << 8) | b;
    }
    g.captureWidth  = w;
    g.captureHeight = h;
}

} // anonymous namespace

// ---------------------------------------------------------------------------
// public C API
// ---------------------------------------------------------------------------
extern "C" int VK8_Available(void)
{
    if (g_api.module) return 1;
    HMODULE mod = LoadLibraryA("vulkan-1.dll");
    if (!mod) return 0;
    FreeLibrary(mod);
    return 1;
}

extern "C" int VK8_IsReady(void) { return g.ready ? 1 : 0; }

// ---------------------------------------------------------------------------
// Fault containment.
//
// Vulkan drivers are third-party code running in-process, and the whole point of
// this backend is that the game must survive a graphics problem instead of
// dying.  A fault code here is also the first thing worth knowing when a driver
// does something unexpected, so it is recorded, not swallowed.
//
// The filter runs with the exception record still live (GetExceptionInformation
// is only valid inside the filter expression), which is how we get the address.
// ---------------------------------------------------------------------------
static int ReportFault(unsigned long code, void* address, const char* where)
{
    SetError("structured exception 0x%08lX at %p during %s",
             code, address, where);
    Trace("FAULT: 0x%08lX at %p during %s", code, address, where);
    return 1;   // EXCEPTION_EXECUTE_HANDLER
}

// Bring-up body.  Kept separate so the __try wrapper below needs no object
// unwinding (C2712).
static int InitImpl(void* hwnd, unsigned width, unsigned height, VK8_FormatHint hint);
static int PresentImpl(void);

extern "C" int VK8_Init(void* hwnd, unsigned width, unsigned height, VK8_FormatHint hint)
{
    int ok = 0;
    VK8_SEH_TRY {
        ok = InitImpl(hwnd, width, height, hint);
    }
    VK8_SEH_EXCEPT("VK8_Init") {
        ok = 0;
    }

    // Leave nothing half-built behind, whether the failure came from a normal
    // error return or an exception; the caller only sees "no Vulkan".
    if (!ok) {
        VK8_Shutdown();
    }
    return ok;
}

static int InitImpl(void* hwnd, unsigned width, unsigned height, VK8_FormatHint hint)
{
    TraceClear();
    g_error[0] = '\0';

    if (g.ready && g.hwnd == hwnd && g.reqWidth == width && g.reqHeight == height) {
        Trace("init: already initialised, reusing");
        return 1;
    }
    if (g.ready) VK8_Shutdown();

    g.hwnd       = hwnd;
    g.reqWidth   = width;
    g.reqHeight  = height;
    g.formatHint = hint;

    Trace("init: hwnd=%p requested=%ux%u hint=%d", hwnd, width, height, (int)hint);

    // --- 1. loader --------------------------------------------------------
    if (!EnsureLoader()) return 0;
    Trace("  1. loader ok (vulkan-1.dll)");

    // --- 2. surface extensions -------------------------------------------
    for (const char* ext : kInstanceExtensions) {
        if (!HasInstanceExtension(ext)) {
            SetError("required instance extension missing: %s", ext);
            Trace("FAIL: instance extension %s not offered", ext);
            return 0;
        }
    }
    Trace("  2. instance extensions present (VK_KHR_surface, VK_KHR_win32_surface)");

    // --- 3. instance ------------------------------------------------------
    VkApplicationInfo app = {};
    app.sType              = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName   = "GeneralsMD";
    app.applicationVersion = 1;
    app.pEngineName        = "WW3D2/vk8";
    app.engineVersion      = 1;
    app.apiVersion         = VK_API_VERSION_1_0;   // widest driver compatibility

    VkInstanceCreateInfo ici = {};
    ici.sType                   = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo        = &app;
    ici.enabledExtensionCount   = (uint32_t)(sizeof(kInstanceExtensions) / sizeof(kInstanceExtensions[0]));
    ici.ppEnabledExtensionNames = kInstanceExtensions;

    VkResult vr = g_api.CreateInstance(&ici, nullptr, &g.instance);
    if (vr != VK_SUCCESS) {
        SetError("vkCreateInstance failed (%d)", (int)vr);
        Trace("FAIL: vkCreateInstance -> %d", (int)vr);
        return 0;
    }

    if (!GIP(g.instance, "vkDestroyInstance", g_api.DestroyInstance) ||
        !GIP(g.instance, "vkEnumeratePhysicalDevices", g_api.EnumeratePhysicalDevices) ||
        !GIP(g.instance, "vkGetPhysicalDeviceProperties", g_api.GetPhysicalDeviceProperties) ||
        !GIP(g.instance, "vkGetPhysicalDeviceQueueFamilyProperties", g_api.GetPhysicalDeviceQueueFamilyProperties) ||
        !GIP(g.instance, "vkEnumerateDeviceExtensionProperties", g_api.EnumerateDeviceExtensionProperties) ||
        !GIP(g.instance, "vkCreateDevice", g_api.CreateDevice) ||
        !GIP(g.instance, "vkCreateWin32SurfaceKHR", g_api.CreateWin32SurfaceKHR) ||
        !GIP(g.instance, "vkDestroySurfaceKHR", g_api.DestroySurfaceKHR) ||
        !GIP(g.instance, "vkGetPhysicalDeviceSurfaceSupportKHR", g_api.GetPhysicalDeviceSurfaceSupportKHR) ||
        !GIP(g.instance, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR", g_api.GetPhysicalDeviceSurfaceCapabilitiesKHR) ||
        !GIP(g.instance, "vkGetPhysicalDeviceSurfaceFormatsKHR", g_api.GetPhysicalDeviceSurfaceFormatsKHR) ||
        !GIP(g.instance, "vkGetPhysicalDeviceSurfacePresentModesKHR", g_api.GetPhysicalDeviceSurfacePresentModesKHR) ||
        !GIP(g.instance, "vkCreateSwapchainKHR", g_api.CreateSwapchainKHR) ||
        !GIP(g.instance, "vkDestroySwapchainKHR", g_api.DestroySwapchainKHR) ||
        !GIP(g.instance, "vkGetSwapchainImagesKHR", g_api.GetSwapchainImagesKHR) ||
        !GIP(g.instance, "vkAcquireNextImageKHR", g_api.AcquireNextImageKHR) ||
        !GIP(g.instance, "vkQueuePresentKHR", g_api.QueuePresentKHR) ||
        !GIP(g.instance, "vkDeviceWaitIdle", g_api.DeviceWaitIdle) ||
        !GIP(g.instance, "vkGetPhysicalDeviceMemoryProperties", g_api.GetPhysicalDeviceMemoryProperties)) {
        SetError("failed to resolve required instance-level entry points");
        Trace("FAIL: instance entry point resolution");
        return 0;
    }
    Trace("  3. instance created");

    // --- 4. win32 surface -------------------------------------------------
    VkWin32SurfaceCreateInfoKHR sci = {};
    sci.sType     = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    sci.hinstance = GetModuleHandleW(nullptr);
    sci.hwnd      = static_cast<HWND>(hwnd);

    vr = g_api.CreateWin32SurfaceKHR(g.instance, &sci, nullptr, &g.surface);
    if (vr != VK_SUCCESS) {
        SetError("vkCreateWin32SurfaceKHR failed (%d)", (int)vr);
        Trace("FAIL: vkCreateWin32SurfaceKHR -> %d", (int)vr);
        return 0;
    }
    Trace("  4. win32 surface created");

    // Report the desktop refresh rate the way D3D8's GetAdapterDisplayMode does;
    // a hardcoded 60 makes full-screen mode selection wrong on high-refresh panels.
    DEVMODEW dm = {};
    dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1) {
        g.refreshHz = (unsigned)dm.dmDisplayFrequency;
    }

    // --- 5. physical device ----------------------------------------------
    if (!PickPhysicalDevice()) {
        Trace("FAIL: %s", g_error);
        return 0;
    }
    Trace("  5. physical device chosen (queue family %u)", g.queueFamily);
    Trace("  6a. entering CreateLogicalDevice");

    // --- 6. logical device + queue ---------------------------------------
    if (!CreateLogicalDevice()) {
        Trace("FAIL: %s", g_error);
        return 0;
    }
    Trace("  6b. logical device created, resolving queue");
    g_api.GetDeviceQueue(g.device, g.queueFamily, 0, &g.queue);
    Trace("  6. logical device + queue created");

    // --- 7. swapchain -----------------------------------------------------
    if (!CreateSwapchain(VK_NULL_HANDLE)) {
        Trace("FAIL: %s", g_error);
        return 0;
    }

    VkFenceCreateInfo fci = {};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    if (g_api.CreateFence(g.device, &fci, nullptr, &g.inFlight) != VK_SUCCESS) {
        SetError("vkCreateFence failed");
        Trace("FAIL: %s", g_error);
        return 0;
    }

    if (!InitDrawResources()) {
        Trace("FAIL: %s", g_error);
        return 0;
    }

    ApplyClearColor(0xFF000000u);   // opaque black until the engine clears
    FillDeviceInfo();

    g.ready = true;
    Trace("ok: Vulkan backend ready (%u swapchain images)", g.imageCount);
    return 1;
}

extern "C" int VK8_Resize(unsigned width, unsigned height)
{
    if (!g.ready) {
        g.reqWidth  = width;
        g.reqHeight = height;
        return 0;
    }

    g.reqWidth  = width;
    g.reqHeight = height;

    // Finish whatever was being recorded for the old swapchain first.
    if (g.frameOpen) VK8_Present();

    // A real resize is detected from the surface capabilities on the next
    // present; force it now so callers that lost/gained the window keep up.
    VkSurfaceCapabilitiesKHR caps = {};
    if (g_api.GetPhysicalDeviceSurfaceCapabilitiesKHR(g.physicalDevice, g.surface, &caps) == VK_SUCCESS) {
        if (caps.currentExtent.width == g.extent.width && caps.currentExtent.height == g.extent.height) {
            return 1;   // already matches
        }
    }
    return RecreateSwapchain() ? 1 : 0;
}

extern "C" void VK8_SetClearColor(unsigned d3dColor)
{
    ApplyClearColor(d3dColor);
}

static void ClearImpl(unsigned d3dColor)
{
    ApplyClearColor(d3dColor);
    // Not recording yet: the render pass load op performs this clear when the
    // frame opens.  Mid-frame it has to be an explicit clear.
    if (!g.frameOpen) return;

    VkClearAttachment att = {};
    att.aspectMask      = VK_IMAGE_ASPECT_COLOR_BIT;
    att.colorAttachment = 0;
    att.clearValue      = g.clearValue;

    VkClearRect rect = {};
    rect.rect.extent    = g.extent;
    rect.baseArrayLayer = 0;
    rect.layerCount     = 1;
    g_api.CmdClearAttachments(g.frameCmd, 1, &att, 1, &rect);
}

extern "C" void VK8_Clear(unsigned d3dColor)
{
    if (!g.ready) { ApplyClearColor(d3dColor); return; }
    VK8_SEH_TRY {
        ClearImpl(d3dColor);
    }
    VK8_SEH_EXCEPT("VK8_Clear") {
    }
}

static int DrawImpl(const VK8_DrawCall* c)
{
    if (!g.ready || !c) return 0;

    const VK8_VertexLayout& L = c->layout;
    const unsigned posBytes = L.positionType == VK8_POSITION_XYZRHW ? 16u : 12u;
    const bool indexed = c->indexSize != 0;
    const bool layoutOk = L.stride >= posBytes && L.stride <= 0xFFFFu &&
                          (L.diffuseOffset < 0 || (unsigned)L.diffuseOffset + 4u <= L.stride);
    const bool dataOk = c->vertices && c->vertexCount &&
                        (!indexed || (c->indices && c->indexCount && (c->indexSize == 2 || c->indexSize == 4)));
    if (!layoutOk || !dataOk) { ++g.droppedDraws; return 0; }

    if (!BeginFrame()) { ++g.droppedDraws; return 0; }

    VkPipeline pipeline = GetPipeline(*c);
    if (pipeline == VK_NULL_HANDLE) { ++g.droppedDraws; return 0; }

    // --- upload -----------------------------------------------------------
    const VkDeviceSize vbytes = (VkDeviceSize)c->vertexCount * L.stride;
    const VkDeviceSize ibytes = indexed ? (VkDeviceSize)c->indexCount * c->indexSize : 0;
    const VkDeviceSize voff   = AlignUp(g.ringUsed, 16);
    const VkDeviceSize ioff   = AlignUp(voff + vbytes, 16);
    const VkDeviceSize end    = ioff + ibytes;
    if (end > g.ringSize) {
        if (g.droppedDraws == 0 || (g.droppedDraws & 1023u) == 0) {
            SetError("upload ring full (%llu of %llu bytes used this frame)",
                     (unsigned long long)g.ringUsed, (unsigned long long)g.ringSize);
        }
        ++g.droppedDraws;
        return 0;
    }
    std::memcpy(g.ringPtr + voff, c->vertices, (size_t)vbytes);
    if (indexed) std::memcpy(g.ringPtr + ioff, c->indices, (size_t)ibytes);
    g.ringUsed = end;
    if (g.ringUsed > g.ringPeak) g.ringPeak = g.ringUsed;

    // --- state ------------------------------------------------------------
    VkCommandBuffer cmd = g.frameCmd;
    if (pipeline != g.boundPipeline) {
        g_api.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        g.boundPipeline = pipeline;
    }

    // D3D8 clips to the viewport, so the scissor is the viewport rectangle.
    unsigned vx = c->viewport.x, vy = c->viewport.y;
    unsigned vw = c->viewport.width, vh = c->viewport.height;
    if (vw == 0 || vh == 0) { vx = 0; vy = 0; vw = g.extent.width; vh = g.extent.height; }
    if (vx >= g.extent.width || vy >= g.extent.height) { ++g.droppedDraws; return 0; }
    if (vx + vw > g.extent.width)  vw = g.extent.width - vx;
    if (vy + vh > g.extent.height) vh = g.extent.height - vy;

    float minZ = c->viewport.minZ, maxZ = c->viewport.maxZ;
    if (minZ < 0.0f) minZ = 0.0f;
    if (maxZ > 1.0f) maxZ = 1.0f;
    if (maxZ < minZ) maxZ = minZ;

    VkViewport vp = {};
    vp.x = (float)vx; vp.y = (float)vy;
    vp.width = (float)vw; vp.height = (float)vh;
    vp.minDepth = minZ; vp.maxDepth = maxZ;
    g_api.CmdSetViewport(cmd, 0, 1, &vp);

    VkRect2D scissor = {};
    scissor.offset.x = (int32_t)vx; scissor.offset.y = (int32_t)vy;
    scissor.extent.width = vw; scissor.extent.height = vh;
    g_api.CmdSetScissor(cmd, 0, 1, &scissor);

    PushConstants pc = {};
    std::memcpy(pc.wvp, c->wvp, sizeof(pc.wvp));
    pc.viewport[0] = (float)vx;
    pc.viewport[1] = (float)vy;
    pc.viewport[2] = 2.0f / (float)vw;
    pc.viewport[3] = 2.0f / (float)vh;
    pc.depth[0]    = minZ;
    pc.depth[1]    = maxZ > minZ ? 1.0f / (maxZ - minZ) : 1.0f;
    pc.flags[0]    = L.positionType == VK8_POSITION_XYZRHW ? 1u : 0u;
    pc.flags[1]    = L.diffuseOffset >= 0 ? 1u : 0u;
    g_api.CmdPushConstants(cmd, g.pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);

    // --- draw -------------------------------------------------------------
    const VkDeviceSize vbOffset = voff;
    g_api.CmdBindVertexBuffers(cmd, 0, 1, &g.ring, &vbOffset);
    if (indexed) {
        g_api.CmdBindIndexBuffer(cmd, g.ring, ioff, c->indexSize == 4 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
        g_api.CmdDrawIndexed(cmd, c->indexCount, 1, 0, c->baseVertex, 0);
    } else {
        g_api.CmdDraw(cmd, c->vertexCount, 1, 0, 0);
    }

    g.frameDrawn = true;
    ++g.drawCount;
    return 1;
}

extern "C" int VK8_DrawPrimitives(const VK8_DrawCall* call)
{
    VK8_SEH_TRY {
        return DrawImpl(call);
    }
    VK8_SEH_EXCEPT("VK8_DrawPrimitives") {
        ++g.droppedDraws;
        return 0;
    }
}

extern "C" int VK8_Present(void)
{
    VK8_SEH_TRY {
        return PresentImpl();
    }
    VK8_SEH_EXCEPT("VK8_Present") {
        ++g.acquireFails;
        g.frameOpen = false;
        return 0;
    }
}

static int PresentImpl(void)
{
    if (!g.ready) return 0;

    // Nothing was drawn since the last Present: still put out a cleared frame.
    if (!g.frameOpen && !BeginFrame()) return 0;

    VkCommandBuffer cmd = g.frameCmd;
    const uint32_t imageIndex = g.frameImage;
    g.frameOpen = false;

    g_api.CmdEndRenderPass(cmd);
    const bool capture = g.captureRequested && g.swapchainCanCopy && RecordCapture(cmd);
    if (g_api.EndCommandBuffer(cmd) != VK_SUCCESS) {
        SetError("vkEndCommandBuffer failed");
        return 0;
    }

    const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si = {};
    si.sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.waitSemaphoreCount   = 1;
    si.pWaitSemaphores      = &g.imageAvailable;
    si.pWaitDstStageMask    = &waitStage;
    si.commandBufferCount   = 1;
    si.pCommandBuffers      = &cmd;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores    = &g.renderFinished[imageIndex];

    if (g_api.QueueSubmit(g.queue, 1, &si, g.inFlight) != VK_SUCCESS) {
        SetError("vkQueueSubmit failed");
        return 0;
    }

    if (capture) {
        g.captureRequested = false;
        if (g_api.WaitForFences(g.device, 1, &g.inFlight, VK_TRUE, 2000000000ull) == VK_SUCCESS) {
            ReadCapture();
        }
    }

    VkPresentInfoKHR pi = {};
    pi.sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores    = &g.renderFinished[imageIndex];
    pi.swapchainCount     = 1;
    pi.pSwapchains        = &g.swapchain;
    pi.pImageIndices      = &imageIndex;

    VkResult vr = g_api.QueuePresentKHR(g.queue, &pi);
    if (vr == VK_ERROR_OUT_OF_DATE_KHR || vr == VK_ERROR_SURFACE_LOST_KHR) {
        RecreateSwapchain();
        return 0;
    }
    if (vr != VK_SUCCESS && vr != VK_SUBOPTIMAL_KHR) {
        SetError("vkQueuePresentKHR -> %d", (int)vr);
        return 0;
    }

    ++g.presentCount;
    return 1;
}

extern "C" void VK8_RequestCapture(void)
{
    g.captureRequested = true;
}

extern "C" int VK8_CaptureSize(unsigned* width, unsigned* height)
{
    if (g.capturePixels.empty()) return 0;
    if (width)  *width  = g.captureWidth;
    if (height) *height = g.captureHeight;
    return 1;
}

extern "C" int VK8_ReadCapturedPixel(unsigned x, unsigned y, unsigned* argb)
{
    if (!argb || x >= g.captureWidth || y >= g.captureHeight || g.capturePixels.empty()) return 0;
    *argb = g.capturePixels[(size_t)y * g.captureWidth + x];
    return 1;
}

extern "C" void VK8_Shutdown(void)
{
    // Submit whatever was recorded so the acquire semaphore and the command
    // buffer are not left pending when they are destroyed.
    if (g.ready && g.frameOpen) VK8_Present();
    g.frameOpen = false;

    // Every call is null-guarded: the entry points are resolved in one batch
    // right after their parent object is created, so a partial bring-up can
    // leave a handle valid while its destroy function is still unresolved.
    if (g.device != VK_NULL_HANDLE) {
        if (g_api.DeviceWaitIdle) g_api.DeviceWaitIdle(g.device);

        DestroyDrawResources();
        if (g.inFlight != VK_NULL_HANDLE && g_api.DestroyFence) { g_api.DestroyFence(g.device, g.inFlight, nullptr); g.inFlight = VK_NULL_HANDLE; }
        if (g.commandPool != VK_NULL_HANDLE && g_api.DestroyCommandPool) {
            g_api.DestroyCommandPool(g.device, g.commandPool, nullptr);
            g.commandPool = VK_NULL_HANDLE;
            for (unsigned i = 0; i < Vk8State::kMaxImages; ++i) g.commandBuffers[i] = VK_NULL_HANDLE;
            g.allocatedCommandBuffers = 0;
        }
        DestroySwapchainResources();
        if (g_api.DestroyDevice) g_api.DestroyDevice(g.device, nullptr);
        g.device = VK_NULL_HANDLE;
    }
    if (g.instance != VK_NULL_HANDLE) {
        if (g.surface != VK_NULL_HANDLE && g_api.DestroySurfaceKHR) { g_api.DestroySurfaceKHR(g.instance, g.surface, nullptr); g.surface = VK_NULL_HANDLE; }
        if (g_api.DestroyInstance) g_api.DestroyInstance(g.instance, nullptr);
        g.instance = VK_NULL_HANDLE;
    }

    g.physicalDevice = VK_NULL_HANDLE;
    g.queue          = VK_NULL_HANDLE;
    g.ready          = false;
    std::memset(&g.deviceInfo, 0, sizeof(g.deviceInfo));
}

extern "C" unsigned VK8_PresentCount(void)  { return g.presentCount; }
extern "C" unsigned VK8_AcquireFailCount(void) { return g.acquireFails; }
extern "C" unsigned VK8_RecreateCount(void) { return g.recreateCount; }
extern "C" unsigned VK8_DrawCount(void)     { return g.drawCount; }
extern "C" unsigned VK8_DroppedDrawCount(void) { return g.droppedDraws; }

extern "C" int VK8_GetDeviceInfo(VK8_DeviceInfo* out)
{
    if (!out || !g.deviceInfo.valid) return 0;
    *out = g.deviceInfo;
    return 1;
}

extern "C" int VK8_GetDisplayInfo(VK8_DisplayInfo* out)
{
    if (!out || !g.ready) return 0;
    out->width               = g.extent.width;
    out->height              = g.extent.height;
    out->refreshHz           = g.refreshHz;
    out->swapchainImageCount = g.imageCount;
    out->presentMode         = (unsigned)VK_PRESENT_MODE_FIFO_KHR;
    out->surfaceFormat       = (unsigned)g.swapchainFormat;
    return 1;
}

extern "C" const char* VK8_LastError(void) { return g_error; }
extern "C" const char* VK8_InitTrace(void) { return g_trace; }

extern "C" const char* VK8_Diagnostics(void)
{
    static char buf[2560];
    const VK8_DeviceInfo& d = g.deviceInfo;

    std::snprintf(buf, sizeof(buf),
        "vulkan backend: %s\n"
        "  loader            : %s\n"
        "  gpu               : %s (vendor 0x%04x device 0x%04x type %u)\n"
        "  api/driver        : %u.%u.%u / 0x%08x\n"
        "  swapchain         : %ux%u fmt=%u images=%u\n"
        "  limits            : maxTex2D=%u maxVtxAttr=%u maxUA=%u maxSamples=%u\n"
        "  limits layout     : %s\n"
        "  frames presented  : %u  (acquire failures %u, recreates %u)\n"
        "  draws             : %u  (dropped %u, pipelines %u, ring peak %u KB)\n"
        "  last error        : %s",
        g.ready ? "READY" : "NOT READY",
        g_api.module ? "vulkan-1.dll" : "(not loaded)",
        d.valid ? d.deviceName : "(none)",
        d.vendorID, d.deviceID, d.deviceType,
        (d.apiVersion >> 22) & 0x7Fu, (d.apiVersion >> 12) & 0x3FFu, d.apiVersion & 0xFFFu,
        d.driverVersion,
        g.extent.width, g.extent.height, (unsigned)g.swapchainFormat, g.imageCount,
        d.maxImageDimension2D, d.maxVertexInputAttributes, d.maxColorAttachments, d.maxSampleCount,
        d.valid ? (d.limitsValid ? "verified" : "MISMATCH (using safe defaults)") : "n/a",
        g.presentCount, g.acquireFails, g.recreateCount,
        g.drawCount, g.droppedDraws, (unsigned)g.pipelines.size(), (unsigned)(g.ringPeak >> 10),
        g_error[0] ? g_error : "(none)");

    return buf;
}
