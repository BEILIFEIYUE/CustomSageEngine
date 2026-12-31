// ---------------------------------------------------------------------------
// vk8_texture.cpp -- textures for the vk8 backend.
//
//   * Device memory is sub-allocated from 64 MB blocks.  A game easily has
//     more textures than the driver's maxMemoryAllocationCount (often 4096).
//   * Uploads are synchronous: copy into a staging buffer, record the copy on
//     a dedicated command buffer, submit and wait.  Simple and always correct;
//     texture uploads happen mostly while loading.  A barrier whose first scope
//     is ALL_COMMANDS orders each upload after everything already submitted.
//   * Textures stay in SHADER_READ_ONLY_OPTIMAL between uploads.
//   * Destruction is deferred until no in-flight frame can still use the image.
// ---------------------------------------------------------------------------
#include <algorithm>
#include <cmath>
#include <cstring>

#include "vk8_internal.h"

using namespace vk8;

namespace {

const VkDeviceSize kBlockSize = 64ull * 1024ull * 1024ull;

bool IsBC(unsigned format)
{
    return format == VK8_TEXFMT_BC1 || format == VK8_TEXFMT_BC2 || format == VK8_TEXFMT_BC3;
}

VkFormat ToVkFormat(unsigned format)
{
    switch (format) {
        case VK8_TEXFMT_BC1: return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
        case VK8_TEXFMT_BC2: return VK_FORMAT_BC2_UNORM_BLOCK;
        case VK8_TEXFMT_BC3: return VK_FORMAT_BC3_UNORM_BLOCK;
        case VK8_TEXFMT_RGBA16F: return VK_FORMAT_R16G16B16A16_SFLOAT;
        case VK8_TEXFMT_RGBA32F: return VK_FORMAT_R32G32B32A32_SFLOAT;
        case VK8_TEXFMT_BGRA8:
        default:             return VK_FORMAT_B8G8R8A8_UNORM;
    }
}

// Bytes a tightly packed mip level occupies.
VkDeviceSize LevelBytes(const Texture& t, unsigned level)
{
    const unsigned w = std::max(1u, t.width >> level);
    const unsigned h = std::max(1u, t.height >> level);
    if (!t.compressed) {
        const unsigned bytes = t.format == VK_FORMAT_R16G16B16A16_SFLOAT ? 8u
                             : t.format == VK_FORMAT_R32G32B32A32_SFLOAT ? 16u : 4u;
        return (VkDeviceSize)w * h * bytes;
    }
    const VkDeviceSize blocks = (VkDeviceSize)((w + 3) / 4) * ((h + 3) / 4);
    return blocks * (t.format == VK_FORMAT_BC1_RGBA_UNORM_BLOCK ? 8u : 16u);
}

// --- device memory -------------------------------------------------------------
bool AllocateFromBlocks(const VkMemoryRequirements& req, VkDeviceMemory* memory, VkDeviceSize* offset, bool linear = false)
{
    const int type = FindMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    const int fallback = type >= 0 ? type : FindMemoryType(req.memoryTypeBits, 0);
    if (fallback < 0) {
        SetError("no memory type for a %llu byte image", (unsigned long long)req.size);
        return false;
    }

    for (State::MemoryBlock& b : g.blocks) {
        if (b.typeIndex != (uint32_t)fallback || b.linear != linear) continue;
        for (size_t i = 0; i < b.free.size(); ++i) {
            const VkDeviceSize start = AlignUp(b.free[i].offset, req.alignment);
            const VkDeviceSize end   = b.free[i].offset + b.free[i].size;
            if (start + req.size > end) continue;

            // Carve [start, start+size) out of this free range.
            const State::MemoryBlock::Range before = { b.free[i].offset, start - b.free[i].offset };
            const State::MemoryBlock::Range after  = { start + req.size, end - (start + req.size) };
            b.free.erase(b.free.begin() + (ptrdiff_t)i);
            if (after.size)  b.free.insert(b.free.begin() + (ptrdiff_t)i, after);
            if (before.size) b.free.insert(b.free.begin() + (ptrdiff_t)i, before);
            *memory = b.memory;
            *offset = start;
            return true;
        }
    }

    // No room: a new block (bigger than the default if one image needs it).
    State::MemoryBlock block;
    block.typeIndex = (uint32_t)fallback;
    block.linear = linear;
    block.size = std::max(kBlockSize, AlignUp(req.size, 65536));
    VkMemoryAllocateInfo mai = {};
    mai.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize  = block.size;
    mai.memoryTypeIndex = block.typeIndex;
    if (g_api.AllocateMemory(g.device, &mai, nullptr, &block.memory) != VK_SUCCESS) {
        SetError("vkAllocateMemory failed for a %llu MB texture block", (unsigned long long)(block.size >> 20));
        return false;
    }
    if (block.size > req.size) block.free.push_back({ req.size, block.size - req.size });
    *memory = block.memory;
    *offset = 0;
    g.blocks.push_back(block);
    Trace("  %s memory block #%u: %llu MB (type %u)", linear ? "buffer" : "texture", (unsigned)g.blocks.size(),
          (unsigned long long)(block.size >> 20), block.typeIndex);
    return true;
}

void FreeToBlocks(VkDeviceMemory memory, VkDeviceSize offset, VkDeviceSize size)
{
    for (State::MemoryBlock& b : g.blocks) {
        if (b.memory != memory) continue;
        // Insert in offset order, then merge with the neighbours.
        auto it = std::lower_bound(b.free.begin(), b.free.end(), offset,
                                   [](const State::MemoryBlock::Range& r, VkDeviceSize o) { return r.offset < o; });
        it = b.free.insert(it, { offset, size });
        size_t i = (size_t)(it - b.free.begin());
        if (i + 1 < b.free.size() && b.free[i].offset + b.free[i].size == b.free[i + 1].offset) {
            b.free[i].size += b.free[i + 1].size;
            b.free.erase(b.free.begin() + (ptrdiff_t)i + 1);
        }
        if (i > 0 && b.free[i - 1].offset + b.free[i - 1].size == b.free[i].offset) {
            b.free[i - 1].size += b.free[i].size;
            b.free.erase(b.free.begin() + (ptrdiff_t)i);
        }
        return;
    }
}

void DestroyBufferNow(GpuBuffer* b)
{
    if (!b) return;
    if (b->buffer != VK_NULL_HANDLE) g_api.DestroyBuffer(g.device, b->buffer, nullptr);
    if (b->memory != VK_NULL_HANDLE) FreeToBlocks(b->memory, b->offset, b->size);
    delete b;
}

void DestroyTextureNow(Texture* t)
{
    if (!t) return;
    DestroyTextureNow(t->ownDepth);     // (a colour target's own depth buffer goes with it)
    if (t->attachView != VK_NULL_HANDLE) g_api.DestroyImageView(g.device, t->attachView, nullptr);
    if (t->view != VK_NULL_HANDLE)  g_api.DestroyImageView(g.device, t->view, nullptr);
    if (t->image != VK_NULL_HANDLE) g_api.DestroyImage(g.device, t->image, nullptr);
    if (t->memory != VK_NULL_HANDLE) FreeToBlocks(t->memory, t->offset, t->size);
    delete t;
}

// --- batched uploads ----------------------------------------------------------------
// The upload command buffer stays open across uploads: each one records its copy (from its
// own part of the staging buffer) into it.  vk8::FlushUploads submits the batch without
// waiting (the GPU works on it in submission order ahead of the frame that will draw what
// was uploaded); vk8::WaitUploads waits for it before its command buffer / staging memory
// is reused, before the recorded resources are destroyed, or before the device goes away.
bool WaitUploadsImpl();

VkCommandBuffer BeginUpload()
{
    if (g.uploadOpen) return g.uploadCmd;
    if (!WaitUploadsImpl()) return VK_NULL_HANDLE;   // (the last batch's command buffer / staging is still on the GPU)
    g_api.ResetCommandBuffer(g.uploadCmd, 0);
    VkCommandBufferBeginInfo bi = {};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (g_api.BeginCommandBuffer(g.uploadCmd, &bi) != VK_SUCCESS) return VK_NULL_HANDLE;
    g.uploadOpen = true;
    return g.uploadCmd;
}

bool FlushUploadsImpl()
{
    if (!g.uploadOpen) return true;
    g.uploadOpen = false;
    const bool ended = g_api.EndCommandBuffer(g.uploadCmd) == VK_SUCCESS;
    g.uploadStagingUsed = 0;
    if (!ended) return false;
    VkCommandBufferSubmitInfo cbi = {};
    cbi.sType         = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cbi.commandBuffer = g.uploadCmd;
    VkSubmitInfo2 si = {};
    si.sType                  = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    si.commandBufferInfoCount = 1;
    si.pCommandBufferInfos    = &cbi;
    g_api.ResetFences(g.device, 1, &g.uploadFence);
    if (g_api.QueueSubmit2(g.queue, 1, &si, g.uploadFence) != VK_SUCCESS) {
        SetError("vkQueueSubmit2 (texture upload) failed");
        return false;
    }
    g.uploadInFlight = true;
    ++g.uploadFlushes;
    return true;
}

bool WaitUploadsImpl()
{
    if (!g.uploadInFlight) return true;
    g.uploadInFlight = false;
    return g_api.WaitForFences(g.device, 1, &g.uploadFence, VK_TRUE, 5000000000ull) == VK_SUCCESS;
}

// The upload command buffer runs on its own and is waited for, so these stage
// masks only order work inside it (and the first use of the image after it).
void Barrier(VkCommandBuffer cmd, VkImage image, unsigned baseLevel, unsigned levels,
             VkImageLayout from, VkImageLayout to,
             VkAccessFlags2 srcAccess, VkAccessFlags2 dstAccess,
             VkPipelineStageFlags2 srcStage, VkPipelineStageFlags2 dstStage)
{
    ImageBarrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, baseLevel, levels, 1,
                 from, to, srcStage, srcAccess, dstStage, dstAccess);
}

bool EnsureStaging(VkDeviceSize bytes)
{
    if (g.stagingSize >= bytes) return true;
    DestroyHostBuffer(g.staging, g.stagingMemory);
    g.stagingPtr = nullptr;
    g.stagingSize = 0;
    const VkDeviceSize size = std::max<VkDeviceSize>(AlignUp(bytes, 1u << 20), 4u << 20);
    void* mapped = nullptr;
    if (!CreateHostBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &g.staging, &g.stagingMemory, &mapped)) return false;
    g.stagingPtr  = static_cast<unsigned char*>(mapped);
    g.stagingSize = size;
    return true;
}

// Reserves 'bytes' in the staging buffer for one upload and returns where to write them.  A
// full staging buffer submits what was recorded so far first (the batch copies what is in the
// staging buffer, so the buffer is only reused after that batch finished); a single upload
// larger than the whole buffer grows it.
unsigned char* StagingFor(VkDeviceSize bytes, VkDeviceSize* offset)
{
    // Staging memory a submitted batch copies from stays busy until that batch finished.
    if (!WaitUploadsImpl()) return nullptr;
    VkDeviceSize off = AlignUp(g.uploadStagingUsed, 16);
    if (off + bytes > g.stagingSize) {
        // Submit what is recorded and wait for it: the staging buffer is only free once the
        // batch copying from it finished.  (Also waits for a batch submitted earlier.)
        if (!FlushUploadsImpl() || !WaitUploadsImpl()) return nullptr;
        off = 0;
        if (!EnsureStaging(bytes)) return nullptr;
    }
    *offset = off;
    g.uploadStagingUsed = off + bytes;
    return g.stagingPtr + off;
}

Texture* CreateTextureImpl(unsigned width, unsigned height, unsigned levels, unsigned format, bool cube = false)
{
    const unsigned layers = cube ? 6u : 1u;
    if (cube && width != height) return nullptr;
    if (width == 0 || height == 0) return nullptr;
    if (IsBC(format) && !g.bcSupported) {
        SetError("block-compressed texture requested but the device cannot sample BC formats");
        return nullptr;
    }

    // Clamp the mip count to what the size allows (D3D8: 0 means "all").
    unsigned maxLevels = 1;
    for (unsigned w = width, h = height; w > 1 || h > 1; w = std::max(1u, w >> 1), h = std::max(1u, h >> 1)) ++maxLevels;
    if (levels == 0 || levels > maxLevels) levels = maxLevels;

    Texture* t = new Texture();
    t->format     = ToVkFormat(format);
    t->compressed = IsBC(format);
    t->cube       = cube;
    t->width = width; t->height = height; t->levels = levels;

    VkImageCreateInfo ici = {};
    ici.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.flags         = cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0u;
    ici.imageType     = VK_IMAGE_TYPE_2D;
    ici.format        = t->format;
    ici.extent        = { width, height, 1 };
    ici.mipLevels     = levels;
    ici.arrayLayers   = layers;
    ici.samples       = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling        = VK_IMAGE_TILING_OPTIMAL;
    ici.usage         = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (g_api.CreateImage(g.device, &ici, nullptr, &t->image) != VK_SUCCESS) {
        SetError("vkCreateImage failed (%ux%u, %u levels, format %d)", width, height, levels, (int)t->format);
        delete t;
        return nullptr;
    }

    VkMemoryRequirements req = {};
    g_api.GetImageMemoryRequirements(g.device, t->image, &req);
    if (!AllocateFromBlocks(req, &t->memory, &t->offset) ||
        g_api.BindImageMemory(g.device, t->image, t->memory, t->offset) != VK_SUCCESS) {
        g_api.DestroyImage(g.device, t->image, nullptr);
        if (t->memory) FreeToBlocks(t->memory, t->offset, req.size);
        delete t;
        return nullptr;
    }
    t->size = req.size;

    VkImageViewCreateInfo vci = {};
    vci.sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image    = t->image;
    vci.viewType = cube ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
    vci.format   = t->format;
    vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vci.subresourceRange.levelCount = levels;
    vci.subresourceRange.layerCount = layers;
    if (g_api.CreateImageView(g.device, &vci, nullptr, &t->view) != VK_SUCCESS) {
        SetError("vkCreateImageView failed for a texture");
        DestroyTextureNow(t);
        return nullptr;
    }

    // Defined initial contents (transparent black) and the resting layout.
    VkCommandBuffer cmd = BeginUpload();
    if (!cmd) { DestroyTextureNow(t); return nullptr; }
    if (t->compressed) {
        ImageBarrier(cmd, t->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, layers,
                     VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    } else {
        ImageBarrier(cmd, t->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, layers,
                     VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkClearColorValue black = {};
        VkImageSubresourceRange range = {};
        range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        range.levelCount = levels;
        range.layerCount = layers;
        g_api.CmdClearColorImage(cmd, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
        ImageBarrier(cmd, t->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, layers,
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
    return t;     // (the clear is part of the upload batch; flushed before the texture is drawn)
}

int UploadImpl(Texture* t, unsigned level, const void* data, size_t bytes, unsigned layer = 0)
{
    if (!t || !data || level >= t->levels || layer >= (t->cube ? 6u : 1u)) return 0;
    if (t->renderTarget) return 0;      // (its pixels are drawn on the GPU)
    const VkDeviceSize need = LevelBytes(*t, level);
    if (bytes < need) {
        SetError("texture upload: level %u needs %llu bytes, got %llu",
                 level, (unsigned long long)need, (unsigned long long)bytes);
        return 0;
    }
    VkDeviceSize soff = 0;
    unsigned char* staged = StagingFor(need, &soff);
    if (!staged) return 0;
    std::memcpy(staged, data, (size_t)need);

    VkCommandBuffer cmd = BeginUpload();
    if (!cmd) return 0;
    // First scope ALL_COMMANDS: earlier submitted frames finish reading first.
    // (a cube map's faces move together)
    const unsigned layers = t->cube ? 6u : 1u;
    ImageBarrier(cmd, t->image, VK_IMAGE_ASPECT_COLOR_BIT, level, 1, layers,
                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy region = {};
    region.bufferOffset                    = soff;
    region.imageSubresource.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel       = level;
    region.imageSubresource.baseArrayLayer = layer;
    region.imageSubresource.layerCount     = 1;
    region.imageExtent = { std::max(1u, t->width >> level), std::max(1u, t->height >> level), 1 };
    g_api.CmdCopyBufferToImage(cmd, g.staging, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    ImageBarrier(cmd, t->image, VK_IMAGE_ASPECT_COLOR_BIT, level, 1, layers,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    ++g.uploadCount;
    return 1;
}

// A 1x1 cube map of one colour, bound to the cube samplers of shader programs
// that were given no cube texture (vk8_program.cpp).
Texture* CreateSolidCube(float r, float gr, float b, float a)
{
    Texture* t = new Texture();
    t->format = VK_FORMAT_B8G8R8A8_UNORM;
    t->width = t->height = t->levels = 1;

    VkImageCreateInfo ici = {};
    ici.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.flags         = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    ici.imageType     = VK_IMAGE_TYPE_2D;
    ici.format        = t->format;
    ici.extent        = { 1, 1, 1 };
    ici.mipLevels     = 1;
    ici.arrayLayers   = 6;
    ici.samples       = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling        = VK_IMAGE_TILING_OPTIMAL;
    ici.usage         = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (g_api.CreateImage(g.device, &ici, nullptr, &t->image) != VK_SUCCESS) {
        delete t;
        return nullptr;
    }
    VkMemoryRequirements req = {};
    g_api.GetImageMemoryRequirements(g.device, t->image, &req);
    if (!AllocateFromBlocks(req, &t->memory, &t->offset) ||
        g_api.BindImageMemory(g.device, t->image, t->memory, t->offset) != VK_SUCCESS) {
        g_api.DestroyImage(g.device, t->image, nullptr);
        if (t->memory) FreeToBlocks(t->memory, t->offset, req.size);
        delete t;
        return nullptr;
    }
    t->size = req.size;

    VkImageViewCreateInfo vci = {};
    vci.sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image    = t->image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_CUBE;
    vci.format   = t->format;
    vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vci.subresourceRange.levelCount = 1;
    vci.subresourceRange.layerCount = 6;
    if (g_api.CreateImageView(g.device, &vci, nullptr, &t->view) != VK_SUCCESS) {
        DestroyTextureNow(t);
        return nullptr;
    }

    VkCommandBuffer cmd = BeginUpload();
    if (!cmd) { DestroyTextureNow(t); return nullptr; }
    VkImageSubresourceRange faces = {};
    faces.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    faces.levelCount = 1;
    faces.layerCount = 6;
    ImageBarrier(cmd, t->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 6,
                 VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkClearColorValue colour = {};
    colour.float32[0] = r; colour.float32[1] = gr; colour.float32[2] = b; colour.float32[3] = a;
    g_api.CmdClearColorImage(cmd, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &colour, 1, &faces);
    ImageBarrier(cmd, t->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 6,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    return t;
}

// Render to texture: a colour target (the scene's format, one level) or a depth
// target (the depth buffer's format).  Both rest in SHADER_READ_ONLY_OPTIMAL (a
// depth target whose format cannot be sampled: as a depth attachment) and are
// cleared (colour: transparent black, depth: 1).
Texture* CreateTargetImpl(unsigned width, unsigned height, bool depth, VkFormat colorFormat = VK_FORMAT_UNDEFINED)
{
    if (width == 0 || height == 0 || width > 16384 || height > 16384) return nullptr;
    Texture* t = new Texture();
    t->format       = depth ? g.depthFormat : (colorFormat != VK_FORMAT_UNDEFINED ? colorFormat : g.targetFormat);
    t->width        = width;
    t->height       = height;
    t->levels       = 1;
    t->renderTarget = !depth;
    t->depthTarget  = depth;
    const bool stencil = depth && g.depthFormat != VK_FORMAT_D32_SFLOAT;
    const bool sampled = !depth || g.depthSampleable;
    const VkImageAspectFlags aspects = depth ? (VkImageAspectFlags)(VK_IMAGE_ASPECT_DEPTH_BIT |
                                               (stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0u))
                                             : (VkImageAspectFlags)VK_IMAGE_ASPECT_COLOR_BIT;

    VkImageCreateInfo ici = {};
    ici.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType     = VK_IMAGE_TYPE_2D;
    ici.format        = t->format;
    ici.extent        = { width, height, 1 };
    ici.mipLevels     = 1;
    ici.arrayLayers   = 1;
    ici.samples       = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling        = VK_IMAGE_TILING_OPTIMAL;
    ici.usage         = (depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) |
                        (sampled ? VK_IMAGE_USAGE_SAMPLED_BIT : 0u) |
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ici.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (t->format == VK_FORMAT_UNDEFINED || g_api.CreateImage(g.device, &ici, nullptr, &t->image) != VK_SUCCESS) {
        SetError("vkCreateImage failed (%s target %ux%u)", depth ? "depth" : "colour", width, height);
        delete t;
        return nullptr;
    }
    VkMemoryRequirements req = {};
    g_api.GetImageMemoryRequirements(g.device, t->image, &req);
    if (!AllocateFromBlocks(req, &t->memory, &t->offset) ||
        g_api.BindImageMemory(g.device, t->image, t->memory, t->offset) != VK_SUCCESS) {
        g_api.DestroyImage(g.device, t->image, nullptr);
        if (t->memory) FreeToBlocks(t->memory, t->offset, req.size);
        delete t;
        return nullptr;
    }
    t->size = req.size;

    VkImageViewCreateInfo vci = {};
    vci.sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image    = t->image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format   = t->format;
    vci.subresourceRange.aspectMask = aspects;
    vci.subresourceRange.levelCount = 1;
    vci.subresourceRange.layerCount = 1;
    VkImageView* attach = depth ? &t->attachView : &t->view;
    if (g_api.CreateImageView(g.device, &vci, nullptr, attach) != VK_SUCCESS) {
        DestroyTextureNow(t);
        return nullptr;
    }
    if (depth && sampled) {
        // sampled: the depth aspect alone
        vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        if (g_api.CreateImageView(g.device, &vci, nullptr, &t->view) != VK_SUCCESS) {
            DestroyTextureNow(t);
            return nullptr;
        }
    }

    VkCommandBuffer cmd = BeginUpload();
    if (!cmd) { DestroyTextureNow(t); return nullptr; }
    ImageBarrier(cmd, t->image, aspects, 0, 1, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageSubresourceRange range = {};
    range.aspectMask = aspects;
    range.levelCount = 1;
    range.layerCount = 1;
    if (depth) {
        VkClearDepthStencilValue one = { 1.0f, 0 };
        g_api.CmdClearDepthStencilImage(cmd, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &one, 1, &range);
    } else {
        VkClearColorValue black = {};
        g_api.CmdClearColorImage(cmd, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
    }
    ImageBarrier(cmd, t->image, aspects, 0, 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, TargetRestLayout(*t),
                 VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    return t;     // (the clear is part of the upload batch; flushed before the target is drawn into)
}

// Kept out of the __try functions below: MSVC does not allow objects that
// need unwinding in a function that uses structured exception handling.
VK8_Texture RegisterTexture(Texture* t)
{
    const uint64_t id = g.nextTextureId++;
    g.textures.emplace(id, t);
    return id;
}

} // namespace

// ---------------------------------------------------------------------------
// backend-internal API
// ---------------------------------------------------------------------------
bool vk8::InitTextureResources()
{
    VkCommandPoolCreateInfo pci = {};
    pci.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = g.queueFamily;
    if (g_api.CreateCommandPool(g.device, &pci, nullptr, &g.uploadPool) != VK_SUCCESS) {
        SetError("vkCreateCommandPool (uploads) failed");
        return false;
    }
    VkCommandBufferAllocateInfo aci = {};
    aci.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    aci.commandPool        = g.uploadPool;
    aci.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    aci.commandBufferCount = 1;
    VkFenceCreateInfo fci = {};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    if (g_api.AllocateCommandBuffers(g.device, &aci, &g.uploadCmd) != VK_SUCCESS ||
        g_api.CreateFence(g.device, &fci, nullptr, &g.uploadFence) != VK_SUCCESS) {
        SetError("creating the texture upload command buffer failed");
        return false;
    }
    Trace("  upload command buffer %p", (void*)g.uploadCmd);

    // DXT needs both the feature and sampling support for all three formats.
    g.bcSupported = g.enabledFeatures.textureCompressionBC != 0;
    const VkFormat bc[] = { VK_FORMAT_BC1_RGBA_UNORM_BLOCK, VK_FORMAT_BC2_UNORM_BLOCK, VK_FORMAT_BC3_UNORM_BLOCK };
    for (VkFormat f : bc) {
        VkFormatProperties fp = {};
        g_api.GetPhysicalDeviceFormatProperties(g.physicalDevice, f, &fp);
        if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)) g.bcSupported = false;
    }

    // Bound to every stage that has no texture, so descriptor sets are always complete.
    g.whiteTexture = CreateTextureImpl(1, 1, 1, VK8_TEXFMT_BGRA8);
    const unsigned white = 0xFFFFFFFFu;
    if (!g.whiteTexture || !UploadImpl(g.whiteTexture, 0, &white, sizeof(white))) {
        SetError("creating the default white texture failed");
        return false;
    }
    g.greyCube = CreateSolidCube(0.5f, 0.5f, 0.5f, 1.0f);
    if (!g.greyCube) Trace("  could not create the default cube map (shader programs with cube samplers will not draw)");
    Trace("  texture resources ready (BC formats %s)", g.bcSupported ? "supported" : "NOT supported");
    return true;
}

void vk8::CollectRetiredTextures(bool all)
{
    size_t keep = 0;
    for (Texture* t : g.retired) {
        if (all || t->retireSerial <= g.completedSerial) DestroyTextureNow(t);
        else g.retired[keep++] = t;
    }
    g.retired.resize(keep);
    keep = 0;
    for (GpuBuffer* b : g.retiredBuffers) {
        if (all || b->retireSerial <= g.completedSerial) DestroyBufferNow(b);
        else g.retiredBuffers[keep++] = b;
    }
    g.retiredBuffers.resize(keep);
}

void vk8::DestroyTextureResources()
{
    if (g.device == VK_NULL_HANDLE) return;
    if (FlushUploadsImpl()) WaitUploadsImpl();   // (recorded uploads may still use images that are destroyed here)
    CollectRetiredTextures(true);
    for (auto& kv : g.textures) DestroyTextureNow(kv.second);
    g.textures.clear();
    for (auto& kv : g.buffers) DestroyBufferNow(kv.second);
    g.buffers.clear();
    DestroyTextureNow(g.whiteTexture);
    g.whiteTexture = nullptr;
    DestroyTextureNow(g.greyCube);
    g.greyCube = nullptr;
    for (auto& kv : g.samplers) g_api.DestroySampler(g.device, kv.second, nullptr);
    g.samplers.clear();
    for (State::MemoryBlock& b : g.blocks) g_api.FreeMemory(g.device, b.memory, nullptr);
    g.blocks.clear();
    DestroyHostBuffer(g.staging, g.stagingMemory);
    g.stagingPtr = nullptr;
    g.stagingSize = 0;
    if (g.uploadFence != VK_NULL_HANDLE) { g_api.DestroyFence(g.device, g.uploadFence, nullptr); g.uploadFence = VK_NULL_HANDLE; }
    if (g.uploadPool != VK_NULL_HANDLE) { g_api.DestroyCommandPool(g.device, g.uploadPool, nullptr); g.uploadPool = VK_NULL_HANDLE; }
    g.uploadCmd = VK_NULL_HANDLE;
}

bool vk8::FlushUploads()
{
    return FlushUploadsImpl();
}

bool vk8::WaitUploads()
{
    return WaitUploadsImpl();
}

Texture* vk8::TextureFromHandle(VK8_Texture handle)
{
    if (!handle) return nullptr;
    auto it = g.textures.find(handle);
    return it == g.textures.end() ? nullptr : it->second;
}

VkSampler vk8::GetSampler(const VK8_TextureStage& s)
{
    // GFXTEXF_*: 0 NONE, 1 POINT, 2 LINEAR, 3 ANISOTROPIC, 4/5 cubic.
    // GFXTADDRESS_*: 1 WRAP, 2 MIRROR, 3 CLAMP, 4 BORDER, 5 MIRRORONCE.
    const bool aniso = g.enabledFeatures.samplerAnisotropy &&
                       (s.minFilter == 3 || s.magFilter == 3) && s.maxAnisotropy > 1;
    float bias = s.mipLodBias;
    // Render scale: the scene's textures are sampled as at the window's size (the
    // upscaling brings the detail back); the interface's are not affected.
    if (InScenePass() && g.frameScaled) bias += std::log2(TargetScaleX());
    uint32_t biasBits;
    std::memcpy(&biasBits, &bias, sizeof(biasBits));

    const uint64_t key = (uint64_t)(s.addressU & 7u)
                       | (uint64_t)(s.addressV & 7u) << 3
                       | (uint64_t)(s.magFilter & 7u) << 6
                       | (uint64_t)(s.minFilter & 7u) << 9
                       | (uint64_t)(s.mipFilter & 7u) << 12
                       | (uint64_t)(aniso ? std::min(s.maxAnisotropy, 31u) : 0u) << 15
                       | (uint64_t)(std::min(s.maxMipLevel, 15u)) << 20
                       | (uint64_t)biasBits << 32;
    auto it = g.samplers.find(key);
    if (it != g.samplers.end()) return it->second;

    auto filter = [](unsigned f) { return f >= 2 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST; };
    auto address = [](unsigned a) {
        switch (a) {
            case 2:  return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
            case 3:  return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            case 4:  return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            case 5:  return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;   // MIRRORONCE: closest core mode
            default: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
        }
    };

    VkSamplerCreateInfo sci = {};
    sci.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter    = filter(s.magFilter);
    sci.minFilter    = filter(s.minFilter);
    sci.mipmapMode   = s.mipFilter >= 2 ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sci.addressModeU = address(s.addressU);
    sci.addressModeV = address(s.addressV);
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.mipLodBias   = bias;
    sci.anisotropyEnable = aniso ? VK_TRUE : VK_FALSE;
    sci.maxAnisotropy    = aniso ? (float)std::min(s.maxAnisotropy, 16u) : 1.0f;
    sci.borderColor  = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;   // D3D8's default border colour
    // GFXTSS_MAXMIPLEVEL is the most detailed level allowed; GFXTEXF_NONE as
    // the mip filter means "base level only".
    sci.minLod = (float)s.maxMipLevel;
    sci.maxLod = s.mipFilter == 0 ? sci.minLod + 0.25f : VK_LOD_CLAMP_NONE;

    VkSampler sampler = VK_NULL_HANDLE;
    if (g_api.CreateSampler(g.device, &sci, nullptr, &sampler) != VK_SUCCESS) {
        SetError("vkCreateSampler failed");
        return VK_NULL_HANDLE;
    }
    g.samplers.emplace(key, sampler);
    return sampler;
}

// ---------------------------------------------------------------------------
// public C API
// ---------------------------------------------------------------------------
extern "C" int VK8_GetMemoryStats(VK8_MemoryStats* out)
{
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    out->textures = (unsigned)g.textures.size();
    out->retiredTextures = (unsigned)g.retired.size();
    out->buffers = (unsigned)g.buffers.size();
    out->blocks = (unsigned)g.blocks.size();
    for (const State::MemoryBlock& b : g.blocks) {
        VkDeviceSize free = 0;
        for (const State::MemoryBlock::Range& r : b.free) free += r.size;
        out->blockBytes += b.size;
        out->usedBytes += b.size - (free < b.size ? free : b.size);
    }
    out->pipelines = (unsigned)g.pipelines.size();
    unsigned programPools = 0;
    ProgramStats(&out->programs, &out->programPipelines, &programPools);
    out->descriptorPools = (unsigned)g.descriptorPools[0].size() + (unsigned)g.descriptorPools[1].size() + programPools;
    return 1;
}

extern "C" int VK8_SupportsBC(void)
{
    return g.bcSupported ? 1 : 0;
}

extern "C" VK8_Texture VK8_CreateTexture(unsigned width, unsigned height, unsigned levels, unsigned format)
{
    if (!g.ready) return 0;
    Texture* t = nullptr;
    VK8_SEH_TRY {
        t = CreateTextureImpl(width, height, levels, format);
    }
    VK8_SEH_EXCEPT("VK8_CreateTexture") {
        t = nullptr;
    }
    return t ? RegisterTexture(t) : 0;
}

Texture* vk8::OwnDepthTarget(Texture* color)
{
    if (!color || !color->renderTarget) return nullptr;
    if (!color->ownDepth) color->ownDepth = CreateTargetImpl(color->width, color->height, true);
    return color->ownDepth;
}

extern "C" VK8_Texture VK8_CreateRenderTarget(unsigned width, unsigned height)
{
    if (!g.ready) return 0;
    Texture* t = nullptr;
    VK8_SEH_TRY {
        t = CreateTargetImpl(width, height, false);
    }
    VK8_SEH_EXCEPT("VK8_CreateRenderTarget") {
        t = nullptr;
    }
    return t ? RegisterTexture(t) : 0;
}

extern "C" VK8_Texture VK8_CreateRenderTargetFormat(unsigned width, unsigned height, unsigned format)
{
    if (!g.ready) return 0;
    const VkFormat f = format == VK8_RTFMT_R32F ? VK_FORMAT_R32_SFLOAT
                     : format == VK8_RTFMT_SCENE_SRGB ? SrgbOfFormat(g.targetFormat)   // (R11: 8 bits also for a scene of floats)
                     : format == VK8_RTFMT_RGBA16F ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_UNDEFINED;
    Texture* t = nullptr;
    VK8_SEH_TRY {
        t = CreateTargetImpl(width, height, false, f);
    }
    VK8_SEH_EXCEPT("VK8_CreateRenderTargetFormat") {
        t = nullptr;
    }
    return t ? RegisterTexture(t) : 0;
}

extern "C" VK8_Texture VK8_CreateDepthTarget(unsigned width, unsigned height)
{
    if (!g.ready) return 0;
    Texture* t = nullptr;
    VK8_SEH_TRY {
        t = CreateTargetImpl(width, height, true);
    }
    VK8_SEH_EXCEPT("VK8_CreateDepthTarget") {
        t = nullptr;
    }
    return t ? RegisterTexture(t) : 0;
}

extern "C" VK8_Texture VK8_CreateCubeTexture(unsigned size, unsigned levels, unsigned format)
{
    if (!g.ready) return 0;
    Texture* t = nullptr;
    VK8_SEH_TRY {
        t = CreateTextureImpl(size, size, levels, format, true);
    }
    VK8_SEH_EXCEPT("VK8_CreateCubeTexture") {
        t = nullptr;
    }
    return t ? RegisterTexture(t) : 0;
}

extern "C" int VK8_UploadTextureFace(VK8_Texture texture, unsigned face, unsigned level, const void* data, size_t bytes)
{
    Texture* t = TextureFromHandle(texture);
    if (!t || !g.ready) return 0;
    VK8_SEH_TRY {
        return UploadImpl(t, level, data, bytes, face);
    }
    VK8_SEH_EXCEPT("VK8_UploadTextureFace") {
        return 0;
    }
}

extern "C" int VK8_UploadTexture(VK8_Texture texture, unsigned level, const void* data, size_t bytes)
{
    Texture* t = TextureFromHandle(texture);
    if (!t || !g.ready) return 0;
    VK8_SEH_TRY {
        return UploadImpl(t, level, data, bytes);
    }
    VK8_SEH_EXCEPT("VK8_UploadTexture") {
        return 0;
    }
}

extern "C" void VK8_DestroyTexture(VK8_Texture texture)
{
    auto it = g.textures.find(texture);
    if (it == g.textures.end()) return;
    Texture* t = it->second;
    g.textures.erase(it);
    // Frames up to frameSerial were submitted; an open frame becomes serial+1.
    t->retireSerial = g.frameSerial + (g.frameOpen ? 1u : 0u);
    g.retired.push_back(t);
}

// ---------------------------------------------------------------------------
// GPU buffers
// ---------------------------------------------------------------------------
GpuBuffer* vk8::BufferFromHandle(VK8_Buffer handle)
{
    if (!handle) return nullptr;
    auto it = g.buffers.find(handle);
    return it == g.buffers.end() ? nullptr : it->second;
}

extern "C" VK8_Buffer VK8_CreateBuffer(size_t bytes)
{
    if (!g.ready || bytes == 0) return 0;
    GpuBuffer* b = new GpuBuffer;
    b->bytes = bytes;
    VkBufferCreateInfo bci = {};
    bci.sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size        = AlignUp(bytes, 16);
    bci.usage       = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (g_api.CreateBuffer(g.device, &bci, nullptr, &b->buffer) != VK_SUCCESS) {
        SetError("vkCreateBuffer failed (%llu bytes, GPU buffer)", (unsigned long long)bytes);
        delete b;
        return 0;
    }
    VkMemoryRequirements req = {};
    g_api.GetBufferMemoryRequirements(g.device, b->buffer, &req);
    if (!AllocateFromBlocks(req, &b->memory, &b->offset, true) ||
        g_api.BindBufferMemory(g.device, b->buffer, b->memory, b->offset) != VK_SUCCESS) {
        if (b->memory) FreeToBlocks(b->memory, b->offset, req.size);
        b->memory = VK_NULL_HANDLE;
        DestroyBufferNow(b);
        return 0;
    }
    b->size = req.size;
    const VK8_Buffer id = g.nextBufferId++;
    g.buffers.emplace(id, b);
    return id;
}

extern "C" int VK8_UploadBuffer(VK8_Buffer buffer, size_t offset, const void* data, size_t bytes)
{
    GpuBuffer* b = BufferFromHandle(buffer);
    if (!b || !data || bytes == 0 || offset + bytes > b->bytes) return 0;
    // Submitted frames that drew from it may still read the old contents.  The
    // caller never uploads into a buffer the open frame has already used.
    const uint64_t busy = std::min<uint64_t>(b->lastUse, g.frameSerial);
    if (busy && !WaitFrame(busy, 2000000000ull)) return 0;
    VkDeviceSize soff = 0;
    unsigned char* staged = StagingFor(bytes, &soff);
    if (!staged) return 0;
    std::memcpy(staged, data, bytes);
    VkCommandBuffer cmd = BeginUpload();
    if (!cmd) return 0;
    VkBufferCopy region = {};
    region.srcOffset = soff;
    region.dstOffset = offset;
    region.size      = bytes;
    g_api.CmdCopyBuffer(cmd, g.staging, b->buffer, 1, &region);
    VkMemoryBarrier2 mb = {};
    mb.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask  = VK_PIPELINE_STAGE_2_COPY_BIT;
    mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    mb.dstStageMask  = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
    mb.dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT;
    VkDependencyInfo di = {};
    di.sType              = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    di.memoryBarrierCount = 1;
    di.pMemoryBarriers    = &mb;
    g_api.CmdPipelineBarrier2(cmd, &di);
    ++g.bufferUploads;
    g.bufferUploadBytes += bytes;
    return 1;   // (the copy is part of the upload batch; flushed before the next frame or draw)
}

extern "C" void VK8_DestroyBuffer(VK8_Buffer buffer)
{
    auto it = g.buffers.find(buffer);
    if (it == g.buffers.end()) return;
    GpuBuffer* b = it->second;
    g.buffers.erase(it);
    // Frames up to frameSerial were submitted; an open frame becomes serial+1.
    b->retireSerial = g.frameSerial + (g.frameOpen ? 1u : 0u);
    g.retiredBuffers.push_back(b);
}

extern "C" unsigned long long VK8_FrameSerial(void)
{
    return g.frameSerial + 1;
}
