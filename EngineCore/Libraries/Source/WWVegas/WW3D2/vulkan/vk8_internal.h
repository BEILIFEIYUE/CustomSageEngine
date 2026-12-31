#pragma once
// ---------------------------------------------------------------------------
// vk8_internal.h -- state and helpers shared by the vk8 backend's source files.
//
//   vk8_core.cpp     loader, device, swapchain, frames, present, capture
//   vk8_draw.cpp     shaders, descriptor sets, pipelines, draw recording
//   vk8_texture.cpp  device memory, textures, uploads, samplers
//
// Nothing outside those three files includes this header; everyone else uses
// the flat C API in vk8_core.h.
// ---------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "vk8_vulkan.h"
#include "vk8_core.h"

namespace vk8 {

// Frames the CPU may record ahead of the GPU (see State::slotCount): 2 for the built-in
// paths, fewer when the device is not ready or the frame does not get a slot.
const unsigned kMaxSlots = 2;

// Temporal AA motion target (pixels to the previous frame's position).
const VkFormat kMotionFormat = VK_FORMAT_R16G16_SFLOAT;

// --- entry points ------------------------------------------------------------
// Every Vulkan function the backend calls, resolved at runtime.  Listing them
// once keeps the declaration, the member and the lookup in step.
#define VK8_INSTANCE_FUNCS(X) \
    X(DestroyInstance) \
    X(EnumeratePhysicalDevices) \
    X(GetPhysicalDeviceProperties) \
    X(GetPhysicalDeviceFeatures) \
    X(GetPhysicalDeviceFeatures2) \
    X(GetPhysicalDeviceFormatProperties) \
    X(GetPhysicalDeviceMemoryProperties) \
    X(GetPhysicalDeviceQueueFamilyProperties) \
    X(EnumerateDeviceExtensionProperties) \
    X(CreateDevice) \
    X(CreateWin32SurfaceKHR) \
    X(DestroySurfaceKHR) \
    X(GetPhysicalDeviceSurfaceSupportKHR) \
    X(GetPhysicalDeviceSurfaceCapabilitiesKHR) \
    X(GetPhysicalDeviceSurfaceFormatsKHR) \
    X(GetPhysicalDeviceSurfacePresentModesKHR) \
    X(CreateSwapchainKHR) \
    X(DestroySwapchainKHR) \
    X(GetSwapchainImagesKHR) \
    X(AcquireNextImageKHR) \
    X(QueuePresentKHR) \
    X(DeviceWaitIdle)

#define VK8_DEVICE_FUNCS(X) \
    X(DestroyDevice) \
    X(GetDeviceQueue) \
    X(CreateImageView) \
    X(DestroyImageView) \
    X(CreateCommandPool) \
    X(DestroyCommandPool) \
    X(AllocateCommandBuffers) \
    X(BeginCommandBuffer) \
    X(EndCommandBuffer) \
    X(ResetCommandBuffer) \
    X(CmdBeginRendering) \
    X(CmdEndRendering) \
    X(CreateSemaphore) \
    X(DestroySemaphore) \
    X(CreateFence) \
    X(DestroyFence) \
    X(WaitForFences) \
    X(ResetFences) \
    X(QueueSubmit2) \
    X(WaitSemaphores) \
    X(QueueWaitIdle) \
    X(CreateBuffer) \
    X(DestroyBuffer) \
    X(GetBufferMemoryRequirements) \
    X(GetBufferDeviceAddress) \
    X(BindBufferMemory) \
    X(CreateImage) \
    X(DestroyImage) \
    X(GetImageMemoryRequirements) \
    X(BindImageMemory) \
    X(AllocateMemory) \
    X(FreeMemory) \
    X(MapMemory) \
    X(UnmapMemory) \
    X(CreateShaderModule) \
    X(DestroyShaderModule) \
    X(CreatePipelineLayout) \
    X(DestroyPipelineLayout) \
    X(CreateGraphicsPipelines) \
    X(DestroyPipeline) \
    X(CreatePipelineCache) \
    X(DestroyPipelineCache) \
    X(GetPipelineCacheData) \
    X(CreateDescriptorSetLayout) \
    X(DestroyDescriptorSetLayout) \
    X(CreateDescriptorPool) \
    X(DestroyDescriptorPool) \
    X(ResetDescriptorPool) \
    X(AllocateDescriptorSets) \
    X(UpdateDescriptorSets) \
    X(CreateSampler) \
    X(DestroySampler) \
    X(CmdBindPipeline) \
    X(CmdBindDescriptorSets) \
    X(CmdBindVertexBuffers) \
    X(CmdBindIndexBuffer) \
    X(CmdDraw) \
    X(CmdPushConstants) \
    X(CmdDrawIndexed) \
    X(CmdSetViewport) \
    X(CmdSetScissor) \
    X(CmdSetStencilReference) \
    X(CmdSetStencilCompareMask) \
    X(CmdSetStencilWriteMask) \
    X(CmdSetDepthBias) \
    X(CmdClearAttachments) \
    X(CmdClearColorImage) \
    X(CmdClearDepthStencilImage) \
    X(CmdPipelineBarrier2) \
    X(CmdCopyBufferToImage) \
    X(CmdCopyBuffer) \
    X(CmdCopyImage) \
    X(CmdBlitImage) \
    X(CmdCopyImageToBuffer) \
    X(CreateQueryPool) \
    X(DestroyQueryPool) \
    X(CmdResetQueryPool) \
    X(CmdWriteTimestamp2) \
    X(GetQueryPoolResults)

struct Api {
    HMODULE                   module = nullptr;
    // What the renderer's instance and device are made and resolved with: the
    // loader's (vulkan-1.dll), or Streamline's when it takes part (SlStartup).
    PFN_vkGetInstanceProcAddr gipa   = nullptr;
    PFN_vkGetDeviceProcAddr   gdpa   = nullptr;
    PFN_vkCreateInstance      CreateInstance = nullptr;
    // Always the loader's (the device probe's throwaway instance).
    PFN_vkGetInstanceProcAddr loaderGipa = nullptr;
    PFN_vkGetDeviceProcAddr   loaderGdpa = nullptr;
    PFN_vkCreateInstance      loaderCreateInstance = nullptr;
    PFN_vkEnumerateInstanceExtensionProperties EnumerateInstanceExtensionProperties = nullptr;

#define VK8_DECLARE_FUNC(name) PFN_vk##name name = nullptr;
    VK8_INSTANCE_FUNCS(VK8_DECLARE_FUNC)
    VK8_DEVICE_FUNCS(VK8_DECLARE_FUNC)
#undef VK8_DECLARE_FUNC
};

extern Api g_api;

// --- textures -----------------------------------------------------------------
struct Texture {
    VkImage        image = VK_NULL_HANDLE;
    VkImageView    view = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;     // the block the image lives in
    VkDeviceSize   offset = 0, size = 0;        // its range inside that block
    VkFormat       format = VK_FORMAT_UNDEFINED;
    unsigned       width = 0, height = 0, levels = 0;
    bool           compressed = false;
    bool           cube = false;                // a cube map: 6 layers (+X, -X, +Y, -Y, +Z, -Z), cube view
    uint64_t       retireSerial = 0;            // frame serial after which it may be freed
    // Render to texture (VK8_CreateRenderTarget / VK8_CreateDepthTarget): a texture
    // that can be drawn into.  It rests in SHADER_READ_ONLY_OPTIMAL like any other
    // and is an attachment only while it is the render target.
    bool           renderTarget = false;
    bool           depthTarget = false;
    VkImageView    attachView = VK_NULL_HANDLE; // depth targets: depth + stencil (view: depth only, for sampling)
    Texture*       ownDepth = nullptr;          // colour targets: the depth buffer used when none is given
};

// --- GPU buffers (vk8_texture.cpp) -------------------------------------------------
struct GpuBuffer {
    VkBuffer       buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;     // the block it lives in
    VkDeviceSize   offset = 0, size = 0;        // its range inside that block
    VkDeviceSize   bytes = 0;                   // what was asked for
    uint64_t       retireSerial = 0;
    uint64_t       lastUse = 0;                 // last frame serial that drew from it
};

// --- pipelines --------------------------------------------------------------------
// Everything that selects a distinct VkPipeline.  Plain bytes, zero-initialised,
// compared and hashed as a whole.
struct PipelineKey {
    uint16_t stride;
    uint8_t  positionType;
    uint8_t  topology;
    int16_t  diffuseOffset;
    int16_t  specularOffset;
    int16_t  texCoordOffset[VK8_MAX_TEXCOORDS];
    uint8_t  texCoordSize[VK8_MAX_TEXCOORDS];
    uint8_t  cullMode, fillMode;
    uint8_t  zEnable, zWrite, zFunc, depthBias;
    uint8_t  blendEnable, srcBlend, destBlend, blendOp;
    uint8_t  colorWriteMask;
    uint8_t  stencilEnable, stencilFunc, stencilFail, stencilZFail, stencilPass;
    uint8_t  pad;
    uint16_t normalOffset;      // 0 = no normal
    uint16_t boneOffset;        // 0 = no blend index
    uint8_t  samples;           // rasterization samples of the pass (MSAA)
    uint8_t  motion;            // the pass has the motion target (temporal AA)
    uint8_t  srcBlendAlpha, destBlendAlpha;   // (R7.7) 0: the colour's
};

struct PipelineKeyHash {
    size_t operator()(const PipelineKey& k) const;
};
struct PipelineKeyEqual {
    bool operator()(const PipelineKey& a, const PipelineKey& b) const;
};

// --- backend state ------------------------------------------------------------
struct State {
    bool ready = false;
    bool streamline = false;      // NVIDIA Streamline made the instance / device (vk8_streamline.cpp)
    bool swapchainStale = false;  // made again at the next frame (frame generation switched on)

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
    VkPhysicalDeviceFeatures         enabledFeatures = {};
    VkPhysicalDeviceMemoryProperties memProps = {};
    VkDeviceSize                     uniformAlign = 256;
    // (CustomSageEngine) One driver pipeline cache for every pipeline of the
    // device: pipelines survive swapchain recreation through it (they are all
    // destroyed then, and rebuilt through this cache on the next frames), and
    // it is loaded from / saved to disk (InitPipelineCache / SavePipelineCache,
    // vk8_core.cpp) so a device compiles the game's shaders once.
    VkPipelineCache  pipelineCache = VK_NULL_HANDLE;

    // --- swapchain ----------------------------------------------------------
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat       swapchainFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D     extent = { 0, 0 };
    uint32_t       imageCount = 0;
    static const unsigned kMaxImages = 8;
    VkImage       images[kMaxImages] = {};
    VkImageView   views[kMaxImages] = {};
    VkSemaphore   renderFinished[kMaxImages] = {};

    // Depth/stencil buffer, sized with the swapchain.
    VkFormat       depthFormat = VK_FORMAT_UNDEFINED;
    VkImage        depthImage = VK_NULL_HANDLE;
    VkImageView    depthView = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory = VK_NULL_HANDLE;
    VkImageView    depthSampleView = VK_NULL_HANDLE;   // depth aspect only, for sampling (temporal AA)
    VkImageView    stencilSampleView = VK_NULL_HANDLE; // (R10.4) stencil aspect only, for sampling (the outlines' marks)
    bool           depthSampleable = false;            // the depth format can be sampled
    // Off-screen scene colour target (swapchain format and size).
    VkImage        sceneImage = VK_NULL_HANDLE;
    VkImageView    sceneView = VK_NULL_HANDLE;
    VkDeviceMemory sceneMemory = VK_NULL_HANDLE;
    VkFormat       sceneFormat = VK_FORMAT_UNDEFINED;   // of sceneImage / the MSAA colour target
    VkFormat       targetFormat = VK_FORMAT_UNDEFINED;  // (R11) of render targets in "the scene's format": the window's
                                                        // (8 bits) also when the scene is of floats (VK8_SetHdrScene)
    bool           hdrSceneWanted = false;              // (R11) VK8_SetHdrScene
    // Multisampled scene targets (MSAA), resolved into sceneImage / depthImage.
    unsigned       msaaSamples = 1;          // of the images below; 1 = none
    VkImage        msaaColorImage = VK_NULL_HANDLE;
    VkImageView    msaaColorView = VK_NULL_HANDLE;
    VkDeviceMemory msaaColorMemory = VK_NULL_HANDLE;
    VkImage        msaaDepthImage = VK_NULL_HANDLE;
    VkImageView    msaaDepthView = VK_NULL_HANDLE;
    VkDeviceMemory msaaDepthMemory = VK_NULL_HANDLE;
    unsigned       passSamples = 1;          // samples of the rendering scope being recorded
    unsigned       sceneFFDraws = 0;         // (VK8_SCENE_LOG) fixed-function / shader-program draws into the scene, this frame
    unsigned       sceneProgramDraws = 0;
    VkSampleCountFlags sampleCounts = VK_SAMPLE_COUNT_1_BIT;   // usable for colour + depth/stencil

    VkCommandPool   commandPool = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffers[kMaxSlots] = {};
    unsigned        allocatedCommandBuffers = 0;

    // Frames in flight: the CPU records a frame while the GPU still executes the last one.
    // A frame uses one slot: its command buffer, an acquire semaphore and a part of the upload
    // ring.  The frame targets themselves are shared; the GPU orders one frame's work after
    // the previous one with a barrier at the start of its command buffer (a pipeline barrier
    // covers the commands submitted before it on the same queue, whatever submission they
    // are in).  slotCount is 2, or 1 when an upscaler / frame generation keeps temporal state
    // of its own (FSR, DLSS, frame generation) and wants one frame at a time.
    unsigned        slotCount = 1;
    unsigned        frameSlot = 0;          // slot of the frame being recorded
    unsigned        nextSlot = 0;           // slot the next frame will use
    uint64_t        slotSerial[kMaxSlots] = {};   // serial of the last frame submitted in each slot
    uint64_t        completedSerial = 0;    // highest frame serial known to have finished on the GPU

    // One acquire semaphore per slot: the semaphore must not be reused by the next acquire
    // before the submit waiting on it finished.
    VkSemaphore acquireSem[kMaxSlots] = {};
    // Timeline semaphore counting submitted frames: frame N signals value N
    // (== frameSerial after its submit), so 'frame N finished' is a wait for N.
    VkSemaphore frameTimeline = VK_NULL_HANDLE;
    char        rejectReason[64] = {};   // why the last device was not usable

    VkClearValue clearColor = {};
    VkClearValue clearDepth = {};

    // --- current frame --------------------------------------------------------
    bool            frameOpen = false;
    bool            frameInScene = false;   // the scene is not finished (before VK8_EndScene)
    unsigned        outlineMarks = 0;       // (R10.4) VK8_SetOutlines this frame: the VK8_OUTLINE_* kinds marked
    bool            gradeFrame = false;     // (R10.5) VK8_SetSceneGrade this frame
    VK8_SceneGrade  grade = {};
    // Render to texture (VK8_SetRenderTarget): while set, draws and clears go into
    // this texture and depth buffer instead of the scene / the window.
    Texture*        rtColor = nullptr;
    float           rtScale = 1.0f;         // (R11.3) VK8_SetRenderTargetScale: its pixels per window pixel
    Texture*        rtDepth = nullptr;      // a depth target, or the shared one below
    bool            rtMainDepth = false;    // rtDepth stands for depthImage (a target of the window's size)
    int             aaMode = 0;             // VK8_AntiAliasing
    float           jitter[2] = { 0.0f, 0.0f };   // sub-pixel offset of this frame's scene draws (temporal AA),
                                                  // in pixels of the scene (render resolution)
    // Render scale (VK8_SetRenderScale): this frame's scene is drawn into the
    // top-left renderExtent of the scene images (the window's size), and temporal
    // AA brings it up to the window's size.  frameScaled: renderExtent < extent.
    float           renderScale = 1.0f;
    int             upscaler = 0;                 // VK8_Upscaler asked for
    int             frameGen = 0;                 // VK8_FrameGeneration asked for
    // Queues frame generation (FSR 3) presents with, besides g.queue (vk8_core.cpp).
    bool            fgQueues = false;
    VkQueue         fgPresentQueue = VK_NULL_HANDLE;  uint32_t fgPresentFamily = 0;
    VkQueue         fgAcquireQueue = VK_NULL_HANDLE;  uint32_t fgAcquireFamily = 0;
    VkQueue         fgComputeQueue = VK_NULL_HANDLE;  uint32_t fgComputeFamily = 0;   // may be none
    bool            frameScaled = false;
    VkExtent2D      renderExtent = { 0, 0 };
    // Temporal AA motion target: a second colour attachment of the scene pass
    // (owned by vk8_post.cpp); opaque draws write where their pixels were in
    // the previous frame.
    bool            motionPass = false;     // this frame's scene pass has it
    VkImage         motionImage = VK_NULL_HANDLE;
    VkImageView     motionView = VK_NULL_HANDLE;
    VkFormat        sceneFormats[2] = {};   // scene colour + motion (RenderingFormats)
    uint32_t        frameImage = 0;
    VkCommandBuffer frameCmd = VK_NULL_HANDLE;
    uint64_t        frameSerial = 0;     // frames submitted so far
    VkPipeline      boundPipeline = VK_NULL_HANDLE;
    VkDescriptorSet boundSet = VK_NULL_HANDLE;
    uint32_t        boundStencilRef = 0xFFFFFFFFu, boundStencilMask = 0xFFFFFFFFu, boundStencilWrite = 0xFFFFFFFFu;
    // Dynamic state known to be recorded into the current command buffer (viewport, scissor,
    // vertex and index buffer binds): the same values again are not recorded again.  Reset by
    // InvalidateDrawState() whenever a rendering scope begins or a post-processing pass records
    // its own pipeline, viewport and vertex buffer.
    bool            vpValid = false, scissorValid = false, vbValid = false, ibValid = false;
    VkViewport      lastVp = {};
    VkRect2D        lastScissor = {};
    uint32_t        lastVbCount = 0;
    VkBuffer        lastVbBuffer[2] = {};
    VkDeviceSize    lastVbOffset[2] = {};
    VkBuffer        lastIbBuffer = VK_NULL_HANDLE;
    VkDeviceSize    lastIbOffset = 0;
    VkIndexType     lastIbType = VK_INDEX_TYPE_UINT16;

    // --- draw resources (vk8_draw.cpp) -----------------------------------------
    VkShaderModule        vertShader = VK_NULL_HANDLE;
    VkShaderModule        fragShader = VK_NULL_HANDLE;
    VkShaderModule        fragShaderMotion = VK_NULL_HANDLE;   // with the temporal AA motion output
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkPipelineLayout      pipelineLayout = VK_NULL_HANDLE;
    std::unordered_map<PipelineKey, VkPipeline, PipelineKeyHash, PipelineKeyEqual> pipelines;

    std::vector<VkDescriptorPool> descriptorPools[kMaxSlots];   // reset every frame, per slot
    size_t                        descriptorPoolInUse[kMaxSlots] = {};
    // The textures/samplers of the last allocated set, to reuse it while they
    // do not change (only the uniform offset differs per draw).
    VkImageView lastViews[VK8_MAX_STAGES] = {};
    VkSampler   lastSamplers[VK8_MAX_STAGES] = {};

    // Host-visible ring for per-draw vertex, index and uniform data.
    VkBuffer       ring = VK_NULL_HANDLE;
    VkDeviceMemory ringMemory = VK_NULL_HANDLE;
    unsigned char* ringPtr = nullptr;
    VkDeviceAddress ringAddress = 0;           // shaders read blend matrices through it
    VkDeviceSize   ringSize = 0;
    VkDeviceSize   ringBase = 0;               // this frame's part of the ring (per slot)
    VkDeviceSize   ringCapacity = 0;           // size of that part
    VkDeviceSize   ringUsed = 0;
    VkDeviceSize   ringPeak = 0;

    // --- textures (vk8_texture.cpp) ---------------------------------------------
    struct MemoryBlock {
        VkDeviceMemory memory = VK_NULL_HANDLE;
        uint32_t       typeIndex = 0;
        VkDeviceSize   size = 0;
        struct Range { VkDeviceSize offset, size; };
        std::vector<Range> free;        // sorted by offset
        bool linear = false;            // buffers; images live in other blocks (bufferImageGranularity)
    };
    std::vector<MemoryBlock> blocks;
    // Live textures by handle.  Handles are never reused, so a stale handle
    // (e.g. the engine releasing a texture after the device went away) simply
    // finds nothing.
    std::unordered_map<uint64_t, Texture*> textures;
    uint64_t                 nextTextureId = 1;
    std::vector<Texture*>    retired;           // waiting for the GPU to finish with them
    Texture*                 whiteTexture = nullptr;   // bound to stages without a texture
    Texture*                 greyCube = nullptr;       // bound to cube samplers of programs without a texture
    bool                     bcSupported = false;
    std::unordered_map<uint64_t, GpuBuffer*> buffers;
    uint64_t                 nextBufferId = 1;
    std::vector<GpuBuffer*>  retiredBuffers;

    VkCommandPool   uploadPool = VK_NULL_HANDLE;
    VkCommandBuffer uploadCmd = VK_NULL_HANDLE;
    VkFence         uploadFence = VK_NULL_HANDLE;
    bool            uploadInFlight = false;     // the submitted batch is still on the GPU
    VkBuffer        staging = VK_NULL_HANDLE;
    VkDeviceMemory  stagingMemory = VK_NULL_HANDLE;
    unsigned char*  stagingPtr = nullptr;
    VkDeviceSize    stagingSize = 0;
    // (CustomSageEngine) Batched uploads: texture uploads, target clears and buffer copies are
    // recorded into the upload command buffer while it stays open, and submitted once by
    // FlushUploads -- when the staging space is needed again, or before anything that reads what
    // was uploaded (a frame, a draw, a render target).  uploadStagingUsed: bytes of the staging
    // buffer the open batch has reserved.
    bool            uploadOpen = false;
    VkDeviceSize    uploadStagingUsed = 0;
    unsigned        uploadFlushes = 0;

    std::unordered_map<uint64_t, VkSampler> samplers;

    // --- capture (tests) --------------------------------------------------------
    bool           captureRequested = false;
    bool           swapchainCanCopy = false;   // TRANSFER_SRC usage granted
    VkBuffer       captureBuffer = VK_NULL_HANDLE;
    VkDeviceMemory captureMemory = VK_NULL_HANDLE;
    VkDeviceSize   captureBufferSize = 0;
    void*          captureMapped = nullptr;
    std::vector<unsigned> capturePixels;       // 0xAARRGGBB
    unsigned       captureWidth = 0;
    unsigned       captureHeight = 0;

    // --- statistics -----------------------------------------------------------------
    unsigned presentCount = 0;
    unsigned drawCount = 0;
    unsigned droppedDraws = 0;
    unsigned renderTargetSwitches = 0;     // VK8_SetRenderTarget into a texture
    unsigned acquireFails = 0;
    unsigned recreateCount = 0;
    unsigned uploadCount = 0;
    unsigned bufferUploads = 0;
    unsigned long long bufferUploadBytes = 0;
    unsigned refreshHz = 60;

    VK8_DeviceInfo deviceInfo = {};
    unsigned maxSampleCount = 1;
    char driverName[64] = {};
    // (VK8_DRAW_STATS=1) time spent inside the draw entry points, to tell the backend's own cost
    // from what the layers above spend before handing a draw over.
    bool     drawStats = false;
    unsigned long long drawStatOpc = 0, progStatOpc = 0;   // QPC ticks, summed over the printed frames
    unsigned long long drawStatCalls = 0, progStatCalls = 0;
    unsigned drawStatNext = 300;                           // present count of the next line
};

extern State g;

// Drawing the scene now (not the interface, not a render target): the draws are
// jittered (temporal AA), scaled (render scale) and write motion.
inline bool InScenePass() { return g.frameInScene && g.rtColor == nullptr; }
// (R11) the scene's image is of another format than the window's (VK8_SetHdrScene)
inline bool SceneOwnFormat() { return g.sceneFormat != g.swapchainFormat; }
// (R11) the scene's draws this frame gave linear colours (its grade says so)
inline bool SceneLinearFrame() { return g.gradeFrame && g.grade.sceneLinear != 0; }

// the sRGB-encoded twin of an 8-bit colour format (the format itself when it has none): a render target in it
// stores what is drawn encoded and gives it back decoded, and takes a raw copy of the scene (VK8_RTFMT_SCENE_SRGB)
inline VkFormat SrgbOfFormat(VkFormat f)
{
    switch (f) {
    case VK_FORMAT_B8G8R8A8_UNORM: return VK_FORMAT_B8G8R8A8_SRGB;
    case VK_FORMAT_R8G8B8A8_UNORM: return VK_FORMAT_R8G8B8A8_SRGB;
    default:                       return f;
    }
}
// The size of what the engine draws into now, in its pixels: a render target's
// size, else the window's.
inline VkExtent2D PassExtent()
{
    if (g.rtColor) { VkExtent2D e = { g.rtColor->width, g.rtColor->height }; return e; }
    return g.extent;
}
// The scene's pixels per window pixel of what is being drawn now: below 1 while
// the scene of a scaled frame is drawn (VK8_SetRenderScale); a render target's
// VK8_SetRenderTargetScale (1 unless set); else 1.
inline float TargetScaleX()
{
    if (g.rtColor) return g.rtScale;
    return InScenePass() && g.frameScaled ? (float)g.renderExtent.width / (float)g.extent.width : 1.0f;
}
inline float TargetScaleY()
{
    if (g.rtColor) return g.rtScale;
    return InScenePass() && g.frameScaled ? (float)g.renderExtent.height / (float)g.extent.height : 1.0f;
}
// The size of what is being drawn into now (the scene's part of the scene images, the window,
// or a render target).
inline VkExtent2D TargetExtent() { return InScenePass() && g.frameScaled ? g.renderExtent : PassExtent(); }
// A rectangle in window pixels (x0, y0 inclusive, x1, y1 exclusive) on what is
// being drawn into now: scaled to the scene's pixels (covering every pixel it
// touches) and clipped to it.  Empty (width 0) when nothing is left.
inline VkRect2D TargetRect(int x0, int y0, int x1, int y1)
{
    const float sx = TargetScaleX(), sy = TargetScaleY();
    if (sx != 1.0f || sy != 1.0f) {
        x0 = (int)((float)x0 * sx);
        y0 = (int)((float)y0 * sy);
        x1 = (int)((float)x1 * sx + 0.999f);
        y1 = (int)((float)y1 * sy + 0.999f);
    }
    const VkExtent2D e = TargetExtent();
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)e.width)  x1 = (int)e.width;
    if (y1 > (int)e.height) y1 = (int)e.height;
    VkRect2D r = {};
    if (x1 > x0 && y1 > y0) {
        r.offset.x = x0;
        r.offset.y = y0;
        r.extent.width  = (uint32_t)(x1 - x0);
        r.extent.height = (uint32_t)(y1 - y0);
    }
    return r;
}

// --- shared helpers -----------------------------------------------------------------
void Trace(const char* fmt, ...);
void SetError(const char* fmt, ...);
// info: the EXCEPTION_POINTERS of the fault (or nullptr); used to name the
// modules of the faulting code and of its callers.
int  ReportFault(unsigned long code, void* address, const char* where, void* info = nullptr);

int  FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags want);
bool CreateHostBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                      VkBuffer* buffer, VkDeviceMemory* memory, void** mapped);
void DestroyHostBuffer(VkBuffer& buffer, VkDeviceMemory& memory);
VkDeviceSize AlignUp(VkDeviceSize v, VkDeviceSize a);

bool BeginFrame();                          // vk8_core.cpp
void LeaveRenderTarget();                   // back to the scene / the window (VK8_SetRenderTarget(0, 0))
bool WaitFrame(uint64_t serial, uint64_t timeoutNs); // vk8_core.cpp: frame <serial> finished on the GPU
void WaitAllFrames();                       // vk8_core.cpp: every submitted frame finished (before targets are redone)

// The attachment formats of the frame, for VkGraphicsPipelineCreateInfo::pNext
// (dynamic rendering: pipelines name formats instead of a render pass).
VkPipelineRenderingCreateInfo RenderingFormats();

// One image layout transition (synchronization2), recorded into cmd.
// layers: array layers from 0; levels: mip levels from baseLevel.
void ImageBarrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
                  unsigned baseLevel, unsigned levels, unsigned layers,
                  VkImageLayout from, VkImageLayout to,
                  VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                  VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess);

bool InitDrawResources();                   // vk8_draw.cpp
void DestroyDrawResources();
void DestroyPipelines();
void ResetFrameDescriptors();
int  DrawImpl(const VK8_DrawCall* call);
// Dynamic state recorded into the frame's command buffer for the draws: a new rendering scope
// (or another pass using the same command buffer) resets what is known to be set (vk8_draw.cpp).
void InvalidateDrawState();
void SetViewportAndScissor(VkCommandBuffer cmd, const VkViewport& vp, const VkRect2D& scissor);
void BindVertexBuffers(VkCommandBuffer cmd, uint32_t count, const VkBuffer* buffers, const VkDeviceSize* offsets);
void BindIndexBuffer(VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize offset, VkIndexType type);

void ProgramStats(unsigned* programs, unsigned* pipelines, unsigned* pools);   // vk8_program.cpp (R7.8 (5))
void DestroyPrograms();                     // vk8_program.cpp
void DestroyProgramPipelines();
void ResetProgramDescriptors();
void CollectRetiredPrograms(bool all);      // vk8_program.cpp: programs released while no frame can use them
int  DrawProgramImpl(const VK8_ProgramDraw* draw);

void PostBeginFrame(VkCommandBuffer cmd);   // vk8_post.cpp: frame start (temporal AA targets, jitter)
// (R7.8 (4)) vk8_gputimer.cpp: the GPU's times (VK8_GpuTimerEnable): the frame's start (outside a rendering
// scope; the last frame's times read), its end (before its command buffer ends); destroyed with the device
void GpuTimerWaited(double ms);             // BeginFrame waited that long (the GPU, a swapchain image)
void GpuTimerFrameBegin(VkCommandBuffer cmd);
void GpuTimerFrameEnd(VkCommandBuffer cmd);
void GpuTimerDestroy();
void PostOutlines(VkCommandBuffer cmd);     // (R10.4) scene rendering ended, before PostSceneEnded: the outlines (VK8_SetOutlines)
void PostGrade(VkCommandBuffer cmd);        // (R10.5) after PostOutlines: the scene's grade (VK8_SetSceneGrade)
// (CustomSageEngine) VK8_CopySceneDepth (vk8_post.cpp): whether it can copy into dst (a float target), then the copy (outside
// any rendering scope)
bool PostDepthCopyReady(const Texture& dst);
void PostCopyDepth(VkCommandBuffer cmd, const Texture& dst, int x, int y, unsigned width, unsigned height);
bool PostSceneEnded(VkCommandBuffer cmd);   // scene rendering ended: temporal AA pass; true = a pass writes the swapchain
void RecordPostProcess(VkCommandBuffer cmd);   // inside the swapchain rendering scope
// Frame generation: the picture before the interface is drawn (hudless).
struct UpscaleImage;
bool PostHudlessWanted();                       // this frame (after RecordPostProcess)
void PostCopyHudless(VkCommandBuffer cmd, VkImage swapImage);   // outside a rendering scope; the swapchain image stays a colour attachment
const UpscaleImage* PostHudlessImage(uint64_t serial);          // the copy of that frame, or nullptr
void DestroyPostPipelines();
void DestroyPostTargets();                  // swapchain-sized images (resize)
void DestroyPostResources();

// AMD FSR 3.1 upscaling (vk8_fsr.cpp; the FidelityFX API DLL is loaded at run time).
// The inputs are the scene images (window-sized, the scene in the top-left 'render'
// part), all readable by shaders (SHADER_READ_ONLY_OPTIMAL), and stay so.
struct UpscaleImage {
    VkImage           image = VK_NULL_HANDLE;
    VkImageView       view = VK_NULL_HANDLE;      // the whole image (depth: the depth aspect)
    VkDeviceMemory    memory = VK_NULL_HANDLE;
    VkFormat          format = VK_FORMAT_UNDEFINED;
    VkImageUsageFlags usage = 0;
};
struct UpscaleInput {
    UpscaleImage color, depth, velocity;          // window-sized images, read-only layout
    VkExtent2D render = { 0, 0 };                 // the scene's part (top left)
    float      jitter[2] = { 0.0f, 0.0f };        // scene pixels: where the samples are, as FSR takes it
    bool       reset = false;                     // no usable history (first frame, camera cut)
    float      frameMs = 16.7f;
    float      cameraNear = 1.0f, cameraFar = 1000.0f, fovY = 1.0f;
    float      sharpness = 0.0f;                  // 0 = no extra sharpening
    // The camera (DLSS): D3D style -- row vectors, row-major -- without the jitter.
    float      viewToClip[16] = {}, clipToView[16] = {}, clipToPrevClip[16] = {}, prevClipToClip[16] = {};
    float      cameraPos[3] = {}, cameraUp[3] = {}, cameraRight[3] = {}, cameraFwd[3] = {};
    float      aspect = 1.0f;
};
bool FsrAvailable();                        // the DLL is there
bool FsrPrepare();                          // the context for the window's size (no frame on the GPU)
int  FsrJitterPhases(unsigned renderWidth, unsigned displayWidth);
bool FsrJitterOffset(int index, int phases, float* x, float* y);
bool FsrDispatch(VkCommandBuffer cmd, const UpscaleInput& in, const UpscaleImage& output);
void FsrDestroy();                          // no frame on the GPU
bool FsrDllPresent();                       // amd_fidelityfx_vk.dll can be loaded (before the device)

// FSR 3 frame generation (vk8_fsr.cpp): its swapchain replaces ours, so the
// swapchain functions in g_api point at its replacements while it is in use.
bool     FgAvailable();                     // the DLL, the queues; not with Streamline
void     FgWaitIdle();                      // until FSR's swapchain has made all its presents
bool     FgSwapchainWanted();               // making a swapchain now: FSR's?
bool     FgSwapchainActive();
VkResult FgCreateSwapchain(const VkSwapchainCreateInfoKHR& info, VkSwapchainKHR* swapchain);
void     FgDestroySwapchain(VkSwapchainKHR swapchain);   // the context stays (resize)
void     FgShutdown();                      // contexts and swapchain (g.swapchain = none); no frame on the GPU
bool     FgActive();                        // frame generation this frame (FSR's swapchain, asked for)
// This frame's inputs (recorded after the scene; depth and motion vectors
// readable), for the frame made up between the last one and this one.
bool     FgPrepare(VkCommandBuffer cmd, const UpscaleInput& in, uint64_t frameID);
// Right before this frame's present: frame generation on or off for it, with
// the picture without the interface (hudless) when on.
void     FgBeforePresent(uint64_t frameID, const UpscaleImage* hudless);
unsigned FgDisplayedFrames();               // presents FSR's swapchain made (0: not in use)

// NVIDIA Streamline: DLSS (vk8_streamline.cpp).  Streamline must see the
// instance and the device being created, so it is started before them.
bool SlStartup();                           // before the instance: true when Streamline takes part
void SlDisable();                           // not again in this process (bring-up failed with it)
void SlDeviceReady();                       // after the device: what the GPU supports
void SlShutdown();                          // before the device is destroyed
void SlBeginFrame();                        // this frame's token (start of a frame)
bool DlssAvailable();
// DLSS for this window size and render scale (the scale picks the DLSS mode,
// 1 = DLAA): the scene size to draw, kept inside the mode's range.
bool DlssPrepare(VkExtent2D output, float renderScale, VkExtent2D* render);
bool DlssDispatch(VkCommandBuffer cmd, const UpscaleInput& in, const UpscaleImage& output);
void DlssRelease();                         // DLSS's own resources (no frame on the GPU)
// The frame for Streamline: latency markers (Reflex), constants, DLSS frame generation.
void SlFrameMarker(int marker);             // VK8_FrameMarker
void SlSubmitted();                         // the frame's command buffer was submitted
void SlBeforePresent(bool scene);           // scene: the frame had the 3D scene (DLSS-G inputs)
void SlAfterPresent();
void SlFrameInputs(VkCommandBuffer cmd, const UpscaleInput& in);   // once per frame with the 3D scene
void SlHudless(VkCommandBuffer cmd, const UpscaleImage& hudless);  // the picture before the interface
bool DlssgAvailable();
bool DlssgActive();                         // DLSS frame generation this frame (asked for, available)
// Streamline's Reflex (low latency; DLSS frame generation keeps it on).
void SlSetLowLatency(int mode);             // VK8_LowLatency asked for
int  SlLowLatency();                        // ... in effect
bool SlReflexAvailable();
void SlLatencyReport();                     // the driver's latency measurements, into the log

// Low latency without Streamline (vk8_latency.cpp): Reflex through
// VK_NV_low_latency2, or AMD Anti-Lag 2 through VK_AMD_anti_lag.
// Device creation: their extensions and features (next: the feature chain so far).
const void* LatencyDeviceChain(const void* next, const char** extensions, uint32_t* count, uint32_t max);
void LatencyDeviceReady();                  // after the device: functions, the sleep semaphore
void LatencyDeviceLost();                   // before the device is destroyed
void LatencySwapchainInfo(VkSwapchainCreateInfoKHR& sci);   // our own swapchain: made for Reflex
void LatencySwapchainMade(bool ours);       // g.swapchain made (ours: not FSR's)
void LatencySwapchainGone();                // before it is destroyed
void LatencyFrameMarker(int marker);        // VK8_FrameMarker (sleeps at the simulation start)
void LatencySubmitInfo(VkSubmitInfo2& si);  // the frame's submit (its ID chained in)
void LatencySubmitted();
void LatencyBeforePresent(VkPresentInfoKHR& pi);
void LatencyAfterPresent();                 // (with Streamline too: the latency report)
// The latency the driver measured for a set of frames (vk8_latency.cpp, vk8_streamline.cpp).
struct LatencySamples {
    unsigned count = 0, old = 0, incomplete = 0;
    uint64_t lastId = 0;
    double   totalMs = 0.0, maxMs = 0.0, cpuMs = 0.0, gpuMs = 0.0;
    // Times in microseconds: simulation start, present start, GPU start and end.
    void Add(uint64_t id, uint64_t simStart, uint64_t presentStart, uint64_t gpuStart, uint64_t gpuEnd);
    void Print(const char* what, int mode) const;
};

// MSAA with this many samples can be used (vk8_core.cpp; see MsaaAllowed there).
bool MsaaUsable(unsigned samples);

// A single-sample colour image of the swapchain's size (vk8_core.cpp).
bool CreateTarget(VkFormat format, VkImageUsageFlags usage, VkImage& image, VkImageView& view, VkDeviceMemory& memory);
void DestroyTarget(VkImage& image, VkImageView& view, VkDeviceMemory& memory);

bool InitTextureResources();                // vk8_texture.cpp
void DestroyTextureResources();
void CollectRetiredTextures(bool all);
bool FlushUploads();                        // vk8_texture.cpp: submit the uploads recorded so far (no wait)
bool WaitUploads();                         // vk8_texture.cpp: the submitted upload batch finished
VkSampler GetSampler(const VK8_TextureStage& stage);
Texture*  TextureFromHandle(VK8_Texture handle);
// The depth buffer a colour target uses when none is given: made on first use, of its size.
Texture*  OwnDepthTarget(Texture* color);
// The layout a render target rests in (between being drawn into).
inline VkImageLayout TargetRestLayout(const Texture& t)
{
    return t.depthTarget && t.view == VK_NULL_HANDLE ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                                                     : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
}
// A texture as a draw samples it; nullptr for none, for a depth target that cannot be
// sampled, and for the render target being drawn into (its layout is an attachment's).
inline Texture* SampledTexture(Texture* t)
{
    return t && t->view != VK_NULL_HANDLE && t != g.rtColor && t != g.rtDepth ? t : nullptr;
}
GpuBuffer* BufferFromHandle(VK8_Buffer handle);   // nullptr for 0 / unknown

} // namespace vk8

// Structured exception handling is an MSVC extension.  Other compilers (the
// MinGW-w64 build, which the cloud test runs under Wine) get plain blocks:
// driver faults are then not contained, but the code paths are otherwise identical.
#if defined(_MSC_VER)
#  define VK8_SEH_TRY            __try
#  define VK8_SEH_EXCEPT(where)  __except (vk8::ReportFault(GetExceptionCode(), \
                                     GetExceptionInformation()->ExceptionRecord->ExceptionAddress, where, \
                                     GetExceptionInformation()))
#else
#  define VK8_SEH_TRY            if (true)
#  define VK8_SEH_EXCEPT(where)  else
#endif
