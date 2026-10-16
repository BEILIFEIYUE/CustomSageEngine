// Layout probe for the hand-written Vulkan declarations.
//
// We do not ship the Vulkan SDK (the build must work on a box that only has the
// runtime loader `vulkan-1.dll`), so vulkan_min.h declares the API subset by
// hand.  That makes every struct layout ABI-critical: the loader and the ICD
// write those blobs straight into our memory.
//
// This probe asserts the expected x64 layout.  The same numbers are also pinned
// as static_asserts in vulkan_min.h, so this program is mostly a readable,
// runnable statement of what "correct" means - and it catches drift on any
// compiler the header is built with, not just MSVC.
//
// `check-vulkan-abi.sh` runs this, then abidiff.py (field lists vs the
// authoritative Khronos header) and icd_probe.cpp (write extent vs the real
// driver).
#include <cstdio>
#include <cstddef>
#include "vulkan_min.h"

static int g_fail = 0;

#define CHK(expr, want)                                                        \
    do {                                                                       \
        const size_t got_ = (size_t)(expr), want_ = (size_t)(want);             \
        const bool ok_ = (got_ == want_);                                       \
        if (!ok_) ++g_fail;                                                     \
        printf("  %-58s %6zu  %s\n", #expr, got_, ok_ ? "ok" : "** MISMATCH **");\
    } while (0)

int main()
{
    printf("=== VkPhysicalDeviceLimits (the struct that regressed) ===\n");
    CHK(sizeof(VkPhysicalDeviceLimits), 504);
    CHK(offsetof(VkPhysicalDeviceLimits, maxDrawIndirectCount), 264);
    CHK(offsetof(VkPhysicalDeviceLimits, maxSamplerLodBias), 268);
    CHK(offsetof(VkPhysicalDeviceLimits, maxSamplerAnisotropy), 272);
    CHK(offsetof(VkPhysicalDeviceLimits, maxViewports), 276);
    CHK(offsetof(VkPhysicalDeviceLimits, maxViewportDimensions), 280);
    CHK(offsetof(VkPhysicalDeviceLimits, viewportBoundsRange), 288);
    CHK(offsetof(VkPhysicalDeviceLimits, viewportSubPixelBits), 296);
    CHK(offsetof(VkPhysicalDeviceLimits, minMemoryMapAlignment), 304);
    CHK(offsetof(VkPhysicalDeviceLimits, minUniformBufferOffsetAlignment), 320);
    CHK(offsetof(VkPhysicalDeviceLimits, maxColorAttachments), 392);
    CHK(offsetof(VkPhysicalDeviceLimits, nonCoherentAtomSize), 496);

    printf("=== VkPhysicalDeviceProperties ===\n");
    CHK(sizeof(VkPhysicalDeviceSparseProperties), 20);
    CHK(sizeof(VkPhysicalDeviceProperties), 824);
    CHK(offsetof(VkPhysicalDeviceProperties, limits), 296);
    CHK(offsetof(VkPhysicalDeviceProperties, sparseProperties), 800);

    printf("=== unions written/read by the driver ===\n");
    CHK(sizeof(VkClearColorValue), 16);
    CHK(sizeof(VkClearValue), 16);

    printf("=== structs the loader/ICD write ===\n");
    CHK(sizeof(VkQueueFamilyProperties), 24);
    CHK(sizeof(VkExtensionProperties), 260);
    CHK(sizeof(VkSurfaceCapabilitiesKHR), 52);
    CHK(sizeof(VkSurfaceFormatKHR), 8);

    printf("=== structs we pass in ===\n");
    CHK(sizeof(VkWin32SurfaceCreateInfoKHR), 40);
    CHK(sizeof(VkSwapchainCreateInfoKHR), 104);
    CHK(sizeof(VkRenderPassCreateInfo), 64);
    CHK(sizeof(VkFramebufferCreateInfo), 64);
    CHK(sizeof(VkSubmitInfo), 72);
    CHK(sizeof(VkPresentInfoKHR), 64);
    CHK(sizeof(VkRenderPassBeginInfo), 64);
    CHK(sizeof(VkImageViewCreateInfo), 80);
    CHK(sizeof(VkSamplerCreateInfo), 80);
    CHK(sizeof(VkAttachmentDescription), 36);
    CHK(sizeof(VkAttachmentReference), 8);
    CHK(sizeof(VkSubpassDescription), 72);
    CHK(sizeof(VkSubpassDependency), 28);
    CHK(sizeof(VkDeviceCreateInfo), 72);
    CHK(sizeof(VkDeviceQueueCreateInfo), 40);
    CHK(sizeof(VkCommandPoolCreateInfo), 24);
    CHK(sizeof(VkCommandBufferAllocateInfo), 32);
    CHK(sizeof(VkCommandBufferBeginInfo), 32);
    CHK(sizeof(VkFenceCreateInfo), 24);
    CHK(sizeof(VkSemaphoreCreateInfo), 24);
    CHK(sizeof(VkInstanceCreateInfo), 64);
    CHK(sizeof(VkApplicationInfo), 48);

    printf("\n%s (failures: %d)\n", g_fail ? "LAYOUT PROBE FAILED" : "LAYOUT PROBE PASSED", g_fail);
    return g_fail ? 1 : 0;
}
