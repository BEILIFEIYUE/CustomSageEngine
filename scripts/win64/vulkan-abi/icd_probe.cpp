// Runtime ABI probe: verifies the hand-written Vulkan declarations against the
// REAL ICD on this machine (not against the spec, and not against our own
// expectations).
//
// Two questions, answered by observing the driver:
//
//  1. How many bytes does vkGetPhysicalDeviceProperties actually write?  If it
//     writes more than sizeof(VkPhysicalDeviceProperties) the /GS cookie is
//     smashed and the process dies with STATUS_STACK_BUFFER_OVERRUN - which is
//     exactly how the missing `maxViewports` field announced itself.
//     Zero-filling a buffer cannot answer this (trailing fields are legitimately
//     zero), so we pre-fill with a sentinel byte and find the longest untouched
//     trailing run: the write extent is exactly where that run starts.  Two
//     different sentinels make the measurement self-checking.
//
//  2. Do our field OFFSETS land on the driver's values?  We print the words the
//     driver left at offsetof(<our struct>, field) and check them against
//     published sanity ranges (maxViewports 1..64, maxViewportDimensions
//     >= 8192, maxSamplerAnisotropy >= 1.0, ...).  A wrong offset shows up
//     immediately as an implausible number.
//
// Run it via scripts/win64/check-vulkan-abi.sh.
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstddef>
#include <cstring>
#include <cstdlib>

#include "vulkan_min.h"

#define PFN2(ret, name, args) typedef ret (*name##_pfn) args

PFN2(PFN_vkVoidFunction_fn, gipa, (VkInstance, const char*));
static gipa_pfn GIPA = nullptr;

static void* resolve(VkInstance inst, const char* n) { return (void*)GIPA(inst, n); }

static size_t UntouchedTail(const unsigned char* buf, size_t cap, unsigned char sentinel)
{
    size_t n = 0;
    while (n < cap && buf[cap - 1 - n] == sentinel) ++n;
    return n;
}

static int g_fail = 0;

int main()
{
    HMODULE mod = LoadLibraryA("vulkan-1.dll");
    if (!mod) { printf("no vulkan-1.dll\n"); return 1; }
    GIPA = (gipa_pfn)(void*)GetProcAddress(mod, "vkGetInstanceProcAddr");

    PFN2(VkResult, createInstance, (const VkInstanceCreateInfo*, const void*, VkInstance*));
    createInstance_pfn vkCreateInstance = (createInstance_pfn)(void*)GetProcAddress(mod, "vkCreateInstance");

    const char* exts[2] = { "VK_KHR_surface", "VK_KHR_win32_surface" };
    VkApplicationInfo app = {};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "vk8-probe";
    app.apiVersion = VK_API_VERSION_1_0;

    VkInstanceCreateInfo ici = {};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = 2;
    ici.ppEnabledExtensionNames = exts;

    VkInstance inst = nullptr;
    if (vkCreateInstance(&ici, nullptr, &inst) != VK_SUCCESS) { printf("createInstance failed\n"); return 1; }

    WNDCLASSA wc = {};
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = "vk8probe";
    RegisterClassA(&wc);
    HWND hwnd = CreateWindowA("vk8probe", "vk8probe", WS_OVERLAPPEDWINDOW,
                              0, 0, 640, 480, nullptr, nullptr, wc.hInstance, nullptr);

    PFN2(VkResult, cws, (VkInstance, const VkWin32SurfaceCreateInfoKHR*, const void*, VkSurfaceKHR*));
    cws_pfn vkCreateWin32SurfaceKHR = (cws_pfn)resolve(inst, "vkCreateWin32SurfaceKHR");
    VkWin32SurfaceCreateInfoKHR scinfo = {};
    scinfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    scinfo.hinstance = (void*)GetModuleHandleW(nullptr);
    scinfo.hwnd = hwnd;
    VkSurfaceKHR surf = nullptr;
    vkCreateWin32SurfaceKHR(inst, &scinfo, nullptr, &surf);

    PFN2(VkResult, enumPhys, (VkInstance, uint32_t*, VkPhysicalDevice*));
    enumPhys_pfn vkEnumPhys = (enumPhys_pfn)resolve(inst, "vkEnumeratePhysicalDevices");
    uint32_t count = 0;
    vkEnumPhys(inst, &count, nullptr);
    VkPhysicalDevice devs[8] = {};
    vkEnumPhys(inst, &count, devs);

    PFN2(void, getProps, (VkPhysicalDevice, VkPhysicalDeviceProperties*));
    getProps_pfn vkGetProps = (getProps_pfn)resolve(inst, "vkGetPhysicalDeviceProperties");

    const size_t CAP = 4096;
    const size_t OUR = sizeof(VkPhysicalDeviceProperties);

    printf("our sizeof(VkPhysicalDeviceProperties) = %zu\n", OUR);
    printf("our offsetof(limits)                   = %zu\n", offsetof(VkPhysicalDeviceProperties, limits));
    printf("our offsetof(sparseProperties)         = %zu\n", offsetof(VkPhysicalDeviceProperties, sparseProperties));
    printf("our sizeof(VkPhysicalDeviceLimits)     = %zu\n\n", sizeof(VkPhysicalDeviceLimits));

    for (uint32_t i = 0; i < count; ++i) {
        printf("---- physical device %u ----\n", i);

        size_t wroteAA = 0, wrote55 = 0;
        unsigned char* keeper = nullptr;

        for (int pass = 0; pass < 2; ++pass) {
            const unsigned char sentinel = pass ? 0x55 : 0xAA;
            unsigned char* buf = (unsigned char*)malloc(CAP);
            memset(buf, sentinel, CAP);
            vkGetProps(devs[i], (VkPhysicalDeviceProperties*)buf);
            const size_t wrote = CAP - UntouchedTail(buf, CAP, sentinel);
            if (pass == 0) { wroteAA = wrote; keeper = buf; }
            else { wrote55 = wrote; free(buf); }
        }

        const char* verdict = (wroteAA > OUR) ? "** OUR STRUCT IS TOO SMALL (overrun) **"
                            : (wroteAA < OUR) ? "** our struct is LARGER than the driver's (harmless) **"
                                              : "exact match";
        printf("driver wrote %zu bytes (second sentinel: %zu), our sizeof = %zu  -> %s\n",
               wroteAA, wrote55, OUR, verdict);
        if (wroteAA != wrote55) { printf("  ** sentinels disagree - measurement unreliable **\n"); ++g_fail; }
        if (wroteAA > OUR) ++g_fail;

        const unsigned char* b = keeper;
        const size_t L = offsetof(VkPhysicalDeviceProperties, limits);

        #define RD32(f)  (*reinterpret_cast<const uint32_t*>(b + L + offsetof(VkPhysicalDeviceLimits, f)))
        #define RDU64(f) (*reinterpret_cast<const uint64_t*>(b + L + offsetof(VkPhysicalDeviceLimits, f)))
        #define RDF(f)   (*reinterpret_cast<const float*>(b + L + offsetof(VkPhysicalDeviceLimits, f)))
        #define CHKPLAUS(f, cond, fmt, val) \
            printf("  limits.%-38s @%4zu = " fmt "  %s\n", #f, offsetof(VkPhysicalDeviceLimits, f), val, \
                   (cond) ? "ok" : "** IMPLAUSIBLE **"); \
            if (!(cond)) ++g_fail

        printf("  deviceName = %.64s\n", reinterpret_cast<const char*>(b + 20));
        printf("  limits.maxImageDimension2D            @%4zu = %u\n", offsetof(VkPhysicalDeviceLimits, maxImageDimension2D), RD32(maxImageDimension2D));
        printf("  limits.maxVertexInputAttributes       @%4zu = %u\n", offsetof(VkPhysicalDeviceLimits, maxVertexInputAttributes), RD32(maxVertexInputAttributes));
        printf("  limits.maxFragmentOutputAttachments   @%4zu = %u\n", offsetof(VkPhysicalDeviceLimits, maxFragmentOutputAttachments), RD32(maxFragmentOutputAttachments));
        CHKPLAUS(maxSamplerAnisotropy, RDF(maxSamplerAnisotropy) >= 1.0f, "%.2f", RDF(maxSamplerAnisotropy));
        CHKPLAUS(maxViewports, RD32(maxViewports) >= 1u && RD32(maxViewports) <= 64u, "%u", RD32(maxViewports));
        CHKPLAUS(maxViewportDimensions, RD32(maxViewportDimensions) >= 8192u, "%u", RD32(maxViewportDimensions));
        CHKPLAUS(viewportBoundsRange, RDF(viewportBoundsRange) <= -16384.0f, "%.1f", RDF(viewportBoundsRange));
        CHKPLAUS(viewportSubPixelBits, RD32(viewportSubPixelBits) >= 4u && RD32(viewportSubPixelBits) <= 16u, "%u", RD32(viewportSubPixelBits));
        CHKPLAUS(minMemoryMapAlignment, RDU64(minMemoryMapAlignment) >= 8ull, "%llu", (unsigned long long)RDU64(minMemoryMapAlignment));
        CHKPLAUS(minUniformBufferOffsetAlignment, RDU64(minUniformBufferOffsetAlignment) >= 16ull, "%llu", (unsigned long long)RDU64(minUniformBufferOffsetAlignment));
        CHKPLAUS(maxFramebufferWidth, RD32(maxFramebufferWidth) >= 8192u, "%u", RD32(maxFramebufferWidth));
        CHKPLAUS(framebufferColorSampleCounts, (RD32(framebufferColorSampleCounts) & 1u) != 0u, "0x%X", RD32(framebufferColorSampleCounts));
        CHKPLAUS(maxColorAttachments, RD32(maxColorAttachments) >= 4u && RD32(maxColorAttachments) <= 8u, "%u", RD32(maxColorAttachments));
        CHKPLAUS(framebufferNoAttachmentsSampleCounts, RD32(framebufferNoAttachmentsSampleCounts) != 0u, "0x%X", RD32(framebufferNoAttachmentsSampleCounts));
        CHKPLAUS(maxSampleMaskWords, RD32(maxSampleMaskWords) >= 1u && RD32(maxSampleMaskWords) <= 8u, "%u", RD32(maxSampleMaskWords));
        CHKPLAUS(timestampPeriod, RDF(timestampPeriod) > 0.0f && RDF(timestampPeriod) < 1e5f, "%.4f", RDF(timestampPeriod));
        CHKPLAUS(discreteQueuePriorities, RD32(discreteQueuePriorities) >= 1u, "%u", RD32(discreteQueuePriorities));
        CHKPLAUS(pointSizeRange, RDF(pointSizeRange) > 0.0f && RDF(pointSizeRange) < 128.0f, "%.2f", RDF(pointSizeRange));
        CHKPLAUS(nonCoherentAtomSize, RDU64(nonCoherentAtomSize) > 0ull, "%llu", (unsigned long long)RDU64(nonCoherentAtomSize));

        #undef RD32
        #undef RDU64
        #undef RDF
        #undef CHKPLAUS

        free(keeper);
    }

    PFN2(void, getQf, (VkPhysicalDevice, uint32_t*, VkQueueFamilyProperties*));
    getQf_pfn vkGetQf = (getQf_pfn)resolve(inst, "vkGetPhysicalDeviceQueueFamilyProperties");
    {
        uint32_t qc = 0;
        vkGetQf(devs[0], &qc, nullptr);
        for (int pass = 0; pass < 2; ++pass) {
            unsigned char s = pass ? 0x55 : 0xAA;
            unsigned char* buf = (unsigned char*)malloc(CAP);
            memset(buf, s, CAP);
            vkGetQf(devs[0], &qc, (VkQueueFamilyProperties*)buf);
            const size_t wrote = CAP - UntouchedTail(buf, CAP, s);
            if (pass == 0) {
                printf("\nVkQueueFamilyProperties: count=%u driver wrote %zu (our %zu, %.2f/entry)\n",
                       qc, wrote, sizeof(VkQueueFamilyProperties),
                       qc ? (double)wrote / qc : 0.0);
                if (qc && (((double)wrote / qc) > sizeof(VkQueueFamilyProperties))) ++g_fail;
            }
        }
    }

    PFN2(VkResult, getCaps, (VkPhysicalDevice, VkSurfaceKHR, VkSurfaceCapabilitiesKHR*));
    getCaps_pfn vkGetCaps = (getCaps_pfn)resolve(inst, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
    for (int pass = 0; pass < 2; ++pass) {
        unsigned char s = pass ? 0x55 : 0xAA;
        unsigned char* buf = (unsigned char*)malloc(CAP);
        memset(buf, s, CAP);
        vkGetCaps(devs[0], surf, (VkSurfaceCapabilitiesKHR*)buf);
        const size_t wrote = CAP - UntouchedTail(buf, CAP, s);
        if (pass == 0) {
            printf("VkSurfaceCapabilitiesKHR: driver wrote %zu (our %zu) -> %s\n",
                   wrote, sizeof(VkSurfaceCapabilitiesKHR),
                   wrote > sizeof(VkSurfaceCapabilitiesKHR) ? "** TOO SMALL **" : "ok");
            if (wrote > sizeof(VkSurfaceCapabilitiesKHR)) ++g_fail;
        }
    }

    PFN2(VkResult, enumExt, (VkPhysicalDevice, const char*, uint32_t*, VkExtensionProperties*));
    enumExt_pfn vkEnumExt = (enumExt_pfn)resolve(inst, "vkEnumerateDeviceExtensionProperties");
    {
        uint32_t ec = 0;
        vkEnumExt(devs[0], nullptr, &ec, nullptr);
        for (int pass = 0; pass < 2; ++pass) {
            unsigned char s = pass ? 0x55 : 0xAA;
            size_t cap = sizeof(VkExtensionProperties) * 512;
            unsigned char* buf = (unsigned char*)malloc(cap);
            memset(buf, s, cap);
            vkEnumExt(devs[0], nullptr, &ec, (VkExtensionProperties*)buf);
            const size_t wrote = cap - UntouchedTail(buf, cap, s);
            if (pass == 0) {
                printf("VkExtensionProperties: count=%u driver wrote %zu (our %zu = %.2f/entry)\n",
                       ec, wrote, sizeof(VkExtensionProperties),
                       ec ? (double)wrote / ec : 0.0);
                if (ec && ((double)wrote / ec) > sizeof(VkExtensionProperties)) ++g_fail;
            }
        }
    }

    DestroyWindow(hwnd);
    printf("\n%s (failures: %d)\n", g_fail ? "ABI PROBE FAILED" : "ABI PROBE PASSED", g_fail);
    return g_fail ? 1 : 0;
}
