#pragma once
// ---------------------------------------------------------------------------
// Minimal, self-contained Vulkan declarations.
//
// Why not <vulkan/vulkan.h>?  The port must build on a machine without the
// Vulkan SDK installed (the build box has only the runtime loader
// `vulkan-1.dll`).  Shipping the SDK would make the build non-reproducible for
// everyone else, so we declare exactly the subset of the API the backend uses.
//
// Everything here is resolved at runtime through vkGetInstanceProcAddr /
// vkGetDeviceProcAddr, so we never link vulkan-1.lib either.
//
// Layout of the structs below is ABI-critical: the loader and the ICD write
// these blobs directly.  See the runtime canary checks in vk8_core.cpp, which
// verify that the declarations match the driver's actual layout before any
// value derived from them is trusted.
// ---------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>

using std::uint32_t;
using std::uint64_t;
using std::uint8_t;
using std::int32_t;
using std::size_t;

#define VK8_MAKE_API_VERSION(variant, major, minor, patch) \
    ((((uint32_t)(variant)) << 29) | (((uint32_t)(major)) << 22) | (((uint32_t)(minor)) << 12) | ((uint32_t)(patch)))

#define VK_API_VERSION_1_0 VK8_MAKE_API_VERSION(0, 1, 0, 0)

#define VK_TRUE  1u
#define VK_FALSE 0u

#define VK_WHOLE_SIZE (~0ull)

// --- opaque handles --------------------------------------------------------
#define VK8_DEFINE_HANDLE(name) struct name##_T; using name = name##_T*
VK8_DEFINE_HANDLE(VkInstance);
VK8_DEFINE_HANDLE(VkPhysicalDevice);
VK8_DEFINE_HANDLE(VkDevice);
VK8_DEFINE_HANDLE(VkQueue);
VK8_DEFINE_HANDLE(VkSurfaceKHR);
VK8_DEFINE_HANDLE(VkSwapchainKHR);
VK8_DEFINE_HANDLE(VkImageView);
VK8_DEFINE_HANDLE(VkRenderPass);
VK8_DEFINE_HANDLE(VkFramebuffer);
VK8_DEFINE_HANDLE(VkCommandPool);
VK8_DEFINE_HANDLE(VkCommandBuffer);
VK8_DEFINE_HANDLE(VkSemaphore);
VK8_DEFINE_HANDLE(VkFence);
VK8_DEFINE_HANDLE(VkImage);
VK8_DEFINE_HANDLE(VkShaderModule);
VK8_DEFINE_HANDLE(VkPipeline);
VK8_DEFINE_HANDLE(VkPipelineLayout);
VK8_DEFINE_HANDLE(VkBuffer);
VK8_DEFINE_HANDLE(VkDeviceMemory);
VK8_DEFINE_HANDLE(VkDescriptorSetLayout);
VK8_DEFINE_HANDLE(VkDescriptorPool);
VK8_DEFINE_HANDLE(VkDescriptorSet);
VK8_DEFINE_HANDLE(VkSampler);
VK8_DEFINE_HANDLE(VkBufferView);
VK8_DEFINE_HANDLE(VkQueryPool);
VK8_DEFINE_HANDLE(VkEvent);

using VkFlags     = uint32_t;
using VkBool32    = uint32_t;
using VkDeviceSize = uint64_t;
using VkCompositeAlphaFlagsKHR   = VkFlags;
using VkSurfaceTransformFlagsKHR = VkFlags;
using VkSampleCountFlags         = VkFlags;
using VkImageUsageFlags          = VkFlags;
#define VK8_NULL_HANDLE nullptr

// --- enums / bitfields -----------------------------------------------------
using VkStructureType = int32_t;
#define VK_STRUCTURE_TYPE_APPLICATION_INFO                        0
#define VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO                    1
#define VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO                2
#define VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO                      3
#define VK_STRUCTURE_TYPE_SUBMIT_INFO                             4
#define VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO                    5
#define VK_STRUCTURE_TYPE_FENCE_CREATE_INFO                       8
#define VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO                   9
#define VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO                      12
#define VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO                       14
#define VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO                  15
#define VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO             30
#define VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO                 38
#define VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO                39
#define VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO            40
#define VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO               42
#define VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO                 37
#define VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO                  43
#define VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO           28
#define VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO               16
#define VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR              1000001000
#define VK_STRUCTURE_TYPE_PRESENT_INFO_KHR                       1000001001
#define VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR          1000009000
#define VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO       32
#define VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO             33
#define VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO            34
#define VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET                    35
#define VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO                     31

using VkResult = int32_t;
#define VK_SUCCESS                       0
#define VK_NOT_READY                     1
#define VK_TIMEOUT                       2
#define VK_INCOMPLETE                    5
#define VK_ERROR_OUT_OF_HOST_MEMORY     (-1)
#define VK_ERROR_OUT_OF_DEVICE_MEMORY   (-2)
#define VK_ERROR_INITIALIZATION_FAILED  (-3)
#define VK_ERROR_DEVICE_LOST            (-4)
#define VK_ERROR_LAYER_NOT_PRESENT      (-6)
#define VK_ERROR_EXTENSION_NOT_PRESENT  (-7)
#define VK_ERROR_INCOMPATIBLE_DRIVER    (-9)
#define VK_ERROR_SURFACE_LOST_KHR     (-1000000000)
#define VK_ERROR_OUT_OF_DATE_KHR      (-1000001004)
#define VK_SUBOPTIMAL_KHR              1000001003

#define VK_MAX_PHYSICAL_DEVICE_NAME_SIZE 256
#define VK_UUID_SIZE 16

// VkImageLayout
#define VK_IMAGE_LAYOUT_UNDEFINED                        0
#define VK_IMAGE_LAYOUT_GENERAL                          1
#define VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL         2
#define VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL         5
#define VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL             7
#define VK_IMAGE_LAYOUT_PRESENT_SRC_KHR             1000001002

// VkImageAspectFlags
#define VK_IMAGE_ASPECT_COLOR_BIT 0x00000001u
#define VK_IMAGE_ASPECT_DEPTH_BIT 0x00000002u

// VkImageUsageFlags
#define VK_IMAGE_USAGE_TRANSFER_SRC_BIT            0x00000001u
#define VK_IMAGE_USAGE_TRANSFER_DST_BIT            0x00000002u
#define VK_IMAGE_USAGE_SAMPLED_BIT                 0x00000004u
#define VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT        0x00000010u
#define VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT 0x00000020u

// VkFormat (subset)
using VkFormat = int32_t;
#define VK_FORMAT_UNDEFINED                0
#define VK_FORMAT_R8G8B8A8_UNORM          37
#define VK_FORMAT_R8G8B8A8_SRGB           43
#define VK_FORMAT_B8G8R8A8_UNORM          44
#define VK_FORMAT_B8G8R8A8_SRGB           50
#define VK_FORMAT_A8B8G8R8_UNORM_PACK32   51
#define VK_FORMAT_D16_UNORM               124
#define VK_FORMAT_D32_SFLOAT              126
#define VK_FORMAT_D24_UNORM_S8_UINT       129

// VkColorSpaceKHR
using VkColorSpaceKHR = int32_t;
#define VK_COLOR_SPACE_SRGB_NONLINEAR_KHR 0

// VkPresentModeKHR
using VkPresentModeKHR = int32_t;
#define VK_PRESENT_MODE_IMMEDIATE_KHR    0
#define VK_PRESENT_MODE_MAILBOX_KHR      1
#define VK_PRESENT_MODE_FIFO_KHR         2
#define VK_PRESENT_MODE_FIFO_RELAXED_KHR 3

// VkCompositeAlphaFlagBitsKHR
#define VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR          0x00000001u
#define VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR  0x00000002u
#define VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR 0x00000004u
#define VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR         0x00000008u

// VkSurfaceTransformFlagBitsKHR
#define VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR 0x00000001u

// VkImageViewType
#define VK_IMAGE_VIEW_TYPE_1D 0
#define VK_IMAGE_VIEW_TYPE_2D 1
#define VK_IMAGE_VIEW_TYPE_3D 2

// VkSharingMode
#define VK_SHARING_MODE_EXCLUSIVE 0
#define VK_SHARING_MODE_CONCURRENT 1

// VkQueueFlagBits
#define VK_QUEUE_GRAPHICS_BIT       0x00000001u
#define VK_QUEUE_COMPUTE_BIT        0x00000002u
#define VK_QUEUE_TRANSFER_BIT       0x00000004u
#define VK_QUEUE_SPARSE_BINDING_BIT 0x00000008u

// VkAttachmentLoadOp / StoreOp
#define VK_ATTACHMENT_LOAD_OP_LOAD     0
#define VK_ATTACHMENT_LOAD_OP_CLEAR    1
#define VK_ATTACHMENT_LOAD_OP_DONT_CARE 2
#define VK_ATTACHMENT_STORE_OP_STORE   0
#define VK_ATTACHMENT_STORE_OP_DONT_CARE 1

// VkSampleCountFlagBits
#define VK_SAMPLE_COUNT_1_BIT  0x00000001u
#define VK_SAMPLE_COUNT_2_BIT  0x00000002u
#define VK_SAMPLE_COUNT_4_BIT  0x00000004u
#define VK_SAMPLE_COUNT_8_BIT  0x00000008u
#define VK_SAMPLE_COUNT_16_BIT 0x00000010u

// VkPipelineBindPoint
#define VK_PIPELINE_BIND_POINT_GRAPHICS 0

// VkSubpassContents
#define VK_SUBPASS_CONTENTS_INLINE 0

// Special subpass index identifying the implicit "outside the render pass"
// scope in VkSubpassDependency.
#define VK_SUBPASS_EXTERNAL 0xFFFFFFFFu

// VkPipelineStageFlagBits
#define VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT              0x00000001u
#define VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT            0x00000002u
#define VK_PIPELINE_STAGE_VERTEX_INPUT_BIT             0x00000004u
#define VK_PIPELINE_STAGE_VERTEX_SHADER_BIT            0x00000008u
#define VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT          0x00000010u
#define VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT     0x00000100u
#define VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT      0x00000200u
#define VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT  0x00000400u
#define VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT           0x00000800u
#define VK_PIPELINE_STAGE_TRANSFER_BIT                 0x00001000u
#define VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT           0x00002000u
#define VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT             0x00008000u
#define VK_PIPELINE_STAGE_ALL_COMMANDS_BIT             0x00010000u

// VkAccessFlagBits
#define VK_ACCESS_INDIRECT_COMMAND_READ_BIT   0x00000001u
#define VK_ACCESS_INDEX_READ_BIT              0x00000002u
#define VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT   0x00000004u
#define VK_ACCESS_UNIFORM_READ_BIT            0x00000008u
#define VK_ACCESS_SHADER_READ_BIT             0x00000020u
#define VK_ACCESS_COLOR_ATTACHMENT_READ_BIT   0x00000080u
#define VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT  0x00000100u
#define VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT  0x00000200u
#define VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT 0x00000400u
#define VK_ACCESS_TRANSFER_READ_BIT           0x00000800u
#define VK_ACCESS_TRANSFER_WRITE_BIT          0x00001000u
#define VK_ACCESS_MEMORY_READ_BIT             0x00008000u
#define VK_ACCESS_MEMORY_WRITE_BIT            0x00010000u

// VkDependencyFlags
#define VK_DEPENDENCY_BY_REGION_BIT 0x00000001u

// VkCommandBufferUsageFlags
#define VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT 0x00000001u

// VkCommandBufferLevel
#define VK_COMMAND_BUFFER_LEVEL_PRIMARY 0

// VkCommandPoolCreateFlags
#define VK_COMMAND_POOL_CREATE_TRANSIENT_BIT            0x00000001u
#define VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT 0x00000002u

// VkFenceCreateFlags
#define VK_FENCE_CREATE_SIGNALED_BIT 0x00000001u

// VkPhysicalDeviceType
using VkPhysicalDeviceType = int32_t;
#define VK_PHYSICAL_DEVICE_TYPE_OTHER          0
#define VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU 1
#define VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU   2
#define VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU    3
#define VK_PHYSICAL_DEVICE_TYPE_CPU            4

// VkComponentSwizzle
#define VK_COMPONENT_SWIZZLE_IDENTITY 0

#define VK8_UINT32_MAX 0xFFFFFFFFu

// --- structs ---------------------------------------------------------------
struct VkExtent2D { uint32_t width; uint32_t height; };
struct VkExtent3D { uint32_t width; uint32_t height; uint32_t depth; };
struct VkOffset2D { int32_t x; int32_t y; };
struct VkOffset3D { int32_t x; int32_t y; int32_t z; };
struct VkRect2D { VkOffset2D offset; VkExtent2D extent; };
struct VkComponentMapping { int32_t r, g, b, a; };
struct VkImageSubresourceRange {
    VkFlags aspectMask; uint32_t baseMipLevel; uint32_t levelCount;
    uint32_t baseArrayLayer; uint32_t layerCount;
};

struct VkApplicationInfo {
    VkStructureType sType; const void* pNext;
    const char* pApplicationName; uint32_t applicationVersion;
    const char* pEngineName; uint32_t engineVersion; uint32_t apiVersion;
};

struct VkInstanceCreateInfo {
    VkStructureType sType; const void* pNext; VkFlags flags;
    const VkApplicationInfo* pApplicationInfo;
    uint32_t enabledLayerCount; const char* const* ppEnabledLayerNames;
    uint32_t enabledExtensionCount; const char* const* ppEnabledExtensionNames;
};

struct VkWin32SurfaceCreateInfoKHR {
    VkStructureType sType; const void* pNext; VkFlags flags;
    void* hinstance; void* hwnd;
};

// VkPhysicalDeviceLimits -- full Vulkan 1.0+ layout.  The order of these fields
// is fixed by the spec and has never changed; it is reproduced here so that the
// offsets match what the ICD writes.  Verified at runtime by VK8_ValidateDeviceInfo.
struct VkPhysicalDeviceLimits {
    uint32_t             maxImageDimension1D;
    uint32_t             maxImageDimension2D;
    uint32_t             maxImageDimension3D;
    uint32_t             maxImageDimensionCube;
    uint32_t             maxImageArrayLayers;
    uint32_t             maxTexelBufferElements;
    uint32_t             maxUniformBufferRange;
    uint32_t             maxStorageBufferRange;
    uint32_t             maxPushConstantsSize;
    uint32_t             maxMemoryAllocationCount;
    uint32_t             maxSamplerAllocationCount;
    VkDeviceSize         bufferImageGranularity;
    VkDeviceSize         sparseAddressSpaceSize;
    uint32_t             maxBoundDescriptorSets;
    uint32_t             maxPerStageDescriptorSamplers;
    uint32_t             maxPerStageDescriptorUniformBuffers;
    uint32_t             maxPerStageDescriptorStorageBuffers;
    uint32_t             maxPerStageDescriptorSampledImages;
    uint32_t             maxPerStageDescriptorStorageImages;
    uint32_t             maxPerStageDescriptorInputAttachments;
    uint32_t             maxPerStageResources;
    uint32_t             maxDescriptorSetSamplers;
    uint32_t             maxDescriptorSetUniformBuffers;
    uint32_t             maxDescriptorSetUniformBuffersDynamic;
    uint32_t             maxDescriptorSetStorageBuffers;
    uint32_t             maxDescriptorSetStorageBuffersDynamic;
    uint32_t             maxDescriptorSetSampledImages;
    uint32_t             maxDescriptorSetStorageImages;
    uint32_t             maxDescriptorSetInputAttachments;
    uint32_t             maxVertexInputAttributes;
    uint32_t             maxVertexInputBindings;
    uint32_t             maxVertexInputAttributeOffset;
    uint32_t             maxVertexInputBindingStride;
    uint32_t             maxVertexOutputComponents;
    uint32_t             maxTessellationGenerationLevel;
    uint32_t             maxTessellationPatchSize;
    uint32_t             maxTessellationControlPerVertexInputComponents;
    uint32_t             maxTessellationControlPerVertexOutputComponents;
    uint32_t             maxTessellationControlPerPatchOutputComponents;
    uint32_t             maxTessellationControlTotalOutputComponents;
    uint32_t             maxTessellationEvaluationInputComponents;
    uint32_t             maxTessellationEvaluationOutputComponents;
    uint32_t             maxGeometryShaderInvocations;
    uint32_t             maxGeometryInputComponents;
    uint32_t             maxGeometryOutputComponents;
    uint32_t             maxGeometryOutputVertices;
    uint32_t             maxGeometryTotalOutputComponents;
    uint32_t             maxFragmentInputComponents;
    uint32_t             maxFragmentOutputAttachments;
    uint32_t             maxFragmentDualSrcAttachments;
    uint32_t             maxFragmentCombinedOutputResources;
    uint32_t             maxComputeSharedMemorySize;
    uint32_t             maxComputeWorkGroupCount[3];
    uint32_t             maxComputeWorkGroupInvocations;
    uint32_t             maxComputeWorkGroupSize[3];
    uint32_t             subPixelPrecisionBits;
    uint32_t             subTexelPrecisionBits;
    uint32_t             mipmapPrecisionBits;
    uint32_t             maxDrawIndexedIndexValue;
    uint32_t             maxDrawIndirectCount;
    float                maxSamplerLodBias;
    float                maxSamplerAnisotropy;
    // maxViewports sits between maxSamplerAnisotropy and maxViewportDimensions.
    // Omitting it shifts every following field by 4 bytes and pads the struct to
    // 500, which makes the whole VkPhysicalDeviceProperties 8 bytes short of the
    // driver's 824 -> the ICD's vkGetPhysicalDeviceProperties() smashes the
    // stack cookie and the process dies with STATUS_STACK_BUFFER_OVERRUN.
    uint32_t             maxViewports;
    uint32_t             maxViewportDimensions[2];
    float                viewportBoundsRange[2];
    uint32_t             viewportSubPixelBits;
    size_t               minMemoryMapAlignment;
    VkDeviceSize         minTexelBufferOffsetAlignment;
    VkDeviceSize         minUniformBufferOffsetAlignment;
    VkDeviceSize         minStorageBufferOffsetAlignment;
    int32_t              minTexelOffset;
    uint32_t             maxTexelOffset;
    int32_t              minTexelGatherOffset;
    uint32_t             maxTexelGatherOffset;
    float                minInterpolationOffset;
    float                maxInterpolationOffset;
    uint32_t             subPixelInterpolationOffsetBits;
    uint32_t             maxFramebufferWidth;
    uint32_t             maxFramebufferHeight;
    uint32_t             maxFramebufferLayers;
    VkFlags              framebufferColorSampleCounts;
    VkFlags              framebufferDepthSampleCounts;
    VkFlags              framebufferStencilSampleCounts;
    VkFlags              framebufferNoAttachmentsSampleCounts;
    uint32_t             maxColorAttachments;
    VkFlags              sampledImageColorSampleCounts;
    VkFlags              sampledImageIntegerSampleCounts;
    VkFlags              sampledImageDepthSampleCounts;
    VkFlags              sampledImageStencilSampleCounts;
    VkFlags              storageImageSampleCounts;
    uint32_t             maxSampleMaskWords;
    VkBool32             timestampComputeAndGraphics;
    float                timestampPeriod;
    uint32_t             maxClipDistances;
    uint32_t             maxCullDistances;
    uint32_t             maxCombinedClipAndCullDistances;
    uint32_t             discreteQueuePriorities;
    float                pointSizeRange[2];
    float                lineWidthRange[2];
    float                pointSizeGranularity;
    float                lineWidthGranularity;
    VkBool32             strictLines;
    VkBool32             standardSampleLocations;
    VkDeviceSize         optimalBufferCopyOffsetAlignment;
    VkDeviceSize         optimalBufferCopyRowPitchAlignment;
    VkDeviceSize         nonCoherentAtomSize;
};

struct VkPhysicalDeviceSparseProperties {
    VkBool32 residencyStandard2DBlockShape;
    VkBool32 residencyStandard2DMultisampleBlockShape;
    VkBool32 residencyStandard3DBlockShape;
    VkBool32 residencyAlignedMipSize;
    VkBool32 residencyNonResidentStrict;
};

struct VkPhysicalDeviceProperties {
    uint32_t                          apiVersion;
    uint32_t                          driverVersion;
    uint32_t                          vendorID;
    uint32_t                          deviceID;
    VkPhysicalDeviceType              deviceType;
    char                              deviceName[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE];
    uint8_t                           pipelineCacheUUID[VK_UUID_SIZE];
    VkPhysicalDeviceLimits            limits;
    VkPhysicalDeviceSparseProperties  sparseProperties;
};

struct VkQueueFamilyProperties {
    VkFlags  queueFlags;
    uint32_t queueCount;
    uint32_t timestampValidBits;
    VkExtent3D minImageTransferGranularity;
};

struct VkSurfaceCapabilitiesKHR {
    uint32_t          minImageCount;
    uint32_t          maxImageCount;
    VkExtent2D        currentExtent;
    VkExtent2D        minImageExtent;
    VkExtent2D        maxImageExtent;
    uint32_t          maxImageArrayLayers;
    VkFlags           supportedTransforms;
    VkFlags           currentTransform;
    VkFlags           supportedCompositeAlpha;
    VkFlags           supportedUsageFlags;
};

struct VkSurfaceFormatKHR { VkFormat format; VkColorSpaceKHR colorSpace; };

struct VkSwapchainCreateInfoKHR {
    VkStructureType  sType; const void* pNext; VkFlags flags;
    VkSurfaceKHR     surface;
    uint32_t         minImageCount;
    VkFormat         imageFormat;
    VkColorSpaceKHR  imageColorSpace;
    VkExtent2D       imageExtent;
    uint32_t         imageArrayLayers;
    VkFlags          imageUsage;
    int32_t          imageSharingMode;
    uint32_t         queueFamilyIndexCount;
    const uint32_t*  pQueueFamilyIndices;
    VkFlags          preTransform;
    VkFlags          compositeAlpha;
    VkPresentModeKHR presentMode;
    VkBool32         clipped;
    VkSwapchainKHR   oldSwapchain;
};

struct VkDeviceQueueCreateInfo {
    VkStructureType sType; const void* pNext; VkFlags flags;
    uint32_t queueFamilyIndex; uint32_t queueCount; const float* pQueuePriorities;
};

struct VkDeviceCreateInfo {
    VkStructureType  sType; const void* pNext; VkFlags flags;
    uint32_t         queueCreateInfoCount; const VkDeviceQueueCreateInfo* pQueueCreateInfos;
    uint32_t         enabledLayerCount; const char* const* ppEnabledLayerNames;
    uint32_t         enabledExtensionCount; const char* const* ppEnabledExtensionNames;
    const void*      pEnabledFeatures;
};

struct VkExtensionProperties { char extensionName[256]; uint32_t specVersion; };
struct VkLayerProperties { char layerName[256]; uint32_t specVersion; uint32_t implementationVersion; char description[256]; };

struct VkImageViewCreateInfo {
    VkStructureType sType; const void* pNext; VkFlags flags;
    VkImage image; int32_t viewType; VkFormat format;
    VkComponentMapping components; VkImageSubresourceRange subresourceRange;
};

struct VkAttachmentDescription {
    VkFlags flags; VkFormat format; VkFlags samples;
    int32_t loadOp; int32_t storeOp; int32_t stencilLoadOp; int32_t stencilStoreOp;
    int32_t initialLayout; int32_t finalLayout;
};

struct VkAttachmentReference { uint32_t attachment; int32_t layout; };

struct VkSubpassDescription {
    VkFlags flags; int32_t pipelineBindPoint;
    uint32_t inputAttachmentCount; const VkAttachmentReference* pInputAttachments;
    uint32_t colorAttachmentCount; const VkAttachmentReference* pColorAttachments;
    const VkAttachmentReference* pResolveAttachments;
    const VkAttachmentReference* pDepthStencilAttachment;
    uint32_t preserveAttachmentCount; const uint32_t* pPreserveAttachments;
};

struct VkSubpassDependency {
    uint32_t srcSubpass; uint32_t dstSubpass;
    VkFlags  srcStageMask; VkFlags dstStageMask;
    VkFlags  srcAccessMask; VkFlags dstAccessMask; VkFlags dependencyFlags;
};

struct VkRenderPassCreateInfo {
    VkStructureType sType; const void* pNext; VkFlags flags;
    uint32_t attachmentCount; const VkAttachmentDescription* pAttachments;
    uint32_t subpassCount; const VkSubpassDescription* pSubpasses;
    uint32_t dependencyCount; const VkSubpassDependency* pDependencies;
};

struct VkFramebufferCreateInfo {
    VkStructureType sType; const void* pNext; VkFlags flags;
    VkRenderPass renderPass;
    uint32_t attachmentCount; const VkImageView* pAttachments;
    uint32_t width; uint32_t height; uint32_t layers;
};

struct VkCommandPoolCreateInfo {
    VkStructureType sType; const void* pNext; VkFlags flags; uint32_t queueFamilyIndex;
};

struct VkCommandBufferAllocateInfo {
    VkStructureType sType; const void* pNext;
    VkCommandPool commandPool; int32_t level; uint32_t commandBufferCount;
};

struct VkCommandBufferInheritanceInfo {
    VkStructureType sType; const void* pNext;
    VkRenderPass renderPass; uint32_t subpass; VkFramebuffer framebuffer;
    VkBool32 occlusionQueryEnable; VkFlags queryFlags; VkFlags pipelineStatistics;
};

struct VkCommandBufferBeginInfo {
    VkStructureType sType; const void* pNext; VkFlags flags;
    const VkCommandBufferInheritanceInfo* pInheritanceInfo;
};

// VkClearColorValue and VkClearValue are UNIONS in Vulkan, not structs: the
// first is 16 bytes (four channels), the second is 16 (max of color /
// depthStencil).  Declaring VkClearColorValue as a struct makes it 48 and the
// whole VkClearValue array stride wrong.
union VkClearColorValue { float float32[4]; int32_t int32[4]; uint32_t uint32[4]; };
struct VkClearDepthStencilValue { float depth; uint32_t stencil; };
union VkClearValue { VkClearColorValue color; VkClearDepthStencilValue depthStencil; };

struct VkRenderPassBeginInfo {
    VkStructureType sType; const void* pNext;
    VkRenderPass renderPass; VkFramebuffer framebuffer; VkRect2D renderArea;
    uint32_t clearValueCount; const VkClearValue* pClearValues;
};

struct VkSubmitInfo {
    VkStructureType sType; const void* pNext;
    uint32_t waitSemaphoreCount; const VkSemaphore* pWaitSemaphores;
    const VkFlags* pWaitDstStageMask;
    uint32_t commandBufferCount; const VkCommandBuffer* pCommandBuffers;
    uint32_t signalSemaphoreCount; const VkSemaphore* pSignalSemaphores;
};

struct VkPresentInfoKHR {
    VkStructureType sType; const void* pNext;
    uint32_t waitSemaphoreCount; const VkSemaphore* pWaitSemaphores;
    uint32_t swapchainCount; const VkSwapchainKHR* pSwapchains;
    const uint32_t* pImageIndices; VkResult* pResults;
};

struct VkSemaphoreCreateInfo { VkStructureType sType; const void* pNext; VkFlags flags; };
struct VkFenceCreateInfo { VkStructureType sType; const void* pNext; VkFlags flags; };

struct VkMemoryAllocateInfo {
    VkStructureType sType; const void* pNext;
    VkDeviceSize allocationSize; uint32_t memoryTypeIndex;
};

struct VkBufferCreateInfo {
    VkStructureType sType; const void* pNext; VkFlags flags;
    VkDeviceSize size; VkFlags usage; int32_t sharingMode;
    uint32_t queueFamilyIndexCount; const uint32_t* pQueueFamilyIndices;
};

struct VkSamplerCreateInfo {
    VkStructureType sType; const void* pNext; VkFlags flags;
    int32_t magFilter, minFilter, mipmapMode;
    int32_t addressModeU, addressModeV, addressModeW;
    float mipLodBias; VkBool32 anisotropyEnable; float maxAnisotropy;
    VkBool32 compareEnable; int32_t compareOp;
    float minLod, maxLod; int32_t borderColor; VkBool32 unnormalizedCoordinates;
};

// --- ABI canaries ----------------------------------------------------------
// The loader and the ICD write these structs directly, so the declarations above
// must match the Khronos layout byte for byte.  These assertions pin the x64
// layout at compile time; scripts/win64/check-vulkan-abi.sh additionally diffs
// the field lists against the authoritative Khronos header, and the runtime
// probe in ThatSameScript verifies the write extent against the real ICD.
//
// Regression this guards against: `maxViewports` was missing from
// VkPhysicalDeviceLimits, which made sizeof(VkPhysicalDeviceLimits) 500 instead
// of 504 and sizeof(VkPhysicalDeviceProperties) 816 instead of 824.  The ICD
// then wrote 8 bytes past the end of the struct, smashing the /GS stack cookie
// and killing VK8_Init with STATUS_STACK_BUFFER_OVERRUN - while every field we
// happened to read still looked correct, so it was invisible until the exact
// write extent was measured with a sentinel-filled buffer.
static_assert(sizeof(VkPhysicalDeviceLimits) == 504,
              "VkPhysicalDeviceLimits layout drifted from the Vulkan ABI");
static_assert(sizeof(VkPhysicalDeviceSparseProperties) == 20,
              "VkPhysicalDeviceSparseProperties layout drifted");
static_assert(sizeof(VkPhysicalDeviceProperties) == 824,
              "VkPhysicalDeviceProperties layout drifted from the Vulkan ABI");
static_assert(offsetof(VkPhysicalDeviceProperties, limits) == 296,
              "VkPhysicalDeviceProperties::limits must start at offset 296");
static_assert(offsetof(VkPhysicalDeviceProperties, sparseProperties) == 800,
              "VkPhysicalDeviceProperties::sparseProperties must start at offset 800");
static_assert(offsetof(VkPhysicalDeviceLimits, maxViewports) == 276,
              "VkPhysicalDeviceLimits::maxViewports must be at offset 276");
static_assert(offsetof(VkPhysicalDeviceLimits, maxViewportDimensions) == 280,
              "VkPhysicalDeviceLimits::maxViewportDimensions must be at offset 280");
static_assert(offsetof(VkPhysicalDeviceLimits, viewportSubPixelBits) == 296,
              "VkPhysicalDeviceLimits::viewportSubPixelBits must be at offset 296");
static_assert(offsetof(VkPhysicalDeviceLimits, minMemoryMapAlignment) == 304,
              "VkPhysicalDeviceLimits::minMemoryMapAlignment must be at offset 304");
static_assert(offsetof(VkPhysicalDeviceLimits, nonCoherentAtomSize) == 496,
              "VkPhysicalDeviceLimits::nonCoherentAtomSize must be at offset 496");
// VkClearColorValue / VkClearValue must be 16-byte unions, not 48-byte structs,
// or cmdBeginRenderPass reads the clear colour from the wrong place.
static_assert(sizeof(VkClearColorValue) == 16, "VkClearColorValue must be a 16-byte union");
static_assert(sizeof(VkClearValue) == 16, "VkClearValue must be a 16-byte union");

// --- PFN typedefs ----------------------------------------------------------
#define VK8_PFN(ret, name, args) typedef ret (*name##_fn) args

VK8_PFN(void, PFN_vkVoidFunction, (void));

// global
VK8_PFN(VkResult, PFN_vkCreateInstance, (const VkInstanceCreateInfo*, const void*, VkInstance*));
VK8_PFN(VkResult, PFN_vkEnumerateInstanceExtensionProperties, (const char*, uint32_t*, VkExtensionProperties*));
VK8_PFN(PFN_vkVoidFunction_fn, PFN_vkGetInstanceProcAddr, (VkInstance, const char*));
VK8_PFN(PFN_vkVoidFunction_fn, PFN_vkGetDeviceProcAddr, (VkDevice, const char*));

// instance level
VK8_PFN(void,     PFN_vkDestroyInstance, (VkInstance, const void*));
VK8_PFN(VkResult, PFN_vkEnumeratePhysicalDevices, (VkInstance, uint32_t*, VkPhysicalDevice*));
VK8_PFN(void,     PFN_vkGetPhysicalDeviceProperties, (VkPhysicalDevice, VkPhysicalDeviceProperties*));
VK8_PFN(void,     PFN_vkGetPhysicalDeviceFeatures, (VkPhysicalDevice, void*));
VK8_PFN(void,     PFN_vkGetPhysicalDeviceQueueFamilyProperties, (VkPhysicalDevice, uint32_t*, VkQueueFamilyProperties*));
VK8_PFN(VkResult, PFN_vkEnumerateDeviceExtensionProperties, (VkPhysicalDevice, const char*, uint32_t*, VkExtensionProperties*));
VK8_PFN(VkResult, PFN_vkCreateDevice, (VkPhysicalDevice, const VkDeviceCreateInfo*, const void*, VkDevice*));
VK8_PFN(VkResult, PFN_vkCreateWin32SurfaceKHR, (VkInstance, const VkWin32SurfaceCreateInfoKHR*, const void*, VkSurfaceKHR*));
VK8_PFN(void,     PFN_vkDestroySurfaceKHR, (VkInstance, VkSurfaceKHR, const void*));
VK8_PFN(VkResult, PFN_vkGetPhysicalDeviceSurfaceSupportKHR, (VkPhysicalDevice, uint32_t, VkSurfaceKHR, VkBool32*));
VK8_PFN(VkResult, PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR, (VkPhysicalDevice, VkSurfaceKHR, VkSurfaceCapabilitiesKHR*));
VK8_PFN(VkResult, PFN_vkGetPhysicalDeviceSurfaceFormatsKHR, (VkPhysicalDevice, VkSurfaceKHR, uint32_t*, VkSurfaceFormatKHR*));
VK8_PFN(VkResult, PFN_vkGetPhysicalDeviceSurfacePresentModesKHR, (VkPhysicalDevice, VkSurfaceKHR, uint32_t*, VkPresentModeKHR*));
VK8_PFN(VkResult, PFN_vkCreateSwapchainKHR, (VkDevice, const VkSwapchainCreateInfoKHR*, const void*, VkSwapchainKHR*));
VK8_PFN(void,     PFN_vkDestroySwapchainKHR, (VkDevice, VkSwapchainKHR, const void*));
VK8_PFN(VkResult, PFN_vkGetSwapchainImagesKHR, (VkDevice, VkSwapchainKHR, uint32_t*, VkImage*));
VK8_PFN(VkResult, PFN_vkAcquireNextImageKHR, (VkDevice, VkSwapchainKHR, uint64_t, VkSemaphore, VkFence, uint32_t*));
VK8_PFN(VkResult, PFN_vkQueuePresentKHR, (VkQueue, const VkPresentInfoKHR*));
VK8_PFN(VkResult, PFN_vkDeviceWaitIdle, (VkDevice));

// device level
VK8_PFN(void,     PFN_vkDestroyDevice, (VkDevice, const void*));
VK8_PFN(void,     PFN_vkGetDeviceQueue, (VkDevice, uint32_t, uint32_t, VkQueue*));
VK8_PFN(VkResult, PFN_vkCreateImageView, (VkDevice, const VkImageViewCreateInfo*, const void*, VkImageView*));
VK8_PFN(void,     PFN_vkDestroyImageView, (VkDevice, VkImageView, const void*));
VK8_PFN(VkResult, PFN_vkCreateRenderPass, (VkDevice, const VkRenderPassCreateInfo*, const void*, VkRenderPass*));
VK8_PFN(void,     PFN_vkDestroyRenderPass, (VkDevice, VkRenderPass, const void*));
VK8_PFN(VkResult, PFN_vkCreateFramebuffer, (VkDevice, const VkFramebufferCreateInfo*, const void*, VkFramebuffer*));
VK8_PFN(void,     PFN_vkDestroyFramebuffer, (VkDevice, VkFramebuffer, const void*));
VK8_PFN(VkResult, PFN_vkCreateCommandPool, (VkDevice, const VkCommandPoolCreateInfo*, const void*, VkCommandPool*));
VK8_PFN(void,     PFN_vkDestroyCommandPool, (VkDevice, VkCommandPool, const void*));
VK8_PFN(VkResult, PFN_vkAllocateCommandBuffers, (VkDevice, const VkCommandBufferAllocateInfo*, VkCommandBuffer*));
VK8_PFN(VkResult, PFN_vkBeginCommandBuffer, (VkCommandBuffer, const VkCommandBufferBeginInfo*));
VK8_PFN(VkResult, PFN_vkEndCommandBuffer, (VkCommandBuffer));
VK8_PFN(void,     PFN_vkCmdBeginRenderPass, (VkCommandBuffer, const VkRenderPassBeginInfo*, int32_t));
VK8_PFN(void,     PFN_vkCmdEndRenderPass, (VkCommandBuffer));
VK8_PFN(VkResult, PFN_vkCreateSemaphore, (VkDevice, const VkSemaphoreCreateInfo*, const void*, VkSemaphore*));
VK8_PFN(void,     PFN_vkDestroySemaphore, (VkDevice, VkSemaphore, const void*));
VK8_PFN(VkResult, PFN_vkCreateFence, (VkDevice, const VkFenceCreateInfo*, const void*, VkFence*));
VK8_PFN(void,     PFN_vkDestroyFence, (VkDevice, VkFence, const void*));
VK8_PFN(VkResult, PFN_vkWaitForFences, (VkDevice, uint32_t, const VkFence*, VkBool32, uint64_t));
VK8_PFN(VkResult, PFN_vkResetFences, (VkDevice, uint32_t, const VkFence*));
VK8_PFN(VkResult, PFN_vkQueueSubmit, (VkQueue, uint32_t, const VkSubmitInfo*, VkFence));
VK8_PFN(VkResult, PFN_vkQueueWaitIdle, (VkQueue));
VK8_PFN(VkResult, PFN_vkResetCommandBuffer, (VkCommandBuffer, VkFlags));
