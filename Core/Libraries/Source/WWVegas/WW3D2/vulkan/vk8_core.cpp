// ---------------------------------------------------------------------------
// vk8_core.cpp -- real Vulkan device/swapchain/present implementation.
//
// This is the actual rendering backend: it creates a Vulkan instance, a
// win32 surface, picks a physical device, creates a logical device + swapchain,
// and presents cleared frames.  See vk8_core.h for the contract.
//
// Design notes
//   * vulkan-1.dll is loaded dynamically, so no Vulkan SDK and no vulkan-1.lib
//     are required to build.  Every entry point is resolved through
//     vkGetInstanceProcAddr / vkGetDeviceProcAddr.
//   * Failures never abort the process: the D3D8 layer above reports the state
//     through VK8_IsReady()/VK8_LastError() and keeps the game alive.
//   * VkPhysicalDeviceLimits is hand-declared in vulkan_min.h, so the layout is
//     validated at runtime (canaries below) before any value is trusted.
// ---------------------------------------------------------------------------
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdlib>

#include "vulkan_min.h"
#include "vk8_core.h"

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

typedef void* (*PFN_GIPA)(VkInstance, const char*);
typedef void* (*PFN_GDPA)(VkDevice, const char*);

struct Vk8Api {
    HMODULE                       module = nullptr;
    PFN_GIPA                      gipa   = nullptr;
    PFN_GDPA                      gdpa   = nullptr;

    PFN_vkCreateInstance_fn       CreateInstance = nullptr;
    PFN_vkEnumerateInstanceExtensionProperties_fn EnumerateInstanceExtensionProperties = nullptr;

    PFN_vkDestroyInstance_fn      DestroyInstance = nullptr;
    PFN_vkEnumeratePhysicalDevices_fn EnumeratePhysicalDevices = nullptr;
    PFN_vkGetPhysicalDeviceProperties_fn GetPhysicalDeviceProperties = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties_fn GetPhysicalDeviceQueueFamilyProperties = nullptr;
    PFN_vkEnumerateDeviceExtensionProperties_fn EnumerateDeviceExtensionProperties = nullptr;
    PFN_vkCreateDevice_fn         CreateDevice = nullptr;
    PFN_vkCreateWin32SurfaceKHR_fn CreateWin32SurfaceKHR = nullptr;
    PFN_vkDestroySurfaceKHR_fn    DestroySurfaceKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceSupportKHR_fn GetPhysicalDeviceSurfaceSupportKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR_fn GetPhysicalDeviceSurfaceCapabilitiesKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR_fn GetPhysicalDeviceSurfaceFormatsKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfacePresentModesKHR_fn GetPhysicalDeviceSurfacePresentModesKHR = nullptr;
    PFN_vkCreateSwapchainKHR_fn   CreateSwapchainKHR = nullptr;
    PFN_vkDestroySwapchainKHR_fn  DestroySwapchainKHR = nullptr;
    PFN_vkGetSwapchainImagesKHR_fn GetSwapchainImagesKHR = nullptr;
    PFN_vkAcquireNextImageKHR_fn  AcquireNextImageKHR = nullptr;
    PFN_vkQueuePresentKHR_fn      QueuePresentKHR = nullptr;
    PFN_vkDeviceWaitIdle_fn       DeviceWaitIdle = nullptr;

    PFN_vkDestroyDevice_fn        DestroyDevice = nullptr;
    PFN_vkGetDeviceQueue_fn       GetDeviceQueue = nullptr;
    PFN_vkCreateImageView_fn      CreateImageView = nullptr;
    PFN_vkDestroyImageView_fn     DestroyImageView = nullptr;
    PFN_vkCreateRenderPass_fn     CreateRenderPass = nullptr;
    PFN_vkDestroyRenderPass_fn    DestroyRenderPass = nullptr;
    PFN_vkCreateFramebuffer_fn    CreateFramebuffer = nullptr;
    PFN_vkDestroyFramebuffer_fn   DestroyFramebuffer = nullptr;
    PFN_vkCreateCommandPool_fn    CreateCommandPool = nullptr;
    PFN_vkDestroyCommandPool_fn   DestroyCommandPool = nullptr;
    PFN_vkAllocateCommandBuffers_fn AllocateCommandBuffers = nullptr;
    PFN_vkBeginCommandBuffer_fn   BeginCommandBuffer = nullptr;
    PFN_vkEndCommandBuffer_fn     EndCommandBuffer = nullptr;
    PFN_vkCmdBeginRenderPass_fn   CmdBeginRenderPass = nullptr;
    PFN_vkCmdEndRenderPass_fn     CmdEndRenderPass = nullptr;
    PFN_vkCreateSemaphore_fn      CreateSemaphore = nullptr;
    PFN_vkDestroySemaphore_fn     DestroySemaphore = nullptr;
    PFN_vkCreateFence_fn          CreateFence = nullptr;
    PFN_vkDestroyFence_fn         DestroyFence = nullptr;
    PFN_vkWaitForFences_fn        WaitForFences = nullptr;
    PFN_vkResetFences_fn          ResetFences = nullptr;
    PFN_vkQueueSubmit_fn          QueueSubmit = nullptr;
    PFN_vkQueueWaitIdle_fn        QueueWaitIdle = nullptr;
    PFN_vkResetCommandBuffer_fn   ResetCommandBuffer = nullptr;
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
    g_api.gipa = reinterpret_cast<PFN_GIPA>(reinterpret_cast<void*>(GetProcAddress(g_api.module, "vkGetInstanceProcAddr")));
    g_api.gdpa = reinterpret_cast<PFN_GDPA>(reinterpret_cast<void*>(GetProcAddress(g_api.module, "vkGetDeviceProcAddr")));
    g_api.CreateInstance = reinterpret_cast<PFN_vkCreateInstance_fn>(
        reinterpret_cast<void*>(GetProcAddress(g_api.module, "vkCreateInstance")));
    g_api.EnumerateInstanceExtensionProperties = reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties_fn>(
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

    VkInstance       instance = VK8_NULL_HANDLE;
    VkSurfaceKHR     surface = VK8_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK8_NULL_HANDLE;
    VkDevice         device = VK8_NULL_HANDLE;
    VkQueue          queue = VK8_NULL_HANDLE;
    uint32_t         queueFamily = 0;

    VkSwapchainKHR swapchain = VK8_NULL_HANDLE;
    VkFormat       swapchainFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D     extent = { 0, 0 };
    uint32_t       imageCount = 0;
    static const unsigned kMaxImages = 8;
    VkImage     images[kMaxImages] = {};
    VkImageView views[kMaxImages] = {};
    VkFramebuffer framebuffers[kMaxImages] = {};
    VkSemaphore   renderFinished[kMaxImages] = {};

    VkRenderPass  renderPass = VK8_NULL_HANDLE;
    VkCommandPool commandPool = VK8_NULL_HANDLE;
    VkCommandBuffer commandBuffers[kMaxImages] = {};
    unsigned      allocatedCommandBuffers = 0;

    VkSemaphore imageAvailable = VK8_NULL_HANDLE;
    VkFence     inFlight = VK8_NULL_HANDLE;

    VkClearValue clearValue = {};

    unsigned presentCount = 0;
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
// VkPhysicalDeviceLimits is hand-declared (no SDK), so before trusting any
// value derived from it we check that the values at our expected offsets are
// physically plausible.  A layout mismatch would shift every field and produce
// nonsense here.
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

    if (g.physicalDevice == VK8_NULL_HANDLE) {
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

    VkInstance inst = VK8_NULL_HANDLE;
    if (g_api.CreateInstance(&ici, nullptr, &inst) != VK_SUCCESS || !inst) return 0;

    PFN_vkDestroyInstance_fn destroyInstance = nullptr;
    if (!GIP(inst, "vkDestroyInstance", destroyInstance)) return 0;

    PFN_vkEnumeratePhysicalDevices_fn    enumDevs = nullptr;
    PFN_vkGetPhysicalDeviceProperties_fn getProps = nullptr;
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
                VkPhysicalDevice best = VK8_NULL_HANDLE;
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
    __try {
        return ProbeDeviceInfoImpl(out);
    }
    __except (ReportFault(GetExceptionCode(),
                          GetExceptionInformation()->ExceptionRecord->ExceptionAddress,
                          "VK8_ProbeDeviceInfo")) {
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
    return ok;
}

// ---------------------------------------------------------------------------
// swapchain
// ---------------------------------------------------------------------------
void DestroySwapchainResources(void)
{
    if (g.device == VK8_NULL_HANDLE) return;

    if (g.imageAvailable != VK8_NULL_HANDLE) {
        g_api.DestroySemaphore(g.device, g.imageAvailable, nullptr);
        g.imageAvailable = VK8_NULL_HANDLE;
    }
    for (unsigned i = 0; i < g.imageCount && i < Vk8State::kMaxImages; ++i) {
        if (g.renderFinished[i] != VK8_NULL_HANDLE) {
            g_api.DestroySemaphore(g.device, g.renderFinished[i], nullptr);
            g.renderFinished[i] = VK8_NULL_HANDLE;
        }
        if (g.framebuffers[i] != VK8_NULL_HANDLE) {
            g_api.DestroyFramebuffer(g.device, g.framebuffers[i], nullptr);
            g.framebuffers[i] = VK8_NULL_HANDLE;
        }
        if (g.views[i] != VK8_NULL_HANDLE) {
            g_api.DestroyImageView(g.device, g.views[i], nullptr);
            g.views[i] = VK8_NULL_HANDLE;
        }
        g.images[i] = VK8_NULL_HANDLE;
    }
    if (g.renderPass != VK8_NULL_HANDLE) {
        g_api.DestroyRenderPass(g.device, g.renderPass, nullptr);
        g.renderPass = VK8_NULL_HANDLE;
    }
    if (g.swapchain != VK8_NULL_HANDLE) {
        g_api.DestroySwapchainKHR(g.device, g.swapchain, nullptr);
        g.swapchain = VK8_NULL_HANDLE;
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
    if (caps.currentExtent.width != VK8_UINT32_MAX && caps.currentExtent.width != 0) {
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

    VkCompositeAlphaFlagsKHR composite = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)) {
        composite = caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR
                  ? VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR
                  : caps.supportedCompositeAlpha;
    }

    VkSurfaceTransformFlagsKHR preTransform = caps.currentTransform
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
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform     = preTransform;
    sci.compositeAlpha   = composite;
    sci.presentMode      = presentMode;
    sci.clipped          = VK_TRUE;
    sci.oldSwapchain     = oldSwapchain;

    if (g_api.CreateSwapchainKHR(g.device, &sci, nullptr, &g.swapchain) != VK_SUCCESS) {
        SetError("vkCreateSwapchainKHR failed (%ux%u fmt=%d)", extent.width, extent.height, (int)chosenFormat);
        g.swapchain = VK8_NULL_HANDLE;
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
    if (g.renderPass == VK8_NULL_HANDLE) {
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
    if (g.commandPool == VK8_NULL_HANDLE || g.allocatedCommandBuffers < g.imageCount) {
        if (g.commandPool != VK8_NULL_HANDLE) {
            g_api.DestroyCommandPool(g.device, g.commandPool, nullptr);
            g.commandPool = VK8_NULL_HANDLE;
            for (unsigned i = 0; i < Vk8State::kMaxImages; ++i) g.commandBuffers[i] = VK8_NULL_HANDLE;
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
    if (g.imageAvailable == VK8_NULL_HANDLE) {
        VkSemaphoreCreateInfo si = {};
        si.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (g_api.CreateSemaphore(g.device, &si, nullptr, &g.imageAvailable) != VK_SUCCESS) {
            SetError("vkCreateSemaphore(imageAvailable) failed");
            return false;
        }
    }
    for (unsigned i = 0; i < g.imageCount; ++i) {
        if (g.renderFinished[i] != VK8_NULL_HANDLE) continue;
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
    if (g.device == VK8_NULL_HANDLE) return false;

    g_api.DeviceWaitIdle(g.device);

    VkSwapchainKHR old = g.swapchain;
    g.swapchain = VK8_NULL_HANDLE;
    DestroySwapchainResources();

    const bool ok = CreateSwapchain(old);
    if (old != VK8_NULL_HANDLE) {
        g_api.DestroySwapchainKHR(g.device, old, nullptr);
    }

    ++g.recreateCount;
    Trace("  swapchain recreated (reason #%u) -> %s", g.recreateCount, ok ? "ok" : "FAILED");
    return ok;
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
    __try {
        ok = InitImpl(hwnd, width, height, hint);
    }
    __except (ReportFault(GetExceptionCode(),
                          GetExceptionInformation()->ExceptionRecord->ExceptionAddress,
                          "VK8_Init")) {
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
        !GIP(g.instance, "vkDeviceWaitIdle", g_api.DeviceWaitIdle)) {
        SetError("failed to resolve required instance-level entry points");
        Trace("FAIL: instance entry point resolution");
        return 0;
    }
    Trace("  3. instance created");

    // --- 4. win32 surface -------------------------------------------------
    VkWin32SurfaceCreateInfoKHR sci = {};
    sci.sType     = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    sci.hinstance = (void*)GetModuleHandleW(nullptr);
    sci.hwnd      = hwnd;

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
    if (!CreateSwapchain(VK8_NULL_HANDLE)) {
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

extern "C" int VK8_Present(void)
{
    __try {
        return PresentImpl();
    }
    __except (ReportFault(GetExceptionCode(),
                          GetExceptionInformation()->ExceptionRecord->ExceptionAddress,
                          "VK8_Present")) {
        ++g.acquireFails;
        return 0;
    }
}

static int PresentImpl(void)
{
    if (!g.ready) return 0;

    VkResult vr = g_api.WaitForFences(g.device, 1, &g.inFlight, VK_TRUE, 1000000000ull /* 1s in ns */);
    if (vr != VK_SUCCESS) {
        SetError("vkWaitForFences -> %d (device lost?)", (int)vr);
        ++g.acquireFails;
        return 0;
    }

    uint32_t imageIndex = 0;
    vr = g_api.AcquireNextImageKHR(g.device, g.swapchain, 1000000000ull, g.imageAvailable, VK8_NULL_HANDLE, &imageIndex);
    if (vr == VK_ERROR_OUT_OF_DATE_KHR || vr == VK_ERROR_SURFACE_LOST_KHR) {
        ++g.acquireFails;
        RecreateSwapchain();
        return 0;
    }
    if (vr != VK_SUCCESS && vr != VK_SUBOPTIMAL_KHR) {
        ++g.acquireFails;
        SetError("vkAcquireNextImageKHR -> %d", (int)vr);
        return 0;
    }
    if (imageIndex >= g.imageCount) {
        ++g.acquireFails;
        SetError("acquired image index %u out of range (%u)", imageIndex, g.imageCount);
        return 0;
    }

    g_api.ResetFences(g.device, 1, &g.inFlight);

    VkCommandBuffer cmd = g.commandBuffers[imageIndex];
    g_api.ResetCommandBuffer(cmd, 0);

    VkCommandBufferBeginInfo bi = {};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (g_api.BeginCommandBuffer(cmd, &bi) != VK_SUCCESS) {
        SetError("vkBeginCommandBuffer failed");
        return 0;
    }

    VkRenderPassBeginInfo rbi = {};
    rbi.sType             = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rbi.renderPass        = g.renderPass;
    rbi.framebuffer       = g.framebuffers[imageIndex];
    rbi.renderArea.offset.x = 0;
    rbi.renderArea.offset.y = 0;
    rbi.renderArea.extent   = g.extent;
    rbi.clearValueCount     = 1;
    rbi.pClearValues        = &g.clearValue;

    g_api.CmdBeginRenderPass(cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);
    g_api.CmdEndRenderPass(cmd);
    g_api.EndCommandBuffer(cmd);

    const VkFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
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

    VkPresentInfoKHR pi = {};
    pi.sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores    = &g.renderFinished[imageIndex];
    pi.swapchainCount     = 1;
    pi.pSwapchains        = &g.swapchain;
    pi.pImageIndices      = &imageIndex;

    vr = g_api.QueuePresentKHR(g.queue, &pi);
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

extern "C" void VK8_Shutdown(void)
{
    // Every call is null-guarded: the entry points are resolved in one batch
    // right after their parent object is created, so a partial bring-up can
    // leave a handle valid while its destroy function is still unresolved.
    if (g.device != VK8_NULL_HANDLE) {
        if (g_api.DeviceWaitIdle) g_api.DeviceWaitIdle(g.device);

        if (g.inFlight != VK8_NULL_HANDLE && g_api.DestroyFence) { g_api.DestroyFence(g.device, g.inFlight, nullptr); g.inFlight = VK8_NULL_HANDLE; }
        if (g.commandPool != VK8_NULL_HANDLE && g_api.DestroyCommandPool) { g_api.DestroyCommandPool(g.device, g.commandPool, nullptr); g.commandPool = VK8_NULL_HANDLE; }
        DestroySwapchainResources();
        if (g_api.DestroyDevice) g_api.DestroyDevice(g.device, nullptr);
        g.device = VK8_NULL_HANDLE;
    }
    if (g.instance != VK8_NULL_HANDLE) {
        if (g.surface != VK8_NULL_HANDLE && g_api.DestroySurfaceKHR) { g_api.DestroySurfaceKHR(g.instance, g.surface, nullptr); g.surface = VK8_NULL_HANDLE; }
        if (g_api.DestroyInstance) g_api.DestroyInstance(g.instance, nullptr);
        g.instance = VK8_NULL_HANDLE;
    }

    g.physicalDevice = VK8_NULL_HANDLE;
    g.queue          = VK8_NULL_HANDLE;
    g.ready          = false;
    std::memset(&g.deviceInfo, 0, sizeof(g.deviceInfo));
}

extern "C" unsigned VK8_PresentCount(void)  { return g.presentCount; }
extern "C" unsigned VK8_AcquireFailCount(void) { return g.acquireFails; }
extern "C" unsigned VK8_RecreateCount(void) { return g.recreateCount; }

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
    static char buf[2048];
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
        g_error[0] ? g_error : "(none)");

    return buf;
}
