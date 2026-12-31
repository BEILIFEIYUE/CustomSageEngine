// ---------------------------------------------------------------------------
// vk8_draw.cpp -- draw recording for the vk8 backend.
//
// One pipeline layout serves every draw: set 0 holds a dynamic uniform buffer
// (per-draw constants, written into the frame's upload ring) and four combined
// image samplers (the D3D8 texture stages).  The shaders in shaders/ff.* emulate
// D3D8's fixed-function pipeline from those constants, so pipelines only differ
// in fixed state: vertex layout, topology, raster, depth/stencil and blending.
// They are created on first use and cached by PipelineKey.
// ---------------------------------------------------------------------------
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

#include "vk8_internal.h"
#include "vk8_shaders_spv.h"

using namespace vk8;

namespace {

// Must match the uniform block in shaders/ff_common.glsl (std140).
struct DrawUniforms {
    float    wvp[16];
    float    wv[16];
    float    texMat[4][16];
    uint32_t texGen[4][4];
    float    viewport[4];
    float    depth[4];
    uint32_t vflags[4];
    uint32_t texCoordSrc[4];
    uint32_t colorOp[4][4];
    uint32_t alphaOp[4][4];
    uint32_t stageInfo[4][4];
    float    textureFactor[4];
    uint32_t pflags[4];
    // Fixed-function lighting (camera space)
    uint32_t lflags[4];          // x: enabled, y: light count, z: material sources, w: colorVertex | localViewer << 1
    float    globalAmbient[4];
    float    matDiffuse[4], matAmbient[4], matSpecular[4], matEmissive[4];
    float    matPower[4];
    struct LightU {
        float diffuse[4], specular[4], ambient[4];
        float posRange[4];       // xyz position, w range
        float dirFalloff[4];     // xyz direction (normalised), w falloff
        float atten[4];          // constant, linear, quadratic, type
        float spot[4];           // cos(theta / 2), cos(phi / 2)
    } lights[VK8_MAX_LIGHTS];
    uint32_t skin[4];            // x, y: blend matrix address (low, high); z: matrix count (0 = no blending)
    float    motionWvp[16];      // temporal AA: previous world * view * projection
    uint32_t motion[4];          // x: VK8_MOTION_*; y, z: previous blend matrix address (low, high)
};
static_assert(sizeof(DrawUniforms) == 1840, "DrawUniforms must match ff_common.glsl");

// Per-frame upload space for vertex, index and uniform data.  One frame is in
// flight, so the whole ring is free again once the previous frame's fence signalled.
const VkDeviceSize kRingSize = 64ull * 1024ull * 1024ull;
const uint32_t     kSetsPerPool = 4096;

// --- D3D8 -> Vulkan enum mapping (D3D8 numbering documented in vk8_core.h) -------
VkCompareOp CompareOp(unsigned d3dcmp)
{
    // GFXCMP_NEVER..ALWAYS are 1..8, VkCompareOp NEVER..ALWAYS are 0..7.
    return (d3dcmp >= 1 && d3dcmp <= 8) ? (VkCompareOp)(d3dcmp - 1) : VK_COMPARE_OP_ALWAYS;
}

VkStencilOp StencilOp(unsigned op)
{
    switch (op) {
        case 2:  return VK_STENCIL_OP_ZERO;
        case 3:  return VK_STENCIL_OP_REPLACE;
        case 4:  return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
        case 5:  return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
        case 6:  return VK_STENCIL_OP_INVERT;
        case 7:  return VK_STENCIL_OP_INCREMENT_AND_WRAP;
        case 8:  return VK_STENCIL_OP_DECREMENT_AND_WRAP;
        default: return VK_STENCIL_OP_KEEP;
    }
}

VkBlendFactor BlendFactor(unsigned b)
{
    switch (b) {
        case 1:  return VK_BLEND_FACTOR_ZERO;
        case 2:  return VK_BLEND_FACTOR_ONE;
        case 3:  return VK_BLEND_FACTOR_SRC_COLOR;
        case 4:  return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
        case 5:  return VK_BLEND_FACTOR_SRC_ALPHA;
        case 6:  return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        case 7:  return VK_BLEND_FACTOR_DST_ALPHA;
        case 8:  return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
        case 9:  return VK_BLEND_FACTOR_DST_COLOR;
        case 10: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
        case 11: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
        default: return VK_BLEND_FACTOR_ONE;
    }
}

VkBlendOp BlendOp(unsigned op)
{
    switch (op) {
        case 2:  return VK_BLEND_OP_SUBTRACT;
        case 3:  return VK_BLEND_OP_REVERSE_SUBTRACT;
        case 4:  return VK_BLEND_OP_MIN;
        case 5:  return VK_BLEND_OP_MAX;
        default: return VK_BLEND_OP_ADD;
    }
}

VkPrimitiveTopology Topology(unsigned t)
{
    switch (t) {
        case VK8_TOPOLOGY_POINT_LIST:     return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
        case VK8_TOPOLOGY_LINE_LIST:      return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
        case VK8_TOPOLOGY_LINE_STRIP:     return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
        case VK8_TOPOLOGY_TRIANGLE_STRIP: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
        case VK8_TOPOLOGY_TRIANGLE_FAN:   return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;
        default:                          return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    }
}

VkFormat TexCoordFormat(unsigned floats)
{
    switch (floats) {
        case 1:  return VK_FORMAT_R32_SFLOAT;
        case 3:  return VK_FORMAT_R32G32B32_SFLOAT;
        case 4:  return VK_FORMAT_R32G32B32A32_SFLOAT;
        default: return VK_FORMAT_R32G32_SFLOAT;
    }
}

bool HasStencil() { return g.depthFormat != VK_FORMAT_D32_SFLOAT; }

// --- pipeline key -------------------------------------------------------------------
PipelineKey MakeKey(const VK8_DrawCall& c)
{
    PipelineKey k;
    std::memset(&k, 0, sizeof(k));
    const VK8_VertexLayout& L = c.layout;
    const VK8_RenderState&  r = c.state;
    k.stride         = (uint16_t)L.stride;
    k.positionType   = (uint8_t)L.positionType;
    k.topology       = (uint8_t)c.topology;
    k.diffuseOffset  = (int16_t)L.diffuseOffset;
    k.specularOffset = (int16_t)L.specularOffset;
    k.normalOffset   = (uint16_t)L.normalOffset;
    k.boneOffset     = c.blendMatrixCount ? (uint16_t)L.boneIndexOffset : 0;
    k.samples        = (uint8_t)g.passSamples;
    k.motion         = (InScenePass() && g.motionPass) ? 1 : 0;
    // (a render target made before the swapchain changed format)
    k.pad            = (g.rtColor && g.rtColor->format != g.swapchainFormat) ? 1 : 0;
    // (R11) the scene itself in its own format (VK8_SetHdrScene)
    if (!g.rtColor && g.frameInScene && SceneOwnFormat()) k.pad |= 2;
    for (int i = 0; i < VK8_MAX_TEXCOORDS; ++i) {
        k.texCoordOffset[i] = (int16_t)L.texCoordOffset[i];
        k.texCoordSize[i]   = L.texCoordOffset[i] >= 0 ? (uint8_t)L.texCoordSize[i] : 0;
    }
    k.cullMode = (uint8_t)r.cullMode;
    k.fillMode = g.enabledFeatures.fillModeNonSolid ? (uint8_t)r.fillMode : 3;   // 3 = GFXFILL_SOLID
    k.zEnable  = r.zEnable ? 1 : 0;
    if (k.zEnable) {
        k.zWrite = r.zWriteEnable ? 1 : 0;
        k.zFunc  = (uint8_t)r.zFunc;
        k.depthBias = r.zBias != 0 ? 1 : 0;
    }
    k.blendEnable = r.alphaBlendEnable ? 1 : 0;
    if (k.blendEnable) {
        unsigned src = r.srcBlend, dst = r.destBlend;
        // GFXBLEND_BOTHSRCALPHA / BOTHINVSRCALPHA set both factors at once.
        if (src == 12) { src = 5; dst = 6; }
        if (src == 13) { src = 6; dst = 5; }
        k.srcBlend  = (uint8_t)src;
        k.destBlend = (uint8_t)dst;
        k.blendOp   = (uint8_t)r.blendOp;
        k.srcBlendAlpha  = (uint8_t)r.srcBlendAlpha;
        k.destBlendAlpha = (uint8_t)r.destBlendAlpha;
    }
    k.colorWriteMask = (uint8_t)(r.colorWriteMask & 0xFu);
    k.stencilEnable  = (r.stencilEnable && HasStencil()) ? 1 : 0;
    if (k.stencilEnable) {
        k.stencilFunc  = (uint8_t)r.stencilFunc;
        k.stencilFail  = (uint8_t)r.stencilFail;
        k.stencilZFail = (uint8_t)r.stencilZFail;
        k.stencilPass  = (uint8_t)r.stencilPass;
    }
    return k;
}

VkPipeline CreatePipeline(const PipelineKey& k)
{
    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = g.vertShader;
    stages[0].pName  = "main";
    stages[1].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = k.motion ? g.fragShaderMotion : g.fragShader;
    stages[1].pName  = "main";

    VkVertexInputBindingDescription binding = {};
    binding.binding   = 0;
    binding.stride    = k.stride;
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    // The shader declares every input; a component the vertex format lacks
    // gets a harmless 4-byte read at offset 0 and the uniforms tell the shader
    // to ignore it.
    VkVertexInputAttributeDescription attrs[5 + VK8_MAX_TEXCOORDS] = {};
    auto attr = [&](uint32_t location, VkFormat format, int offset) {
        attrs[location].location = location;
        attrs[location].binding  = 0;
        attrs[location].format   = offset >= 0 ? format : VK_FORMAT_R32_SFLOAT;
        attrs[location].offset   = offset >= 0 ? (uint32_t)offset : 0u;
    };
    attr(0, k.positionType == VK8_POSITION_XYZRHW ? VK_FORMAT_R32G32B32A32_SFLOAT : VK_FORMAT_R32G32B32_SFLOAT, 0);
    attr(1, VK_FORMAT_B8G8R8A8_UNORM, k.diffuseOffset);
    attr(2, VK_FORMAT_B8G8R8A8_UNORM, k.specularOffset);
    for (uint32_t i = 0; i < VK8_MAX_TEXCOORDS; ++i) {
        attr(3 + i, TexCoordFormat(k.texCoordSize[i]), k.texCoordOffset[i]);
    }
    attr(3 + VK8_MAX_TEXCOORDS, VK_FORMAT_R32G32B32_SFLOAT, k.normalOffset ? (int)k.normalOffset : -1);
    // The blend index is an integer input, so its stand-in must be one too.
    attr(4 + VK8_MAX_TEXCOORDS, VK_FORMAT_R8G8B8A8_UINT, k.boneOffset ? (int)k.boneOffset : 0);

    VkPipelineVertexInputStateCreateInfo vi = {};
    vi.sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi.vertexBindingDescriptionCount   = 1;
    vi.pVertexBindingDescriptions      = &binding;
    vi.vertexAttributeDescriptionCount = 5 + VK8_MAX_TEXCOORDS;
    vi.pVertexAttributeDescriptions    = attrs;

    VkPipelineInputAssemblyStateCreateInfo ia = {};
    ia.sType    = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = Topology(k.topology);

    VkPipelineViewportStateCreateInfo vps = {};
    vps.sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vps.viewportCount = 1;
    vps.scissorCount  = 1;

    // The vertex shader flips Y so the image lands the way D3D8 draws it, which
    // keeps on-screen winding identical to D3D8's.  D3D8's front face is
    // clockwise; GFXCULL_CCW therefore removes back faces.
    VkPipelineRasterizationStateCreateInfo rs = {};
    rs.sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = k.fillMode == 1 ? VK_POLYGON_MODE_POINT
                   : k.fillMode == 2 ? VK_POLYGON_MODE_LINE
                   :                   VK_POLYGON_MODE_FILL;
    rs.frontFace   = VK_FRONT_FACE_CLOCKWISE;
    rs.cullMode    = k.cullMode == VK8_CULL_CCW ? VK_CULL_MODE_BACK_BIT
                   : k.cullMode == VK8_CULL_CW  ? VK_CULL_MODE_FRONT_BIT
                   :                              VK_CULL_MODE_NONE;
    rs.depthBiasEnable = k.depthBias ? VK_TRUE : VK_FALSE;
    rs.lineWidth   = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms = {};
    ms.sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = (VkSampleCountFlagBits)(k.samples ? k.samples : 1);

    VkStencilOpState so = {};
    so.failOp      = StencilOp(k.stencilFail);
    so.passOp      = StencilOp(k.stencilPass);
    so.depthFailOp = StencilOp(k.stencilZFail);
    so.compareOp   = CompareOp(k.stencilFunc);
    so.compareMask = so.writeMask = so.reference = 0xFFu;   // dynamic

    VkPipelineDepthStencilStateCreateInfo dss = {};
    dss.sType             = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    dss.depthTestEnable   = k.zEnable ? VK_TRUE : VK_FALSE;
    dss.depthWriteEnable  = k.zWrite ? VK_TRUE : VK_FALSE;
    dss.depthCompareOp    = k.zEnable ? CompareOp(k.zFunc) : VK_COMPARE_OP_ALWAYS;
    dss.stencilTestEnable = k.stencilEnable ? VK_TRUE : VK_FALSE;
    dss.front = so;
    dss.back  = so;     // D3D8 has no two-sided stencil
    dss.maxDepthBounds = 1.0f;

    VkPipelineColorBlendAttachmentState blend = {};
    blend.blendEnable = k.blendEnable ? VK_TRUE : VK_FALSE;
    blend.srcColorBlendFactor = blend.srcAlphaBlendFactor = BlendFactor(k.srcBlend);
    blend.dstColorBlendFactor = blend.dstAlphaBlendFactor = BlendFactor(k.destBlend);
    if (k.srcBlendAlpha)  blend.srcAlphaBlendFactor = BlendFactor(k.srcBlendAlpha);    // (R7.7)
    if (k.destBlendAlpha) blend.dstAlphaBlendFactor = BlendFactor(k.destBlendAlpha);
    blend.colorBlendOp = blend.alphaBlendOp = BlendOp(k.blendOp);
    blend.colorWriteMask = k.colorWriteMask;   // GFXCOLORWRITEENABLE bits match VkColorComponentFlags

    // Temporal AA motion target: written by opaque draws that write depth, so
    // it describes the surface the depth buffer keeps.
    VkPipelineColorBlendAttachmentState attachments[2] = { blend, {} };
    if (k.zWrite && !k.blendEnable) attachments[1].colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;

    VkPipelineColorBlendStateCreateInfo cb = {};
    cb.sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = k.motion ? 2u : 1u;
    cb.pAttachments    = attachments;

    const VkDynamicState dynamics[] = {
        VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS,
        VK_DYNAMIC_STATE_STENCIL_REFERENCE, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
    };
    VkPipelineDynamicStateCreateInfo ds = {};
    ds.sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    ds.dynamicStateCount = (uint32_t)(sizeof(dynamics) / sizeof(dynamics[0]));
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
    gpci.pDepthStencilState  = &dss;
    gpci.pColorBlendState    = &cb;
    gpci.pDynamicState       = &ds;
    gpci.layout              = g.pipelineLayout;
    const VkPipelineRenderingCreateInfo formats = RenderingFormats();
    gpci.pNext               = &formats;

    VkPipeline pipeline = VK_NULL_HANDLE;
    if (g_api.CreateGraphicsPipelines(g.device, g.pipelineCache, 1, &gpci, nullptr, &pipeline) != VK_SUCCESS) {
        SetError("vkCreateGraphicsPipelines failed (stride %u topology %u)", (unsigned)k.stride, (unsigned)k.topology);
        return VK_NULL_HANDLE;
    }
    Trace("  pipeline #%u: stride %u rhw %u topo %u cull %u z %u/%u blend %u(%u,%u) stencil %u samples %u",
          (unsigned)g.pipelines.size() + 1, (unsigned)k.stride, (unsigned)k.positionType, (unsigned)k.topology,
          (unsigned)k.cullMode, (unsigned)k.zEnable, (unsigned)k.zWrite, (unsigned)k.blendEnable,
          (unsigned)k.srcBlend, (unsigned)k.destBlend, (unsigned)k.stencilEnable, (unsigned)k.samples);
    return pipeline;
}

VkPipeline GetPipeline(const VK8_DrawCall& c)
{
    const PipelineKey key = MakeKey(c);
    auto it = g.pipelines.find(key);
    if (it != g.pipelines.end()) return it->second;
    VkPipeline p = CreatePipeline(key);
    if (p != VK_NULL_HANDLE) g.pipelines.emplace(key, p);
    return p;
}

// --- descriptors ----------------------------------------------------------------------
bool AddDescriptorPool()
{
    const VkDescriptorPoolSize sizes[2] = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, kSetsPerPool },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kSetsPerPool * VK8_MAX_STAGES },
    };
    VkDescriptorPoolCreateInfo dpci = {};
    dpci.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpci.maxSets       = kSetsPerPool;
    dpci.poolSizeCount = 2;
    dpci.pPoolSizes    = sizes;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    if (g_api.CreateDescriptorPool(g.device, &dpci, nullptr, &pool) != VK_SUCCESS) {
        SetError("vkCreateDescriptorPool failed");
        return false;
    }
    g.descriptorPools[g.frameSlot].push_back(pool);
    return true;
}

VkDescriptorSet AllocateSet()
{
    const unsigned slot = g.frameSlot;
    for (;;) {
        if (g.descriptorPoolInUse[slot] >= g.descriptorPools[slot].size() && !AddDescriptorPool()) return VK_NULL_HANDLE;
        VkDescriptorSetAllocateInfo dsai = {};
        dsai.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsai.descriptorPool     = g.descriptorPools[slot][g.descriptorPoolInUse[slot]];
        dsai.descriptorSetCount = 1;
        dsai.pSetLayouts        = &g.setLayout;
        VkDescriptorSet set = VK_NULL_HANDLE;
        const VkResult r = g_api.AllocateDescriptorSets(g.device, &dsai, &set);
        if (r == VK_SUCCESS) return set;
        if (r != VK_ERROR_OUT_OF_POOL_MEMORY && r != VK_ERROR_FRAGMENTED_POOL) {
            SetError("vkAllocateDescriptorSets -> %d", (int)r);
            return VK_NULL_HANDLE;
        }
        ++g.descriptorPoolInUse[slot];   // this pool is full for the frame; try the next
    }
}

// Returns a set holding the ring (uniforms) and the four stage textures.
// Consecutive draws with the same textures and samplers share one set; only
// the dynamic uniform offset changes.
VkDescriptorSet SetForStages(VkImageView views[VK8_MAX_STAGES], VkSampler samplers[VK8_MAX_STAGES])
{
    if (g.boundSet != VK_NULL_HANDLE &&
        std::equal(views, views + VK8_MAX_STAGES, g.lastViews) &&
        std::equal(samplers, samplers + VK8_MAX_STAGES, g.lastSamplers)) {
        return g.boundSet;
    }

    VkDescriptorSet set = AllocateSet();
    if (set == VK_NULL_HANDLE) return VK_NULL_HANDLE;

    VkDescriptorBufferInfo ubo = {};
    ubo.buffer = g.ring;
    ubo.offset = 0;
    ubo.range  = sizeof(DrawUniforms);

    VkDescriptorImageInfo images[VK8_MAX_STAGES] = {};
    VkWriteDescriptorSet writes[1 + VK8_MAX_STAGES] = {};
    writes[0].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet          = set;
    writes[0].dstBinding      = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    writes[0].pBufferInfo     = &ubo;
    for (uint32_t s = 0; s < VK8_MAX_STAGES; ++s) {
        images[s].sampler     = samplers[s];
        images[s].imageView   = views[s];
        images[s].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        writes[1 + s].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1 + s].dstSet          = set;
        writes[1 + s].dstBinding      = 1 + s;
        writes[1 + s].descriptorCount = 1;
        writes[1 + s].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[1 + s].pImageInfo      = &images[s];
    }
    g_api.UpdateDescriptorSets(g.device, 1 + VK8_MAX_STAGES, writes, 0, nullptr);

    std::copy(views, views + VK8_MAX_STAGES, g.lastViews);
    std::copy(samplers, samplers + VK8_MAX_STAGES, g.lastSamplers);
    return set;
}

void FillUniforms(const VK8_DrawCall& c, unsigned vx, unsigned vy, unsigned vw, unsigned vh,
                  float minZ, float maxZ, const bool textured[VK8_MAX_STAGES], DrawUniforms* u)
{
    std::memset(u, 0, sizeof(*u));
    std::memcpy(u->wvp, c.wvp, sizeof(u->wvp));
    std::memcpy(u->wv, c.worldView, sizeof(u->wv));
    // The viewport in pixels of the target: the half-pixel shift and the motion
    // are in those pixels (render scale: the scene's).  Vertices already in window
    // pixels (XYZRHW) are converted with the viewport in window pixels.
    const bool screen = c.layout.positionType == VK8_POSITION_XYZRHW;
    const float sx = screen ? 1.0f : TargetScaleX(), sy = screen ? 1.0f : TargetScaleY();
    u->viewport[0] = (float)vx * sx;
    u->viewport[1] = (float)vy * sy;
    u->viewport[2] = 2.0f / ((float)vw * sx);
    u->viewport[3] = 2.0f / ((float)vh * sy);
    u->depth[0]    = minZ;
    u->depth[1]    = maxZ > minZ ? 1.0f / (maxZ - minZ) : 1.0f;

    const VK8_VertexLayout& L = c.layout;
    u->vflags[0] = L.positionType == VK8_POSITION_XYZRHW ? 1u : 0u;
    u->vflags[1] = L.diffuseOffset >= 0 ? 1u : 0u;
    u->vflags[2] = L.specularOffset >= 0 ? 1u : 0u;
    u->vflags[3] = L.normalOffset != 0 ? 1u : 0u;

    for (int s = 0; s < VK8_MAX_STAGES; ++s) {
        const VK8_TextureStage& t = c.stages[s];
        u->texCoordSrc[s]  = t.texCoordIndex & 3u;
        // texGen: x = GFXTSS_TCI_* mode, y = GFXTTFF_COUNTn (0 = no transform),
        // z = GFXTTFF_PROJECTED, w = floats in the source coordinate set
        const unsigned count = t.transformFlags & 0xFFu;
        u->texGen[s][0] = t.texCoordGen <= 3u ? t.texCoordGen : 0u;
        u->texGen[s][1] = count <= 4u ? count : 0u;
        u->texGen[s][2] = (count >= 2u && count <= 4u && (t.transformFlags & 256u)) ? 1u : 0u;
        const int set = (int)(t.texCoordIndex & 3u);
        u->texGen[s][3] = L.texCoordOffset[set] >= 0 ? L.texCoordSize[set] : 2u;
        if (u->texGen[s][1]) std::memcpy(u->texMat[s], t.transform, sizeof(u->texMat[s]));
        u->colorOp[s][0]   = t.colorOp;
        u->colorOp[s][1]   = t.colorArg1;
        u->colorOp[s][2]   = t.colorArg2;
        u->colorOp[s][3]   = t.colorArg0;
        u->alphaOp[s][0]   = t.alphaOp;
        u->alphaOp[s][1]   = t.alphaArg1;
        u->alphaOp[s][2]   = t.alphaArg2;
        u->alphaOp[s][3]   = t.alphaArg0;
        u->stageInfo[s][0] = (t.resultArg & 15u) == 5u ? 1u : 0u;   // GFXTA_TEMP
        u->stageInfo[s][1] = textured[s] ? 1u : 0u;
    }

    const VK8_RenderState& r = c.state;
    const unsigned tf = r.textureFactor;
    u->textureFactor[0] = ((tf >> 16) & 0xFFu) / 255.0f;
    u->textureFactor[1] = ((tf >> 8) & 0xFFu) / 255.0f;
    u->textureFactor[2] = (tf & 0xFFu) / 255.0f;
    u->textureFactor[3] = ((tf >> 24) & 0xFFu) / 255.0f;
    u->pflags[0] = r.alphaTestEnable ? (r.alphaFunc ? r.alphaFunc : 8u) : 0u;
    u->pflags[1] = r.alphaRef & 0xFFu;
    u->pflags[2] = r.specularEnable ? 1u : 0u;

    const VK8_Lighting& lt = c.lighting;
    if (lt.enabled && L.positionType != VK8_POSITION_XYZRHW) {
        const unsigned count = lt.lightCount <= VK8_MAX_LIGHTS ? lt.lightCount : VK8_MAX_LIGHTS;
        u->lflags[0] = 1u;
        u->lflags[1] = count;
        u->lflags[2] = (lt.diffuseSource & 3u) | (lt.ambientSource & 3u) << 2 | (lt.specularSource & 3u) << 4 | (lt.emissiveSource & 3u) << 6;
        u->lflags[3] = (lt.colorVertex ? 1u : 0u) | (lt.localViewer ? 2u : 0u);
        std::memcpy(u->globalAmbient, lt.globalAmbient, sizeof(u->globalAmbient));
        std::memcpy(u->matDiffuse, lt.matDiffuse, sizeof(u->matDiffuse));
        std::memcpy(u->matAmbient, lt.matAmbient, sizeof(u->matAmbient));
        std::memcpy(u->matSpecular, lt.matSpecular, sizeof(u->matSpecular));
        std::memcpy(u->matEmissive, lt.matEmissive, sizeof(u->matEmissive));
        u->matPower[0] = lt.matPower;
        for (unsigned i = 0; i < count; ++i) {
            const VK8_Light& l = lt.lights[i];
            DrawUniforms::LightU& o = u->lights[i];
            std::memcpy(o.diffuse, l.diffuse, sizeof(o.diffuse));
            std::memcpy(o.specular, l.specular, sizeof(o.specular));
            std::memcpy(o.ambient, l.ambient, sizeof(o.ambient));
            o.posRange[0] = l.position[0]; o.posRange[1] = l.position[1]; o.posRange[2] = l.position[2];
            o.posRange[3] = l.range > 0.0f ? l.range : 3.0e38f;
            float dx = l.direction[0], dy = l.direction[1], dz = l.direction[2];
            const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (len > 0.0f) { dx /= len; dy /= len; dz /= len; }
            o.dirFalloff[0] = dx; o.dirFalloff[1] = dy; o.dirFalloff[2] = dz; o.dirFalloff[3] = l.falloff;
            o.atten[0] = l.attenuation[0]; o.atten[1] = l.attenuation[1]; o.atten[2] = l.attenuation[2];
            o.atten[3] = (float)l.type;
            o.spot[0] = std::cos(l.theta * 0.5f);
            o.spot[1] = std::cos(l.phi * 0.5f);
        }
    }
}

} // namespace

// ---------------------------------------------------------------------------
// PipelineKey hashing (declared in vk8_internal.h)
// ---------------------------------------------------------------------------
size_t vk8::PipelineKeyHash::operator()(const PipelineKey& k) const
{
    // FNV-1a over the bytes; the key is zero-initialised, padding included.
    const unsigned char* p = reinterpret_cast<const unsigned char*>(&k);
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < sizeof(k); ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return (size_t)h;
}

bool vk8::PipelineKeyEqual::operator()(const PipelineKey& a, const PipelineKey& b) const
{
    return std::memcmp(&a, &b, sizeof(a)) == 0;
}

// ---------------------------------------------------------------------------
// backend-internal API
// ---------------------------------------------------------------------------
bool vk8::InitDrawResources()
{
    VkShaderModuleCreateInfo smci = {};
    smci.sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smci.codeSize = sizeof(kVk8_ff_vert);
    smci.pCode    = kVk8_ff_vert;
    if (g_api.CreateShaderModule(g.device, &smci, nullptr, &g.vertShader) != VK_SUCCESS) {
        SetError("vkCreateShaderModule (vertex) failed");
        return false;
    }
    smci.codeSize = sizeof(kVk8_ff_frag);
    smci.pCode    = kVk8_ff_frag;
    if (g_api.CreateShaderModule(g.device, &smci, nullptr, &g.fragShader) != VK_SUCCESS) {
        SetError("vkCreateShaderModule (fragment) failed");
        return false;
    }
    smci.codeSize = sizeof(kVk8_ff_frag_motion);
    smci.pCode    = kVk8_ff_frag_motion;
    if (g_api.CreateShaderModule(g.device, &smci, nullptr, &g.fragShaderMotion) != VK_SUCCESS) {
        SetError("vkCreateShaderModule (fragment, motion) failed");
        return false;
    }

    VkDescriptorSetLayoutBinding bindings[1 + VK8_MAX_STAGES] = {};
    bindings[0].binding         = 0;
    bindings[0].descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags      = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    for (uint32_t s = 0; s < VK8_MAX_STAGES; ++s) {
        bindings[1 + s].binding         = 1 + s;
        bindings[1 + s].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[1 + s].descriptorCount = 1;
        bindings[1 + s].stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo dslci = {};
    dslci.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslci.bindingCount = 1 + VK8_MAX_STAGES;
    dslci.pBindings    = bindings;
    if (g_api.CreateDescriptorSetLayout(g.device, &dslci, nullptr, &g.setLayout) != VK_SUCCESS) {
        SetError("vkCreateDescriptorSetLayout failed");
        return false;
    }

    VkPipelineLayoutCreateInfo plci = {};
    plci.sType          = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plci.setLayoutCount = 1;
    plci.pSetLayouts    = &g.setLayout;
    if (g_api.CreatePipelineLayout(g.device, &plci, nullptr, &g.pipelineLayout) != VK_SUCCESS) {
        SetError("vkCreatePipelineLayout failed");
        return false;
    }

    void* mapped = nullptr;
    if (!CreateHostBuffer(kRingSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                     VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                          &g.ring, &g.ringMemory, &mapped)) {
        return false;
    }
    VkBufferDeviceAddressInfo bai = {};
    bai.sType  = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    bai.buffer = g.ring;
    g.ringAddress = g_api.GetBufferDeviceAddress(g.device, &bai);
    g.ringPtr  = static_cast<unsigned char*>(mapped);
    g.ringSize = kRingSize;
    g.ringBase = 0;
    g.ringCapacity = kRingSize;
    g.ringUsed = 0;

    if (!AddDescriptorPool()) return false;
    Trace("  draw resources ready (upload ring %u MB)", (unsigned)(kRingSize >> 20));
    return true;
}

void vk8::DestroyPipelines()
{
    if (g.device != VK_NULL_HANDLE && g_api.DestroyPipeline) {
        for (auto& kv : g.pipelines) g_api.DestroyPipeline(g.device, kv.second, nullptr);
    }
    g.pipelines.clear();
    g.boundPipeline = VK_NULL_HANDLE;
    DestroyProgramPipelines();   // shader programs are built against the same render pass
    DestroyPostPipelines();
}

void vk8::InvalidateDrawState()
{
    g.boundPipeline = VK_NULL_HANDLE;
    g.boundSet      = VK_NULL_HANDLE;
    g.boundStencilRef = g.boundStencilMask = g.boundStencilWrite = 0xFFFFFFFFu;
    g.vpValid = g.scissorValid = g.vbValid = g.ibValid = false;
}

void vk8::SetViewportAndScissor(VkCommandBuffer cmd, const VkViewport& vp, const VkRect2D& sc)
{
    if (!g.vpValid || g.lastVp.x != vp.x || g.lastVp.y != vp.y || g.lastVp.width != vp.width ||
        g.lastVp.height != vp.height || g.lastVp.minDepth != vp.minDepth || g.lastVp.maxDepth != vp.maxDepth) {
        g_api.CmdSetViewport(cmd, 0, 1, &vp);
        g.lastVp = vp;
        g.vpValid = true;
    }
    if (!g.scissorValid || g.lastScissor.offset.x != sc.offset.x || g.lastScissor.offset.y != sc.offset.y ||
        g.lastScissor.extent.width != sc.extent.width || g.lastScissor.extent.height != sc.extent.height) {
        g_api.CmdSetScissor(cmd, 0, 1, &sc);
        g.lastScissor = sc;
        g.scissorValid = true;
    }
}

void vk8::BindVertexBuffers(VkCommandBuffer cmd, uint32_t count, const VkBuffer* buffers, const VkDeviceSize* offsets)
{
    if (count <= 2 && g.vbValid && g.lastVbCount == count) {
        bool same = true;
        for (uint32_t i = 0; i < count; ++i)
            if (g.lastVbBuffer[i] != buffers[i] || g.lastVbOffset[i] != offsets[i]) { same = false; break; }
        if (same) return;
    }
    g_api.CmdBindVertexBuffers(cmd, 0, count, buffers, offsets);
    if (count > 2) { g.vbValid = false; return; }
    g.vbValid = true;
    g.lastVbCount = count;
    for (uint32_t i = 0; i < count; ++i) { g.lastVbBuffer[i] = buffers[i]; g.lastVbOffset[i] = offsets[i]; }
}

void vk8::BindIndexBuffer(VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize offset, VkIndexType type)
{
    if (g.ibValid && g.lastIbBuffer == buffer && g.lastIbOffset == offset && g.lastIbType == type) return;
    g_api.CmdBindIndexBuffer(cmd, buffer, offset, type);
    g.ibValid = true;
    g.lastIbBuffer = buffer;
    g.lastIbOffset = offset;
    g.lastIbType = type;
}

void vk8::ResetFrameDescriptors()
{
    const unsigned slot = g.frameSlot;
    for (VkDescriptorPool pool : g.descriptorPools[slot]) g_api.ResetDescriptorPool(g.device, pool, 0);
    g.descriptorPoolInUse[slot] = 0;
    g.boundSet = VK_NULL_HANDLE;
    ResetProgramDescriptors();
    std::fill(g.lastViews, g.lastViews + VK8_MAX_STAGES, (VkImageView)VK_NULL_HANDLE);
    std::fill(g.lastSamplers, g.lastSamplers + VK8_MAX_STAGES, (VkSampler)VK_NULL_HANDLE);
}

void vk8::DestroyDrawResources()
{
    if (g.device == VK_NULL_HANDLE) return;
    DestroyPipelines();
    DestroyPrograms();
    DestroyPostResources();
    for (unsigned s = 0; s < kMaxSlots; ++s) {
        for (VkDescriptorPool pool : g.descriptorPools[s]) g_api.DestroyDescriptorPool(g.device, pool, nullptr);
        g.descriptorPools[s].clear();
        g.descriptorPoolInUse[s] = 0;
    }
    g.boundSet = VK_NULL_HANDLE;
    if (g.pipelineLayout != VK_NULL_HANDLE) { g_api.DestroyPipelineLayout(g.device, g.pipelineLayout, nullptr); g.pipelineLayout = VK_NULL_HANDLE; }
    if (g.setLayout != VK_NULL_HANDLE) { g_api.DestroyDescriptorSetLayout(g.device, g.setLayout, nullptr); g.setLayout = VK_NULL_HANDLE; }
    if (g.vertShader != VK_NULL_HANDLE) { g_api.DestroyShaderModule(g.device, g.vertShader, nullptr); g.vertShader = VK_NULL_HANDLE; }
    if (g.fragShader != VK_NULL_HANDLE) { g_api.DestroyShaderModule(g.device, g.fragShader, nullptr); g.fragShader = VK_NULL_HANDLE; }
    if (g.fragShaderMotion != VK_NULL_HANDLE) { g_api.DestroyShaderModule(g.device, g.fragShaderMotion, nullptr); g.fragShaderMotion = VK_NULL_HANDLE; }
    DestroyHostBuffer(g.ring, g.ringMemory);
    DestroyHostBuffer(g.captureBuffer, g.captureMemory);
    g.ringPtr = nullptr;
    g.ringSize = g.ringUsed = 0;
    g.captureBufferSize = 0;
    g.captureMapped = nullptr;
}

// Diagnostics: VK8_TRACE_DRAWS=<present count> traces every draw of that frame
// (state, stages and the first vertex) to the trace log.  Off unless set.
static void TraceDraw(const VK8_DrawCall* c)
{
    static int s_frame = -2;
    if (s_frame == -2) {
        char buf[32] = {};
        s_frame = GetEnvironmentVariableA("VK8_TRACE_DRAWS", buf, sizeof(buf)) > 0 ? atoi(buf) : -1;
    }
    if (s_frame < 0 || g.presentCount != (unsigned)s_frame || !c) return;
    static unsigned s_n = 0;
    const VK8_VertexLayout& L = c->layout;
    const VK8_RenderState&  r = c->state;
    Trace("draw %u: stride %u rhw %u diff %d spec %d nrm %u tc %d/%u %d/%u  verts %u idx %u topo %u  "
          "cull %u z %u/%u/%u blend %u %u,%u atest %u/%u  dropped-so-far %u",
          s_n++, L.stride, L.positionType, L.diffuseOffset, L.specularOffset, L.normalOffset,
          L.texCoordOffset[0], L.texCoordSize[0], L.texCoordOffset[1], L.texCoordSize[1],
          c->vertexCount, c->indexCount, c->topology, r.cullMode, r.zEnable, r.zWriteEnable, r.zFunc,
          r.alphaBlendEnable, r.srcBlend, r.destBlend, r.alphaTestEnable, r.alphaRef, g.droppedDraws);
    for (int s = 0; s < 2; ++s) {
        const VK8_TextureStage& t = c->stages[s];
        Trace("   st%d tex %u cop %u(%x,%x) aop %u(%x,%x) tci %u gen %u xf %x addr %u/%u", s,
              (unsigned)t.texture, t.colorOp, t.colorArg1, t.colorArg2, t.alphaOp, t.alphaArg1, t.alphaArg2,
              t.texCoordIndex, t.texCoordGen, t.transformFlags, t.addressU, t.addressV);
        if (t.transformFlags & 0xFFu) {
            const float* m = t.transform;
            Trace("      xf [%g %g %g %g | %g %g %g %g | %g %g %g %g | %g %g %g %g]",
                  m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15]);
        }
    }
    {
        const float* m = c->worldView;
        Trace("   wv [%g %g %g %g | %g %g %g %g | %g %g %g %g | %g %g %g %g]",
              m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15]);
    }
    if (c->vertices && L.stride >= 12) {
        const unsigned char* v = static_cast<const unsigned char*>(c->vertices);
        float p[4] = {};
        std::memcpy(p, v, L.positionType == VK8_POSITION_XYZRHW ? 16 : 12);
        unsigned dif = 0;
        if (L.diffuseOffset >= 0) std::memcpy(&dif, v + L.diffuseOffset, 4);
        float t0[2] = {};
        if (L.texCoordOffset[0] >= 0) std::memcpy(t0, v + L.texCoordOffset[0], 8);
        Trace("   v0 pos %.2f %.2f %.2f %.3f diffuse %08x tc0 %.4f %.4f", p[0], p[1], p[2], p[3], dif, t0[0], t0[1]);
    }
}

// (VK8_DRAW_STATS=1) accumulates the time a draw call spends in the backend.
struct StatTimer {
    bool on, drawStat;
    LARGE_INTEGER t0 = {};
    explicit StatTimer(bool isDraw) : on(g.drawStats), drawStat(isDraw) {
        if (!on) return;
        QueryPerformanceCounter(&t0);
        if (drawStat) ++g.drawStatCalls; else ++g.progStatCalls;
    }
    ~StatTimer() {
        if (!on) return;
        LARGE_INTEGER t1;
        QueryPerformanceCounter(&t1);
        const unsigned long long d = (unsigned long long)(t1.QuadPart - t0.QuadPart);
        if (drawStat) g.drawStatOpc += d; else g.progStatOpc += d;
    }
};

int vk8::DrawImpl(const VK8_DrawCall* c)
{
    if (!g.ready || !c) return 0;
    StatTimer stat(true);
    TraceDraw(c);
    if (g.uploadOpen && !FlushUploads()) { ++g.droppedDraws; return 0; }   // (uploads recorded while the frame is open)

    const VK8_VertexLayout& L = c->layout;
    const unsigned posBytes = L.positionType == VK8_POSITION_XYZRHW ? 16u : 12u;
    bool layoutOk = L.stride >= posBytes && L.stride <= 0xFFFFu &&
                    (L.diffuseOffset < 0 || (unsigned)L.diffuseOffset + 4u <= L.stride) &&
                    (L.specularOffset < 0 || (unsigned)L.specularOffset + 4u <= L.stride);
    for (int i = 0; i < VK8_MAX_TEXCOORDS; ++i) {
        if (L.texCoordOffset[i] < 0) continue;
        const unsigned size = L.texCoordSize[i] >= 1 && L.texCoordSize[i] <= 4 ? L.texCoordSize[i] : 2u;
        layoutOk = layoutOk && (unsigned)L.texCoordOffset[i] + size * 4u <= L.stride;
    }
    const bool indexed = c->indexSize != 0;
    // Vertices and indices come either from memory (copied into the ring) or
    // from a GPU buffer made with VK8_CreateBuffer.
    GpuBuffer* gvb = BufferFromHandle(c->vertexBuffer);
    GpuBuffer* gib = indexed ? BufferFromHandle(c->indexBuffer) : nullptr;
    const bool dataOk = (c->vertices || gvb) && c->vertexCount &&
                        (!indexed || ((c->indices || gib) && c->indexCount && (c->indexSize == 2 || c->indexSize == 4)));
    if (!layoutOk || !dataOk) { ++g.droppedDraws; return 0; }
    if (gvb && c->vertexBufferOffset + (VkDeviceSize)c->vertexCount * L.stride > gvb->bytes) { ++g.droppedDraws; return 0; }
    if (gib && c->indexBufferOffset + (VkDeviceSize)c->indexCount * c->indexSize > gib->bytes) { ++g.droppedDraws; return 0; }

    if (!BeginFrame()) { ++g.droppedDraws; return 0; }

    VkPipeline pipeline = GetPipeline(*c);
    if (pipeline == VK_NULL_HANDLE) { ++g.droppedDraws; return 0; }

    // --- textures ---------------------------------------------------------------
    VkImageView views[VK8_MAX_STAGES];
    VkSampler   samplers[VK8_MAX_STAGES];
    bool        textured[VK8_MAX_STAGES];
    for (int s = 0; s < VK8_MAX_STAGES; ++s) {
        Texture* t = SampledTexture(TextureFromHandle(c->stages[s].texture));
        if (t && t->cube) t = nullptr;      // (the fixed-function stages sample 2D textures)
        textured[s] = t != nullptr;
        views[s]    = (t ? t : g.whiteTexture)->view;
        samplers[s] = GetSampler(c->stages[s]);
        if (samplers[s] == VK_NULL_HANDLE) { ++g.droppedDraws; return 0; }
    }

    // --- viewport -------------------------------------------------------------
    // D3D8 clips to the viewport, so the scissor is the viewport rectangle.
    unsigned vx = c->viewport.x, vy = c->viewport.y;
    unsigned vw = c->viewport.width, vh = c->viewport.height;
    // (in pixels of what is drawn into: the window, or a render target)
    const VkExtent2D pass = PassExtent();
    if (vw == 0 || vh == 0) { vx = 0; vy = 0; vw = pass.width; vh = pass.height; }
    if (vx >= pass.width || vy >= pass.height) { ++g.droppedDraws; return 0; }
    if (vx + vw > pass.width)  vw = pass.width - vx;
    if (vy + vh > pass.height) vh = pass.height - vy;
    float minZ = std::min(std::max(c->viewport.minZ, 0.0f), 1.0f);
    float maxZ = std::min(std::max(c->viewport.maxZ, 0.0f), 1.0f);
    if (maxZ < minZ) maxZ = minZ;

    // --- upload: vertices, indices, uniforms -----------------------------------------
    const VkDeviceSize vbytes = gvb ? 0 : (VkDeviceSize)c->vertexCount * L.stride;
    const VkDeviceSize ibytes = indexed && !gib ? (VkDeviceSize)c->indexCount * c->indexSize : 0;
    const VkDeviceSize voff   = AlignUp(g.ringUsed, 16);
    const VkDeviceSize ioff   = AlignUp(voff + vbytes, 16);
    const unsigned     blendCount = L.boneIndexOffset && c->blendMatrices ? std::min(c->blendMatrixCount, 256u) : 0u;
    const VkDeviceSize mbytes = (VkDeviceSize)blendCount * 64;
    const VkDeviceSize moff   = AlignUp(ioff + ibytes, 16);
    // The motion is only drawn while the scene has a motion target (temporal AA).
    const unsigned     motion = InScenePass() && g.motionPass && L.positionType != VK8_POSITION_XYZRHW
                                ? (c->motion == VK8_MOTION_BLEND ? (blendCount && c->prevBlendMatrices ? VK8_MOTION_BLEND : 0u)
                                                                 : (c->motion == VK8_MOTION_TRANSFORM ? VK8_MOTION_TRANSFORM : 0u))
                                : 0u;
    const VkDeviceSize pmoff  = AlignUp(moff + mbytes, 16);
    const VkDeviceSize pmbytes = motion == VK8_MOTION_BLEND ? mbytes : 0;
    const VkDeviceSize uoff   = AlignUp(pmoff + pmbytes, g.uniformAlign);
    const VkDeviceSize end    = uoff + sizeof(DrawUniforms);
    if (end > g.ringCapacity) {
        if (g.droppedDraws == 0 || (g.droppedDraws & 1023u) == 0) {
            SetError("upload ring full (%llu of %llu bytes used this frame)",
                     (unsigned long long)g.ringUsed, (unsigned long long)g.ringCapacity);
        }
        ++g.droppedDraws;
        return 0;
    }
    const VkDeviceSize rbase = g.ringBase;      // this frame's part of the ring
    if (vbytes) std::memcpy(g.ringPtr + rbase + voff, c->vertices, (size_t)vbytes);
    if (ibytes) std::memcpy(g.ringPtr + rbase + ioff, c->indices, (size_t)ibytes);
    DrawUniforms* uniforms = reinterpret_cast<DrawUniforms*>(g.ringPtr + rbase + uoff);
    FillUniforms(*c, vx, vy, vw, vh, minZ, maxZ, textured, uniforms);
    if (blendCount) {
        std::memcpy(g.ringPtr + rbase + moff, c->blendMatrices, (size_t)mbytes);
        const uint64_t address = g.ringAddress + rbase + moff;
        uniforms->skin[0] = (uint32_t)address;
        uniforms->skin[1] = (uint32_t)(address >> 32);
        uniforms->skin[2] = blendCount;
    }
    if (motion == VK8_MOTION_TRANSFORM) {
        std::memcpy(uniforms->motionWvp, c->motionWvp, sizeof(uniforms->motionWvp));
        uniforms->motion[0] = VK8_MOTION_TRANSFORM;
    } else if (motion == VK8_MOTION_BLEND) {
        std::memcpy(g.ringPtr + rbase + pmoff, c->prevBlendMatrices, (size_t)pmbytes);
        const uint64_t address = g.ringAddress + rbase + pmoff;
        uniforms->motion[0] = VK8_MOTION_BLEND;
        uniforms->motion[1] = (uint32_t)address;
        uniforms->motion[2] = (uint32_t)(address >> 32);
    }
    g.ringUsed = end;
    if (g.ringUsed > g.ringPeak) g.ringPeak = g.ringUsed;

    VkDescriptorSet set = SetForStages(views, samplers);
    if (set == VK_NULL_HANDLE) { ++g.droppedDraws; return 0; }

    // --- record -------------------------------------------------------------------
    VkCommandBuffer cmd = g.frameCmd;
    if (pipeline != g.boundPipeline) {
        g_api.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        g.boundPipeline = pipeline;
    }
    const uint32_t dynamicOffset = (uint32_t)(rbase + uoff);
    g_api.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g.pipelineLayout, 0, 1, &set, 1, &dynamicOffset);
    g.boundSet = set;

    // Render scale: scene draws land on the scene's (smaller) part of the images.
    const float sx = TargetScaleX(), sy = TargetScaleY();
    VkViewport vp = {};
    vp.x = (float)vx * sx; vp.y = (float)vy * sy;
    vp.width = (float)vw * sx; vp.height = (float)vh * sy;
    vp.minDepth = minZ; vp.maxDepth = maxZ;
    // Temporal AA: the scene moves by a sub-pixel offset every frame.  Vertices
    // already in window pixels (XYZRHW) are screen overlays and stay put.
    if (InScenePass() && L.positionType != VK8_POSITION_XYZRHW) { vp.x += g.jitter[0]; vp.y += g.jitter[1]; }
    VkRect2D scissor = TargetRect((int)vx, (int)vy, (int)(vx + vw), (int)(vy + vh));
    SetViewportAndScissor(cmd, vp, scissor);

    // Dynamic state the pipelines declare must be set before drawing.  It is
    // cheap, so set it whenever it changes rather than tracking the pipeline.
    const VK8_RenderState& r = c->state;
    const uint32_t ref = r.stencilRef & 0xFFu, mask = r.stencilMask & 0xFFu, wmask = r.stencilWriteMask & 0xFFu;
    if (ref != g.boundStencilRef)     { g_api.CmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, ref);    g.boundStencilRef = ref; }
    if (mask != g.boundStencilMask)   { g_api.CmdSetStencilCompareMask(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, mask); g.boundStencilMask = mask; }
    if (wmask != g.boundStencilWrite) { g_api.CmdSetStencilWriteMask(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, wmask); g.boundStencilWrite = wmask; }
    // D3D8 ZBIAS (0..16, larger = closer) as a constant depth bias.  The scale
    // follows d3d8to9 (bias of 0.000005 per step), in units of the depth
    // format's resolution.
    const float biasUnits = g.depthFormat == VK_FORMAT_D16_UNORM_S8_UINT ? 65535.0f : 16777215.0f;
    g_api.CmdSetDepthBias(cmd, -(float)r.zBias * 0.000005f * biasUnits, 0.0f, 0.0f);

    const VkBuffer     vb       = gvb ? gvb->buffer : g.ring;
    const VkDeviceSize vbOffset = gvb ? (VkDeviceSize)c->vertexBufferOffset : rbase + voff;
    BindVertexBuffers(cmd, 1, &vb, &vbOffset);
    if (indexed) {
        BindIndexBuffer(cmd, gib ? gib->buffer : g.ring, gib ? (VkDeviceSize)c->indexBufferOffset : rbase + ioff,
                        c->indexSize == 4 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
        g_api.CmdDrawIndexed(cmd, c->indexCount, 1, 0, c->baseVertex, 0);
    } else {
        g_api.CmdDraw(cmd, c->vertexCount, 1, 0, 0);
    }
    if (gvb) gvb->lastUse = g.frameSerial + 1;
    if (gib) gib->lastUse = g.frameSerial + 1;
    ++g.drawCount;
    if (InScenePass()) {
        // (VK8_SCENE_LOG=1) what fixed-function draws go into the scene: each kind once
        ++g.sceneFFDraws;
        static const bool log = getenv("VK8_SCENE_LOG") && getenv("VK8_SCENE_LOG")[0] == '1';
        if (log) {
            static std::set<uint64_t> seen;
            const VK8_RenderState& r = c->state;
            const uint64_t key = (uint64_t)L.stride | (uint64_t)L.positionType << 12 | (uint64_t)(c->stages[0].texture != 0) << 16 |
                                 (uint64_t)r.alphaBlendEnable << 17 | (uint64_t)r.srcBlend << 20 | (uint64_t)r.destBlend << 28 |
                                 (uint64_t)r.zEnable << 36 | (uint64_t)r.zWriteEnable << 37 | (uint64_t)L.diffuseOffset << 40;
            if (seen.size() < 64 && seen.insert(key).second)
                fprintf(stderr, "[vk8] scene fixed-function draw: stride %u position %u textured %d blend %d %u %u z %d %d "
                        "diffuse %d, %u vertices (frame %llu)\n", L.stride, L.positionType, c->stages[0].texture != 0,
                        r.alphaBlendEnable, r.srcBlend, r.destBlend, r.zEnable, r.zWriteEnable, L.diffuseOffset,
                        c->vertexCount, (unsigned long long)g.frameSerial);
        }
    }
    return 1;
}
