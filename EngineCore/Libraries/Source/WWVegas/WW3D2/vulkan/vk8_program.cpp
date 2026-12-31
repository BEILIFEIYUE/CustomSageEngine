// ---------------------------------------------------------------------------
// vk8_program -- drawing with application-supplied SPIR-V shaders.
//
// Used for Red Alert 3's effects, converted from D3D9 HLSL by
// tools/ra3shaders/fx2spirv.py.  The shader interface is described in
// vk8_core.h (VK8_CreateProgram): one uniform buffer of float4 registers at
// binding 0 and combined image samplers from binding 1.  Each program has its
// own descriptor set layout and pipeline layout; pipelines are cached per
// program by vertex layout and render state.
//
// Vertex, index and register data go through the same per-frame upload ring
// as the fixed-function draws (vk8_draw.cpp).
// ---------------------------------------------------------------------------
#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "vk8_internal.h"

using namespace vk8;

namespace {

struct Program {
    VkShaderModule        vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkPipelineLayout      layout = VK_NULL_HANDLE;
    unsigned              samplerCount = 0;
    unsigned              samplerKinds[VK8_MAX_PROGRAM_SAMPLERS] = {};
    std::unordered_map<uint64_t, VkPipeline> pipelines;
    // (CustomSageEngine) the set of the last draw, reused while its textures and samplers are
    // the same (only the uniform offset differs per draw, given at bind time): RA3's effect
    // meshes draw in batches over an unchanged set.  Cleared when the pools are reset (every
    // frame, ResetProgramDescriptors) -- the sets live in those pools.
    VkDescriptorSet       lastSet = VK_NULL_HANDLE;
    VkImageView           lastViews[VK8_MAX_PROGRAM_SAMPLERS] = {};
    VkSampler             lastSamplers[VK8_MAX_PROGRAM_SAMPLERS] = {};
    unsigned              lastSamplerCount = 0;
};

std::unordered_map<uint64_t, Program*> g_programs;
uint64_t g_nextProgram = 1;
// (CustomSageEngine) Programs destroyed while a frame could still be using them: freed by
// CollectRetiredPrograms once that frame finished (like the retired textures), instead of
// waiting for the whole device to go idle in VK8_DestroyProgram.
std::vector<std::pair<Program*, uint64_t>> g_retiredPrograms;

const uint32_t kSetsPerPool = 1024;
std::vector<VkDescriptorPool> g_pools[kMaxSlots];     // reset every frame, per frame slot
size_t g_poolInUse[kMaxSlots] = {};

// --- D3D numbering -> Vulkan (same rules as vk8_draw.cpp) ---------------------------------
VkCompareOp CompareOp(unsigned d3dcmp)
{
    return (d3dcmp >= 1 && d3dcmp <= 8) ? (VkCompareOp)(d3dcmp - 1) : VK_COMPARE_OP_ALWAYS;
}

// D3DSTENCILOP_* (KEEP 1 .. DECR 8) -> VkStencilOp (KEEP 0 .. DECREMENT_AND_WRAP 7)
VkStencilOp StencilOp(unsigned op)
{
    return (op >= 1 && op <= 8) ? (VkStencilOp)(op - 1) : VK_STENCIL_OP_KEEP;
}

// (R10.4) Program draws test and write the stencil only in the scene (the outlines' marks): render
// targets have depth buffers of their own, which may have no stencil.
bool UsesStencil(const VK8_RenderState& r)
{
    return r.stencilEnable && g.depthFormat != VK_FORMAT_D32_SFLOAT && InScenePass();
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
        // (CustomSageEngine, R7.8) D3D9's BLENDFACTOR / INVBLENDFACTOR, the factor being textureFactor's alpha: a model drawn
        // see-through whatever its shader writes as alpha (RA3Render: a building being placed)
        case 14: return VK_BLEND_FACTOR_CONSTANT_ALPHA;
        case 15: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
        default: return VK_BLEND_FACTOR_ONE;
    }
}

bool UsesBlendFactor(const VK8_RenderState& r)
{
    return r.alphaBlendEnable && (r.srcBlend == 14 || r.srcBlend == 15 || r.destBlend == 14 || r.destBlend == 15);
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

VkFormat AttributeFormat(unsigned f)
{
    switch (f) {
        case VK8_ATTR_FLOAT1:  return VK_FORMAT_R32_SFLOAT;
        case VK8_ATTR_FLOAT2:  return VK_FORMAT_R32G32_SFLOAT;
        case VK8_ATTR_FLOAT3:  return VK_FORMAT_R32G32B32_SFLOAT;
        case VK8_ATTR_FLOAT4:  return VK_FORMAT_R32G32B32A32_SFLOAT;
        case VK8_ATTR_UBYTE4N: return VK_FORMAT_R8G8B8A8_UNORM;
        case VK8_ATTR_UBYTE4:  return VK_FORMAT_R8G8B8A8_USCALED;
        case VK8_ATTR_D3DCOLOR: return VK_FORMAT_B8G8R8A8_UNORM;   // (vertex fetch support is required by Vulkan)
        default:               return VK_FORMAT_UNDEFINED;
    }
}

uint64_t Mix(uint64_t h, uint64_t v)
{
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
    return h;
}

uint64_t PipelineHash(const VK8_ProgramDraw& d)
{
    uint64_t h = 1469598103934665603ull;
    h = Mix(h, d.topology);
    h = Mix(h, d.stride);
    for (unsigned i = 0; i < d.attributeCount; ++i)
        h = Mix(h, (uint64_t)d.attributes[i].location | (uint64_t)d.attributes[i].format << 8 | (uint64_t)d.attributes[i].offset << 16);
    for (unsigned i = 0; i < d.constantCount; ++i) h = Mix(h, 0x100000000ull | d.constants[i].location);
    const VK8_RenderState& r = d.state;
    h = Mix(h, r.cullMode | r.fillMode << 4 | r.zEnable << 8 | r.zWriteEnable << 12 | r.zFunc << 16 | (uint64_t)r.colorWriteMask << 24);
    h = Mix(h, r.alphaBlendEnable | r.srcBlend << 4 | r.destBlend << 12 | r.blendOp << 20);
    h = Mix(h, 0x300000000ull | (uint64_t)(uint32_t)r.zBias);
    if (UsesBlendFactor(r))
        h = Mix(h, 0x400000000ull | r.textureFactor);
    if (UsesStencil(r)) {
        h = Mix(h, 0x500000000ull | r.stencilFunc | r.stencilFail << 4 | r.stencilZFail << 8 | r.stencilPass << 12);
        h = Mix(h, 0x600000000ull | (r.stencilRef & 255u) | (r.stencilMask & 255u) << 8 | (r.stencilWriteMask & 255u) << 16);
    }
    // the colour attachment's format (a render target may differ from the scene: an R32F shadow map)
    // (R11: the scene itself in its own format, VK8_SetHdrScene)
    h = Mix(h, 0x200000000ull | g.passSamples | (uint64_t)(InScenePass() && g.motionPass) << 8 |
               (uint64_t)(g.rtColor && g.rtColor->format != g.swapchainFormat) << 9 |
               (uint64_t)(!g.rtColor && g.frameInScene && SceneOwnFormat()) << 10 |
               (uint64_t)(g.rtColor ? (uint32_t)g.rtColor->format : 0u) << 12);
    return h;
}

VkPipeline CreateProgramPipeline(const Program& p, const VK8_ProgramDraw& d)
{
    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = p.vs;
    stages[0].pName  = "_main";
    stages[1].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = p.fs;
    stages[1].pName  = "_main";

    // binding 0: the vertices; binding 1 (stride 0): constants for inputs the vertices lack
    VkVertexInputBindingDescription bindings[2] = {};
    bindings[0].binding   = 0;
    bindings[0].stride    = d.stride;
    bindings[0].inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    bindings[1].binding   = 1;
    bindings[1].stride    = 0;
    bindings[1].inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    VkVertexInputAttributeDescription attrs[VK8_MAX_PROGRAM_ATTRIBUTES + VK8_MAX_PROGRAM_CONSTANTS] = {};
    uint32_t n = 0;
    for (unsigned i = 0; i < d.attributeCount; ++i, ++n) {
        attrs[n].location = d.attributes[i].location;
        attrs[n].binding  = 0;
        attrs[n].format   = AttributeFormat(d.attributes[i].format);
        attrs[n].offset   = d.attributes[i].offset;
    }
    for (unsigned i = 0; i < d.constantCount; ++i, ++n) {
        attrs[n].location = d.constants[i].location;
        attrs[n].binding  = 1;
        attrs[n].format   = VK_FORMAT_R32G32B32A32_SFLOAT;
        attrs[n].offset   = 16 * i;
    }

    VkPipelineVertexInputStateCreateInfo vi = {};
    vi.sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi.vertexBindingDescriptionCount   = d.constantCount ? 2 : 1;
    vi.pVertexBindingDescriptions      = bindings;
    vi.vertexAttributeDescriptionCount = n;
    vi.pVertexAttributeDescriptions    = attrs;

    VkPipelineInputAssemblyStateCreateInfo ia = {};
    ia.sType    = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = Topology(d.topology);

    VkPipelineViewportStateCreateInfo vps = {};
    vps.sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vps.viewportCount = 1;
    vps.scissorCount  = 1;

    // Y is flipped in the vertex shader, so on-screen winding is D3D's (see vk8_draw.cpp).
    const VK8_RenderState& r = d.state;
    VkPipelineRasterizationStateCreateInfo rs = {};
    rs.sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = r.fillMode == 1 ? VK_POLYGON_MODE_POINT : r.fillMode == 2 ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
    rs.frontFace   = VK_FRONT_FACE_CLOCKWISE;
    rs.cullMode    = r.cullMode == VK8_CULL_CCW ? VK_CULL_MODE_BACK_BIT
                   : r.cullMode == VK8_CULL_CW  ? VK_CULL_MODE_FRONT_BIT
                   :                              VK_CULL_MODE_NONE;
    rs.lineWidth   = 1.0f;
    if (r.zBias != 0) {
        // Programs draw geometry again over itself through another shader (the RA3 terrain's
        // cliffs and underwater passes): the depths may differ in the last bits, so a few units
        // of the depth format (4 per step, larger = closer) are enough. (The fixed-function
        // ZBIAS steps are much larger, vk8_draw.cpp; that much would let hidden geometry through.)
        rs.depthBiasEnable         = VK_TRUE;
        rs.depthBiasConstantFactor = -4.0f * (float)r.zBias;
    }

    VkPipelineMultisampleStateCreateInfo ms = {};
    ms.sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = (VkSampleCountFlagBits)g.passSamples;

    VkPipelineDepthStencilStateCreateInfo dss = {};
    dss.sType            = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    dss.depthTestEnable  = r.zEnable ? VK_TRUE : VK_FALSE;
    dss.depthWriteEnable = r.zWriteEnable ? VK_TRUE : VK_FALSE;
    dss.depthCompareOp   = r.zEnable ? CompareOp(r.zFunc) : VK_COMPARE_OP_ALWAYS;
    dss.maxDepthBounds   = 1.0f;
    if (UsesStencil(r)) {
        // (the reference and masks are part of the pipeline: few values, the outlines' marks)
        dss.stencilTestEnable = VK_TRUE;
        dss.front.failOp      = StencilOp(r.stencilFail);
        dss.front.passOp      = StencilOp(r.stencilPass);
        dss.front.depthFailOp = StencilOp(r.stencilZFail);
        dss.front.compareOp   = CompareOp(r.stencilFunc);
        dss.front.compareMask = r.stencilMask & 255u;
        dss.front.writeMask   = r.stencilWriteMask & 255u;
        dss.front.reference   = r.stencilRef & 255u;
        dss.back = dss.front;
    }

    VkPipelineColorBlendAttachmentState blend = {};
    blend.blendEnable = r.alphaBlendEnable ? VK_TRUE : VK_FALSE;
    blend.srcColorBlendFactor = blend.srcAlphaBlendFactor = BlendFactor(r.srcBlend);
    blend.dstColorBlendFactor = blend.dstAlphaBlendFactor = BlendFactor(r.destBlend);
    blend.colorBlendOp = blend.alphaBlendOp = BlendOp(r.blendOp);
    blend.colorWriteMask = r.colorWriteMask;

    // The temporal AA motion target (scene pass): the converted shaders do not
    // write it, so it is left as it is (these objects count as not moving).
    const VkPipelineColorBlendAttachmentState attachments[2] = { blend, {} };
    VkPipelineColorBlendStateCreateInfo cb = {};
    cb.sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = (InScenePass() && g.motionPass) ? 2u : 1u;
    cb.pAttachments    = attachments;
    if (UsesBlendFactor(r)) {
        // (the constant: textureFactor, ARGB)
        cb.blendConstants[0] = ((r.textureFactor >> 16) & 255) / 255.0f;
        cb.blendConstants[1] = ((r.textureFactor >> 8) & 255) / 255.0f;
        cb.blendConstants[2] = (r.textureFactor & 255) / 255.0f;
        cb.blendConstants[3] = ((r.textureFactor >> 24) & 255) / 255.0f;
    }

    const VkDynamicState dynamics[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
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
    gpci.pDepthStencilState  = &dss;
    gpci.pColorBlendState    = &cb;
    gpci.pDynamicState       = &ds;
    gpci.layout              = p.layout;
    const VkPipelineRenderingCreateInfo formats = RenderingFormats();
    gpci.pNext               = &formats;

    VkPipeline pipeline = VK_NULL_HANDLE;
    if (g_api.CreateGraphicsPipelines(g.device, g.pipelineCache, 1, &gpci, nullptr, &pipeline) != VK_SUCCESS) {
        SetError("vkCreateGraphicsPipelines failed for a shader program");
        return VK_NULL_HANDLE;
    }
    return pipeline;
}

bool AddPool()
{
    const VkDescriptorPoolSize sizes[2] = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, kSetsPerPool },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kSetsPerPool * VK8_MAX_PROGRAM_SAMPLERS },
    };
    VkDescriptorPoolCreateInfo dpci = {};
    dpci.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpci.maxSets       = kSetsPerPool;
    dpci.poolSizeCount = 2;
    dpci.pPoolSizes    = sizes;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    if (g_api.CreateDescriptorPool(g.device, &dpci, nullptr, &pool) != VK_SUCCESS) {
        SetError("vkCreateDescriptorPool (programs) failed");
        return false;
    }
    g_pools[g.frameSlot].push_back(pool);
    return true;
}

VkDescriptorSet AllocateSet(VkDescriptorSetLayout layout)
{
    const unsigned slot = g.frameSlot;
    for (;;) {
        if (g_poolInUse[slot] >= g_pools[slot].size() && !AddPool()) return VK_NULL_HANDLE;
        VkDescriptorSetAllocateInfo dsai = {};
        dsai.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsai.descriptorPool     = g_pools[slot][g_poolInUse[slot]];
        dsai.descriptorSetCount = 1;
        dsai.pSetLayouts        = &layout;
        VkDescriptorSet set = VK_NULL_HANDLE;
        const VkResult res = g_api.AllocateDescriptorSets(g.device, &dsai, &set);
        if (res == VK_SUCCESS) return set;
        if (res != VK_ERROR_OUT_OF_POOL_MEMORY && res != VK_ERROR_FRAGMENTED_POOL) {
            SetError("vkAllocateDescriptorSets (programs) -> %d", (int)res);
            return VK_NULL_HANDLE;
        }
        ++g_poolInUse[slot];
    }
}

void DestroyProgramNow(Program* p)
{
    for (auto& kv : p->pipelines) g_api.DestroyPipeline(g.device, kv.second, nullptr);
    if (p->layout)    g_api.DestroyPipelineLayout(g.device, p->layout, nullptr);
    if (p->setLayout) g_api.DestroyDescriptorSetLayout(g.device, p->setLayout, nullptr);
    if (p->vs)        g_api.DestroyShaderModule(g.device, p->vs, nullptr);
    if (p->fs)        g_api.DestroyShaderModule(g.device, p->fs, nullptr);
    delete p;
}

void CollectRetiredProgramsNow(bool all)
{
    size_t keep = 0;
    for (auto& r : g_retiredPrograms) {
        if (all || r.second <= g.completedSerial) DestroyProgramNow(r.first);
        else g_retiredPrograms[keep++] = r;
    }
    g_retiredPrograms.resize(keep);
}

VK8_Program CreateProgramImpl(const void* vsCode, size_t vsBytes, const void* fsCode, size_t fsBytes,
                              unsigned samplerCount, const unsigned* kinds)
{
    if (!g.ready || !vsCode || !fsCode || (vsBytes & 3) || (fsBytes & 3)) return 0;
    if (samplerCount > VK8_MAX_PROGRAM_SAMPLERS) {
        SetError("%u samplers (at most %u)", samplerCount, (unsigned)VK8_MAX_PROGRAM_SAMPLERS);
        return 0;
    }
    Program* p = new Program();
    p->samplerCount = samplerCount;
    for (unsigned i = 0; i < samplerCount; ++i) p->samplerKinds[i] = kinds ? kinds[i] : VK8_SAMPLER_2D;

    VkShaderModuleCreateInfo smci = {};
    smci.sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smci.codeSize = vsBytes;
    smci.pCode    = static_cast<const uint32_t*>(vsCode);
    bool ok = g_api.CreateShaderModule(g.device, &smci, nullptr, &p->vs) == VK_SUCCESS;
    smci.codeSize = fsBytes;
    smci.pCode    = static_cast<const uint32_t*>(fsCode);
    ok = ok && g_api.CreateShaderModule(g.device, &smci, nullptr, &p->fs) == VK_SUCCESS;

    VkDescriptorSetLayoutBinding b[1 + VK8_MAX_PROGRAM_SAMPLERS] = {};
    b[0].binding         = 0;
    b[0].descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    b[0].descriptorCount = 1;
    b[0].stageFlags      = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    for (unsigned i = 0; i < samplerCount; ++i) {
        b[1 + i].binding         = 1 + i;
        b[1 + i].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        b[1 + i].descriptorCount = 1;
        b[1 + i].stageFlags      = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo dslci = {};
    dslci.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslci.bindingCount = 1 + samplerCount;
    dslci.pBindings    = b;
    ok = ok && g_api.CreateDescriptorSetLayout(g.device, &dslci, nullptr, &p->setLayout) == VK_SUCCESS;

    VkPipelineLayoutCreateInfo plci = {};
    plci.sType          = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plci.setLayoutCount = 1;
    plci.pSetLayouts    = &p->setLayout;
    ok = ok && g_api.CreatePipelineLayout(g.device, &plci, nullptr, &p->layout) == VK_SUCCESS;
    if (!ok) {
        SetError("creating a shader program failed");
        DestroyProgramNow(p);
        return 0;
    }
    const uint64_t id = g_nextProgram++;
    g_programs.emplace(id, p);
    return id;
}

} // namespace

// ---------------------------------------------------------------------------
// backend-internal
// ---------------------------------------------------------------------------
void vk8::CollectRetiredPrograms(bool all)
{
    CollectRetiredProgramsNow(all);
}

void vk8::DestroyProgramPipelines()
{
    if (g.device == VK_NULL_HANDLE) return;
    for (auto& kv : g_programs) {
        for (auto& pk : kv.second->pipelines) g_api.DestroyPipeline(g.device, pk.second, nullptr);
        kv.second->pipelines.clear();
    }
    // (the retired ones were built for the same swapchain formats)
    for (auto& r : g_retiredPrograms) {
        for (auto& pk : r.first->pipelines) g_api.DestroyPipeline(g.device, pk.second, nullptr);
        r.first->pipelines.clear();
    }
}

void vk8::ResetProgramDescriptors()
{
    if (g.device == VK_NULL_HANDLE) return;
    const unsigned slot = g.frameSlot;
    for (VkDescriptorPool pool : g_pools[slot]) g_api.ResetDescriptorPool(g.device, pool, 0);
    g_poolInUse[slot] = 0;
    // the sets lived in those pools
    for (auto& kv : g_programs) {
        kv.second->lastSet = VK_NULL_HANDLE;
        kv.second->lastSamplerCount = 0;
    }
}

void vk8::DestroyPrograms()
{
    if (g.device == VK_NULL_HANDLE) return;
    CollectRetiredPrograms(true);
    for (auto& kv : g_programs) DestroyProgramNow(kv.second);
    g_programs.clear();
    for (unsigned s = 0; s < kMaxSlots; ++s) {
        for (VkDescriptorPool pool : g_pools[s]) g_api.DestroyDescriptorPool(g.device, pool, nullptr);
        g_pools[s].clear();
        g_poolInUse[s] = 0;
    }
}

int vk8::DrawProgramImpl(const VK8_ProgramDraw* d)
{
    if (!g.ready || !d) return 0;
    struct ProgStatTimer {
        bool on;
        LARGE_INTEGER t0 = {};
        ProgStatTimer() : on(g.drawStats) {
            if (!on) return;
            QueryPerformanceCounter(&t0);
            ++g.progStatCalls;
        }
        ~ProgStatTimer() {
            if (!on) return;
            LARGE_INTEGER t1;
            QueryPerformanceCounter(&t1);
            g.progStatOpc += (unsigned long long)(t1.QuadPart - t0.QuadPart);
        }
    } stat;
    if (g.uploadOpen && !FlushUploads()) { ++g.droppedDraws; return 0; }   // (uploads recorded while the frame is open)
    auto it = g_programs.find(d->program);
    if (it == g_programs.end()) { ++g.droppedDraws; return 0; }
    Program& p = *it->second;

    const bool indexed = d->indexSize != 0;
    GpuBuffer* gvb = BufferFromHandle(d->vertexBuffer);
    GpuBuffer* gib = indexed ? BufferFromHandle(d->indexBuffer) : nullptr;
    bool ok = (d->vertices || gvb) && d->vertexCount && d->stride && d->stride <= 0xFFFFu &&
              d->attributeCount <= VK8_MAX_PROGRAM_ATTRIBUTES && d->constantCount <= VK8_MAX_PROGRAM_CONSTANTS &&
              d->registers && d->registerCount &&
              (!indexed || ((d->indices || gib) && d->indexCount && (d->indexSize == 2 || d->indexSize == 4)));
    if (ok && gvb) ok = d->vertexBufferOffset + (VkDeviceSize)d->vertexCount * d->stride <= gvb->bytes;
    if (ok && gib) ok = d->indexBufferOffset + (VkDeviceSize)d->indexCount * d->indexSize <= gib->bytes;
    for (unsigned i = 0; ok && i < d->attributeCount; ++i) ok = AttributeFormat(d->attributes[i].format) != VK_FORMAT_UNDEFINED;
    if (!ok) { ++g.droppedDraws; return 0; }

    if (!BeginFrame()) { ++g.droppedDraws; return 0; }

    const uint64_t key = PipelineHash(*d);
    VkPipeline pipeline = VK_NULL_HANDLE;
    auto pit = p.pipelines.find(key);
    if (pit != p.pipelines.end()) pipeline = pit->second;
    else {
        pipeline = CreateProgramPipeline(p, *d);
        if (pipeline == VK_NULL_HANDLE) { ++g.droppedDraws; return 0; }
        p.pipelines.emplace(key, pipeline);
    }

    // viewport (as in vk8_draw.cpp: D3D clips to the viewport)
    unsigned vx = d->viewport.x, vy = d->viewport.y, vw = d->viewport.width, vh = d->viewport.height;
    const VkExtent2D pass = PassExtent();
    if (vw == 0 || vh == 0) { vx = 0; vy = 0; vw = pass.width; vh = pass.height; }
    if (vx >= pass.width || vy >= pass.height) { ++g.droppedDraws; return 0; }
    if (vx + vw > pass.width)  vw = pass.width - vx;
    if (vy + vh > pass.height) vh = pass.height - vy;
    float minZ = std::min(std::max(d->viewport.minZ, 0.0f), 1.0f);
    float maxZ = std::min(std::max(d->viewport.maxZ, 0.0f), 1.0f);
    if (maxZ < minZ) maxZ = minZ;

    // upload: vertices, constants, indices, registers
    const VkDeviceSize vbytes = gvb ? 0 : (VkDeviceSize)d->vertexCount * d->stride;
    const VkDeviceSize cbytes = (VkDeviceSize)d->constantCount * 16;
    const VkDeviceSize ibytes = indexed && !gib ? (VkDeviceSize)d->indexCount * d->indexSize : 0;
    const VkDeviceSize rbytes = (VkDeviceSize)d->registerCount * 16;
    const VkDeviceSize voff = AlignUp(g.ringUsed, 16);
    const VkDeviceSize coff = AlignUp(voff + vbytes, 16);
    const VkDeviceSize ioff = AlignUp(coff + cbytes, 16);
    const VkDeviceSize uoff = AlignUp(ioff + ibytes, g.uniformAlign);
    const VkDeviceSize end  = uoff + rbytes;
    if (end > g.ringCapacity) {
        SetError("upload ring full (shader program draw)");
        ++g.droppedDraws;
        return 0;
    }
    const VkDeviceSize rbase = g.ringBase;      // this frame's part of the ring
    if (vbytes) std::memcpy(g.ringPtr + rbase + voff, d->vertices, (size_t)vbytes);
    for (unsigned i = 0; i < d->constantCount; ++i) std::memcpy(g.ringPtr + rbase + coff + 16 * i, d->constants[i].value, 16);
    if (ibytes) std::memcpy(g.ringPtr + rbase + ioff, d->indices, (size_t)ibytes);
    std::memcpy(g.ringPtr + rbase + uoff, d->registers, (size_t)rbytes);
    g.ringUsed = end;
    if (g.ringUsed > g.ringPeak) g.ringPeak = g.ringUsed;

    // the set's image bindings, computed first so an unchanged set can be reused
    VkDescriptorImageInfo images[VK8_MAX_PROGRAM_SAMPLERS] = {};
    for (unsigned i = 0; i < p.samplerCount; ++i) {
        const VK8_ProgramSampler& s = d->samplers[i];
        Texture* t = SampledTexture(TextureFromHandle(s.texture));
        if (p.samplerKinds[i] == VK8_SAMPLER_CUBE) {
            if (!t || !t->cube) t = g.greyCube;
        } else if (p.samplerKinds[i] != VK8_SAMPLER_2D) {
            t = nullptr;        // (3D textures: not supported yet)
        } else if (!t || t->cube) {
            t = g.whiteTexture;
        }
        if (!t) { ++g.droppedDraws; return 0; }
        VK8_TextureStage st = {};
        st.addressU = s.addressU; st.addressV = s.addressV;
        st.magFilter = s.magFilter; st.minFilter = s.minFilter; st.mipFilter = s.mipFilter;
        st.maxAnisotropy = s.maxAnisotropy;
        images[i].sampler     = GetSampler(st);
        images[i].imageView   = t->view;
        images[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        if (images[i].sampler == VK_NULL_HANDLE) { ++g.droppedDraws; return 0; }
    }

    // descriptors: the last draw's set while every binding is the same (a batch over one
    // material writes nothing), a new one otherwise
    bool reuse = p.lastSet != VK_NULL_HANDLE && p.lastSamplerCount == p.samplerCount;
    for (unsigned i = 0; reuse && i < p.samplerCount; ++i)
        reuse = p.lastViews[i] == images[i].imageView && p.lastSamplers[i] == images[i].sampler;
    VkDescriptorSet set;
    if (reuse) {
        set = p.lastSet;
    } else {
        set = AllocateSet(p.setLayout);
        if (set == VK_NULL_HANDLE) { ++g.droppedDraws; return 0; }
        VkDescriptorBufferInfo ubo = {};
        ubo.buffer = g.ring;
        ubo.range  = rbytes;
        VkWriteDescriptorSet writes[1 + VK8_MAX_PROGRAM_SAMPLERS] = {};
        writes[0].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet          = set;
        writes[0].dstBinding      = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        writes[0].pBufferInfo     = &ubo;
        uint32_t nw = 1;
        for (unsigned i = 0; i < p.samplerCount; ++i) {
            writes[nw].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[nw].dstSet          = set;
            writes[nw].dstBinding      = 1 + i;
            writes[nw].descriptorCount = 1;
            writes[nw].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[nw].pImageInfo      = &images[i];
            ++nw;
        }
        g_api.UpdateDescriptorSets(g.device, nw, writes, 0, nullptr);
        p.lastSet = set;
        p.lastSamplerCount = p.samplerCount;
        for (unsigned i = 0; i < p.samplerCount; ++i) {
            p.lastViews[i] = images[i].imageView;
            p.lastSamplers[i] = images[i].sampler;
        }
    }

    // record
    VkCommandBuffer cmd = g.frameCmd;
    if (pipeline != g.boundPipeline) {
        g_api.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        g.boundPipeline = pipeline;
    }
    const uint32_t dynamicOffset = (uint32_t)(rbase + uoff);
    g_api.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p.layout, 0, 1, &set, 1, &dynamicOffset);
    g.boundSet = VK_NULL_HANDLE;
    g.boundStencilRef = g.boundStencilMask = g.boundStencilWrite = 0xFFFFFFFFu;

    // render scale and temporal AA jitter as in vk8_draw.cpp
    const float sx = TargetScaleX(), sy = TargetScaleY();
    VkViewport vp = {};
    vp.x = (float)vx * sx; vp.y = (float)vy * sy; vp.width = (float)vw * sx; vp.height = (float)vh * sy;
    vp.minDepth = minZ; vp.maxDepth = maxZ;
    if (InScenePass()) { vp.x += g.jitter[0]; vp.y += g.jitter[1]; }
    VkRect2D scissor = TargetRect((int)vx, (int)vy, (int)(vx + vw), (int)(vy + vh));
    SetViewportAndScissor(cmd, vp, scissor);

    VkBuffer buffers[2] = { gvb ? gvb->buffer : g.ring, g.ring };
    VkDeviceSize offsets[2] = { gvb ? (VkDeviceSize)d->vertexBufferOffset : rbase + voff, rbase + coff };
    BindVertexBuffers(cmd, d->constantCount ? 2u : 1u, buffers, offsets);
    if (indexed) {
        BindIndexBuffer(cmd, gib ? gib->buffer : g.ring, gib ? (VkDeviceSize)d->indexBufferOffset : rbase + ioff,
                        d->indexSize == 4 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
        g_api.CmdDrawIndexed(cmd, d->indexCount, 1, 0, d->baseVertex, 0);
    } else {
        g_api.CmdDraw(cmd, d->vertexCount, 1, 0, 0);
    }
    if (gvb) gvb->lastUse = g.frameSerial + 1;
    if (gib) gib->lastUse = g.frameSerial + 1;
    ++g.drawCount;
    if (InScenePass()) ++g.sceneProgramDraws;
    return 1;
}

// ---------------------------------------------------------------------------
// C API
// ---------------------------------------------------------------------------
void vk8::ProgramStats(unsigned* programs, unsigned* pipelines, unsigned* pools)
{
    unsigned p = 0;
    for (const auto& kv : g_programs) p += (unsigned)kv.second->pipelines.size();
    if (programs) *programs = (unsigned)g_programs.size();
    if (pipelines) *pipelines = p;
    if (pools) { unsigned n = 0; for (unsigned s = 0; s < kMaxSlots; ++s) n += (unsigned)g_pools[s].size(); *pools = n; }
}

extern "C" VK8_Program VK8_CreateProgram(const void* vs, size_t vsBytes, const void* fs, size_t fsBytes,
                                         unsigned samplerCount, const unsigned* samplerKinds)
{
    return CreateProgramImpl(vs, vsBytes, fs, fsBytes, samplerCount, samplerKinds);
}

extern "C" void VK8_DestroyProgram(VK8_Program program)
{
    auto it = g_programs.find(program);
    if (it == g_programs.end()) return;
    if (g.device == VK_NULL_HANDLE) return;
    // The program may still be used by the frame being recorded or in flight: it is freed once
    // that frame finished (CollectRetiredPrograms at the start of a frame), not by waiting for
    // the whole device to go idle here.  Frames up to frameSerial were submitted; an open frame
    // becomes serial + 1.
    g_retiredPrograms.emplace_back(it->second, g.frameSerial + (g.frameOpen ? 1u : 0u));
    g_programs.erase(it);
}

extern "C" int VK8_DrawProgram(const VK8_ProgramDraw* draw)
{
    return DrawProgramImpl(draw);
}

extern "C" const VK8_ProgramApi* VK8_GetProgramApi(void)
{
    static VK8_ProgramApi api;
    if (!api.size) {
        api.IsReady        = VK8_IsReady;
        api.SupportsBC     = VK8_SupportsBC;
        api.GetDisplayInfo = VK8_GetDisplayInfo;
        api.CreateTexture  = VK8_CreateTexture;
        api.UploadTexture  = VK8_UploadTexture;
        api.DestroyTexture = VK8_DestroyTexture;
        api.CreateProgram  = VK8_CreateProgram;
        api.DestroyProgram = VK8_DestroyProgram;
        api.DrawProgram    = VK8_DrawProgram;
        api.Clear          = VK8_Clear;
        api.LastError      = VK8_LastError;
        api.CreateBuffer   = VK8_CreateBuffer;
        api.UploadBuffer   = VK8_UploadBuffer;
        api.DestroyBuffer  = VK8_DestroyBuffer;
        api.CreateRenderTarget = VK8_CreateRenderTarget;
        api.CreateDepthTarget  = VK8_CreateDepthTarget;
        api.SetRenderTarget    = VK8_SetRenderTarget;
        api.CreateCubeTexture  = VK8_CreateCubeTexture;
        api.UploadTextureFace  = VK8_UploadTextureFace;
        api.CopySceneColor     = VK8_CopySceneColor;
        api.GetSceneSize       = VK8_GetSceneSize;
        api.CreateRenderTargetFormat = VK8_CreateRenderTargetFormat;
        api.SetOutlines        = VK8_SetOutlines;
        api.SetSceneGrade      = VK8_SetSceneGrade;
        api.CopySceneDepth     = VK8_CopySceneDepth;
        api.size           = sizeof(api);
    }
    return &api;
}
