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
#include <cctype>
#include <cstring>
#include <cstdlib>

#include <string>
#include <vector>

#include "vk8_internal.h"

namespace vk8 {
Api   g_api;
State g;
}
using namespace vk8;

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

void vk8::Trace(const char* fmt, ...)
{
    // The live stream does not depend on the bring-up buffer, which fills up
    // (and then stops recording) early in a long run.
    if (TraceLive()) {
        char line[1024];
        va_list lp;
        va_start(lp, fmt);
        std::vsnprintf(line, sizeof(line), fmt, lp);
        va_end(lp);
        std::fputs(line, stderr);
        std::fputc('\n', stderr);
        std::fflush(stderr);
    }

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

}

void vk8::SetError(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(g_error, sizeof(g_error), fmt, ap);
    va_end(ap);
    // With the live trace on, errors are streamed too (the first 200).
    static int reported = 0;
    if (TraceLive() && reported < 200) {
        ++reported;
        std::fprintf(stderr, "vk8 error: %s\n", g_error);
        std::fflush(stderr);
    }
}

// ---------------------------------------------------------------------------
// function table
// ---------------------------------------------------------------------------
namespace {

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
    g_api.loaderGipa = g_api.gipa;
    g_api.loaderGdpa = g_api.gdpa;
    g_api.loaderCreateInstance = g_api.CreateInstance;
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

void GfxColorToFloat(unsigned d3dColor, float out[4])
{
    // GFXCOLOR is 0xAARRGGBB.
    out[0] = ((d3dColor >> 16) & 0xFFu) / 255.0f;
    out[1] = ((d3dColor >> 8) & 0xFFu) / 255.0f;
    out[2] = (d3dColor & 0xFFu) / 255.0f;
    out[3] = ((d3dColor >> 24) & 0xFFu) / 255.0f;
}

void ApplyClearColor(unsigned d3dColor)
{
    GfxColorToFloat(d3dColor, g.clearColor.color.float32);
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

// The renderer is written against Vulkan 1.3: dynamic rendering, synchronization2,
// timeline semaphores, descriptor indexing (bindless textures) and buffer device
// addresses.  A device without them is not used; *why says what was missing.
struct Features13 {
    VkPhysicalDeviceFeatures2        f2  = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    VkPhysicalDeviceVulkan11Features v11 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES };
    VkPhysicalDeviceVulkan12Features v12 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    VkPhysicalDeviceVulkan13Features v13 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
    Features13() { f2.pNext = &v11; v11.pNext = &v12; v12.pNext = &v13; v13.pNext = nullptr; }
};

bool SupportsVulkan13(VkPhysicalDevice dev, const VkPhysicalDeviceProperties& props, const char** why)
{
    if (props.apiVersion < VK_API_VERSION_1_3) { *why = "driver below Vulkan 1.3"; return false; }
    Features13 f;
    g_api.GetPhysicalDeviceFeatures2(dev, &f.f2);
    struct Need { const char* name; VkBool32 have; };
    const Need needs[] = {
        { "dynamicRendering",                          f.v13.dynamicRendering },
        { "synchronization2",                          f.v13.synchronization2 },
        { "timelineSemaphore",                         f.v12.timelineSemaphore },
        { "descriptorIndexing",                        f.v12.descriptorIndexing },
        { "runtimeDescriptorArray",                    f.v12.runtimeDescriptorArray },
        { "descriptorBindingPartiallyBound",           f.v12.descriptorBindingPartiallyBound },
        { "shaderSampledImageArrayNonUniformIndexing", f.v12.shaderSampledImageArrayNonUniformIndexing },
        { "bufferDeviceAddress",                       f.v12.bufferDeviceAddress },
    };
    for (const Need& n : needs) {
        if (!n.have) { *why = n.name; return false; }
    }
    *why = nullptr;
    return true;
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

// VK8_GPU=<n> (the GPU's number in the log's list, from 0) or a part of its name
// (any case, e.g. "radeon"): that GPU is used when it can be, before the
// preference by type.  For testing on a second GPU (a laptop's integrated one).
int GpuChoiceBonus(uint32_t index, const char* name)
{
    char want[128] = {};
    if (GetEnvironmentVariableA("VK8_GPU", want, sizeof(want)) == 0 || !want[0]) return 0;
    char* end = nullptr;
    const long number = std::strtol(want, &end, 10);
    if (end && end != want && *end == 0) return number == (long)index ? 100000 : 0;
    for (char* c = want; *c; ++c) *c = (char)std::tolower((unsigned char)*c);
    char lower[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE] = {};
    for (size_t i = 0; name[i] && i + 1 < sizeof(lower); ++i) lower[i] = (char)std::tolower((unsigned char)name[i]);
    return std::strstr(lower, want) ? 100000 : 0;
}

bool PickPhysicalDevice(void)
{
    g.rejectReason[0] = '\0';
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
        const char* missing13 = nullptr;
        const bool vk13Ok = SupportsVulkan13(devs[i], props, &missing13);

        VkPhysicalDevice save = g.physicalDevice;
        g.physicalDevice = devs[i];
        uint32_t family = 0;
        const bool queueOk = FindQueueFamily(devs[i], &family);
        g.physicalDevice = save;

        Trace("  gpu[%u] \"%s\" type=%d api=%u.%u swapchain=%s queue=%s vulkan1.3=%s",
              i, props.deviceName, (int)props.deviceType,
              VK_API_VERSION_MAJOR(props.apiVersion), VK_API_VERSION_MINOR(props.apiVersion),
              swapchainOk ? "yes" : "no", queueOk ? "yes" : "no", vk13Ok ? "yes" : missing13);

        if (!vk13Ok) {
            CopyStr(g.rejectReason, sizeof(g.rejectReason), missing13);
            continue;
        }
        if (!swapchainOk || !queueOk) continue;

        int score = ScoreDeviceType(props.deviceType) + GpuChoiceBonus(i, props.deviceName);
        if (score > bestScore) {
            bestScore = score;
            g.physicalDevice = devs[i];
            g.queueFamily = family;
        }
    }
    std::free(devs);
    Trace("  scan complete (best score %d)", bestScore);

    if (g.physicalDevice == VK_NULL_HANDLE) {
        if (g.rejectReason[0])
            SetError("no Vulkan 1.3 device: this game needs a Vulkan 1.3 GPU and driver (missing: %s)", g.rejectReason);
        else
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
    g.sampleCounts = props.limits.framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts &
                     props.limits.framebufferStencilSampleCounts;
}

// ---------------------------------------------------------------------------
// Device info without a device.
//
// GfxWrapper::Create_Device() calls GfxAdapter::GetDeviceCaps for the caps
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
    app.pApplicationName = "CustomSageEngine Vulkan probe";
    app.apiVersion       = VK_API_VERSION_1_3;

    VkInstanceCreateInfo ici = {};
    ici.sType            = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    // Deliberately no enabled extensions: device enumeration and properties need
    // no surface support.

    // The loader's own functions: a throwaway instance is not Streamline's business.
    VkInstance inst = VK_NULL_HANDLE;
    if (g_api.loaderCreateInstance(&ici, nullptr, &inst) != VK_SUCCESS || !inst) return 0;

    PFN_vkDestroyInstance destroyInstance =
        reinterpret_cast<PFN_vkDestroyInstance>(g_api.loaderGipa(inst, "vkDestroyInstance"));
    if (!destroyInstance) return 0;

    PFN_vkEnumeratePhysicalDevices    enumDevs =
        reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(g_api.loaderGipa(inst, "vkEnumeratePhysicalDevices"));
    PFN_vkGetPhysicalDeviceProperties getProps =
        reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(g_api.loaderGipa(inst, "vkGetPhysicalDeviceProperties"));
    int ok = 0;

    if (enumDevs && getProps)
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
                    const int score = ScoreDeviceType(p.deviceType) + GpuChoiceBonus(i, p.deviceName);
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

// Frame generation (FSR 3, vk8_fsr.cpp) presents from queues of its own, all
// distinct from ours: one that can present (the interface is composed on it
// when it can also draw), one to acquire images on (no capability needed), and
// optionally one for asynchronous compute.  Picked from the GPU's queue
// families; none of them when the GPU lacks them (no frame generation then).
struct FgQueueChoice {
    bool     ok = false;
    uint32_t presentFamily = 0, presentIndex = 0;
    uint32_t acquireFamily = 0, acquireIndex = 0;
    bool     compute = false;
    uint32_t computeFamily = 0, computeIndex = 0;
    uint32_t used[16] = {};   // queues asked for, per family
};

FgQueueChoice ChooseFgQueues()
{
    FgQueueChoice c;
    uint32_t count = 0;
    g_api.GetPhysicalDeviceQueueFamilyProperties(g.physicalDevice, &count, nullptr);
    if (count == 0 || count > 16 || g.queueFamily >= count) return c;
    VkQueueFamilyProperties fams[16] = {};
    g_api.GetPhysicalDeviceQueueFamilyProperties(g.physicalDevice, &count, fams);
    c.used[g.queueFamily] = 1;   // ours
    auto take = [&](uint32_t family, uint32_t& index) -> bool {
        if (c.used[family] >= fams[family].queueCount) return false;
        index = c.used[family]++;
        return true;
    };
    auto canPresent = [&](uint32_t family) -> bool {
        VkBool32 yes = VK_FALSE;
        return g_api.GetPhysicalDeviceSurfaceSupportKHR(g.physicalDevice, family, g.surface, &yes) == VK_SUCCESS && yes;
    };
    const VkQueueFlags gc = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
    // present: a second queue of our family, else a compute family that can present
    bool present = take(g.queueFamily, c.presentIndex);
    if (present) c.presentFamily = g.queueFamily;
    for (uint32_t i = 0; i < count && !present; ++i) {
        if (i == g.queueFamily || !(fams[i].queueFlags & gc) || !canPresent(i)) continue;
        if (take(i, c.presentIndex)) { c.presentFamily = i; present = true; }
    }
    // image acquire: a transfer-only family first, then any without graphics, then ours
    bool acquire = false;
    for (uint32_t i = 0; i < count && !acquire; ++i) {
        if ((fams[i].queueFlags & gc) || !(fams[i].queueFlags & VK_QUEUE_TRANSFER_BIT)) continue;
        if (take(i, c.acquireIndex)) { c.acquireFamily = i; acquire = true; }
    }
    for (uint32_t i = 0; i < count && !acquire; ++i) {
        if (fams[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) continue;
        if (take(i, c.acquireIndex)) { c.acquireFamily = i; acquire = true; }
    }
    if (!acquire && take(g.queueFamily, c.acquireIndex)) { c.acquireFamily = g.queueFamily; acquire = true; }
    // asynchronous compute (optional): a compute family without graphics
    for (uint32_t i = 0; i < count && !c.compute; ++i) {
        if ((fams[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) || !(fams[i].queueFlags & VK_QUEUE_COMPUTE_BIT)) continue;
        if (take(i, c.computeIndex)) { c.computeFamily = i; c.compute = true; }
    }
    c.ok = present && acquire;
    return c;
}

// The device's persistent pipeline cache (defined below CreateLogicalDevice).
bool InitPipelineCache(void);
void SavePipelineCache(void);

bool CreateLogicalDevice(void)
{
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo qci = {};
    qci.sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = g.queueFamily;
    qci.queueCount       = 1;
    qci.pQueuePriorities = &priority;

    // Our queue, and frame generation's when FSR is there to use them.
    FgQueueChoice fq;
    if (FsrDllPresent()) fq = ChooseFgQueues();
    static const float kPriorities[16] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
    VkDeviceQueueCreateInfo qcis[16] = {};
    uint32_t qciCount = 0;
    if (fq.ok) {
        for (uint32_t family = 0; family < 16; ++family) {
            if (fq.used[family] == 0) continue;
            VkDeviceQueueCreateInfo& q = qcis[qciCount++];
            q.sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
            q.queueFamilyIndex = family;
            q.queueCount       = fq.used[family];
            q.pQueuePriorities = kPriorities;
        }
    } else {
        qcis[qciCount++] = qci;
    }

    // Core features: only where the device has them.  The Vulkan 1.2/1.3 features
    // the renderer is built on were checked by SupportsVulkan13.
    VkPhysicalDeviceFeatures available = {};
    g_api.GetPhysicalDeviceFeatures(g.physicalDevice, &available);
    VkPhysicalDeviceFeatures& want = g.enabledFeatures;
    want = VkPhysicalDeviceFeatures{};
    want.textureCompressionBC = available.textureCompressionBC;   // DXT1-5
    want.samplerAnisotropy    = available.samplerAnisotropy;      // GFXTEXF_ANISOTROPIC
    want.fillModeNonSolid     = available.fillModeNonSolid;       // GFXFILL_WIREFRAME / POINT
    want.depthBiasClamp       = available.depthBiasClamp;
    // Indices past the end of a GPU-resident vertex buffer read zeros instead
    // of faulting (the ring path never had that problem: it copies the range).
    want.robustBufferAccess   = available.robustBufferAccess;
    // Temporal AA's motion target is written with its own write mask beside the
    // blended scene colour (vk8_post.cpp leaves it out without this).
    want.independentBlend     = available.independentBlend;
    Trace("      6.1 features: BC=%u aniso=%u wireframe=%u robust=%u",
          (unsigned)want.textureCompressionBC, (unsigned)want.samplerAnisotropy, (unsigned)want.fillModeNonSolid,
          (unsigned)want.robustBufferAccess);

    // Optional features the upscalers' compute shaders use when the device has
    // them (AMD FSR checks the device's support, not what was enabled): 16-bit
    // arithmetic and storage, subgroup size control.
    Features13 have;
    g_api.GetPhysicalDeviceFeatures2(g.physicalDevice, &have.f2);
    want.shaderInt16 = available.shaderInt16;

    Features13 enable;
    enable.f2.features = want;
    enable.v11.storageBuffer16BitAccess           = have.v11.storageBuffer16BitAccess;
    enable.v11.uniformAndStorageBuffer16BitAccess = have.v11.uniformAndStorageBuffer16BitAccess;
    enable.v12.shaderFloat16                      = have.v12.shaderFloat16;
    enable.v13.subgroupSizeControl                = have.v13.subgroupSizeControl;
    enable.v13.computeFullSubgroups               = have.v13.computeFullSubgroups;
    // FSR moves only the depth aspect of the depth-stencil image between
    // layouts; NVIDIA's DLSS (NGX) uses private data slots.
    enable.v12.separateDepthStencilLayouts        = have.v12.separateDepthStencilLayouts;
    enable.v13.privateData                        = have.v13.privateData;
    Trace("      6.1 optional: float16=%u int16=%u 16bit-storage=%u subgroup-size=%u separate-depth-stencil=%u private-data=%u",
          (unsigned)have.v12.shaderFloat16, (unsigned)available.shaderInt16,
          (unsigned)have.v11.storageBuffer16BitAccess, (unsigned)have.v13.subgroupSizeControl,
          (unsigned)have.v12.separateDepthStencilLayouts, (unsigned)have.v13.privateData);
    enable.v12.timelineSemaphore                         = VK_TRUE;
    enable.v12.descriptorIndexing                        = VK_TRUE;
    enable.v12.runtimeDescriptorArray                    = VK_TRUE;
    enable.v12.descriptorBindingPartiallyBound           = VK_TRUE;
    enable.v12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
    enable.v12.bufferDeviceAddress                       = VK_TRUE;
    enable.v13.dynamicRendering                          = VK_TRUE;
    enable.v13.synchronization2                          = VK_TRUE;

    VkDeviceCreateInfo dci = {};
    dci.sType                   = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.pNext                   = &enable.f2;
    dci.pEnabledFeatures        = nullptr;   // carried by VkPhysicalDeviceFeatures2
    dci.queueCreateInfoCount    = qciCount;
    dci.pQueueCreateInfos       = qcis;
    // Streamline adds VK_NV_low_latency2 (Reflex), which needs VK_KHR_present_id.
    const char* extensions[8] = {};
    uint32_t extensionCount = 0;
    for (const char* e : kDeviceExtensions) extensions[extensionCount++] = e;
    if (g.streamline && DeviceHasExtension(g.physicalDevice, "VK_KHR_present_id"))
        extensions[extensionCount++] = "VK_KHR_present_id";
    // Low latency without Streamline: Reflex or Anti-Lag 2 (vk8_latency.cpp).
    dci.pNext = LatencyDeviceChain(dci.pNext, extensions, &extensionCount, 8);
    dci.enabledExtensionCount   = extensionCount;
    dci.ppEnabledExtensionNames = extensions;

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

    // (CustomSageEngine) every pipeline of the device is created through this
    // cache; it is loaded from the last run's file and saved on shutdown.
    InitPipelineCache();

    g.fgQueues = false;
    g.fgPresentQueue = g.fgAcquireQueue = g.fgComputeQueue = VK_NULL_HANDLE;
    if (fq.ok) {
        g_api.GetDeviceQueue(g.device, fq.presentFamily, fq.presentIndex, &g.fgPresentQueue);
        g_api.GetDeviceQueue(g.device, fq.acquireFamily, fq.acquireIndex, &g.fgAcquireQueue);
        if (fq.compute) g_api.GetDeviceQueue(g.device, fq.computeFamily, fq.computeIndex, &g.fgComputeQueue);
        g.fgPresentFamily = fq.presentFamily;
        g.fgAcquireFamily = fq.acquireFamily;
        g.fgComputeFamily = fq.computeFamily;
        g.fgQueues = g.fgPresentQueue != VK_NULL_HANDLE && g.fgAcquireQueue != VK_NULL_HANDLE;
        Trace("      6.3b frame generation queues: present %u.%u, acquire %u.%u, compute %s",
              fq.presentFamily, fq.presentIndex, fq.acquireFamily, fq.acquireIndex, fq.compute ? "yes" : "none");
    }

    g_api.GetPhysicalDeviceMemoryProperties(g.physicalDevice, &g.memProps);
    VkPhysicalDeviceProperties props = {};
    g_api.GetPhysicalDeviceProperties(g.physicalDevice, &props);
    g.uniformAlign = props.limits.minUniformBufferOffsetAlignment ? props.limits.minUniformBufferOffsetAlignment : 256;

    // Depth/stencil: the engine uses the stencil buffer (shadows), so prefer a
    // combined format.  D24S8 is the D3D8 format but not every GPU has it.
    const VkFormat depthCandidates[] = { VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT,
                                         VK_FORMAT_D16_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT };
    g.depthFormat = VK_FORMAT_UNDEFINED;
    for (VkFormat f : depthCandidates) {
        VkFormatProperties fp = {};
        g_api.GetPhysicalDeviceFormatProperties(g.physicalDevice, f, &fp);
        if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) { g.depthFormat = f; break; }
    }
    if (g.depthFormat == VK_FORMAT_UNDEFINED) {
        SetError("no usable depth/stencil format");
        return false;
    }
    {
        // Temporal anti-aliasing reads the depth buffer.
        VkFormatProperties fp = {};
        g_api.GetPhysicalDeviceFormatProperties(g.physicalDevice, g.depthFormat, &fp);
        g.depthSampleable = (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) != 0;
    }
    Trace("      6.4 depth format %d%s", (int)g.depthFormat, g.depthSampleable ? " (sampleable)" : "");
    return true;
}

// Resolve every device-level entry point we use.  Kept right after the device
// is created so a missing symbol fails the bring-up instead of crashing later.
bool ResolveDeviceFunctions(VkDevice device)
{
    bool ok = true;
#define VK8_RESOLVE_DEVICE(name) \
    if (!GDP(device, "vk" #name, g_api.name)) { Trace("  missing device entry point vk" #name); ok = false; }
    VK8_DEVICE_FUNCS(VK8_RESOLVE_DEVICE)
#undef VK8_RESOLVE_DEVICE
    return ok;
}

// ---------------------------------------------------------------------------
// the device's pipeline cache, persisted per device (CustomSageEngine)
//
// Every pipeline of the backend (fixed-function, RA3 effect programs, post
// chain) is created through this one VkPipelineCache.  The driver keeps the
// compiled shaders of the device in it, so
//   * the pipeline storm after a swapchain recreation (alt-tab, resize, MSAA
//     switch -- DestroyPipelines destroys them all) rebuilds from the cache
//     instead of recompiling, and
//   * the cache is saved on shutdown and loaded at the next start, so the
//     game's shaders (the fixed-function emulation and the RA3 .fx effects,
//     both shipped as SPIR-V) are compiled into the device's ISA once, not
//     every run.
// The file lives in %LOCALAPPDATA%\CustomSageEngine\PipelineCache (override:
// VK8_PIPELINE_CACHE=<dir>; VK8_PIPELINE_CACHE=off keeps the cache in memory).
// The driver validates its own header inside the data (device, driver version,
// UUID), so a stale or foreign file is refused with VK_INCOMPATIBLE_DRIVER and
// a fresh cache is started; the file name carries the device identity anyway.
// ---------------------------------------------------------------------------
static std::wstring g_pipelineCacheFile;   // empty: memory only

bool InitPipelineCache(void)
{
    if (g.device == VK_NULL_HANDLE || !g_api.CreatePipelineCache) return false;
    std::vector<unsigned char> loaded;   // the previous run's cache data

    // where the cache file lives (wide: the user name may not be representable
    // in this file's code page): VK8_PIPELINE_CACHE=<dir>, "off" = memory only,
    // else %LOCALAPPDATA%\CustomSageEngine\PipelineCache
    wchar_t dir[MAX_PATH] = {};
    char env[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableA("VK8_PIPELINE_CACHE", env, sizeof(env));
    bool disk = true;
    if (n > 0 && (!_stricmp(env, "off") || (env[0] == '0' && env[1] == '\0'))) {
        disk = false;
    } else if (n > 0) {
        MultiByteToWideChar(CP_UTF8, 0, env, -1, dir, MAX_PATH);   // a dev setting: ASCII expected
        if (!dir[0]) disk = false;
    } else {
        wchar_t local[MAX_PATH];
        const DWORD m = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        if (m > 0 && m < MAX_PATH)
            std::swprintf(dir, MAX_PATH, L"%s\\CustomSageEngine\\PipelineCache", local);
        else
            disk = false;
    }

    if (disk) {
        VkPhysicalDeviceProperties props = {};
        g_api.GetPhysicalDeviceProperties(g.physicalDevice, &props);
        char name[MAX_PATH];
        std::snprintf(name, sizeof(name), "cache_%04x_%04x_%08x_%08x.bin",
                      (unsigned)props.vendorID, (unsigned)props.deviceID,
                      (unsigned)props.driverVersion, (unsigned)props.apiVersion);
        wchar_t wname[MAX_PATH];
        if (MultiByteToWideChar(CP_UTF8, 0, name, -1, wname, MAX_PATH) > 0) {
            CreateDirectoryW(dir, nullptr);   // exists is fine
            g_pipelineCacheFile = std::wstring(dir) + L"\\" + wname;
            HANDLE h = CreateFileW(g_pipelineCacheFile.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                   OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                LARGE_INTEGER size;
                if (GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart <= 256ull * 1024 * 1024) {
                    std::vector<unsigned char> data((size_t)size.QuadPart);
                    DWORD got = 0;
                    if (ReadFile(h, data.data(), (DWORD)data.size(), &got, nullptr) && got == data.size())
                        loaded.swap(data);
                }
                CloseHandle(h);
            }
        } else {
            disk = false;
        }
    }

    VkPipelineCacheCreateInfo pcci = {};
    pcci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    pcci.initialDataSize = loaded.size();
    pcci.pInitialData = loaded.empty() ? nullptr : loaded.data();
    const VkResult vr = g_api.CreatePipelineCache(g.device, &pcci, nullptr, &g.pipelineCache);
    if (vr != VK_SUCCESS) {
        // stale or foreign data (VK_INCOMPATIBLE_DRIVER, a driver update...): start over empty
        Trace("  pipeline cache: %u bytes from disk refused (%d), starting empty", (unsigned)loaded.size(), (int)vr);
        loaded.clear();
        pcci.initialDataSize = 0;
        pcci.pInitialData = nullptr;
        if (g_api.CreatePipelineCache(g.device, &pcci, nullptr, &g.pipelineCache) != VK_SUCCESS) {
            g.pipelineCache = VK_NULL_HANDLE;   // cacheless pipelines still work
            return false;
        }
        return true;
    }
    if (!loaded.empty())
        Trace("  pipeline cache: %u bytes loaded", (unsigned)loaded.size());
    else if (!disk)
        Trace("  pipeline cache: in memory (VK8_PIPELINE_CACHE=off)");
    return true;
}

void SavePipelineCache(void)
{
    if (g.pipelineCache == VK_NULL_HANDLE || g_api.GetPipelineCacheData == nullptr || g_pipelineCacheFile.empty()) return;
    size_t bytes = 0;
    if (g_api.GetPipelineCacheData(g.device, g.pipelineCache, &bytes, nullptr) != VK_SUCCESS || bytes == 0 || bytes > 256ull * 1024 * 1024) return;
    std::vector<unsigned char> data(bytes);
    if (g_api.GetPipelineCacheData(g.device, g.pipelineCache, &bytes, data.data()) != VK_SUCCESS) return;

    // write beside the target and move over it, so a crash mid-write keeps the old cache
    const std::wstring tmp = g_pipelineCacheFile + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    const bool ok = WriteFile(h, data.data(), (DWORD)data.size(), &written, nullptr) && written == data.size();
    CloseHandle(h);
    if (!ok) {
        DeleteFileW(tmp.c_str());
        return;
    }
    if (!MoveFileExW(tmp.c_str(), g_pipelineCacheFile.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        return;
    }
    Trace("  pipeline cache: %u bytes saved", (unsigned)data.size());
}

// ---------------------------------------------------------------------------
// swapchain
// ---------------------------------------------------------------------------
// --- MSAA targets -----------------------------------------------------------------
void DestroyImageSet(VkImage& image, VkImageView& view, VkDeviceMemory& memory)
{
    if (view != VK_NULL_HANDLE) { g_api.DestroyImageView(g.device, view, nullptr); view = VK_NULL_HANDLE; }
    if (image != VK_NULL_HANDLE) { g_api.DestroyImage(g.device, image, nullptr); image = VK_NULL_HANDLE; }
    if (memory != VK_NULL_HANDLE) { g_api.FreeMemory(g.device, memory, nullptr); memory = VK_NULL_HANDLE; }
}

void DestroyMsaaTargets(void)
{
    if (g.device == VK_NULL_HANDLE) return;
    DestroyImageSet(g.msaaColorImage, g.msaaColorView, g.msaaColorMemory);
    DestroyImageSet(g.msaaDepthImage, g.msaaDepthView, g.msaaDepthMemory);
    g.msaaSamples = 1;
}

// A device-local 2D attachment of the swapchain's size.
bool CreateAttachment(VkFormat format, unsigned samples, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                      VkImage& image, VkImageView& view, VkDeviceMemory& memory)
{
    VkImageCreateInfo ici = {};
    ici.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType     = VK_IMAGE_TYPE_2D;
    ici.format        = format;
    ici.extent        = { g.extent.width, g.extent.height, 1 };
    ici.mipLevels     = 1;
    ici.arrayLayers   = 1;
    ici.samples       = (VkSampleCountFlagBits)samples;
    ici.tiling        = VK_IMAGE_TILING_OPTIMAL;
    ici.usage         = usage;
    ici.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (g_api.CreateImage(g.device, &ici, nullptr, &image) != VK_SUCCESS) { image = VK_NULL_HANDLE; return false; }
    VkMemoryRequirements req = {};
    g_api.GetImageMemoryRequirements(g.device, image, &req);
    const int type = FindMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkMemoryAllocateInfo mai = {};
    mai.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize  = req.size;
    mai.memoryTypeIndex = type < 0 ? 0u : (uint32_t)type;
    if (type < 0 || g_api.AllocateMemory(g.device, &mai, nullptr, &memory) != VK_SUCCESS ||
        g_api.BindImageMemory(g.device, image, memory, 0) != VK_SUCCESS) {
        return false;
    }
    VkImageViewCreateInfo vci = {};
    vci.sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image    = image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format   = format;
    vci.subresourceRange.aspectMask = aspect;
    vci.subresourceRange.levelCount = 1;
    vci.subresourceRange.layerCount = 1;
    return g_api.CreateImageView(g.device, &vci, nullptr, &view) == VK_SUCCESS;
}

// MSAA draws lose the device on the development machine (RTX 4070 Laptop, driver
// 594.x) although the validation layers report nothing and the same code path with
// one-sample images works (DEVLOG 2.3).  Until that is understood MSAA stays off
// unless VK8_ALLOW_MSAA=1 is set.
bool MsaaAllowed(void)
{
    static int allowed = -1;
    if (allowed < 0) {
        char b[4] = {};
        allowed = (GetEnvironmentVariableA("VK8_ALLOW_MSAA", b, sizeof(b)) > 0 && b[0] == '1') ? 1 : 0;
    }
    return allowed == 1;
}

// Samples the anti-aliasing setting asks for, limited to what the device has.
unsigned WantedSamples(void)
{
    unsigned want = g.aaMode == VK8_AA_MSAA2 ? 2u : g.aaMode == VK8_AA_MSAA4 ? 4u : g.aaMode == VK8_AA_MSAA8 ? 8u : 1u;
    if (want > 1 && !MsaaAllowed()) {
        static bool told = false;
        if (!told) { told = true; Trace("  MSAA requested but disabled (set VK8_ALLOW_MSAA=1 to try it)"); }
        return 1;
    }
    while (want > 1 && !(g.sampleCounts & want)) want >>= 1;
    return want;
}

// Called at the start of a frame (no frame of ours is on the GPU any more).
void EnsureMsaaTargets(void)
{
    const unsigned want = WantedSamples();
    if (want == g.msaaSamples && (want == 1 || g.msaaColorImage != VK_NULL_HANDLE)) return;
    WaitAllFrames();    // (the previous frames may still draw into the old MSAA images)
    DestroyMsaaTargets();
    if (want == 1) return;
    const VkImageAspectFlags depthAspect = VK_IMAGE_ASPECT_DEPTH_BIT |
        (g.depthFormat == VK_FORMAT_D32_SFLOAT ? 0u : (VkImageAspectFlags)VK_IMAGE_ASPECT_STENCIL_BIT);
    if (!CreateAttachment(g.sceneFormat, want, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT,
                          VK_IMAGE_ASPECT_COLOR_BIT, g.msaaColorImage, g.msaaColorView, g.msaaColorMemory) ||
        !CreateAttachment(g.depthFormat, want, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT,
                          depthAspect, g.msaaDepthImage, g.msaaDepthView, g.msaaDepthMemory)) {
        SetError("creating the %ux MSAA targets failed; anti-aliasing off", want);
        DestroyMsaaTargets();
        g.aaMode = VK8_AA_NONE;
        return;
    }
    g.msaaSamples = want;
    Trace("  MSAA %ux targets %ux%u", want, g.extent.width, g.extent.height);
}

void DestroySwapchainResources(void)
{
    if (g.device == VK_NULL_HANDLE) return;
    FgWaitIdle();   // FSR's swapchain may still be presenting from our images
    LatencySwapchainGone();

    // Pipelines are built for the swapchain's colour/depth formats.
    DestroyPipelines();

    for (unsigned s = 0; s < kMaxSlots; ++s) {
        if (g.acquireSem[s] != VK_NULL_HANDLE) {
            g_api.DestroySemaphore(g.device, g.acquireSem[s], nullptr);
            g.acquireSem[s] = VK_NULL_HANDLE;
        }
    }
    for (unsigned i = 0; i < g.imageCount && i < State::kMaxImages; ++i) {
        if (g.renderFinished[i] != VK_NULL_HANDLE) {
            g_api.DestroySemaphore(g.device, g.renderFinished[i], nullptr);
            g.renderFinished[i] = VK_NULL_HANDLE;
        }
        if (g.views[i] != VK_NULL_HANDLE) {
            g_api.DestroyImageView(g.device, g.views[i], nullptr);
            g.views[i] = VK_NULL_HANDLE;
        }
        g.images[i] = VK_NULL_HANDLE;
    }
    DestroyPostTargets();
    if (g.depthSampleView != VK_NULL_HANDLE) { g_api.DestroyImageView(g.device, g.depthSampleView, nullptr); g.depthSampleView = VK_NULL_HANDLE; }
    if (g.stencilSampleView != VK_NULL_HANDLE) { g_api.DestroyImageView(g.device, g.stencilSampleView, nullptr); g.stencilSampleView = VK_NULL_HANDLE; }
    if (g.depthView != VK_NULL_HANDLE) { g_api.DestroyImageView(g.device, g.depthView, nullptr); g.depthView = VK_NULL_HANDLE; }
    if (g.depthImage != VK_NULL_HANDLE) { g_api.DestroyImage(g.device, g.depthImage, nullptr); g.depthImage = VK_NULL_HANDLE; }
    if (g.depthMemory != VK_NULL_HANDLE) { g_api.FreeMemory(g.device, g.depthMemory, nullptr); g.depthMemory = VK_NULL_HANDLE; }
    if (g.sceneView != VK_NULL_HANDLE) { g_api.DestroyImageView(g.device, g.sceneView, nullptr); g.sceneView = VK_NULL_HANDLE; }
    if (g.sceneImage != VK_NULL_HANDLE) { g_api.DestroyImage(g.device, g.sceneImage, nullptr); g.sceneImage = VK_NULL_HANDLE; }
    if (g.sceneMemory != VK_NULL_HANDLE) { g_api.FreeMemory(g.device, g.sceneMemory, nullptr); g.sceneMemory = VK_NULL_HANDLE; }
    DestroyMsaaTargets();
    if (g.swapchain != VK_NULL_HANDLE) {
        if (FgSwapchainActive()) FgDestroySwapchain(g.swapchain);
        else g_api.DestroySwapchainKHR(g.device, g.swapchain, nullptr);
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
                // CustomSageEngine: VK8_PRESENT_MODE=immediate|mailbox presents without waiting for the
                // display's refresh (performance measurements: the frame rate is not capped at it)
                const char* want = std::getenv("VK8_PRESENT_MODE");
                if (want && *want) {
                    VkPresentModeKHR wanted = VK_PRESENT_MODE_FIFO_KHR;
                    if (std::strcmp(want, "immediate") == 0) wanted = VK_PRESENT_MODE_IMMEDIATE_KHR;
                    else if (std::strcmp(want, "mailbox") == 0) wanted = VK_PRESENT_MODE_MAILBOX_KHR;
                    bool found = false;
                    for (uint32_t i = 0; i < modeCount; ++i) if (modes[i] == wanted) found = true;
                    if (found) presentMode = wanted;
                    vk8::Trace("present mode %s: %s", want, found ? "used" : "not supported, FIFO");
                }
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
    if (imageCount > State::kMaxImages) imageCount = State::kMaxImages;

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

    // Frame generation: FSR's swapchain in place of ours (falls back to ours).
    VkResult made = VK_ERROR_INITIALIZATION_FAILED;
    bool ours = false;
    if (FgSwapchainActive() || FgSwapchainWanted()) made = FgCreateSwapchain(sci, &g.swapchain);
    if (made != VK_SUCCESS && !FgSwapchainActive()) {
        LatencySwapchainInfo(sci);   // (Reflex: a swapchain made for it)
        made = g_api.CreateSwapchainKHR(g.device, &sci, nullptr, &g.swapchain);
        ours = true;
    }
    if (made != VK_SUCCESS) {
        SetError("vkCreateSwapchainKHR failed (%ux%u fmt=%d)", extent.width, extent.height, (int)chosenFormat);
        g.swapchain = VK_NULL_HANDLE;
        return false;
    }
    LatencySwapchainMade(ours);
    g.extent = extent;

    // --- images + views ---------------------------------------------------
    uint32_t count = 0;
    if (g_api.GetSwapchainImagesKHR(g.device, g.swapchain, &count, nullptr) != VK_SUCCESS || count == 0) {
        SetError("vkGetSwapchainImagesKHR failed");
        return false;
    }
    if (count > State::kMaxImages) count = State::kMaxImages;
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

    // --- depth/stencil buffer -----------------------------------------------
    {
        VkImageCreateInfo ici = {};
        ici.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType     = VK_IMAGE_TYPE_2D;
        ici.format        = g.depthFormat;
        ici.extent        = { extent.width, extent.height, 1 };
        ici.mipLevels     = 1;
        ici.arrayLayers   = 1;
        ici.samples       = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling        = VK_IMAGE_TILING_OPTIMAL;
        // (Copied by DLSS frame generation, which keeps it until the present.)
        ici.usage         = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                            (g.depthSampleable ? (VkImageUsageFlags)VK_IMAGE_USAGE_SAMPLED_BIT : 0u);
        ici.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
        ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (g_api.CreateImage(g.device, &ici, nullptr, &g.depthImage) != VK_SUCCESS) {
            SetError("vkCreateImage (depth) failed");
            return false;
        }
        VkMemoryRequirements req = {};
        g_api.GetImageMemoryRequirements(g.device, g.depthImage, &req);
        const int type = FindMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VkMemoryAllocateInfo mai = {};
        mai.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        mai.allocationSize  = req.size;
        mai.memoryTypeIndex = type < 0 ? 0u : (uint32_t)type;
        if (type < 0 || g_api.AllocateMemory(g.device, &mai, nullptr, &g.depthMemory) != VK_SUCCESS ||
            g_api.BindImageMemory(g.device, g.depthImage, g.depthMemory, 0) != VK_SUCCESS) {
            SetError("allocating the depth buffer failed");
            return false;
        }
        VkImageViewCreateInfo vci = {};
        vci.sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vci.image    = g.depthImage;
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vci.format   = g.depthFormat;
        vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT |
            (g.depthFormat == VK_FORMAT_D32_SFLOAT ? 0u : (VkImageAspectFlags)VK_IMAGE_ASPECT_STENCIL_BIT);
        vci.subresourceRange.levelCount = 1;
        vci.subresourceRange.layerCount = 1;
        if (g_api.CreateImageView(g.device, &vci, nullptr, &g.depthView) != VK_SUCCESS) {
            SetError("vkCreateImageView (depth) failed");
            return false;
        }
        if (g.depthSampleable) {
            vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            if (g_api.CreateImageView(g.device, &vci, nullptr, &g.depthSampleView) != VK_SUCCESS) {
                g.depthSampleView = VK_NULL_HANDLE;   // temporal AA stays off
            }
            // (R10.4) the stencil, read by the outlines' passes
            vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
            if (g.depthFormat == VK_FORMAT_D32_SFLOAT ||
                g_api.CreateImageView(g.device, &vci, nullptr, &g.stencilSampleView) != VK_SUCCESS) {
                g.stencilSampleView = VK_NULL_HANDLE;   // no outlines
            }
        }
    }

    // --- off-screen scene colour target -------------------------------------------
    {
        VkImageCreateInfo ici = {};
        ici.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType     = VK_IMAGE_TYPE_2D;
        // (R11) VK8_SetHdrScene: 16-bit floats, where the device can draw, blend, sample and copy them and blit them
        // onto the swapchain's images; render targets "in the scene's format" keep the window's (8 bits)
        g.targetFormat    = chosenFormat;
        g.sceneFormat     = chosenFormat;
        if (g.hdrSceneWanted) {
            // (and blit into the 8-bit targets, the sRGB ones too: the copies of the scene for the water's refraction)
            VkFormatProperties hp = {}, sp = {}, tp = {};
            g_api.GetPhysicalDeviceFormatProperties(g.physicalDevice, VK_FORMAT_R16G16B16A16_SFLOAT, &hp);
            g_api.GetPhysicalDeviceFormatProperties(g.physicalDevice, chosenFormat, &sp);
            g_api.GetPhysicalDeviceFormatProperties(g.physicalDevice, SrgbOfFormat(chosenFormat), &tp);
            const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT |
                VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_BLIT_SRC_BIT;
            if ((hp.optimalTilingFeatures & need) == need && (sp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT) &&
                (tp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT)) {
                g.sceneFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
                Trace("  scene: 16-bit floats (HDR)");
            } else {
                Trace("  scene: the device cannot draw it in 16-bit floats; the window's format");
            }
        }
        ici.format        = g.sceneFormat;
        ici.extent        = { extent.width, extent.height, 1 };
        ici.mipLevels     = 1;
        ici.arrayLayers   = 1;
        ici.samples       = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling        = VK_IMAGE_TILING_OPTIMAL;
        ici.usage         = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        ici.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
        ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (g_api.CreateImage(g.device, &ici, nullptr, &g.sceneImage) != VK_SUCCESS) {
            SetError("vkCreateImage (scene) failed");
            return false;
        }
        VkMemoryRequirements req = {};
        g_api.GetImageMemoryRequirements(g.device, g.sceneImage, &req);
        const int type = FindMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VkMemoryAllocateInfo mai = {};
        mai.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        mai.allocationSize  = req.size;
        mai.memoryTypeIndex = type < 0 ? 0u : (uint32_t)type;
        if (type < 0 || g_api.AllocateMemory(g.device, &mai, nullptr, &g.sceneMemory) != VK_SUCCESS ||
            g_api.BindImageMemory(g.device, g.sceneImage, g.sceneMemory, 0) != VK_SUCCESS) {
            SetError("allocating the scene target failed");
            return false;
        }
        VkImageViewCreateInfo vci = {};
        vci.sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vci.image    = g.sceneImage;
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vci.format   = g.sceneFormat;
        vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        vci.subresourceRange.levelCount = 1;
        vci.subresourceRange.layerCount = 1;
        if (g_api.CreateImageView(g.device, &vci, nullptr, &g.sceneView) != VK_SUCCESS) {
            SetError("vkCreateImageView (scene) failed");
            return false;
        }
    }

    // --- command buffers --------------------------------------------------
    // The pool owns one primary buffer per frame slot (a frame uses its slot's buffer,
    // not the swapchain image's, since two frames may be recorded ahead of their images).
    if (g.commandPool == VK_NULL_HANDLE || g.allocatedCommandBuffers < kMaxSlots) {
        if (g.commandPool != VK_NULL_HANDLE) {
            g_api.DestroyCommandPool(g.device, g.commandPool, nullptr);
            g.commandPool = VK_NULL_HANDLE;
            for (unsigned i = 0; i < State::kMaxImages; ++i) g.commandBuffers[i] = VK_NULL_HANDLE;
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
        aci.commandBufferCount = kMaxSlots;
        if (g_api.AllocateCommandBuffers(g.device, &aci, g.commandBuffers) != VK_SUCCESS) {
            SetError("vkAllocateCommandBuffers failed");
            return false;
        }
        g.allocatedCommandBuffers = kMaxSlots;
        Trace("  frame command buffers %p %p", (void*)g.commandBuffers[0], (void*)g.commandBuffers[1]);
    }

    // --- synchronisation --------------------------------------------------
    for (unsigned s = 0; s < kMaxSlots; ++s) {
        if (g.acquireSem[s] != VK_NULL_HANDLE) continue;
        VkSemaphoreCreateInfo si = {};
        si.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (g_api.CreateSemaphore(g.device, &si, nullptr, &g.acquireSem[s]) != VK_SUCCESS) {
            SetError("vkCreateSemaphore(acquire %u) failed", s);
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
    g.completedSerial = g.frameSerial;
    for (unsigned s = 0; s < kMaxSlots; ++s) g.slotSerial[s] = 0;
    g.nextSlot = 0;
    g.frameSlot = 0;
    g.slotCount = 1;

    VkSwapchainKHR old = g.swapchain;
    g.swapchain = VK_NULL_HANDLE;
    LatencySwapchainGone();
    DestroySwapchainResources();
    // FSR's swapchain cannot take over an old one: that goes first.
    if (old != VK_NULL_HANDLE && (FgSwapchainActive() || FgSwapchainWanted())) {
        if (FgSwapchainActive()) FgDestroySwapchain(old);
        else g_api.DestroySwapchainKHR(g.device, old, nullptr);
        old = VK_NULL_HANDLE;
    }

    const bool ok = CreateSwapchain(old);
    if (old != VK_NULL_HANDLE) {
        g_api.DestroySwapchainKHR(g.device, old, nullptr);
    }

    ++g.recreateCount;
    Trace("  swapchain recreated (reason #%u) -> %s", g.recreateCount, ok ? "ok" : "FAILED");
    return ok;
}

} // anonymous namespace

bool vk8::MsaaUsable(unsigned samples)
{
    return MsaaAllowed() && (g.sampleCounts & samples) != 0;
}

bool vk8::CreateTarget(VkFormat format, VkImageUsageFlags usage, VkImage& image, VkImageView& view, VkDeviceMemory& memory)
{
    if (CreateAttachment(format, 1, usage, VK_IMAGE_ASPECT_COLOR_BIT, image, view, memory)) return true;
    DestroyImageSet(image, view, memory);
    return false;
}

void vk8::DestroyTarget(VkImage& image, VkImageView& view, VkDeviceMemory& memory)
{
    DestroyImageSet(image, view, memory);
}

// ---------------------------------------------------------------------------
// memory helpers (shared with vk8_draw.cpp / vk8_texture.cpp)
// ---------------------------------------------------------------------------
VkDeviceSize vk8::AlignUp(VkDeviceSize v, VkDeviceSize a) { return (v + a - 1) & ~(a - 1); }

int vk8::FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags want)
{
    for (uint32_t i = 0; i < g.memProps.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) && (g.memProps.memoryTypes[i].propertyFlags & want) == want) {
            return (int)i;
        }
    }
    return -1;
}

void vk8::DestroyHostBuffer(VkBuffer& buffer, VkDeviceMemory& memory)
{
    // vkFreeMemory implicitly unmaps.
    if (buffer != VK_NULL_HANDLE) { g_api.DestroyBuffer(g.device, buffer, nullptr); buffer = VK_NULL_HANDLE; }
    if (memory != VK_NULL_HANDLE) { g_api.FreeMemory(g.device, memory, nullptr); memory = VK_NULL_HANDLE; }
}

// A buffer in host-visible, host-coherent memory, persistently mapped.
bool vk8::CreateHostBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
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
    // (V2 of the comparison with the original) a buffer only copied into (a frame's capture) is read by the CPU: cached
    // memory where there is, else reading it back (uncached, write-combined) takes most of a second a 1280x720 frame
    int type = -1;
    if (usage == VK_BUFFER_USAGE_TRANSFER_DST_BIT)
        type = FindMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                                  VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    if (type < 0)
        type = FindMemoryType(req.memoryTypeBits,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (type < 0) {
        SetError("no host-visible coherent memory type for a %llu byte buffer", (unsigned long long)size);
        g_api.DestroyBuffer(g.device, *buffer, nullptr);
        *buffer = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryAllocateFlagsInfo flags = {};
    flags.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
    flags.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    VkMemoryAllocateInfo mai = {};
    mai.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.pNext           = (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) ? &flags : nullptr;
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

void vk8::ImageBarrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
                       unsigned baseLevel, unsigned levels, unsigned layers,
                       VkImageLayout from, VkImageLayout to,
                       VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                       VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess)
{
    VkImageMemoryBarrier2 b = {};
    b.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    b.srcStageMask        = srcStage;
    b.srcAccessMask       = srcAccess;
    b.dstStageMask        = dstStage;
    b.dstAccessMask       = dstAccess;
    b.oldLayout           = from;
    b.newLayout           = to;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image               = image;
    b.subresourceRange.aspectMask     = aspect;
    b.subresourceRange.baseMipLevel   = baseLevel;
    b.subresourceRange.levelCount     = levels;
    b.subresourceRange.baseArrayLayer = 0;
    b.subresourceRange.layerCount     = layers;
    VkDependencyInfo di = {};
    di.sType                   = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    di.imageMemoryBarrierCount = 1;
    di.pImageMemoryBarriers    = &b;
    g_api.CmdPipelineBarrier2(cmd, &di);
}

static bool DepthHasStencil(void)
{
    return g.depthFormat != VK_FORMAT_D32_SFLOAT;
}

VkPipelineRenderingCreateInfo vk8::RenderingFormats(void)
{
    VkPipelineRenderingCreateInfo r = {};
    r.sType                   = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    r.colorAttachmentCount    = 1;
    r.pColorAttachmentFormats = g.rtColor ? &g.rtColor->format : (g.frameInScene ? &g.sceneFormat : &g.swapchainFormat);
    if (InScenePass() && g.motionPass) {
        // scene colour + temporal AA motion
        g.sceneFormats[0]         = g.sceneFormat;
        g.sceneFormats[1]         = kMotionFormat;
        r.colorAttachmentCount    = 2;
        r.pColorAttachmentFormats = g.sceneFormats;
    }
    r.depthAttachmentFormat   = g.depthFormat;
    r.stencilAttachmentFormat = DepthHasStencil() ? g.depthFormat : VK_FORMAT_UNDEFINED;
    return r;
}

// Waits until every submitted frame up to 'serial' has finished on the GPU.
bool vk8::WaitFrame(uint64_t serial, uint64_t timeoutNs)
{
    if (serial == 0 || g.frameTimeline == VK_NULL_HANDLE) return true;   // (nothing submitted / gone)
    VkSemaphoreWaitInfo wi = {};
    wi.sType          = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    wi.semaphoreCount = 1;
    wi.pSemaphores    = &g.frameTimeline;
    wi.pValues        = &serial;
    const VkResult vr = g_api.WaitSemaphores(g.device, &wi, timeoutNs);
    if (vr != VK_SUCCESS) {
        SetError("vkWaitSemaphores(frame %llu) -> %d (device lost?)", (unsigned long long)serial, (int)vr);
        return false;
    }
    if (serial > g.completedSerial) g.completedSerial = serial;
    return true;
}

// Every submitted frame finished on the GPU (the newest one implies the earlier ones).
void vk8::WaitAllFrames()
{
    if (g.frameSerial) WaitFrame(g.frameSerial, 2000000000ull);
}

// How many frames the CPU may record ahead of the GPU: two for the built-in paths; one when
// an upscaler or frame generation keeps temporal state of its own (FSR, DLSS, their frame
// generation) or Streamline takes part, which want one frame at a time.  VK8_FRAMES_IN_FLIGHT
// overrides (1 or 2), for tests and to compare.
static unsigned WantedFramesInFlight()
{
    static int forced = -1;
    if (forced < 0) {
        char b[8] = {};
        forced = GetEnvironmentVariableA("VK8_FRAMES_IN_FLIGHT", b, sizeof(b)) > 0 ? std::atoi(b) : 0;
        if (forced != 1 && forced != 2) forced = 0;
    }
    if (forced) return (unsigned)forced;
    if (g.streamline || g.frameGen != VK8_FRAMEGEN_OFF) return 1;
    if (VK8_GetUpscaler() != VK8_UPSCALER_TAAU) return 1;
    return 2;
}

// ---------------------------------------------------------------------------
// frame
// ---------------------------------------------------------------------------
// Opens the frame if it is not open yet: waits for the previous frame, acquires
// a swapchain image and starts rendering into it (dynamic rendering; the load
// ops clear colour and depth/stencil to the current clear values).
// Begins the rendering scope of the scene: at the frame start (clear: the load
// ops clear colour, depth and motion), or again after drawing into a render
// target (the contents are kept).
static void BeginScenePass(VkCommandBuffer cmd, bool clear)
{
    const bool msaa = g.msaaSamples > 1;
    const VkAttachmentLoadOp load = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    VkRenderingAttachmentInfo color = {};
    color.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color.imageView   = g.sceneView;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp      = load;
    color.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue  = g.clearColor;
    VkRenderingAttachmentInfo depth = {};
    depth.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth.imageView   = g.depthView;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depth.loadOp      = load;
    depth.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;    // the interface pass draws on with it
    if (msaa) {
        // (stored too: drawing into a render target may interrupt the scene, which
        // then goes on from the multisampled images; each end resolves them again)
        color.imageView          = g.msaaColorView;
        color.resolveMode        = VK_RESOLVE_MODE_AVERAGE_BIT;
        color.resolveImageView   = g.sceneView;
        color.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        // Depth/stencil: sample 0 (every device supports it).
        depth.imageView          = g.msaaDepthView;
        depth.resolveMode        = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
        depth.resolveImageView   = g.depthView;
        depth.resolveImageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    }
    depth.clearValue  = g.clearDepth;

    VkRenderingAttachmentInfo colors[2] = { color, {} };
    if (g.motionPass) {
        colors[1].sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        colors[1].imageView   = g.motionView;
        colors[1].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colors[1].loadOp      = load;   // cleared to zero: did not move
        colors[1].storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    }

    VkRenderingInfo ri = {};
    ri.sType                = VK_STRUCTURE_TYPE_RENDERING_INFO;
    // Render scale: the scene is drawn into the top-left renderExtent of the images.
    ri.renderArea.extent    = g.frameScaled ? g.renderExtent : g.extent;
    ri.layerCount           = 1;
    ri.colorAttachmentCount = g.motionPass ? 2u : 1u;
    ri.pColorAttachments    = colors;
    ri.pDepthAttachment     = &depth;
    ri.pStencilAttachment   = DepthHasStencil() ? &depth : nullptr;
    g_api.CmdBeginRendering(cmd, &ri);
    InvalidateDrawState();
    g.passSamples = g.msaaSamples;
}

bool vk8::BeginFrame(void)
{
    if (!g.ready) return false;
    if (g.frameOpen) return true;
    if (g.swapchainStale) {
        // Frame generation was switched on: FSR's swapchain in place of ours.
        g.swapchainStale = false;
        RecreateSwapchain();
    }

    if (g.uploadOpen) FlushUploads();   // batched uploads go before the frame
    if (!WaitUploads()) { ++g.acquireFails; return false; }

    // Frames in flight: 2 normally (see State::slotCount and WantedFramesInFlight).
    const unsigned wantSlots = WantedFramesInFlight();
    if (wantSlots != g.slotCount) {
        // Switched (an upscaler or frame generation came or went): let what was submitted
        // finish, then start the slots afresh.
        if (g.frameSerial && !WaitFrame(g.frameSerial, 1000000000ull)) { ++g.acquireFails; return false; }
        g.slotCount = wantSlots;
        g.nextSlot = 0;
        for (unsigned s = 0; s < kMaxSlots; ++s) g.slotSerial[s] = 0;
        Trace("  frames in flight: %u", wantSlots);
    }
    const unsigned slot = g.nextSlot;
    g.frameSlot = slot;

    // (R7.8 (4) -perfReport: how long the CPU waits here for the GPU and for a swapchain image)
    LARGE_INTEGER waitStart;
    QueryPerformanceCounter(&waitStart);
    // This slot's previous frame must be finished on the GPU: its command buffer, descriptor
    // pools and part of the upload ring are about to be used again.  (The frame just before
    // it may still be executing: the GPU orders one frame after the other by the barrier at
    // the start of each frame's command buffer.)
    if (g.slotSerial[slot] && !WaitFrame(g.slotSerial[slot], 1000000000ull /* 1s in ns */)) {
        ++g.acquireFails;
        return false;
    }
    VkResult vr;

    uint32_t imageIndex = 0;
    vr = g_api.AcquireNextImageKHR(g.device, g.swapchain, 1000000000ull, g.acquireSem[slot], VK_NULL_HANDLE, &imageIndex);
    {
        LARGE_INTEGER waitEnd, freq;
        QueryPerformanceCounter(&waitEnd);
        QueryPerformanceFrequency(&freq);
        GpuTimerWaited((double)(waitEnd.QuadPart - waitStart.QuadPart) * 1000.0 / (double)freq.QuadPart);
    }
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

    // The slot's previous frame is finished: its descriptor sets, ring space and any
    // textures / programs released while frames in flight could still use them are recycled.
    ResetFrameDescriptors();
    CollectRetiredTextures(false);
    CollectRetiredPrograms(false);
    EnsureMsaaTargets();
    const bool msaa = g.msaaSamples > 1;

    VkCommandBuffer cmd = g.commandBuffers[slot];
    g_api.ResetCommandBuffer(cmd, 0);

    VkCommandBufferBeginInfo bi = {};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (g_api.BeginCommandBuffer(cmd, &bi) != VK_SUCCESS) {
        SetError("vkBeginCommandBuffer failed");
        return false;
    }
    // The frame targets (scene, depth, history, post images), the upload ring and the
    // descriptor pools are shared with the frames still executing on the GPU.  One barrier
    // orders everything recorded for this frame after all commands submitted before it on
    // the queue (the previous frame, whatever submission it is in).  The GPU is not the
    // bottleneck, so serialising the GPU work costs nothing; the CPU no longer waits.
    {
        VkMemoryBarrier2 mb = {};
        mb.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        mb.srcStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        mb.srcAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        mb.dstStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        mb.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        VkDependencyInfo di = {};
        di.sType              = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        di.memoryBarrierCount = 1;
        di.pMemoryBarriers    = &mb;
        g_api.CmdPipelineBarrier2(cmd, &di);
    }
    PostBeginFrame(cmd);   // temporal AA: history targets, this frame's jitter
    GpuTimerFrameBegin(cmd);   // (-perfReport: the GPU's times)

    // The scene target and the depth buffer start the frame with undefined
    // contents (they are cleared by the load ops).  The scene target's previous
    // contents were read by last frame's copy to the swapchain; the depth
    // buffer's by last frame's depth tests.  The swapchain image is first
    // written when the scene is copied onto it (CompositeScene).
    const VkImageAspectFlags depthAspect = VK_IMAGE_ASPECT_DEPTH_BIT |
        (DepthHasStencil() ? (VkImageAspectFlags)VK_IMAGE_ASPECT_STENCIL_BIT : 0u);
    ImageBarrier(cmd, g.sceneImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    ImageBarrier(cmd, g.depthImage, depthAspect, 0, 1, 1,
                 VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT |
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                 VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    if (g.motionPass) {
        // Temporal AA motion target: cleared to "did not move".
        ImageBarrier(cmd, g.motionImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                     VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    }
    if (msaa) {
        // MSAA: the scene is drawn into multisampled images, resolved into the
        // scene image and the depth buffer when the scene rendering ends.
        ImageBarrier(cmd, g.msaaColorImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                     VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_NONE,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        ImageBarrier(cmd, g.msaaDepthImage, depthAspect, 0, 1, 1,
                     VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                     VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                     VK_ACCESS_2_NONE,
                     VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                     VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    }

    BeginScenePass(cmd, true);

    g.frameOpen     = true;
    g.frameInScene  = true;
    g.outlineMarks  = 0;
    g.gradeFrame    = false;
    g.rtColor       = nullptr;
    g.rtDepth       = nullptr;
    g.frameImage    = imageIndex;
    g.frameCmd      = cmd;
    InvalidateDrawState();
    g.ringBase      = slot * (g.ringSize / g.slotCount);
    g.ringCapacity  = g.ringSize / g.slotCount;
    g.ringUsed      = 0;
    return true;
}

// Ends the scene: copies the scene target onto the swapchain image and continues
// the frame on the swapchain image, with the depth buffer kept.
static void CompositeScene(void)
{
    VkCommandBuffer cmd = g.frameCmd;
    VkImage swap = g.images[g.frameImage];
    g_api.CmdEndRendering(cmd);

    if (g.msaaSamples > 1) {
        // The depth resolve wrote the depth buffer the interface pass loads.
        const VkImageAspectFlags depthAspect = VK_IMAGE_ASPECT_DEPTH_BIT |
            (DepthHasStencil() ? (VkImageAspectFlags)VK_IMAGE_ASPECT_STENCIL_BIT : 0u);
        ImageBarrier(cmd, g.depthImage, depthAspect, 0, 1, 1,
                     VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                     VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                     VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    }
    g.passSamples = 1;

    // (R10.4) Red Alert 3's selection outlines, onto the scene before its anti-aliasing.
    if (g.outlineMarks) PostOutlines(cmd);
    // (R10.5) and its post effects (bloom, resolve curve, lookup table)
    if (g.gradeFrame) PostGrade(cmd);

    // Post-processing (anti-aliasing) leaves its result readable and draws it
    // onto the swapchain image in the interface's rendering scope below.
    const bool post = PostSceneEnded(cmd);
    if (post) {
        // A full-screen pass writes every swapchain pixel.
        // Waits on the acquire semaphore, whose wait stage includes colour output.
        ImageBarrier(cmd, swap, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                     VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_NONE,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                     VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    } else {
        ImageBarrier(cmd, g.sceneImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        // Waits on the acquire semaphore, whose wait stage includes COPY.
        ImageBarrier(cmd, swap, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                     VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_NONE,
                     VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        if (SceneOwnFormat()) {
            // (R11) a scene of floats (VK8_SetHdrScene): converted as it is copied
            VkImageBlit blit = {};
            blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            blit.srcSubresource.layerCount = 1;
            blit.dstSubresource = blit.srcSubresource;
            blit.srcOffsets[1] = { (int32_t)g.extent.width, (int32_t)g.extent.height, 1 };
            blit.dstOffsets[1] = blit.srcOffsets[1];
            g_api.CmdBlitImage(cmd, g.sceneImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               swap, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
        } else {
            VkImageCopy region = {};
            region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            region.srcSubresource.layerCount = 1;
            region.dstSubresource = region.srcSubresource;
            region.extent = { g.extent.width, g.extent.height, 1 };
            g_api.CmdCopyImage(cmd, g.sceneImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               swap, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        }
        ImageBarrier(cmd, swap, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                     VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    }

    VkRenderingAttachmentInfo color = {};
    color.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color.imageView   = g.views[g.frameImage];
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp      = post ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo depth = {};
    depth.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth.imageView   = g.depthView;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depth.loadOp      = VK_ATTACHMENT_LOAD_OP_LOAD;
    depth.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;    // (kept when a render target interrupts the interface)
    if (g.frameScaled) {
        // Render scale: the scene's depth covers only part of the buffer, at
        // another scale; the interface (2D, no depth test) starts from a cleared one.
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth.clearValue.depthStencil.depth   = 1.0f;
        depth.clearValue.depthStencil.stencil = 0;
    }
    VkRenderingInfo ri = {};
    ri.sType                = VK_STRUCTURE_TYPE_RENDERING_INFO;
    ri.renderArea.extent    = g.extent;
    ri.layerCount           = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments    = &color;
    ri.pDepthAttachment     = &depth;
    ri.pStencilAttachment   = DepthHasStencil() ? &depth : nullptr;
    g_api.CmdBeginRendering(cmd, &ri);
    InvalidateDrawState();
    if (post) RecordPostProcess(cmd);
    if (post && PostHudlessWanted()) {
        // Frame generation: a copy of the picture before the interface is drawn
        // on it, for FSR to tell the interface apart (and not smear it).
        g_api.CmdEndRendering(cmd);
        PostCopyHudless(cmd, swap);
        color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        g_api.CmdBeginRendering(cmd, &ri);
        InvalidateDrawState();
    }

    // A new rendering scope: bound pipeline and sets stay valid, dynamic state is set again.
    InvalidateDrawState();
    g.frameInScene = false;
}

// --- render to texture -------------------------------------------------------------
// Between two rendering scopes that may use the same images: a target drawn into
// and then sampled, the window's depth buffer shared by the scene and a target.
static void PassBarrier(VkCommandBuffer cmd)
{
    const VkPipelineStageFlags2 attach = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT |
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    VkMemoryBarrier2 mb = {};
    mb.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask  = attach;
    mb.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    mb.dstStageMask  = attach | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT |
                       VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                       VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    VkDependencyInfo di = {};
    di.sType              = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    di.memoryBarrierCount = 1;
    di.pMemoryBarriers    = &mb;
    g_api.CmdPipelineBarrier2(cmd, &di);
}

static VkImageAspectFlags DepthAspects(void)
{
    return VK_IMAGE_ASPECT_DEPTH_BIT | (DepthHasStencil() ? (VkImageAspectFlags)VK_IMAGE_ASPECT_STENCIL_BIT : 0u);
}

// After the render target's rendering scope ended: it goes back to being a texture.
static void FinishTarget(VkCommandBuffer cmd)
{
    Texture* c = g.rtColor;
    ImageBarrier(cmd, c->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
                 VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    if (g.rtDepth && !g.rtMainDepth && TargetRestLayout(*g.rtDepth) != VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL) {
        ImageBarrier(cmd, g.rtDepth->image, DepthAspects(), 0, 1, 1,
                     VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, TargetRestLayout(*g.rtDepth),
                     VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                     VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
                     VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
    g.rtColor = nullptr;
    g.rtScale = 1.0f;
    g.rtDepth = nullptr;
    g.rtMainDepth = false;
}

// Goes on drawing on the swapchain image (the interface), after a render target.
static void ResumeWindowPass(VkCommandBuffer cmd)
{
    VkRenderingAttachmentInfo color = {};
    color.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color.imageView   = g.views[g.frameImage];
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp      = VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo depth = {};
    depth.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth.imageView   = g.depthView;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depth.loadOp      = VK_ATTACHMENT_LOAD_OP_LOAD;
    depth.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri = {};
    ri.sType                = VK_STRUCTURE_TYPE_RENDERING_INFO;
    ri.renderArea.extent    = g.extent;
    ri.layerCount           = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments    = &color;
    ri.pDepthAttachment     = &depth;
    ri.pStencilAttachment   = DepthHasStencil() ? &depth : nullptr;
    g_api.CmdBeginRendering(cmd, &ri);
    InvalidateDrawState();
    g.passSamples = 1;
}

static int SetRenderTargetImpl(VK8_Texture colorHandle, VK8_Texture depthHandle)
{
    Texture* color = colorHandle ? TextureFromHandle(colorHandle) : nullptr;
    if (colorHandle && (!color || !color->renderTarget)) return 0;
    if (!color && !g.rtColor) return 1;     // already drawing into the scene / the window
    if (!g.frameOpen && !BeginFrame()) return 0;
    if (g.uploadOpen && !FlushUploads()) return 0;   // (the target may have been made and cleared by the upload batch)

    // the depth buffer: a depth target; the window's (a target of the window's size,
    // as D3D8 shares it); else one of the target's size
    Texture* depth = nullptr;
    bool mainDepth = false;
    if (color) {
        Texture* given = depthHandle && depthHandle != VK8_MAIN_DEPTH ? TextureFromHandle(depthHandle) : nullptr;
        if (given && given->depthTarget && given->width >= color->width && given->height >= color->height) depth = given;
        else if (depthHandle == VK8_MAIN_DEPTH && color->width == g.extent.width && color->height == g.extent.height) mainDepth = true;
        else depth = OwnDepthTarget(color);
        if (!depth && !mainDepth) return 0;
        if (color->format != g.sceneFormat && color->format != SrgbOfFormat(g.sceneFormat) && color->format != VK_FORMAT_R32_SFLOAT &&
            color->format != VK_FORMAT_R16G16B16A16_SFLOAT && color->format != g.targetFormat &&
            color->format != SrgbOfFormat(g.targetFormat)) {
            SetError("render target %ux%u was made for another swapchain format", color->width, color->height);
            return 0;
        }
    }

    VkCommandBuffer cmd = g.frameCmd;
    g_api.CmdEndRendering(cmd);
    if (g.rtColor) FinishTarget(cmd);
    PassBarrier(cmd);
    InvalidateDrawState();
    if (!color) {
        if (g.frameInScene) BeginScenePass(cmd, false);
        else ResumeWindowPass(cmd);
        return 1;
    }

    ImageBarrier(cmd, color->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    if (depth && TargetRestLayout(*depth) != VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL) {
        ImageBarrier(cmd, depth->image, DepthAspects(), 0, 1, 1,
                     TargetRestLayout(*depth), VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_NONE,
                     VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                     VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    }
    VkRenderingAttachmentInfo ca = {};
    ca.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    ca.imageView   = color->view;
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp      = VK_ATTACHMENT_LOAD_OP_LOAD;      // (D3D8: a target keeps its pixels until cleared)
    ca.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo da = {};
    da.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    da.imageView   = mainDepth ? g.depthView : depth->attachView;
    da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    da.loadOp      = VK_ATTACHMENT_LOAD_OP_LOAD;
    da.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri = {};
    ri.sType                = VK_STRUCTURE_TYPE_RENDERING_INFO;
    ri.renderArea.extent    = { color->width, color->height };
    ri.layerCount           = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments    = &ca;
    ri.pDepthAttachment     = &da;
    ri.pStencilAttachment   = DepthHasStencil() ? &da : nullptr;
    g_api.CmdBeginRendering(cmd, &ri);
    InvalidateDrawState();
    g.rtColor     = color;
    g.rtScale     = 1.0f;
    g.rtDepth     = depth;
    g.rtMainDepth = mainDepth;
    g.passSamples = 1;
    ++g.renderTargetSwitches;
    return 1;
}

void vk8::LeaveRenderTarget(void)
{
    if (g.rtColor) SetRenderTargetImpl(0, 0);
}

extern "C" void VK8_SetRenderTargetScale(float scale)
{
    if (g.rtColor) g.rtScale = scale < 1.0f ? 1.0f : scale > 8.0f ? 8.0f : scale;
}

extern "C" int VK8_SetRenderTarget(VK8_Texture color, VK8_Texture depth)
{
    if (!g.ready) return 0;
    VK8_SEH_TRY {
        return SetRenderTargetImpl(color, depth);
    }
    VK8_SEH_EXCEPT("VK8_SetRenderTarget") {
        return 0;
    }
}

// --- copy of the scene ------------------------------------------------------------
// A rectangle of the window (null: all of it) in the scene's pixels (render scale), inside the scene.
static void SceneRect(const VK8_Rect* windowRect, int& x0, int& y0, unsigned& width, unsigned& height)
{
    const VkExtent2D scene = g.frameScaled ? g.renderExtent : g.extent;
    const float sx = (float)scene.width / (float)g.extent.width, sy = (float)scene.height / (float)g.extent.height;
    x0 = 0;
    y0 = 0;
    int x1 = (int)scene.width, y1 = (int)scene.height;
    if (windowRect) {
        x0 = (int)((float)windowRect->x * sx);
        y0 = (int)((float)windowRect->y * sy);
        x1 = (int)((float)(windowRect->x + (int)windowRect->width) * sx + 0.5f);
        y1 = (int)((float)(windowRect->y + (int)windowRect->height) * sy + 0.5f);
        x0 = x0 < 0 ? 0 : x0;
        y0 = y0 < 0 ? 0 : y0;
        x1 = x1 > (int)scene.width ? (int)scene.width : x1;
        y1 = y1 > (int)scene.height ? (int)scene.height : y1;
    }
    width = x1 > x0 ? (unsigned)(x1 - x0) : 0u;
    height = y1 > y0 ? (unsigned)(y1 - y0) : 0u;
}

// The scene drawn so far (its part of the scene image, resolved) into the top left of a
// render target; the scene then goes on.  For effects that sample what lies behind them
// (the refraction of water).
static int CopySceneColorImpl(VK8_Texture dstHandle, const VK8_Rect* windowRect)
{
    Texture* dst = TextureFromHandle(dstHandle);
    if (!dst || !dst->renderTarget || (dst->format != g.sceneFormat && dst->format != SrgbOfFormat(g.sceneFormat) &&
                                       dst->format != g.targetFormat && dst->format != SrgbOfFormat(g.targetFormat))) return 0;
    if (!g.frameOpen || !g.frameInScene || g.rtColor) return 0;    // only while the scene itself is drawn
    if (g.uploadOpen && !FlushUploads()) return 0;
    VkCommandBuffer cmd = g.frameCmd;
    g_api.CmdEndRendering(cmd);     // (resolves a multisampled scene into the scene image)
    ImageBarrier(cmd, g.sceneImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    ImageBarrier(cmd, dst->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    // the rectangle in the scene's pixels (render scale), inside the scene
    int x0 = 0, y0 = 0;
    unsigned cw = 0, ch = 0;
    SceneRect(windowRect, x0, y0, cw, ch);
    VkImageCopy region = {};
    region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.srcSubresource.layerCount = 1;
    region.dstSubresource = region.srcSubresource;
    region.srcOffset = { x0, y0, 0 };
    region.extent = { cw < dst->width ? cw : dst->width, ch < dst->height ? ch : dst->height, 1 };
    if (!region.extent.width || !region.extent.height) region.extent = { 1, 1, 1 };
    if (dst->format == g.sceneFormat || dst->format == SrgbOfFormat(g.sceneFormat)) {
        // (the sRGB twin of an 8-bit scene: its bytes as they are, so that sampling decodes them)
        g_api.CmdCopyImage(cmd, g.sceneImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           dst->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    } else {
        // (R11) a scene of floats into an 8-bit target: converted
        VkImageBlit blit = {};
        blit.srcSubresource = region.srcSubresource;
        blit.dstSubresource = region.dstSubresource;
        blit.srcOffsets[0] = region.srcOffset;
        blit.srcOffsets[1] = { region.srcOffset.x + (int32_t)region.extent.width, region.srcOffset.y + (int32_t)region.extent.height, 1 };
        blit.dstOffsets[1] = { (int32_t)region.extent.width, (int32_t)region.extent.height, 1 };
        g_api.CmdBlitImage(cmd, g.sceneImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           dst->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
    }
    ImageBarrier(cmd, dst->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
                 VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    ImageBarrier(cmd, g.sceneImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    PassBarrier(cmd);
    g.boundStencilRef = g.boundStencilMask = g.boundStencilWrite = 0xFFFFFFFFu;
    BeginScenePass(cmd, false);
    ++g.renderTargetSwitches;
    return 1;
}

extern "C" int VK8_CopySceneColor(VK8_Texture dst, const VK8_Rect* windowRect)
{
    if (!g.ready) return 0;
    VK8_SEH_TRY {
        return CopySceneColorImpl(dst, windowRect);
    }
    VK8_SEH_EXCEPT("VK8_CopySceneColor") {
        return 0;
    }
}

// (CustomSageEngine) The same rectangle of the depth buffer (resolved: sample 0) into the top left of an R32F target, through a
// full-screen pass that reads it (vk8_post.cpp, PostCopyDepth); the scene then goes on.  For passes that rebuild each
// pixel's world position from the depth (Red Alert 3's UnderwaterDeferred: the tint and the caustics below the water).
static int CopySceneDepthImpl(VK8_Texture dstHandle, const VK8_Rect* windowRect)
{
    Texture* dst = TextureFromHandle(dstHandle);
    if (!dst || !dst->renderTarget || dst->depthTarget || dst->view == VK_NULL_HANDLE) return 0;
    if (!g.frameOpen || !g.frameInScene || g.rtColor) return 0;    // only while the scene itself is drawn
    if (!PostDepthCopyReady(*dst)) return 0;
    if (g.uploadOpen && !FlushUploads()) return 0;
    int x0 = 0, y0 = 0;
    unsigned cw = 0, ch = 0;
    SceneRect(windowRect, x0, y0, cw, ch);
    VkCommandBuffer cmd = g.frameCmd;
    g_api.CmdEndRendering(cmd);     // (resolves a multisampled depth buffer into the depth image: sample 0)
    PostCopyDepth(cmd, *dst, x0, y0, cw, ch);
    PassBarrier(cmd);
    g.boundStencilRef = g.boundStencilMask = g.boundStencilWrite = 0xFFFFFFFFu;
    BeginScenePass(cmd, false);
    ++g.renderTargetSwitches;
    return 1;
}

extern "C" int VK8_CopySceneDepth(VK8_Texture dst, const VK8_Rect* windowRect)
{
    if (!g.ready) return 0;
    VK8_SEH_TRY {
        return CopySceneDepthImpl(dst, windowRect);
    }
    VK8_SEH_EXCEPT("VK8_CopySceneDepth") {
        return 0;
    }
}

extern "C" int VK8_GetSceneSize(unsigned windowWidth, unsigned windowHeight, unsigned* width, unsigned* height)
{
    if (!g.ready || !width || !height || !g.extent.width || !g.extent.height) return 0;
    const VkExtent2D e = g.frameScaled ? g.renderExtent : g.extent;
    *width = (unsigned)((float)windowWidth * (float)e.width / (float)g.extent.width + 0.5f);
    *height = (unsigned)((float)windowHeight * (float)e.height / (float)g.extent.height + 0.5f);
    return 1;
}

extern "C" void VK8_SetOutlines(unsigned marked)
{
    if (g.ready && g.frameOpen && g.frameInScene) g.outlineMarks |= marked & VK8_OUTLINE_MASK;
}

extern "C" void VK8_SetHdrScene(int on)
{
    g.hdrSceneWanted = on != 0;
}

extern "C" void VK8_SetSceneGrade(const VK8_SceneGrade* grade)
{
    if (!g.ready || !g.frameOpen || !g.frameInScene) return;
    g.gradeFrame = grade != nullptr;
    if (grade) g.grade = *grade;
}

extern "C" void VK8_EndScene(void)
{
    if (!g.ready) return;
    VK8_SEH_TRY {
        if (!g.frameOpen && !BeginFrame()) return;
        LeaveRenderTarget();
        if (g.frameInScene) {
            // (VK8_SCENE_LOG=1) every 300 frames: the scene's fixed-function and shader-program draws
            static const bool log = getenv("VK8_SCENE_LOG") && getenv("VK8_SCENE_LOG")[0] == '1';
            if (log && g.frameSerial % 300 == 0)
                fprintf(stderr, "[vk8] scene draws (frame %llu): %u fixed-function, %u shader programs\n",
                        (unsigned long long)g.frameSerial, g.sceneFFDraws, g.sceneProgramDraws);
            g.sceneFFDraws = g.sceneProgramDraws = 0;
            CompositeScene();
        }
    }
    VK8_SEH_EXCEPT("VK8_EndScene") {
    }
}

// The layout a finished frame is handed to the present in: PRESENT_SRC for a
// swapchain image; FSR's swapchain (frame generation) takes its images -- not
// the display's -- as shader-readable, which it reads and copies them as.
static VkImageLayout PresentLayout(void)
{
    return FgSwapchainActive() ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
}

// Copies the just-rendered swapchain image into the capture buffer.  Recorded
// after rendering ended and the image went to PresentLayout().
static bool RecordCapture(VkCommandBuffer cmd)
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

    ImageBarrier(cmd, g.images[g.frameImage], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 PresentLayout(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);

    VkBufferImageCopy region = {};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent.width  = g.extent.width;
    region.imageExtent.height = g.extent.height;
    region.imageExtent.depth  = 1;
    g_api.CmdCopyImageToBuffer(cmd, g.images[g.frameImage], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               g.captureBuffer, 1, &region);

    // Back to presentable, and the copied bytes made visible to the host.
    VkImageMemoryBarrier2 toPresent = {};
    toPresent.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    toPresent.srcStageMask        = VK_PIPELINE_STAGE_2_COPY_BIT;
    toPresent.srcAccessMask       = VK_ACCESS_2_TRANSFER_READ_BIT;
    toPresent.dstStageMask        = VK_PIPELINE_STAGE_2_NONE;
    toPresent.dstAccessMask       = VK_ACCESS_2_NONE;
    toPresent.oldLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    toPresent.newLayout           = PresentLayout();
    toPresent.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toPresent.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toPresent.image               = g.images[g.frameImage];
    toPresent.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    toPresent.subresourceRange.levelCount = 1;
    toPresent.subresourceRange.layerCount = 1;
    VkMemoryBarrier2 toHost = {};
    toHost.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    toHost.srcStageMask  = VK_PIPELINE_STAGE_2_COPY_BIT;
    toHost.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    toHost.dstStageMask  = VK_PIPELINE_STAGE_2_HOST_BIT;
    toHost.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo di = {};
    di.sType                   = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    di.memoryBarrierCount      = 1;
    di.pMemoryBarriers         = &toHost;
    di.imageMemoryBarrierCount = 1;
    di.pImageMemoryBarriers    = &toPresent;
    g_api.CmdPipelineBarrier2(cmd, &di);
    return true;
}

// --- frame dumps ------------------------------------------------------------------
// Diagnostics for running the real game: VK8_DUMP_FRAMES="60,300,900" saves
// those presented frames as BMPs into VK8_DUMP_DIR (default: current directory).
static std::vector<unsigned> g_dumpFrames;
static char g_dumpDir[MAX_PATH] = ".";
static char g_dumpName[96] = "";   // (R7.8 (6)) VK8_DumpNextFrame: the next presented frame, by this name
// (V2 of the comparison with the original) a name ending in .jpg is saved by the program's writer (VK8_SetDumpWriter: a
// JPEG), VK8_DUMP_SCALE (1..4) times smaller; without a writer, as a BMP
static VK8_DumpWriter g_dumpWriter = nullptr;

static void LoadDumpSettings(void)
{
    static bool loaded = false;
    if (loaded) return;
    loaded = true;
    char buf[512] = {};
    if (GetEnvironmentVariableA("VK8_DUMP_FRAMES", buf, sizeof(buf)) > 0) {
        for (char* p = buf; *p;) {
            char* end = nullptr;
            const unsigned long n = std::strtoul(p, &end, 10);
            if (end == p) { ++p; continue; }
            g_dumpFrames.push_back((unsigned)n);
            p = end;
        }
    }
    GetEnvironmentVariableA("VK8_DUMP_DIR", g_dumpDir, sizeof(g_dumpDir));
    if (!g_dumpDir[0]) std::strcpy(g_dumpDir, ".");
}

static bool DumpThisFrame(unsigned frame)
{
    for (unsigned f : g_dumpFrames) if (f == frame) return true;
    return false;
}

static void WriteCaptureBmp(unsigned frame)
{
    char path[MAX_PATH + 128];
    const size_t nameLen = std::strlen(g_dumpName);
    if (g_dumpWriter && nameLen > 4 && _stricmp(g_dumpName + nameLen - 4, ".jpg") == 0) {
        std::snprintf(path, sizeof(path), "%s\\%s", g_dumpDir, g_dumpName);
        g_dumpName[0] = 0;
        char buf[16] = {};
        int scale = GetEnvironmentVariableA("VK8_DUMP_SCALE", buf, sizeof(buf)) > 0 ? std::atoi(buf) : 1;
        if (scale < 1) scale = 1;
        if (scale > 4) scale = 4;
        const unsigned w = g.captureWidth / (unsigned)scale, h = g.captureHeight / (unsigned)scale;
        std::vector<unsigned char> rgb((size_t)w * h * 3u);
        for (unsigned y = 0; y < h; ++y)
            for (unsigned x = 0; x < w; ++x) {
                unsigned r = 0, gr = 0, b = 0;
                for (int dy = 0; dy < scale; ++dy)
                    for (int dx = 0; dx < scale; ++dx) {
                        const unsigned p = g.capturePixels[(size_t)(y * scale + dy) * g.captureWidth + x * scale + dx];
                        r += (p >> 16) & 0xFF; gr += (p >> 8) & 0xFF; b += p & 0xFF;
                    }
                const unsigned n = (unsigned)(scale * scale);
                unsigned char* o = &rgb[((size_t)y * w + x) * 3u];
                o[0] = (unsigned char)(r / n); o[1] = (unsigned char)(gr / n); o[2] = (unsigned char)(b / n);
            }
        if (!g_dumpWriter(path, (int)w, (int)h, rgb.data()))
            Trace("dump: cannot write %s", path);
        return;
    }
    if (g_dumpName[0]) {
        std::snprintf(path, sizeof(path), "%s\\%s.bmp", g_dumpDir, g_dumpName);
        g_dumpName[0] = 0;
    } else {
        std::snprintf(path, sizeof(path), "%s\\vk8_frame_%05u.bmp", g_dumpDir, frame);
    }
    FILE* f = std::fopen(path, "wb");
    if (!f) { Trace("dump: cannot write %s", path); return; }
    BITMAPFILEHEADER fh = {};
    BITMAPINFOHEADER ih = {};
    ih.biSize = sizeof(ih);
    ih.biWidth = (LONG)g.captureWidth;
    ih.biHeight = -(LONG)g.captureHeight;    // top-down
    ih.biPlanes = 1;
    ih.biBitCount = 32;
    ih.biCompression = BI_RGB;
    ih.biSizeImage = g.captureWidth * g.captureHeight * 4u;
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(fh) + sizeof(ih);
    fh.bfSize = fh.bfOffBits + ih.biSizeImage;
    std::fwrite(&fh, sizeof(fh), 1, f);
    std::fwrite(&ih, sizeof(ih), 1, f);
    std::fwrite(g.capturePixels.data(), 4, g.capturePixels.size(), f);   // 0xAARRGGBB == B,G,R,A bytes
    std::fclose(f);
    Trace("dump: frame %u -> %s (%ux%u, %u draws so far)", frame, path, g.captureWidth, g.captureHeight, g.drawCount);
}

// Converts the capture buffer to 0xAARRGGBB after the frame's fence signalled.
static void ReadCapture(void)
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
namespace {
// "module+offset" for a code address, for the fault report.
void DescribeAddress(DWORD64 address, char* out, size_t size)
{
    HMODULE mod = nullptr;
    char path[MAX_PATH] = {};
    if (address && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                      reinterpret_cast<LPCSTR>(address), &mod) && mod
        && GetModuleFileNameA(mod, path, sizeof(path)) > 0) {
        const char* name = path;
        for (const char* c = path; *c; ++c) if (*c == '\\' || *c == '/') name = c + 1;
        std::snprintf(out, size, "%s+0x%llX", name, (unsigned long long)(address - (DWORD64)mod));
    } else {
        std::snprintf(out, size, "0x%llX", (unsigned long long)address);
    }
}

#if defined(_M_X64) || defined(__x86_64__)
// The faulting code and the calls that led to it, from the exception's
// context, by the unwind data of each module (x64).  A call through a null
// function pointer faults at address 0 with the return address on the top of
// the stack: that return address is where the call was made.
void TraceFaultStack(const CONTEXT* fault)
{
    CONTEXT c = *fault;
    if (c.Rip == 0 && c.Rsp) {
        c.Rip = *reinterpret_cast<const DWORD64*>(c.Rsp);
        c.Rsp += 8;
    }
    for (int depth = 0; depth < 16 && c.Rip; ++depth) {
        char where[MAX_PATH + 32];
        DescribeAddress(c.Rip, where, sizeof(where));
        Trace("  fault stack %2d: %s", depth, where);
        DWORD64 imageBase = 0;
        PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c.Rip, &imageBase, nullptr);
        if (!fn) {
            // A leaf function: the return address is on the top of the stack.
            if (!c.Rsp) break;
            c.Rip = *reinterpret_cast<const DWORD64*>(c.Rsp);
            c.Rsp += 8;
            continue;
        }
        void* handlerData = nullptr;
        DWORD64 establisher = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, c.Rip, fn, &c, &handlerData, &establisher, nullptr);
    }
}
#endif
} // namespace

int vk8::ReportFault(unsigned long code, void* address, const char* where, void* info)
{
    char at[MAX_PATH + 32];
    DescribeAddress((DWORD64)address, at, sizeof(at));
    SetError("structured exception 0x%08lX at %p (%s) during %s",
             code, address, at, where);
    Trace("FAULT: 0x%08lX at %p (%s) during %s", code, address, at, where);
#if defined(_M_X64) || defined(__x86_64__)
    const EXCEPTION_POINTERS* ep = static_cast<const EXCEPTION_POINTERS*>(info);
    if (ep && ep->ContextRecord) TraceFaultStack(ep->ContextRecord);
#else
    (void)info;
#endif
    return 1;   // EXCEPTION_EXECUTE_HANDLER
}

// Bring-up body.  Kept separate so the __try wrapper below needs no object
// unwinding (C2712).
static int InitImpl(void* hwnd, unsigned width, unsigned height, VK8_FormatHint hint);
static int PresentImpl(void);

static int GuardedInit(void* hwnd, unsigned width, unsigned height, VK8_FormatHint hint)
{
    int ok = 0;
    VK8_SEH_TRY {
        ok = InitImpl(hwnd, width, height, hint);
    }
    VK8_SEH_EXCEPT("VK8_Init") {
        ok = 0;
    }
    return ok;
}

extern "C" int VK8_Init(void* hwnd, unsigned width, unsigned height, VK8_FormatHint hint)
{
    int ok = GuardedInit(hwnd, width, height, hint);
    if (!ok && g.streamline) {
        // Streamline's part in the instance or the device can be what failed:
        // once more without it (no DLSS) rather than no renderer at all.
        Trace("init failed with Streamline taking part; again without it");
        VK8_Shutdown();
        SlDisable();
        ok = GuardedInit(hwnd, width, height, hint);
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
    // NVIDIA Streamline (DLSS) must make the instance and the device itself.
    if (SlStartup()) Trace("  1b. Streamline takes part (instance and device made through sl.interposer.dll)");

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
    app.pApplicationName   = "CustomSageEngine";
    app.applicationVersion = 1;
    app.pEngineName        = "WW3D2/vk8";
    app.engineVersion      = 1;
    app.apiVersion         = VK_API_VERSION_1_3;   // the renderer's baseline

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

    bool resolved = true;
#define VK8_RESOLVE_INSTANCE(name) \
    if (!GIP(g.instance, "vk" #name, g_api.name)) { Trace("  missing instance entry point vk" #name); resolved = false; }
    VK8_INSTANCE_FUNCS(VK8_RESOLVE_INSTANCE)
#undef VK8_RESOLVE_INSTANCE
    if (!resolved) {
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
    SlDeviceReady();
    LatencyDeviceReady();

    // --- 7. swapchain -----------------------------------------------------
    if (!CreateSwapchain(VK_NULL_HANDLE)) {
        Trace("FAIL: %s", g_error);
        return 0;
    }

    VkSemaphoreTypeCreateInfo tci = {};
    tci.sType         = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    tci.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    tci.initialValue  = 0;
    VkSemaphoreCreateInfo tsi = {};
    tsi.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    tsi.pNext = &tci;
    g.frameSerial = 0;
    g.completedSerial = 0;
    g.slotCount = 1;
    g.frameSlot = 0;
    g.nextSlot = 0;
    for (unsigned i = 0; i < kMaxSlots; ++i) g.slotSerial[i] = 0;
    if (g_api.CreateSemaphore(g.device, &tsi, nullptr, &g.frameTimeline) != VK_SUCCESS) {
        SetError("vkCreateSemaphore(frame timeline) failed");
        Trace("FAIL: %s", g_error);
        return 0;
    }

    LoadDumpSettings();
    if (!InitTextureResources() || !InitDrawResources()) {
        Trace("FAIL: %s", g_error);
        return 0;
    }

    ApplyClearColor(0xFF000000u);   // opaque black until the engine clears
    g.clearDepth.depthStencil.depth   = 1.0f;
    g.clearDepth.depthStencil.stencil = 0;
    FillDeviceInfo();

    g.ready = true;
    Trace("ok: Vulkan backend ready (%u swapchain images)", g.imageCount);
    {
        // VK8_AA=<VK8_AntiAliasing>: force an anti-aliasing mode (tests).
        char aa[8] = {};
        if (GetEnvironmentVariableA("VK8_AA", aa, sizeof(aa)) > 0) VK8_SetAntiAliasing(std::atoi(aa));
        char ds[8] = {};
        g.drawStats = GetEnvironmentVariableA("VK8_DRAW_STATS", ds, sizeof(ds)) > 0 && ds[0] == '1';
    }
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

static void ClearImpl(unsigned flags, unsigned d3dColor, float z, unsigned stencil,
                      const VK8_Rect* rects, unsigned count)
{
    if (flags & VK8_CLEAR_COLOR) ApplyClearColor(d3dColor);
    if (flags & VK8_CLEAR_DEPTH) g.clearDepth.depthStencil.depth = z < 0.0f ? 0.0f : (z > 1.0f ? 1.0f : z);
    if (flags & VK8_CLEAR_STENCIL) g.clearDepth.depthStencil.stencil = stencil;

    // Before the frame opens the target's contents are undefined anyway
    // (GFXSWAPEFFECT_DISCARD), so a whole-target clear simply becomes the
    // render pass load op, which clears colour and depth/stencil together.
    if (!g.frameOpen && count == 0) return;
    if (!BeginFrame()) return;

    VkClearAttachment atts[3] = {};
    uint32_t attCount = 0;
    if (flags & VK8_CLEAR_COLOR) {
        atts[attCount].aspectMask      = VK_IMAGE_ASPECT_COLOR_BIT;
        atts[attCount].colorAttachment = 0;
        atts[attCount].clearValue      = g.clearColor;
        ++attCount;
    }
    if (InScenePass() && g.motionPass && (flags & (VK8_CLEAR_COLOR | VK8_CLEAR_DEPTH))) {
        // The temporal AA motion belongs to the surfaces being cleared.
        atts[attCount].aspectMask      = VK_IMAGE_ASPECT_COLOR_BIT;
        atts[attCount].colorAttachment = 1;
        ++attCount;
    }
    VkImageAspectFlags ds = 0;
    if (flags & VK8_CLEAR_DEPTH) ds |= VK_IMAGE_ASPECT_DEPTH_BIT;
    if ((flags & VK8_CLEAR_STENCIL) && g.depthFormat != VK_FORMAT_D32_SFLOAT) ds |= VK_IMAGE_ASPECT_STENCIL_BIT;
    if (ds) {
        atts[attCount].aspectMask = ds;
        atts[attCount].clearValue = g.clearDepth;
        ++attCount;
    }
    if (attCount == 0) return;

    // (render scale: inside the scene's part of the images, scaled)
    VkClearRect whole = {};
    whole.rect.extent = TargetExtent();
    whole.layerCount  = 1;
    if (count == 0) {
        g_api.CmdClearAttachments(g.frameCmd, attCount, atts, 1, &whole);
        return;
    }
    for (unsigned i = 0; i < count; ++i) {
        const int x0 = rects[i].x, y0 = rects[i].y;
        VkClearRect r = {};
        r.rect = TargetRect(x0, y0, x0 + (int)rects[i].width, y0 + (int)rects[i].height);
        if (r.rect.extent.width == 0) continue;
        r.layerCount = 1;
        g_api.CmdClearAttachments(g.frameCmd, attCount, atts, 1, &r);
    }
}

extern "C" void VK8_Clear(unsigned flags, unsigned d3dColor, float z, unsigned stencil,
                          const VK8_Rect* rects, unsigned count)
{
    if (!g.ready) {
        if (flags & VK8_CLEAR_COLOR) ApplyClearColor(d3dColor);
        return;
    }
    VK8_SEH_TRY {
        ClearImpl(flags, d3dColor, z, stencil, rects, count);
    }
    VK8_SEH_EXCEPT("VK8_Clear") {
    }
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

// VK8_AA_CYCLE=<n> (tests): every n frames switch to the next anti-aliasing
// mode -- none, FXAA, SMAA, TAA -- as the options menu does between frames.
static void CycleAntiAliasingForTests(void)
{
    static int every = -1;
    if (every < 0) {
        char b[16] = {};
        every = GetEnvironmentVariableA("VK8_AA_CYCLE", b, sizeof(b)) > 0 ? std::atoi(b) : 0;
    }
    if (every <= 0 || g.presentCount == 0 || g.presentCount % (unsigned)every != 0) return;
    static const int modes[] = { VK8_AA_NONE, VK8_AA_FXAA, VK8_AA_SMAA, VK8_AA_TAA };
    static unsigned next = 1;
    VK8_SetAntiAliasing(modes[next++ % 4]);
    Trace("  frame %u: anti-aliasing mode %d", g.presentCount, g.aaMode);
}

static int PresentImpl(void)
{
    if (!g.ready) return 0;
    CycleAntiAliasingForTests();     // mid-frame, like the options menu

    // Nothing was drawn since the last Present: still put out a cleared frame.
    if (!g.frameOpen && !BeginFrame()) return 0;

    LeaveRenderTarget();
    if (g.frameInScene) CompositeScene();

    VkCommandBuffer cmd = g.frameCmd;
    const uint32_t imageIndex = g.frameImage;
    g.frameOpen = false;

    g_api.CmdEndRendering(cmd);
    ImageBarrier(cmd, g.images[imageIndex], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, PresentLayout(),
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE);
    GpuTimerFrameEnd(cmd);
    const unsigned frameNumber = g.presentCount + 1;
    const bool dump = DumpThisFrame(frameNumber) || g_dumpName[0] != 0;
    const bool capture = (g.captureRequested || dump) && g.swapchainCanCopy && RecordCapture(cmd);
    if (g_api.EndCommandBuffer(cmd) != VK_SUCCESS) {
        SetError("vkEndCommandBuffer failed");
        return 0;
    }

    const uint64_t serial = g.frameSerial + 1;
    VkSemaphoreSubmitInfo wait = {};
    wait.sType     = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    wait.semaphore = g.acquireSem[g.frameSlot];
    wait.stageMask = VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphoreSubmitInfo signals[2] = {};
    signals[0].sType     = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    signals[0].semaphore = g.renderFinished[imageIndex];
    signals[0].stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    signals[1].sType     = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    signals[1].semaphore = g.frameTimeline;
    signals[1].value     = serial;
    signals[1].stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkCommandBufferSubmitInfo cbi = {};
    cbi.sType         = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cbi.commandBuffer = cmd;
    VkSubmitInfo2 si = {};
    si.sType                    = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    si.waitSemaphoreInfoCount   = 1;
    si.pWaitSemaphoreInfos      = &wait;
    si.commandBufferInfoCount   = 1;
    si.pCommandBufferInfos      = &cbi;
    si.signalSemaphoreInfoCount = 2;
    si.pSignalSemaphoreInfos    = signals;
    LatencySubmitInfo(si);   // (Reflex: the frame's ID)

    if (g_api.QueueSubmit2(g.queue, 1, &si, VK_NULL_HANDLE) != VK_SUCCESS) {
        SetError("vkQueueSubmit2 failed");
        return 0;
    }
    g.frameSerial = serial;
    g.slotSerial[g.frameSlot] = serial;
    g.nextSlot = (g.frameSlot + 1) % g.slotCount;
    if (g.streamline) SlSubmitted();
    else LatencySubmitted();

    if (capture) {
        g.captureRequested = false;
        if (WaitFrame(serial, 2000000000ull)) {
            ReadCapture();
            if (dump) WriteCaptureBmp(frameNumber);
        }
    }

    // Frame generation on or off for this frame (FSR's swapchain, DLSS-G).
    const UpscaleImage* hudless = PostHudlessImage(serial);
    if (FgSwapchainActive()) FgBeforePresent(serial, hudless);
    if (g.streamline) SlBeforePresent(hudless != nullptr);

    VkPresentInfoKHR pi = {};
    pi.sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores    = &g.renderFinished[imageIndex];
    pi.swapchainCount     = 1;
    pi.pSwapchains        = &g.swapchain;
    pi.pImageIndices      = &imageIndex;
    LatencyBeforePresent(pi);   // (Reflex: the frame's ID; Anti-Lag)

    VkResult vr = g_api.QueuePresentKHR(g.queue, &pi);
    if (g.streamline) SlAfterPresent();
    LatencyAfterPresent();
    if (vr == VK_ERROR_OUT_OF_DATE_KHR || vr == VK_ERROR_SURFACE_LOST_KHR) {
        RecreateSwapchain();
        return 0;
    }
    if (vr != VK_SUCCESS && vr != VK_SUBOPTIMAL_KHR) {
        SetError("vkQueuePresentKHR -> %d", (int)vr);
        return 0;
    }

    ++g.presentCount;
    if (g.drawStats && g.presentCount >= g.drawStatNext) {
        LARGE_INTEGER freq;
        QueryPerformanceFrequency(&freq);
        const double msPerTick = 1000.0 / (double)freq.QuadPart;
        fprintf(stderr, "[vk8] draw stats over %u presents: fixed-function %.3f ms (%llu calls, %.2f us each), "
                "programs %.3f ms (%llu calls, %.2f us each), upload batches %u\n",
                300u, (double)g.drawStatOpc * msPerTick, g.drawStatCalls,
                g.drawStatCalls ? (double)g.drawStatOpc * msPerTick / (double)g.drawStatCalls * 1000.0 : 0.0,
                (double)g.progStatOpc * msPerTick, g.progStatCalls,
                g.progStatCalls ? (double)g.progStatOpc * msPerTick / (double)g.progStatCalls * 1000.0 : 0.0,
                g.uploadFlushes);
        fflush(stderr);
        g.drawStatOpc = g.progStatOpc = 0;
        g.drawStatCalls = g.progStatCalls = 0;
        g.drawStatNext += 300;
    }
    if (g.presentCount <= 3)
        Trace("  present #%u (draws %u, dropped %u, MSAA %ux)", g.presentCount, g.drawCount, g.droppedDraws, g.msaaSamples);
    return 1;
}

extern "C" void VK8_DumpNextFrame(const char* name)
{
    // (R7.8 (6)) a test's picture of the next presented frame: VK8_DUMP_DIR\<name>.bmp (letters, digits, - _ . only)
    LoadDumpSettings();
    size_t n = 0;
    for (const char* c = name; c && *c && n + 1 < sizeof(g_dumpName); ++c)
        g_dumpName[n++] = (isalnum((unsigned char)*c) || *c == '-' || *c == '_' || *c == '.') ? *c : '_';
    g_dumpName[n] = 0;
}

extern "C" void VK8_SetDumpWriter(VK8_DumpWriter writer)
{
    g_dumpWriter = writer;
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
    if (g.ready) {
        if (g.uploadOpen) FlushUploads();
        WaitUploads();
        if (g.frameOpen) VK8_Present();
    }
    g.frameOpen = false;

    // Every call is null-guarded: the entry points are resolved in one batch
    // right after their parent object is created, so a partial bring-up can
    // leave a handle valid while its destroy function is still unresolved.
    if (g.device != VK_NULL_HANDLE) {
        if (g_api.DeviceWaitIdle) g_api.DeviceWaitIdle(g.device);
        g.completedSerial = g.frameSerial;
        g.slotCount = 1;
        g.frameSlot = 0;
        g.nextSlot = 0;
        for (unsigned i = 0; i < kMaxSlots; ++i) g.slotSerial[i] = 0;

        DestroyDrawResources();
        DestroyTextureResources();
        GpuTimerDestroy();
        if (g.frameTimeline != VK_NULL_HANDLE && g_api.DestroySemaphore) { g_api.DestroySemaphore(g.device, g.frameTimeline, nullptr); g.frameTimeline = VK_NULL_HANDLE; }
        if (g.commandPool != VK_NULL_HANDLE && g_api.DestroyCommandPool) {
            g_api.DestroyCommandPool(g.device, g.commandPool, nullptr);
            g.commandPool = VK_NULL_HANDLE;
            for (unsigned i = 0; i < State::kMaxImages; ++i) g.commandBuffers[i] = VK_NULL_HANDLE;
            g.allocatedCommandBuffers = 0;
        }
        DestroySwapchainResources();
        FgShutdown();   // FSR's frame generation and swapchain contexts
        SlShutdown();   // Streamline before the device it works with
        LatencyDeviceLost();
        // (CustomSageEngine) the device's compiled pipelines for the next run
        SavePipelineCache();
        if (g.pipelineCache != VK_NULL_HANDLE && g_api.DestroyPipelineCache) {
            g_api.DestroyPipelineCache(g.device, g.pipelineCache, nullptr);
            g.pipelineCache = VK_NULL_HANDLE;
        }
        if (g_api.DestroyDevice) g_api.DestroyDevice(g.device, nullptr);
        g.device = VK_NULL_HANDLE;
    }
    if (g.instance != VK_NULL_HANDLE) {
        SlShutdown();   // (when the device was never made)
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
extern "C" unsigned VK8_TextureCount(void)  { return (unsigned)g.textures.size(); }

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
    out->sceneFormat         = (unsigned)g.sceneFormat;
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
        "  frames in flight  : %u\n"
        "  limits            : maxTex2D=%u maxVtxAttr=%u maxUA=%u maxSamples=%u\n"
        "  limits layout     : %s\n"
        "  frames presented  : %u  (acquire failures %u, recreates %u)\n"
        "  draws             : %u  (dropped %u, pipelines %u, ring peak %u KB)\n"
        "  textures          : %u  (uploads %u in %u batches, samplers %u, BC %s, depth fmt %d)\n"
        "  last error        : %s",
        g.ready ? "READY" : "NOT READY",
        g_api.module ? "vulkan-1.dll" : "(not loaded)",
        d.valid ? d.deviceName : "(none)",
        d.vendorID, d.deviceID, d.deviceType,
        (d.apiVersion >> 22) & 0x7Fu, (d.apiVersion >> 12) & 0x3FFu, d.apiVersion & 0xFFFu,
        d.driverVersion,
        g.extent.width, g.extent.height, (unsigned)g.swapchainFormat, g.imageCount, g.slotCount,
        d.maxImageDimension2D, d.maxVertexInputAttributes, d.maxColorAttachments, d.maxSampleCount,
        d.valid ? (d.limitsValid ? "verified" : "MISMATCH (using safe defaults)") : "n/a",
        g.presentCount, g.acquireFails, g.recreateCount,
        g.drawCount, g.droppedDraws, (unsigned)g.pipelines.size(), (unsigned)(g.ringPeak >> 10),
        (unsigned)g.textures.size(), g.uploadCount, g.uploadFlushes, (unsigned)g.samplers.size(),
        g.bcSupported ? "yes" : "no", (int)g.depthFormat,
        g_error[0] ? g_error : "(none)");

    return buf;
}
