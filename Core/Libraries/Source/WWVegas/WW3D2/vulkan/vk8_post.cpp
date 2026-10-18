// ---------------------------------------------------------------------------
// vk8_post.cpp -- post-processing of the 3D scene (anti-aliasing).
//
// The scene is drawn into g.sceneImage.  At VK8_EndScene it is put onto the
// swapchain image either by a plain copy (no post-processing) or by a
// full-screen pass that samples it (FXAA, ...).  The interface is drawn on
// top afterwards, so post-processing never touches it.
// ---------------------------------------------------------------------------
#include <cstring>

#include "vk8_internal.h"
#include "vk8_shaders_spv.h"

using namespace vk8;

namespace {

struct PostState {
    bool                  failed = false;     // creation failed once: fall back to the copy
    VkShaderModule        vertex = VK_NULL_HANDLE;
    VkShaderModule        fxaa = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkPipelineLayout      layout = VK_NULL_HANDLE;
    VkDescriptorPool      pool = VK_NULL_HANDLE;
    VkDescriptorSet       set = VK_NULL_HANDLE;
    VkSampler             sampler = VK_NULL_HANDLE;
    VkImageView           boundView = VK_NULL_HANDLE;   // scene view the set points at
    VkPipeline            fxaaPipeline = VK_NULL_HANDLE;
};
PostState p;

struct FxaaParams {
    float rcpFrame[2];
    float subpixel;
    float edgeThreshold;
    float edgeThresholdMin;
};

bool CreateModule(const uint32_t* code, size_t bytes, VkShaderModule* out)
{
    VkShaderModuleCreateInfo smci = {};
    smci.sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smci.codeSize = bytes;
    smci.pCode    = code;
    return g_api.CreateShaderModule(g.device, &smci, nullptr, out) == VK_SUCCESS;
}

bool InitPost()
{
    if (p.layout != VK_NULL_HANDLE) return true;
    if (p.failed) return false;
    p.failed = true;   // until everything below succeeded

    if (!CreateModule(kVk8_post_vert, sizeof(kVk8_post_vert), &p.vertex) ||
        !CreateModule(kVk8_post_fxaa_frag, sizeof(kVk8_post_fxaa_frag), &p.fxaa)) {
        SetError("post: vkCreateShaderModule failed");
        return false;
    }

    VkDescriptorSetLayoutBinding b = {};
    b.binding         = 0;
    b.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    b.descriptorCount = 1;
    b.stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dslci = {};
    dslci.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslci.bindingCount = 1;
    dslci.pBindings    = &b;
    if (g_api.CreateDescriptorSetLayout(g.device, &dslci, nullptr, &p.setLayout) != VK_SUCCESS) {
        SetError("post: vkCreateDescriptorSetLayout failed");
        return false;
    }

    VkPushConstantRange pcr = {};
    pcr.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    pcr.size       = 32;
    VkPipelineLayoutCreateInfo plci = {};
    plci.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plci.setLayoutCount         = 1;
    plci.pSetLayouts            = &p.setLayout;
    plci.pushConstantRangeCount = 1;
    plci.pPushConstantRanges    = &pcr;
    if (g_api.CreatePipelineLayout(g.device, &plci, nullptr, &p.layout) != VK_SUCCESS) {
        SetError("post: vkCreatePipelineLayout failed");
        p.layout = VK_NULL_HANDLE;
        return false;
    }

    VkDescriptorPoolSize size = {};
    size.type            = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    size.descriptorCount = 1;
    VkDescriptorPoolCreateInfo dpci = {};
    dpci.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpci.maxSets       = 1;
    dpci.poolSizeCount = 1;
    dpci.pPoolSizes    = &size;
    VkDescriptorSetAllocateInfo dsai = {};
    dsai.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsai.descriptorSetCount = 1;
    dsai.pSetLayouts        = &p.setLayout;
    if (g_api.CreateDescriptorPool(g.device, &dpci, nullptr, &p.pool) != VK_SUCCESS ||
        (dsai.descriptorPool = p.pool, g_api.AllocateDescriptorSets(g.device, &dsai, &p.set) != VK_SUCCESS)) {
        SetError("post: descriptor set allocation failed");
        return false;
    }

    VkSamplerCreateInfo sci = {};
    sci.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter    = VK_FILTER_LINEAR;
    sci.minFilter    = VK_FILTER_LINEAR;
    sci.mipmapMode   = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.maxLod       = 0.0f;
    if (g_api.CreateSampler(g.device, &sci, nullptr, &p.sampler) != VK_SUCCESS) {
        SetError("post: vkCreateSampler failed");
        return false;
    }

    p.failed = false;
    Trace("  post-processing ready");
    return true;
}

VkPipeline CreatePostPipeline(VkShaderModule fragment)
{
    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = p.vertex;
    stages[0].pName  = "main";
    stages[1].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragment;
    stages[1].pName  = "main";

    VkPipelineVertexInputStateCreateInfo vi = {};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineInputAssemblyStateCreateInfo ia = {};
    ia.sType    = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vps = {};
    vps.sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vps.viewportCount = 1;
    vps.scissorCount  = 1;
    VkPipelineRasterizationStateCreateInfo rs = {};
    rs.sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode    = VK_CULL_MODE_NONE;
    rs.lineWidth   = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms = {};
    ms.sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo dss = {};
    dss.sType          = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    dss.depthCompareOp = VK_COMPARE_OP_ALWAYS;
    dss.maxDepthBounds = 1.0f;
    VkPipelineColorBlendAttachmentState blend = {};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                           VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb = {};
    cb.sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments    = &blend;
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
    if (g_api.CreateGraphicsPipelines(g.device, VK_NULL_HANDLE, 1, &gpci, nullptr, &pipeline) != VK_SUCCESS) {
        SetError("post: vkCreateGraphicsPipelines failed");
        return VK_NULL_HANDLE;
    }
    return pipeline;
}

void BindSceneView()
{
    if (p.boundView == g.sceneView) return;
    VkDescriptorImageInfo ii = {};
    ii.sampler     = p.sampler;
    ii.imageView   = g.sceneView;
    ii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkWriteDescriptorSet w = {};
    w.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet          = p.set;
    w.descriptorCount = 1;
    w.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo      = &ii;
    // The set may still be in use by the previous frame.
    if (g.frameSerial) WaitFrame(g.frameSerial, 2000000000ull);
    g_api.UpdateDescriptorSets(g.device, 1, &w, 0, nullptr);
    p.boundView = g.sceneView;
}

} // namespace

bool vk8::PostProcessActive()
{
    return g.aaMode == VK8_AA_FXAA && InitPost();
}

// Called inside the swapchain rendering scope, with the scene image readable.
void vk8::RecordPostProcess(VkCommandBuffer cmd)
{
    if (p.fxaaPipeline == VK_NULL_HANDLE) p.fxaaPipeline = CreatePostPipeline(p.fxaa);
    if (p.fxaaPipeline == VK_NULL_HANDLE) return;
    BindSceneView();

    g_api.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p.fxaaPipeline);
    g_api.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p.layout, 0, 1, &p.set, 0, nullptr);
    VkViewport vp = {};
    vp.width = (float)g.extent.width; vp.height = (float)g.extent.height; vp.maxDepth = 1.0f;
    g_api.CmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D sc = {};
    sc.extent = g.extent;
    g_api.CmdSetScissor(cmd, 0, 1, &sc);
    FxaaParams params = {};
    params.rcpFrame[0]      = 1.0f / (float)g.extent.width;
    params.rcpFrame[1]      = 1.0f / (float)g.extent.height;
    params.subpixel         = 0.75f;
    params.edgeThreshold    = 0.166f;
    params.edgeThresholdMin = 0.0833f;
    g_api.CmdPushConstants(cmd, p.layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(params), &params);
    g_api.CmdDraw(cmd, 3, 1, 0, 0);

    // The fixed-function draws that follow bind their own pipeline and set.
    g.boundPipeline = VK_NULL_HANDLE;
    g.boundSet      = VK_NULL_HANDLE;
}

void vk8::DestroyPostPipelines()
{
    if (g.device == VK_NULL_HANDLE || !g_api.DestroyPipeline) return;
    if (p.fxaaPipeline != VK_NULL_HANDLE) { g_api.DestroyPipeline(g.device, p.fxaaPipeline, nullptr); p.fxaaPipeline = VK_NULL_HANDLE; }
}

void vk8::DestroyPostResources()
{
    if (g.device == VK_NULL_HANDLE) return;
    DestroyPostPipelines();
    if (p.sampler != VK_NULL_HANDLE) g_api.DestroySampler(g.device, p.sampler, nullptr);
    if (p.pool != VK_NULL_HANDLE) g_api.DestroyDescriptorPool(g.device, p.pool, nullptr);
    if (p.layout != VK_NULL_HANDLE) g_api.DestroyPipelineLayout(g.device, p.layout, nullptr);
    if (p.setLayout != VK_NULL_HANDLE) g_api.DestroyDescriptorSetLayout(g.device, p.setLayout, nullptr);
    if (p.vertex != VK_NULL_HANDLE) g_api.DestroyShaderModule(g.device, p.vertex, nullptr);
    if (p.fxaa != VK_NULL_HANDLE) g_api.DestroyShaderModule(g.device, p.fxaa, nullptr);
    p = PostState();
}

extern "C" void VK8_SetAntiAliasing(int mode)
{
    g.aaMode = (mode >= VK8_AA_FXAA && mode <= VK8_AA_MSAA8) ? mode : VK8_AA_NONE;
}

extern "C" int VK8_GetAntiAliasing(void)
{
    return g.aaMode;
}
