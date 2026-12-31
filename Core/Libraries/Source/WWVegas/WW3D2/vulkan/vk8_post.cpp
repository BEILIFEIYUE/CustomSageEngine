// ---------------------------------------------------------------------------
// vk8_post.cpp -- post-processing of the 3D scene (anti-aliasing).
//
// The scene is drawn into g.sceneImage.  At VK8_EndScene it is put onto the
// swapchain image either by a plain copy (no post-processing) or by a
// full-screen pass at the start of the interface's rendering scope: FXAA on
// the scene, or for temporal AA the resolve of the history.
//
// SMAA (VK8_AA_SMAA) adds two passes before that -- edge detection and blending
// weights, into two swapchain-sized images -- and the full-screen pass blends
// each pixel with its neighbours by those weights.
//
// Temporal AA (VK8_AA_TAA) adds a pass of its own before that.  Every frame
// the scene draws are moved by a sub-pixel offset (g.jitter, applied to the
// viewport in vk8_draw.cpp / vk8_program.cpp); the TAA pass blends the frame
// into a history image reprojected from the previous frame with the depth
// buffer and both frames' cameras (VK8_SetSceneCamera), plus, for objects that
// moved, the motion their draws wrote into the scene pass's second colour
// attachment (g.motionImage).  Two history images alternate: one is read, the
// other written.
//
// Render scale (VK8_SetRenderScale, temporal AA only): the scene is drawn into
// the top-left g.renderExtent of the scene images (viewports and scissors scaled
// in vk8_draw.cpp / vk8_program.cpp, texture LOD biased in vk8_texture.cpp) and
// the TAA pass, writing the window-sized history, brings it up to the window's
// size (TAAU).  The jitter is in scene pixels and has more positions per cycle
// the smaller the scene.
//
// Full motion vectors (g.velocityImage, for upscalers that need one per pixel:
// FSR, DLSS): a pass after the TAA pass adds the camera's motion, found from the
// depth buffer as the TAA pass does, to the objects' own motion.  It runs when
// an upscaler needs it, or for its debug view (VK8_MV_DEBUG=1).
//
// FSR (VK8_UPSCALER_FSR, vk8_fsr.cpp) and DLSS (VK8_UPSCALER_DLSS,
// vk8_streamline.cpp) take the place of the TAA pass: they read the scene, the
// depth and the full motion vectors and write a window-sized storage image,
// which the resolve pass puts on the screen.  With FSR the jitter follows FSR's
// sequence; DLSS uses ours.
//
// Selection outlines (R10.4, VK8_SetOutlines): before all that, when the scene's
// draws marked selected or hovered objects in the stencil buffer, two passes put
// Red Alert 3's glow around them onto the scene image (PostOutlines).
//
// The scene's grade (R10.5, VK8_SetSceneGrade): after the outlines, Red Alert 3's
// post effects -- the bloom chain (the bright parts downsampled to three sizes,
// blurred, summed) and the resolve pass (linear colours plus the bloom, its curve
// to the screen's colours, a colour lookup table) -- rewrite the scene image
// (PostGrade).
// ---------------------------------------------------------------------------
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "vk8_internal.h"
#include "vk8_shaders_spv.h"

using namespace vk8;

namespace {

const VkFormat kHistoryFormat     = VK_FORMAT_R16G16B16A16_SFLOAT;
const unsigned kJitterPhases      = 8;       // Halton(2,3) positions per cycle
const float    kTaaCurrentWeight  = 0.1f;    // share of the new frame in the history
const float    kTaaClipSigmas     = 1.25f;   // clip box half size, in standard deviations
const float    kTaaSharpen        = 0.5f;    // contrast-adaptive sharpening when the history is shown (0..1)
const VkFormat kSmaaEdgeFormat    = VK_FORMAT_R8G8_UNORM;
const VkFormat kSmaaWeightFormat  = VK_FORMAT_R8G8B8A8_UNORM;
const float    kSmaaThreshold     = 0.1f;    // luma step that counts as an edge (SMAA "high")
const float    kSmaaAdaptation    = 2.0f;    // local contrast adaptation factor
const float    kTaaFilter         = 2.29f;   // falloff of the current frame's reconstruction filter (Gaussian fit of Blackman-Harris; 0 = none)
const VkFormat kVelocityFormat    = VK_FORMAT_R16G16_SFLOAT;
const VkFormat kUpscaleOutputFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
const VkImageUsageFlags kUpscaleOutputUsage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
// (DLSS frame generation copies the motion vectors as well as reading them.)
const VkImageUsageFlags kVelocityUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
// As vk8_core.cpp makes the scene and depth images (the upscalers are told).
const VkImageUsageFlags kSceneUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
const VkImageUsageFlags kDepthUsage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
const float    kDlssSharpen       = 0.0f;    // the resolve pass's sharpening after DLSS (0..1)
const float    kFsrSharpness      = 0.75f;   // FSR's own sharpening (RCAS), 0..1: closest to the full-size picture (DEVLOG 4.3)
// (R10.4) Selection outlines, as Red Alert 3's look: the marks blurred into an image this many times smaller than the
// window, by four samples this many window pixels away (diagonally), this many times stronger; the sizes at a window
// this high, in proportion at others (fitted to Red Alert 3's own outlines at 2048 x 1152: the glow fades over about
// five pixels).
const VkFormat kOutlineFormat     = VK_FORMAT_R8G8B8A8_UNORM;
const float    kOutlineScale      = 3.5f;
const float    kOutlineDistance   = 3.5f;
const float    kOutlineStrength   = 5.0f;
const float    kOutlineHeight     = 1152.0f;
// (R10.5) The scene's grade: the bloom's largest image is this many pixels wide (Red Alert 3's PC sizes: 256 x 144
// for 16:9, the next two each a quarter of it), its images keep more than 8 bits.
const unsigned kBloomWidth        = 256;
const VkFormat kBloomFormat       = VK_FORMAT_R16G16B16A16_SFLOAT;

enum PostMode { kPostNone, kPostCopy, kPostFxaa, kPostTaa, kPostSmaa };

struct Camera {
    bool   valid = false;
    double viewProj[16] = {};       // D3D: row vectors, view * projection
    double view[16] = {};           // the parts (DLSS's camera constants)
    double projection[16] = {};
    int    viewport[4] = {};        // x, y, width, height in pixels
    float  zNear = 1.0f, zFar = 1000.0f, fovY = 1.0f;   // from the projection (FSR)
};

struct PostState {
    bool                  failed = false;     // creation failed once: fall back to the copy
    VkShaderModule        vertex = VK_NULL_HANDLE;
    VkShaderModule        fxaa = VK_NULL_HANDLE;
    VkShaderModule        taa = VK_NULL_HANDLE;
    VkShaderModule        resolve = VK_NULL_HANDLE;
    VkShaderModule        smaaEdges = VK_NULL_HANDLE;
    VkShaderModule        smaaWeights = VK_NULL_HANDLE;
    VkShaderModule        smaaBlend = VK_NULL_HANDLE;
    VkShaderModule        velocityFrag = VK_NULL_HANDLE;
    VkShaderModule        velocityViewFrag = VK_NULL_HANDLE;
    VkShaderModule        outlineBlurFrag = VK_NULL_HANDLE;
    VkShaderModule        outlineFrag = VK_NULL_HANDLE;
    VkShaderModule        depthCopyFrag = VK_NULL_HANDLE;   // (CustomSageEngine) the scene's depth into a texture
    VkDescriptorSetLayout set2Layout = VK_NULL_HANDLE;     // two sampled images (SMAA blending)
    VkPipelineLayout      layout2 = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;      // one sampled image
    VkDescriptorSetLayout taaSetLayout = VK_NULL_HANDLE;   // scene colour, depth, history, motion
    VkPipelineLayout      layout = VK_NULL_HANDLE;
    VkPipelineLayout      taaLayout = VK_NULL_HANDLE;
    VkDescriptorPool      pool = VK_NULL_HANDLE;
    VkDescriptorSet       sceneSet = VK_NULL_HANDLE;       // the scene image (FXAA, copy)
    VkDescriptorSet       resolveSet[2] = {};              // history image i
    VkDescriptorSet       taaSet[2] = {};                  // writing history i: reads history 1 - i
    VkDescriptorSet       smaaEdgeSet = VK_NULL_HANDLE;    // scene
    VkDescriptorSet       smaaWeightSet = VK_NULL_HANDLE;  // edges
    VkDescriptorSet       smaaBlendSet = VK_NULL_HANDLE;   // scene, weights
    VkDescriptorSet       velocitySet = VK_NULL_HANDLE;    // as taaSet (depth, motion)
    VkDescriptorSet       velocityViewSet = VK_NULL_HANDLE;   // velocity, scene (debug view)
    VkDescriptorSet       upscaleSet = VK_NULL_HANDLE;     // the upscaler's output (resolve)
    VkDescriptorSet       outlineBlurSet = VK_NULL_HANDLE; // the stencil (outlines: blur)
    VkDescriptorSet       outlineSet = VK_NULL_HANDLE;     // the blurred image, the stencil (outlines: over the scene)
    VkDescriptorSet       depthCopySet = VK_NULL_HANDLE;   // the depth buffer (VK8_CopySceneDepth)
    VkSampler             linear = VK_NULL_HANDLE;
    VkSampler             nearest = VK_NULL_HANDLE;
    VkImageView           boundView = VK_NULL_HANDLE;      // scene view sceneSet points at
    VkPipeline            fxaaPipeline = VK_NULL_HANDLE;
    VkPipeline            resolvePipeline = VK_NULL_HANDLE;
    VkPipeline            taaPipeline = VK_NULL_HANDLE;
    VkPipeline            smaaEdgePipeline = VK_NULL_HANDLE;
    VkPipeline            smaaWeightPipeline = VK_NULL_HANDLE;
    VkPipeline            smaaBlendPipeline = VK_NULL_HANDLE;
    VkPipeline            velocityPipeline = VK_NULL_HANDLE;
    VkPipeline            velocityViewPipeline = VK_NULL_HANDLE;
    VkPipeline            outlineBlurPipeline = VK_NULL_HANDLE;
    VkPipeline            outlinePipeline = VK_NULL_HANDLE;
    VkPipeline            depthCopyPipeline = VK_NULL_HANDLE;
    VkImageView           depthCopyBound = VK_NULL_HANDLE; // the depth view depthCopySet points at

    // --- the scene's grade (R10.5) ---
    bool                  gradeFailed = false;
    VkShaderModule        bloomDownFrag = VK_NULL_HANDLE, bloomBlurFrag = VK_NULL_HANDLE, bloomAddFrag = VK_NULL_HANDLE;
    VkShaderModule        gradeFrag = VK_NULL_HANDLE;
    VkDescriptorSetLayout set3Layout = VK_NULL_HANDLE;     // three sampled images (the grade)
    VkPipelineLayout      gradeLayout = VK_NULL_HANDLE;
    VkDescriptorPool      gradePool = VK_NULL_HANDLE;
    VkPipeline            bloomDownPipeline = VK_NULL_HANDLE, bloomBlurPipeline = VK_NULL_HANDLE, bloomAddPipeline = VK_NULL_HANDLE;
    VkPipeline            gradePipeline = VK_NULL_HANDLE;
    enum { kBloomH0, kBloomH1, kBloomM0, kBloomM1, kBloomL0, kBloomL1, kBloomCount };
    VkImage               bloom[kBloomCount] = {};         // high, medium, low: two of each
    VkImageView           bloomView[kBloomCount] = {};
    VkDeviceMemory        bloomMemory[kBloomCount] = {};
    VkExtent2D            bloomExtent[kBloomCount] = {};
    VkDescriptorSet       bloomSet[kBloomCount] = {};      // reading that image
    VkImage               gradeSource = VK_NULL_HANDLE;    // the scene copied (window-sized)
    VkImageView           gradeSourceView = VK_NULL_HANDLE;
    VkDeviceMemory        gradeSourceMemory = VK_NULL_HANDLE;
    VkDescriptorSet       gradeSourceSet = VK_NULL_HANDLE; // reading the copy
    VkDescriptorSet       bloomAddSet[2] = {};             // M0 + L0, H0 + M1
    VkDescriptorSet       gradeSet = VK_NULL_HANDLE;       // the copy, H1, the lookup table
    VkExtent2D            gradeWindow = { 0, 0 }, gradeScene = { 0, 0 };   // what the images were made for
    VkFormat              gradeFormat = VK_FORMAT_UNDEFINED;
    VkImageView           gradeLutView = VK_NULL_HANDLE;   // the table the set points at
    bool                  gradeTraced = false;

    // --- selection outlines ---
    VkImage               outlineImage = VK_NULL_HANDLE;   // the blurred marks (window-sized; a third of it used)
    VkImageView           outlineView = VK_NULL_HANDLE;
    VkDeviceMemory        outlineMemory = VK_NULL_HANDLE;
    VkExtent2D            outlineExtent = { 0, 0 };        // of the image; 0 = none
    VkImageView           outlineStencil = VK_NULL_HANDLE; // the stencil view the sets point at
    bool                  outlineTraced = false;

    // --- full motion vectors ---
    VkImage               velocityImage = VK_NULL_HANDLE;
    VkImageView           velocityView = VK_NULL_HANDLE;
    VkDeviceMemory        velocityMemory = VK_NULL_HANDLE;
    VkExtent2D            velocityExtent = { 0, 0 };       // of the velocity image; 0 = none
    bool                  velocityFrame = false;           // this frame computes it
    bool                  velocityShown = false;           // this frame shows it (debug)

    // --- FSR / DLSS ---
    VkImage               upscaleOutput = VK_NULL_HANDLE;
    VkImageView           upscaleOutputView = VK_NULL_HANDLE;
    VkDeviceMemory        upscaleOutputMemory = VK_NULL_HANDLE;
    VkExtent2D            upscaleExtent = { 0, 0 };        // of the output image; 0 = none
    bool                  upscaleFrame = false;            // this frame is upscaled by FSR or DLSS
    VK8_Upscaler          upscaler = VK8_UPSCALER_TAAU;    // ... by which
    bool                  upscaleHistory = false;          // the same upscaler did the last frame
    unsigned              fsrJitterIndex = 0;

    // --- frame generation (FSR 3) ---
    bool                  fgFrame = false;                 // its inputs are made this frame
    bool                  fgPrepared = false;              // its prepare pass was recorded
    VkImage               hudless = VK_NULL_HANDLE;        // the picture before the interface
    VkImageView           hudlessView = VK_NULL_HANDLE;
    VkDeviceMemory        hudlessMemory = VK_NULL_HANDLE;
    VkExtent2D            hudlessExtent = { 0, 0 };
    VkFormat              hudlessFormat = VK_FORMAT_UNDEFINED;
    uint64_t              hudlessSerial = 0;               // the frame it holds
    UpscaleImage          hudlessImage;
    LARGE_INTEGER         lastFrameStart = {};             // frame time (FSR)
    float                 frameMs = 16.7f;

    // --- SMAA ---
    VkImage               smaaEdgeImage = VK_NULL_HANDLE, smaaWeightImage = VK_NULL_HANDLE;
    VkImageView           smaaEdgeView = VK_NULL_HANDLE, smaaWeightView = VK_NULL_HANDLE;
    VkDeviceMemory        smaaEdgeMemory = VK_NULL_HANDLE, smaaWeightMemory = VK_NULL_HANDLE;
    VkExtent2D            smaaExtent = { 0, 0 };           // of the SMAA images; 0 = none
    bool                  smaaFrame = false;               // this frame runs SMAA

    PostMode              mode = kPostNone;                // of the frame being recorded

    // --- temporal AA ---
    VkImage               history[2] = {};
    VkImageView           historyView[2] = {};
    VkDeviceMemory        historyMemory[2] = {};
    VkDeviceMemory        motionMemory = VK_NULL_HANDLE;   // g.motionImage
    VkExtent2D            taaExtent = { 0, 0 };            // of the history images; 0 = none
    bool                  taaFrame = false;                // this frame runs temporal AA
    bool                  historyValid = false;            // history[1 - current] holds a frame
    unsigned              current = 0;                     // history image written next
    unsigned              shown = 0;                       // history image resolved this frame
    uint64_t              historySerial = 0;               // frame serial the history belongs to
    unsigned              jitterIndex = 0;
    // statistics (trace): frames, frames with usable history, frames whose camera moved
    unsigned              statFrames = 0, statHistory = 0, statMoved = 0;
    float                 statMaxMove = 0.0f;       // pixels, at the screen centre
    Camera                camera;                          // this frame's (VK8_SetSceneCamera)
    Camera                previous;                        // the last frame's
};
PostState p;

struct FxaaParams {
    float rcpFrame[2];
    float subpixel;
    float edgeThreshold;
    float edgeThresholdMin;
};

// Must match post_taa.frag.
struct TaaParams {
    float reproject[16];
    float frame[4];
    float control[4];
    float debug[4];
    float render[4];    // scene pixels per window pixel (x, y), scene size in pixels (z, w)
};
static_assert(sizeof(TaaParams) == 128, "TaaParams must match post_taa.frag");

struct ResolveParams {
    float params[4];
};

// Tuning overrides from the environment (tests): VK8_TAA_SHARPEN, VK8_TAA_WEIGHT,
// VK8_TAA_FILTER.
float TaaSetting(const char* name, float fallback, float lo, float hi)
{
    char b[16] = {};
    if (GetEnvironmentVariableA(name, b, sizeof(b)) > 0) {
        const float v = (float)std::atof(b);
        if (v >= lo && v <= hi) return v;
    }
    return fallback;
}

struct TaaTuning {
    float sharpen, weight, filter, debug, mvDebug, upscaleSharpen, dlssSharpen, upscaleDebug;
};

const TaaTuning& Tuning()
{
    static TaaTuning t = { -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    if (t.sharpen < 0.0f) {
        t.sharpen = TaaSetting("VK8_TAA_SHARPEN", kTaaSharpen, 0.0f, 1.0f);
        t.weight  = TaaSetting("VK8_TAA_WEIGHT", kTaaCurrentWeight, 0.01f, 1.0f);
        t.filter  = TaaSetting("VK8_TAA_FILTER", kTaaFilter, 0.0f, 100.0f);
        t.debug   = TaaSetting("VK8_TAA_DEBUG", 0.0f, 0.0f, 1.0f);   // 1: show the motion target
        t.mvDebug = TaaSetting("VK8_MV_DEBUG", 0.0f, 0.0f, 1.0f);    // 1: show the full motion vectors
        t.upscaleSharpen = TaaSetting("VK8_UPSCALE_SHARPEN", kFsrSharpness, 0.0f, 1.0f);   // FSR's sharpening
        t.dlssSharpen = TaaSetting("VK8_DLSS_SHARPEN", kDlssSharpen, 0.0f, 1.0f);           // ours after DLSS (it has none)
        t.upscaleDebug = TaaSetting("VK8_UPSCALE_DEBUG", 0.0f, 0.0f, 1.0f);   // 1: log why the upscaler's history is reset
        Trace("  temporal AA: weight %.3f, filter %.2f, sharpening %.2f%s", t.weight, t.filter, t.sharpen,
              t.debug > 0.5f ? ", showing motion" : "");
    }
    return t;
}

bool DepthHasStencil()
{
    return g.depthFormat != VK_FORMAT_D32_SFLOAT;
}

VkImageAspectFlags DepthAspect()
{
    return VK_IMAGE_ASPECT_DEPTH_BIT | (DepthHasStencil() ? (VkImageAspectFlags)VK_IMAGE_ASPECT_STENCIL_BIT : 0u);
}

// --- 4x4 matrices, row-major, row vectors (D3D) ----------------------------------
void Identity(double m[16])
{
    std::memset(m, 0, sizeof(double) * 16);
    m[0] = m[5] = m[10] = m[15] = 1.0;
}

void Multiply(const double a[16], const double b[16], double out[16])
{
    double r[16];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            r[i * 4 + j] = a[i * 4 + 0] * b[0 * 4 + j] + a[i * 4 + 1] * b[1 * 4 + j] +
                           a[i * 4 + 2] * b[2 * 4 + j] + a[i * 4 + 3] * b[3 * 4 + j];
    std::memcpy(out, r, sizeof(r));
}

bool Invert(const double m[16], double out[16])
{
    double inv[16];
    inv[0]  =  m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4]  = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8]  =  m[4] * m[9]  * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9]  * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1]  = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5]  =  m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9]  = -m[0] * m[9]  * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] =  m[0] * m[9]  * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2]  =  m[1] * m[6]  * m[15] - m[1] * m[7]  * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7]  - m[13] * m[3] * m[6];
    inv[6]  = -m[0] * m[6]  * m[15] + m[0] * m[7]  * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7]  + m[12] * m[3] * m[6];
    inv[10] =  m[0] * m[5]  * m[15] - m[0] * m[7]  * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7]  - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5]  * m[14] + m[0] * m[6]  * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6]  + m[12] * m[2] * m[5];
    inv[3]  = -m[1] * m[6]  * m[11] + m[1] * m[7]  * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9]  * m[2] * m[7]  + m[9]  * m[3] * m[6];
    inv[7]  =  m[0] * m[6]  * m[11] - m[0] * m[7]  * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8]  * m[2] * m[7]  - m[8]  * m[3] * m[6];
    inv[11] = -m[0] * m[5]  * m[11] + m[0] * m[7]  * m[9]  + m[4] * m[1] * m[11] - m[4] * m[3] * m[9]  - m[8]  * m[1] * m[7]  + m[8]  * m[3] * m[5];
    inv[15] =  m[0] * m[5]  * m[10] - m[0] * m[6]  * m[9]  - m[4] * m[1] * m[10] + m[4] * m[2] * m[9]  + m[8]  * m[1] * m[6]  - m[8]  * m[2] * m[5];
    const double det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (det == 0.0 || det != det) return false;
    for (int i = 0; i < 16; ++i) out[i] = inv[i] / det;
    return true;
}

// The matrix taking (u, v, depth, 1) of a pixel this frame -- u, v from 0 to 1
// over the swapchain image -- to (u, v, depth, 1) * w of the same world point in
// the previous frame.  D3D conventions as in ff.vert: clip +Y up, pixel centres
// on integer window coordinates (half a pixel off Vulkan's).
bool Reprojection(const Camera& cur, const Camera& prev, float out[16])
{
    const double W = (double)g.extent.width, H = (double)g.extent.height;
    // this frame: (u, v) -> D3D normalised device coordinates
    double a[16];
    Identity(a);
    const double vx = cur.viewport[0], vy = cur.viewport[1], vw = cur.viewport[2], vh = cur.viewport[3];
    a[0]  = 2.0 * W / vw;
    a[5]  = -2.0 * H / vh;
    a[12] = -2.0 * (vx + 0.5) / vw - 1.0;
    a[13] = 1.0 + 2.0 * (vy + 0.5) / vh;
    // previous frame: clip -> (u, v) * w
    double b[16];
    Identity(b);
    const double px = prev.viewport[0], py = prev.viewport[1], pw = prev.viewport[2], ph = prev.viewport[3];
    b[0]  = pw / (2.0 * W);
    b[5]  = -ph / (2.0 * H);
    b[12] = (pw * 0.5 + px + 0.5) / W;
    b[13] = (ph * 0.5 + py + 0.5) / H;

    double inv[16], m[16];
    if (!Invert(cur.viewProj, inv)) return false;
    Multiply(a, inv, m);
    Multiply(m, prev.viewProj, m);
    Multiply(m, b, m);
    // Row-major with row vectors is column-major with column vectors: the
    // shader's mat4 takes the same 16 numbers.
    for (int i = 0; i < 16; ++i) out[i] = (float)m[i];
    return true;
}

float Halton(unsigned index, unsigned base)
{
    float f = 1.0f, r = 0.0f;
    while (index > 0) {
        f /= (float)base;
        r += f * (float)(index % base);
        index /= base;
    }
    return r;
}

// --- creation ----------------------------------------------------------------------
bool CreateModule(const uint32_t* code, size_t bytes, VkShaderModule* out)
{
    VkShaderModuleCreateInfo smci = {};
    smci.sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smci.codeSize = bytes;
    smci.pCode    = code;
    return g_api.CreateShaderModule(g.device, &smci, nullptr, out) == VK_SUCCESS;
}

bool CreateSetLayout(unsigned bindings, VkDescriptorSetLayout* out)
{
    VkDescriptorSetLayoutBinding b[4] = {};
    if (bindings > 4) return false;
    for (unsigned i = 0; i < bindings; ++i) {
        b[i].binding         = i;
        b[i].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        b[i].descriptorCount = 1;
        b[i].stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo dslci = {};
    dslci.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslci.bindingCount = bindings;
    dslci.pBindings    = b;
    return g_api.CreateDescriptorSetLayout(g.device, &dslci, nullptr, out) == VK_SUCCESS;
}

bool CreateLayout(VkDescriptorSetLayout set, uint32_t pushBytes, VkPipelineLayout* out)
{
    VkPushConstantRange pcr = {};
    pcr.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    pcr.size       = pushBytes;
    VkPipelineLayoutCreateInfo plci = {};
    plci.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plci.setLayoutCount         = 1;
    plci.pSetLayouts            = &set;
    plci.pushConstantRangeCount = 1;
    plci.pPushConstantRanges    = &pcr;
    return g_api.CreatePipelineLayout(g.device, &plci, nullptr, out) == VK_SUCCESS;
}

bool CreateSampler(VkFilter filter, VkSampler* out)
{
    VkSamplerCreateInfo sci = {};
    sci.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter    = filter;
    sci.minFilter    = filter;
    sci.mipmapMode   = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.maxLod       = 0.0f;
    return g_api.CreateSampler(g.device, &sci, nullptr, out) == VK_SUCCESS;
}

bool InitPost()
{
    if (p.layout != VK_NULL_HANDLE) return true;
    if (p.failed) return false;
    p.failed = true;   // until everything below succeeded

    if (!CreateModule(kVk8_post_vert, sizeof(kVk8_post_vert), &p.vertex) ||
        !CreateModule(kVk8_post_fxaa_frag, sizeof(kVk8_post_fxaa_frag), &p.fxaa) ||
        !CreateModule(kVk8_post_taa_frag, sizeof(kVk8_post_taa_frag), &p.taa) ||
        !CreateModule(kVk8_post_resolve_frag, sizeof(kVk8_post_resolve_frag), &p.resolve) ||
        !CreateModule(kVk8_post_smaa_edges_frag, sizeof(kVk8_post_smaa_edges_frag), &p.smaaEdges) ||
        !CreateModule(kVk8_post_smaa_weights_frag, sizeof(kVk8_post_smaa_weights_frag), &p.smaaWeights) ||
        !CreateModule(kVk8_post_smaa_blend_frag, sizeof(kVk8_post_smaa_blend_frag), &p.smaaBlend) ||
        !CreateModule(kVk8_post_velocity_frag, sizeof(kVk8_post_velocity_frag), &p.velocityFrag) ||
        !CreateModule(kVk8_post_velocity_view_frag, sizeof(kVk8_post_velocity_view_frag), &p.velocityViewFrag) ||
        !CreateModule(kVk8_post_outline_blur_frag, sizeof(kVk8_post_outline_blur_frag), &p.outlineBlurFrag) ||
        !CreateModule(kVk8_post_outline_frag, sizeof(kVk8_post_outline_frag), &p.outlineFrag) ||
        !CreateModule(kVk8_post_depth_copy_frag, sizeof(kVk8_post_depth_copy_frag), &p.depthCopyFrag)) {
        SetError("post: vkCreateShaderModule failed");
        return false;
    }
    if (!CreateSetLayout(1, &p.setLayout) || !CreateSetLayout(4, &p.taaSetLayout) || !CreateSetLayout(2, &p.set2Layout)) {
        SetError("post: vkCreateDescriptorSetLayout failed");
        return false;
    }
    if (!CreateLayout(p.taaSetLayout, sizeof(TaaParams), &p.taaLayout) ||
        !CreateLayout(p.set2Layout, 32, &p.layout2) ||
        !CreateLayout(p.setLayout, 32, &p.layout)) {
        SetError("post: vkCreatePipelineLayout failed");
        p.layout = VK_NULL_HANDLE;
        return false;
    }

    // Sets: the scene, two resolves, two TAA passes (4 images each), SMAA edges,
    // weights and blending (1 + 1 + 2 images), motion vectors (4) and their view (2),
    // the upscaler's output (1), the outlines' passes (1 + 2), the depth copy (1).
    VkDescriptorPoolSize size = {};
    size.type            = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    size.descriptorCount = 1 + 2 + 2 * 4 + 4 + 4 + 2 + 1 + 3 + 1;
    VkDescriptorPoolCreateInfo dpci = {};
    dpci.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpci.maxSets       = 14;
    dpci.poolSizeCount = 1;
    dpci.pPoolSizes    = &size;
    if (g_api.CreateDescriptorPool(g.device, &dpci, nullptr, &p.pool) != VK_SUCCESS) {
        SetError("post: vkCreateDescriptorPool failed");
        p.pool = VK_NULL_HANDLE;
        p.layout = VK_NULL_HANDLE;
        return false;
    }
    const VkDescriptorSetLayout layouts[14] = { p.setLayout, p.setLayout, p.setLayout, p.taaSetLayout, p.taaSetLayout,
                                                p.setLayout, p.setLayout, p.set2Layout, p.taaSetLayout, p.set2Layout,
                                                p.setLayout, p.setLayout, p.set2Layout, p.setLayout };
    VkDescriptorSet sets[14] = {};
    VkDescriptorSetAllocateInfo dsai = {};
    dsai.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsai.descriptorPool     = p.pool;
    dsai.descriptorSetCount = 14;
    dsai.pSetLayouts        = layouts;
    if (g_api.AllocateDescriptorSets(g.device, &dsai, sets) != VK_SUCCESS) {
        SetError("post: descriptor set allocation failed");
        p.layout = VK_NULL_HANDLE;
        return false;
    }
    p.sceneSet      = sets[0];
    p.resolveSet[0] = sets[1];
    p.resolveSet[1] = sets[2];
    p.taaSet[0]     = sets[3];
    p.taaSet[1]     = sets[4];
    p.smaaEdgeSet   = sets[5];
    p.smaaWeightSet = sets[6];
    p.smaaBlendSet  = sets[7];
    p.velocitySet   = sets[8];
    p.velocityViewSet = sets[9];
    p.upscaleSet        = sets[10];
    p.outlineBlurSet    = sets[11];
    p.outlineSet        = sets[12];
    p.depthCopySet      = sets[13];

    if (!CreateSampler(VK_FILTER_LINEAR, &p.linear) || !CreateSampler(VK_FILTER_NEAREST, &p.nearest)) {
        SetError("post: vkCreateSampler failed");
        p.layout = VK_NULL_HANDLE;
        return false;
    }

    p.failed = false;
    Trace("  post-processing ready");
    return true;
}

// A full-screen pass drawing into one colour attachment; 'withDepth' when the
// rendering scope also has the depth buffer (the interface's scope does); 'blend':
// over what is there, premultiplied by the source's alpha (the alpha channel kept).
VkPipeline CreatePostPipeline(VkShaderModule fragment, VkPipelineLayout layout, VkFormat colorFormat, bool withDepth,
                              bool blend = false)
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
    VkPipelineColorBlendAttachmentState over = {};
    over.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    if (blend) {
        over.blendEnable         = VK_TRUE;
        over.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        over.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        over.colorBlendOp        = VK_BLEND_OP_ADD;
        over.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        over.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        over.alphaBlendOp        = VK_BLEND_OP_ADD;
    }
    VkPipelineColorBlendStateCreateInfo cb = {};
    cb.sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments    = &over;
    const VkDynamicState dynamics[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo ds = {};
    ds.sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    ds.dynamicStateCount = 2;
    ds.pDynamicStates    = dynamics;

    VkPipelineRenderingCreateInfo formats = {};
    formats.sType                   = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    formats.colorAttachmentCount    = 1;
    formats.pColorAttachmentFormats = &colorFormat;
    if (withDepth) {
        formats.depthAttachmentFormat   = g.depthFormat;
        formats.stencilAttachmentFormat = DepthHasStencil() ? g.depthFormat : VK_FORMAT_UNDEFINED;
    }

    VkGraphicsPipelineCreateInfo gpci = {};
    gpci.sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gpci.pNext               = &formats;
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
    gpci.layout              = layout;
    VkPipeline pipeline = VK_NULL_HANDLE;
    if (g_api.CreateGraphicsPipelines(g.device, VK_NULL_HANDLE, 1, &gpci, nullptr, &pipeline) != VK_SUCCESS) {
        SetError("post: vkCreateGraphicsPipelines failed");
        return VK_NULL_HANDLE;
    }
    return pipeline;
}

void WriteImage(VkDescriptorSet set, uint32_t binding, VkImageView view, VkSampler sampler, VkImageLayout layout,
                VkDescriptorImageInfo& info, VkWriteDescriptorSet& w)
{
    info = {};
    info.sampler     = sampler;
    info.imageView   = view;
    info.imageLayout = layout;
    w = {};
    w.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet          = set;
    w.dstBinding      = binding;
    w.descriptorCount = 1;
    w.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo      = &info;
}

void BindSceneView()
{
    if (p.boundView == g.sceneView) return;
    VkDescriptorImageInfo ii;
    VkWriteDescriptorSet w;
    WriteImage(p.sceneSet, 0, g.sceneView, p.linear, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, ii, w);
    // The set may still be in use by the previous frame.
    if (g.frameSerial) WaitFrame(g.frameSerial, 2000000000ull);
    g_api.UpdateDescriptorSets(g.device, 1, &w, 0, nullptr);
    p.boundView = g.sceneView;
}

void DestroyVelocityTarget()
{
    DestroyTarget(p.velocityImage, p.velocityView, p.velocityMemory);
    p.velocityExtent = { 0, 0 };
}

void DestroyTaaTargets()
{
    DestroyVelocityTarget();   // its set points at the TAA targets
    for (int i = 0; i < 2; ++i) DestroyTarget(p.history[i], p.historyView[i], p.historyMemory[i]);
    DestroyTarget(g.motionImage, g.motionView, p.motionMemory);
    g.motionPass   = false;
    p.taaExtent    = { 0, 0 };
    p.historyValid = false;
}

void DestroySmaaTargets()
{
    DestroyTarget(p.smaaEdgeImage, p.smaaEdgeView, p.smaaEdgeMemory);
    DestroyTarget(p.smaaWeightImage, p.smaaWeightView, p.smaaWeightMemory);
    p.smaaExtent = { 0, 0 };
}

// The history images, at the swapchain's size.  Called at the start of a frame
// (no frame of ours is on the GPU), before the scene rendering begins.
bool EnsureTaaTargets(VkCommandBuffer cmd)
{
    if (p.taaExtent.width == g.extent.width && p.taaExtent.height == g.extent.height &&
        p.history[0] != VK_NULL_HANDLE) {
        return true;
    }
    DestroyTaaTargets();
    for (int i = 0; i < 2; ++i) {
        if (!CreateTarget(kHistoryFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                          p.history[i], p.historyView[i], p.historyMemory[i])) {
            SetError("post: creating the temporal AA history (%ux%u) failed", g.extent.width, g.extent.height);
            DestroyTaaTargets();
            return false;
        }
    }
    if (!CreateTarget(kMotionFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                      g.motionImage, g.motionView, p.motionMemory)) {
        SetError("post: creating the temporal AA motion target (%ux%u) failed", g.extent.width, g.extent.height);
        DestroyTaaTargets();
        return false;
    }

    VkDescriptorImageInfo infos[10];
    VkWriteDescriptorSet  writes[10];
    unsigned n = 0;
    for (unsigned i = 0; i < 2; ++i) {
        WriteImage(p.taaSet[i], 0, g.sceneView, p.linear, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[n], writes[n]); ++n;
        WriteImage(p.taaSet[i], 1, g.depthSampleView, p.nearest, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, infos[n], writes[n]); ++n;
        WriteImage(p.taaSet[i], 2, p.historyView[1 - i], p.linear, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[n], writes[n]); ++n;
        WriteImage(p.taaSet[i], 3, g.motionView, p.nearest, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[n], writes[n]); ++n;
        WriteImage(p.resolveSet[i], 0, p.historyView[i], p.linear, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[n], writes[n]); ++n;
    }
    g_api.UpdateDescriptorSets(g.device, n, writes, 0, nullptr);

    // Both images are bound as readable from now on; the contents stay undefined
    // until the first pass writes them (the shader does not read an invalid history).
    for (int i = 0; i < 2; ++i) {
        ImageBarrier(cmd, p.history[i], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                     VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
    p.taaExtent    = g.extent;
    p.historyValid = false;
    p.current      = 0;
    Trace("  temporal AA history %ux%u", g.extent.width, g.extent.height);
    return true;
}

// The temporal AA pass: scene + depth + old history -> new history.  The scene
// image is already readable; the depth buffer is made readable for the pass and
// given back to the interface's scope afterwards.
// A full-screen pass writing all of 'image' (its old contents are dropped),
// which is readable by the fragment shaders afterwards.
void RecordPass(VkCommandBuffer cmd, VkImage image, VkImageView view, VkPipeline pipeline, VkPipelineLayout layout,
                VkDescriptorSet set, const void* push, uint32_t pushBytes, VkExtent2D area = { 0, 0 })
{
    if (area.width == 0) area = g.extent;   // (only this part of 'image' is written)
    ImageBarrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo color = {};
    color.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color.imageView   = view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp      = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri = {};
    ri.sType                = VK_STRUCTURE_TYPE_RENDERING_INFO;
    ri.renderArea.extent    = area;
    ri.layerCount           = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments    = &color;
    g_api.CmdBeginRendering(cmd, &ri);
    g_api.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    g_api.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
    VkViewport vp = {};
    vp.width = (float)area.width; vp.height = (float)area.height; vp.maxDepth = 1.0f;
    g_api.CmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D sc = {};
    sc.extent = area;
    g_api.CmdSetScissor(cmd, 0, 1, &sc);
    if (pushBytes) g_api.CmdPushConstants(cmd, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, pushBytes, push);
    g_api.CmdDraw(cmd, 3, 1, 0, 0);
    g_api.CmdEndRendering(cmd);
    ImageBarrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    g.boundPipeline = VK_NULL_HANDLE;
    g.boundSet      = VK_NULL_HANDLE;
}

// Whether this frame needs the full motion vectors: an upscaler that takes them,
// or their debug view.
bool VelocityWanted()
{
    return Tuning().mvDebug > 0.5f || VK8_GetUpscaler() != VK8_UPSCALER_TAAU || FgActive() || DlssgActive();
}

void DestroyHudless()
{
    DestroyTarget(p.hudless, p.hudlessView, p.hudlessMemory);
    p.hudlessExtent = { 0, 0 };
    p.hudlessSerial = 0;
}

// The image the picture before the interface is copied into, at the
// swapchain's size and format.
bool EnsureHudless()
{
    if (p.hudless != VK_NULL_HANDLE && p.hudlessExtent.width == g.extent.width &&
        p.hudlessExtent.height == g.extent.height && p.hudlessFormat == g.swapchainFormat) return true;
    DestroyHudless();
    // (FSR copies it as well as reading it.)
    const VkImageUsageFlags usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (!CreateTarget(g.swapchainFormat, usage, p.hudless, p.hudlessView, p.hudlessMemory)) {
        SetError("post: creating the hudless image (%ux%u) failed", g.extent.width, g.extent.height);
        DestroyHudless();
        return false;
    }
    p.hudlessExtent = g.extent;
    p.hudlessFormat = g.swapchainFormat;
    p.hudlessImage  = { p.hudless, p.hudlessView, p.hudlessMemory, p.hudlessFormat, usage };
    Trace("  hudless image %ux%u (frame generation)", g.extent.width, g.extent.height);
    return true;
}

// The full motion vector image, at the swapchain's size (the scene's part is
// written).  Called at the start of a frame, after EnsureTaaTargets.
bool EnsureVelocityTarget(VkCommandBuffer cmd)
{
    if (p.velocityExtent.width == g.extent.width && p.velocityExtent.height == g.extent.height &&
        p.velocityImage != VK_NULL_HANDLE) {
        return true;
    }
    DestroyVelocityTarget();
    if (!CreateTarget(kVelocityFormat, kVelocityUsage,
                      p.velocityImage, p.velocityView, p.velocityMemory)) {
        SetError("post: creating the motion vector image (%ux%u) failed", g.extent.width, g.extent.height);
        DestroyVelocityTarget();
        return false;
    }
    VkDescriptorImageInfo infos[6];
    VkWriteDescriptorSet  writes[6];
    unsigned n = 0;
    WriteImage(p.velocitySet, 0, g.sceneView, p.nearest, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[n], writes[n]); ++n;
    WriteImage(p.velocitySet, 1, g.depthSampleView, p.nearest, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, infos[n], writes[n]); ++n;
    WriteImage(p.velocitySet, 2, p.historyView[0], p.nearest, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[n], writes[n]); ++n;
    WriteImage(p.velocitySet, 3, g.motionView, p.nearest, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[n], writes[n]); ++n;
    WriteImage(p.velocityViewSet, 0, p.velocityView, p.nearest, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[n], writes[n]); ++n;
    WriteImage(p.velocityViewSet, 1, g.sceneView, p.nearest, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[n], writes[n]); ++n;
    g_api.UpdateDescriptorSets(g.device, n, writes, 0, nullptr);
    ImageBarrier(cmd, p.velocityImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    p.velocityExtent = g.extent;
    Trace("  motion vector image %ux%u", g.extent.width, g.extent.height);
    return true;
}

void DestroyUpscaleOutput()
{
    DestroyTarget(p.upscaleOutput, p.upscaleOutputView, p.upscaleOutputMemory);
    p.upscaleExtent  = { 0, 0 };
    p.upscaleHistory = false;
}

// The upscaler's output (FSR, DLSS), a window-sized storage image the resolve
// pass reads.  Called at the start of a frame.
bool EnsureUpscaleOutput(VkCommandBuffer cmd)
{
    if (p.upscaleExtent.width == g.extent.width && p.upscaleExtent.height == g.extent.height && p.upscaleOutput != VK_NULL_HANDLE)
        return true;
    DestroyUpscaleOutput();
    if (!CreateTarget(kUpscaleOutputFormat, kUpscaleOutputUsage,
                      p.upscaleOutput, p.upscaleOutputView, p.upscaleOutputMemory)) {
        SetError("post: creating the upscaler output (%ux%u) failed", g.extent.width, g.extent.height);
        DestroyUpscaleOutput();
        return false;
    }
    VkDescriptorImageInfo ii;
    VkWriteDescriptorSet w;
    WriteImage(p.upscaleSet, 0, p.upscaleOutputView, p.nearest, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, ii, w);
    g_api.UpdateDescriptorSets(g.device, 1, &w, 0, nullptr);
    ImageBarrier(cmd, p.upscaleOutput, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    p.upscaleExtent = g.extent;
    Trace("  upscaler output %ux%u", g.extent.width, g.extent.height);
    return true;
}

// The SMAA images, at the swapchain's size.  Called at the start of a frame.
bool EnsureSmaaTargets()
{
    if (p.smaaExtent.width == g.extent.width && p.smaaExtent.height == g.extent.height &&
        p.smaaEdgeImage != VK_NULL_HANDLE) {
        return true;
    }
    DestroySmaaTargets();
    if (!CreateTarget(kSmaaEdgeFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                      p.smaaEdgeImage, p.smaaEdgeView, p.smaaEdgeMemory) ||
        !CreateTarget(kSmaaWeightFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                      p.smaaWeightImage, p.smaaWeightView, p.smaaWeightMemory)) {
        SetError("post: creating the SMAA images (%ux%u) failed", g.extent.width, g.extent.height);
        DestroySmaaTargets();
        return false;
    }
    VkDescriptorImageInfo infos[4];
    VkWriteDescriptorSet  writes[4];
    WriteImage(p.smaaEdgeSet, 0, g.sceneView, p.nearest, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[0], writes[0]);
    WriteImage(p.smaaWeightSet, 0, p.smaaEdgeView, p.nearest, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[1], writes[1]);
    WriteImage(p.smaaBlendSet, 0, g.sceneView, p.linear, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[2], writes[2]);
    WriteImage(p.smaaBlendSet, 1, p.smaaWeightView, p.nearest, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[3], writes[3]);
    g_api.UpdateDescriptorSets(g.device, 4, writes, 0, nullptr);
    p.smaaExtent = g.extent;
    Trace("  SMAA images %ux%u", g.extent.width, g.extent.height);
    return true;
}

// SMAA passes 1 and 2: edges, then blending weights.  The scene image is readable.
// The camera as DLSS takes it: D3D-style matrices (row vectors, row-major)
// without the jitter, and the camera's place and axes in the world.
void ToFloats(const double m[16], float out[16])
{
    for (int i = 0; i < 16; ++i) out[i] = (float)m[i];
}

void FillUpscaleCamera(UpscaleInput& in, bool previousKnown)
{
    double inv[16], m[16];
    Identity(m);
    ToFloats(p.camera.projection, in.viewToClip);
    if (Invert(p.camera.projection, inv)) ToFloats(inv, in.clipToView); else ToFloats(m, in.clipToView);
    // clip -> world (inverse of view * projection) -> the previous clip.
    double toPrev[16], fromPrev[16];
    Identity(toPrev);
    Identity(fromPrev);
    if (previousKnown && Invert(p.camera.viewProj, inv)) {
        Multiply(inv, p.previous.viewProj, toPrev);
        if (!Invert(toPrev, fromPrev)) { Identity(toPrev); Identity(fromPrev); }
    }
    ToFloats(toPrev, in.clipToPrevClip);
    ToFloats(fromPrev, in.prevClipToClip);
    // The view matrix's inverse: rows are the camera's axes and its place.
    if (Invert(p.camera.view, inv)) {
        for (int k = 0; k < 3; ++k) {
            in.cameraRight[k] = (float)inv[0 * 4 + k];
            in.cameraUp[k]    = (float)inv[1 * 4 + k];
            in.cameraFwd[k]   = (float)-inv[2 * 4 + k];   // W3D's camera looks down -z
            in.cameraPos[k]   = (float)inv[3 * 4 + k];
        }
    }
    in.aspect = p.camera.projection[0] != 0.0 ? (float)(p.camera.projection[5] / p.camera.projection[0]) : 1.0f;
}

bool RecordSmaa(VkCommandBuffer cmd)
{
    if (p.smaaEdgePipeline == VK_NULL_HANDLE)
        p.smaaEdgePipeline = CreatePostPipeline(p.smaaEdges, p.layout, kSmaaEdgeFormat, false);
    if (p.smaaWeightPipeline == VK_NULL_HANDLE)
        p.smaaWeightPipeline = CreatePostPipeline(p.smaaWeights, p.layout, kSmaaWeightFormat, false);
    if (p.smaaEdgePipeline == VK_NULL_HANDLE || p.smaaWeightPipeline == VK_NULL_HANDLE) return false;
    const float edgeParams[4] = { kSmaaThreshold, kSmaaAdaptation, 0.0f, 0.0f };
    RecordPass(cmd, p.smaaEdgeImage, p.smaaEdgeView, p.smaaEdgePipeline, p.layout, p.smaaEdgeSet, edgeParams, sizeof(edgeParams));
    RecordPass(cmd, p.smaaWeightImage, p.smaaWeightView, p.smaaWeightPipeline, p.layout, p.smaaWeightSet, nullptr, 0);
    return true;
}

bool RecordTaa(VkCommandBuffer cmd)
{
    if (p.taaPipeline == VK_NULL_HANDLE) p.taaPipeline = CreatePostPipeline(p.taa, p.taaLayout, kHistoryFormat, false);
    if (p.taaPipeline == VK_NULL_HANDLE) return false;

    const unsigned cur = p.current;
    TaaParams params = {};
    const bool cameraKnown   = p.camera.valid && p.previous.valid && Reprojection(p.camera, p.previous, params.reproject);
    const bool historyUsable = p.historyValid && p.historySerial == g.frameSerial && cameraKnown;
    if (historyUsable) {
        // How far the screen centre (at mid depth) moved: camera motion statistics.
        const float* m = params.reproject;   // column-major
        const float in[4] = { 0.5f, 0.5f, 0.5f, 1.0f };
        float out[4];
        for (int r = 0; r < 4; ++r) out[r] = m[0 * 4 + r] * in[0] + m[1 * 4 + r] * in[1] + m[2 * 4 + r] * in[2] + m[3 * 4 + r] * in[3];
        if (out[3] != 0.0f) {
            const float dx = (out[0] / out[3] - 0.5f) * (float)g.extent.width;
            const float dy = (out[1] / out[3] - 0.5f) * (float)g.extent.height;
            const float move = std::sqrt(dx * dx + dy * dy);
            if (move > 0.01f) ++p.statMoved;
            if (move > p.statMaxMove) p.statMaxMove = move;
        }
        ++p.statHistory;
    }
    if (++p.statFrames % 300 == 0) {
        Trace("  temporal AA: %u frames, %u with history, %u with camera motion (max %.2f px)",
              p.statFrames, p.statHistory, p.statMoved, p.statMaxMove);
        p.statMaxMove = 0.0f;
    }
    params.frame[0]   = 1.0f / (float)g.extent.width;
    params.frame[1]   = 1.0f / (float)g.extent.height;
    params.frame[2]   = g.jitter[0];
    params.frame[3]   = g.jitter[1];
    params.control[0] = historyUsable ? 1.0f : 0.0f;
    params.control[1] = Tuning().weight;
    params.control[2] = kTaaClipSigmas;
    params.control[3] = Tuning().filter;
    params.debug[0]   = Tuning().debug;
    const VkExtent2D scene = g.frameScaled ? g.renderExtent : g.extent;
    params.render[0]  = (float)scene.width / (float)g.extent.width;
    params.render[1]  = (float)scene.height / (float)g.extent.height;
    params.render[2]  = (float)scene.width;
    params.render[3]  = (float)scene.height;

    ImageBarrier(cmd, g.depthImage, DepthAspect(), 0, 1, 1,
                 VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    // The history written: its old contents (two frames back) are not needed.
    // (FSR keeps its own history instead.)
    if (!p.upscaleFrame)
        RecordPass(cmd, p.history[cur], p.historyView[cur], p.taaPipeline, p.taaLayout, p.taaSet[cur], &params, sizeof(params));
    // Full motion vectors, over the scene's part of the image (same parameters).
    if (p.velocityFrame) {
        if (p.velocityPipeline == VK_NULL_HANDLE)
            p.velocityPipeline = CreatePostPipeline(p.velocityFrag, p.taaLayout, kVelocityFormat, false);
        if (p.velocityPipeline != VK_NULL_HANDLE) {
            TaaParams mv = params;
            mv.control[0] = cameraKnown ? 1.0f : 0.0f;
            RecordPass(cmd, p.velocityImage, p.velocityView, p.velocityPipeline, p.taaLayout, p.velocitySet, &mv, sizeof(mv),
                       g.frameScaled ? g.renderExtent : g.extent);
        } else {
            p.velocityFrame = p.velocityShown = false;
        }
    }
    VkImageLayout depthLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    if ((p.upscaleFrame || p.fgFrame) && p.velocityFrame) {
        // FSR / DLSS read the depth as a shader-readable image.
        ImageBarrier(cmd, g.depthImage, DepthAspect(), 0, 1, 1,
                     VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        depthLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        UpscaleInput in;
        in.color    = { g.sceneImage, g.sceneView, g.sceneMemory, g.sceneFormat, kSceneUsage };
        in.depth    = { g.depthImage, g.depthSampleView, g.depthMemory, g.depthFormat, kDepthUsage };
        in.velocity = { p.velocityImage, p.velocityView, p.velocityMemory, kVelocityFormat, kVelocityUsage };
        in.render = g.frameScaled ? g.renderExtent : g.extent;
        // The scene's samples relative to the usual pixel grid of a smaller
        // picture: the draws move by half a pixel as Direct3D 8 did (ff.vert),
        // half a *scene* pixel, where the window's half pixel (what the picture
        // at full size gets) is less by half of (1 - scale) scene pixels.  The
        // picture is that much further right / down, as a jitter moves it.
        in.jitter[0] = g.jitter[0] + 0.5f * (1.0f - (float)in.render.width / (float)g.extent.width);
        in.jitter[1] = g.jitter[1] + 0.5f * (1.0f - (float)in.render.height / (float)g.extent.height);
        in.reset = !(cameraKnown && p.upscaleHistory);
        if (in.reset && Tuning().upscaleDebug > 0.5f) {
            static unsigned logged = 0;
            if (logged++ < 40)
                Trace("  upscale reset at frame %llu: camera %d, previous camera %d, reprojection %d, history kept %d",
                      (unsigned long long)(g.frameSerial + 1), (int)p.camera.valid, (int)p.previous.valid, (int)cameraKnown,
                      (int)p.upscaleHistory);
        }
        in.frameMs = p.frameMs;
        in.cameraNear = p.camera.zNear;
        in.cameraFar  = p.camera.zFar;
        in.fovY       = p.camera.fovY;
        in.sharpness  = Tuning().upscaleSharpen;
        FillUpscaleCamera(in, cameraKnown);
        // Streamline: the frame's camera constants (DLSS, DLSS-G) and DLSS-G's inputs.
        if (g.streamline) SlFrameInputs(cmd, in);
        if (p.upscaleFrame) {
            const UpscaleImage output = { p.upscaleOutput, p.upscaleOutputView, p.upscaleOutputMemory, kUpscaleOutputFormat, kUpscaleOutputUsage };
            p.upscaleHistory = p.upscaler == VK8_UPSCALER_DLSS ? DlssDispatch(cmd, in, output) : FsrDispatch(cmd, in, output);
            if (!p.upscaleHistory) p.upscaleFrame = false;   // (the screen shows the plain scene this frame)
        }
        // Frame generation's inputs for this frame (the serial it gets when submitted).
        if (p.fgFrame && FgActive()) p.fgPrepared = FgPrepare(cmd, in, g.frameSerial + 1);
        if (p.fgFrame && DlssgActive()) p.fgPrepared = true;   // (tagged with SlFrameInputs)
    } else {
        p.upscaleFrame = false;
        p.fgFrame = false;
    }
    ImageBarrier(cmd, g.depthImage, DepthAspect(), 0, 1, 1,
                 depthLayout, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

    if (p.upscaleFrame) {
        p.historyValid = false;   // the TAA history was not kept up
        return true;
    }
    p.upscaleHistory    = false;
    p.shown         = cur;
    p.current       = 1 - cur;
    p.historyValid  = true;
    p.historySerial = g.frameSerial + 1;   // the serial this frame gets when submitted
    return true;
}

// (R10.4) The outlines' image (window-sized, the blurred marks in its top left) and the sets reading it and the
// stencil; made again when the window's size changes.
bool EnsureOutlineTarget()
{
    if (p.outlineImage != VK_NULL_HANDLE && p.outlineExtent.width == g.extent.width &&
        p.outlineExtent.height == g.extent.height && p.outlineStencil == g.stencilSampleView) {
        return true;
    }
    // The sets may still be in use by the previous frame.
    if (g.frameSerial) WaitFrame(g.frameSerial, 2000000000ull);
    if (p.outlineExtent.width != g.extent.width || p.outlineExtent.height != g.extent.height || p.outlineImage == VK_NULL_HANDLE) {
        DestroyTarget(p.outlineImage, p.outlineView, p.outlineMemory);
        p.outlineExtent = { 0, 0 };
        if (!CreateTarget(kOutlineFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                          p.outlineImage, p.outlineView, p.outlineMemory)) {
            SetError("post: creating the outlines' image (%ux%u) failed", g.extent.width, g.extent.height);
            return false;
        }
        p.outlineExtent = g.extent;
    }
    VkDescriptorImageInfo infos[3];
    VkWriteDescriptorSet  writes[3];
    WriteImage(p.outlineBlurSet, 0, g.stencilSampleView, p.nearest, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, infos[0], writes[0]);
    WriteImage(p.outlineSet, 0, p.outlineView, p.linear, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, infos[1], writes[1]);
    WriteImage(p.outlineSet, 1, g.stencilSampleView, p.nearest, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, infos[2], writes[2]);
    g_api.UpdateDescriptorSets(g.device, 3, writes, 0, nullptr);
    p.outlineStencil = g.stencilSampleView;
    return true;
}

bool IsSrgb(VkFormat f)
{
    return f == VK_FORMAT_B8G8R8A8_SRGB || f == VK_FORMAT_R8G8B8A8_SRGB || f == VK_FORMAT_A8B8G8R8_SRGB_PACK32;
}

// --- the scene's grade (R10.5) -------------------------------------------------------
// A colour image of its own size (single sample, one level).
bool CreateSizedTarget(VkFormat format, VkImageUsageFlags usage, VkExtent2D extent, VkImage& image, VkImageView& view,
                       VkDeviceMemory& memory)
{
    VkImageCreateInfo ici = {};
    ici.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType     = VK_IMAGE_TYPE_2D;
    ici.format        = format;
    ici.extent        = { extent.width, extent.height, 1 };
    ici.mipLevels     = 1;
    ici.arrayLayers   = 1;
    ici.samples       = VK_SAMPLE_COUNT_1_BIT;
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
        DestroyTarget(image, view, memory);
        return false;
    }
    VkImageViewCreateInfo vci = {};
    vci.sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image    = image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format   = format;
    vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vci.subresourceRange.levelCount = 1;
    vci.subresourceRange.layerCount = 1;
    if (g_api.CreateImageView(g.device, &vci, nullptr, &view) != VK_SUCCESS) {
        view = VK_NULL_HANDLE;
        DestroyTarget(image, view, memory);
        return false;
    }
    return true;
}

void DestroyGradeTargets()
{
    for (int i = 0; i < PostState::kBloomCount; ++i) {
        DestroyTarget(p.bloom[i], p.bloomView[i], p.bloomMemory[i]);
        p.bloomExtent[i] = { 0, 0 };
    }
    DestroyTarget(p.gradeSource, p.gradeSourceView, p.gradeSourceMemory);
    p.gradeWindow = p.gradeScene = { 0, 0 };
    p.gradeFormat  = VK_FORMAT_UNDEFINED;
    p.gradeLutView = VK_NULL_HANDLE;
}

bool InitGrade()
{
    if (p.gradeLayout != VK_NULL_HANDLE) return true;
    if (p.gradeFailed) return false;
    p.gradeFailed = true;   // until everything below succeeded
    if (!CreateModule(kVk8_post_bloom_down_frag, sizeof(kVk8_post_bloom_down_frag), &p.bloomDownFrag) ||
        !CreateModule(kVk8_post_bloom_blur_frag, sizeof(kVk8_post_bloom_blur_frag), &p.bloomBlurFrag) ||
        !CreateModule(kVk8_post_bloom_add_frag, sizeof(kVk8_post_bloom_add_frag), &p.bloomAddFrag) ||
        !CreateModule(kVk8_post_grade_frag, sizeof(kVk8_post_grade_frag), &p.gradeFrag)) {
        SetError("post: the grade's shader modules failed");
        return false;
    }
    if (!CreateSetLayout(3, &p.set3Layout) || !CreateLayout(p.set3Layout, 64, &p.gradeLayout)) {
        SetError("post: the grade's layouts failed");
        p.gradeLayout = VK_NULL_HANDLE;
        return false;
    }
    // Sets: each bloom image and the copy (one image each), two sums (two), the grade (three).
    const unsigned singles = PostState::kBloomCount + 1;
    VkDescriptorPoolSize size = {};
    size.type            = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    size.descriptorCount = singles + 2 * 2 + 3;
    VkDescriptorPoolCreateInfo dpci = {};
    dpci.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpci.maxSets       = singles + 2 + 1;
    dpci.poolSizeCount = 1;
    dpci.pPoolSizes    = &size;
    if (g_api.CreateDescriptorPool(g.device, &dpci, nullptr, &p.gradePool) != VK_SUCCESS) {
        SetError("post: the grade's descriptor pool failed");
        p.gradePool = VK_NULL_HANDLE;
        g_api.DestroyPipelineLayout(g.device, p.gradeLayout, nullptr);
        p.gradeLayout = VK_NULL_HANDLE;
        return false;
    }
    VkDescriptorSetLayout layouts[PostState::kBloomCount + 4];
    for (unsigned i = 0; i < singles; ++i) layouts[i] = p.setLayout;
    layouts[singles] = layouts[singles + 1] = p.set2Layout;
    layouts[singles + 2] = p.set3Layout;
    VkDescriptorSet sets[PostState::kBloomCount + 4] = {};
    VkDescriptorSetAllocateInfo dsai = {};
    dsai.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsai.descriptorPool     = p.gradePool;
    dsai.descriptorSetCount = singles + 3;
    dsai.pSetLayouts        = layouts;
    if (g_api.AllocateDescriptorSets(g.device, &dsai, sets) != VK_SUCCESS) {
        SetError("post: the grade's descriptor sets failed");
        g_api.DestroyPipelineLayout(g.device, p.gradeLayout, nullptr);
        p.gradeLayout = VK_NULL_HANDLE;
        return false;
    }
    for (int i = 0; i < PostState::kBloomCount; ++i) p.bloomSet[i] = sets[i];
    p.gradeSourceSet = sets[PostState::kBloomCount];
    p.bloomAddSet[0] = sets[singles];
    p.bloomAddSet[1] = sets[singles + 1];
    p.gradeSet       = sets[singles + 2];
    p.gradeFailed = false;
    return true;
}

// The bloom's images for this scene size and the copy of the scene for the window's; the sets reading them.
bool EnsureGradeTargets(VkCommandBuffer cmd, VkExtent2D scene)
{
    if (p.gradeSource != VK_NULL_HANDLE && p.gradeWindow.width == g.extent.width && p.gradeWindow.height == g.extent.height &&
        p.gradeScene.width == scene.width && p.gradeScene.height == scene.height && p.gradeFormat == g.sceneFormat) {
        return true;
    }
    if (g.frameSerial) WaitFrame(g.frameSerial, 2000000000ull);   // (the sets may be in use)
    DestroyGradeTargets();
    VkExtent2D e[PostState::kBloomCount];
    e[0].width  = std::max(1u, std::min(kBloomWidth, scene.width));
    e[0].height = std::max(1u, (uint32_t)((float)e[0].width * (float)scene.height / (float)scene.width + 0.5f));
    e[2] = { std::max(1u, e[0].width / 4), std::max(1u, e[0].height / 4) };
    e[4] = { std::max(1u, e[2].width / 4), std::max(1u, e[2].height / 4) };
    e[1] = e[0]; e[3] = e[2]; e[5] = e[4];
    for (int i = 0; i < PostState::kBloomCount; ++i) {
        if (!CreateSizedTarget(kBloomFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, e[i],
                               p.bloom[i], p.bloomView[i], p.bloomMemory[i])) {
            SetError("post: creating the bloom's images failed");
            DestroyGradeTargets();
            return false;
        }
        p.bloomExtent[i] = e[i];
    }
    if (!CreateTarget(g.sceneFormat, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                      p.gradeSource, p.gradeSourceView, p.gradeSourceMemory)) {
        SetError("post: creating the grade's copy of the scene failed");
        DestroyGradeTargets();
        return false;
    }
    // all readable from now on (contents undefined until written)
    for (int i = 0; i < PostState::kBloomCount; ++i) {
        ImageBarrier(cmd, p.bloom[i], VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                     VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
    ImageBarrier(cmd, p.gradeSource, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    VkDescriptorImageInfo infos[16];
    VkWriteDescriptorSet  writes[16];
    unsigned n = 0;
    const VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    for (int i = 0; i < PostState::kBloomCount; ++i, ++n)
        WriteImage(p.bloomSet[i], 0, p.bloomView[i], p.linear, ro, infos[n], writes[n]);
    WriteImage(p.gradeSourceSet, 0, p.gradeSourceView, p.linear, ro, infos[n], writes[n]); ++n;
    WriteImage(p.bloomAddSet[0], 0, p.bloomView[PostState::kBloomM0], p.nearest, ro, infos[n], writes[n]); ++n;
    WriteImage(p.bloomAddSet[0], 1, p.bloomView[PostState::kBloomL0], p.linear, ro, infos[n], writes[n]); ++n;
    WriteImage(p.bloomAddSet[1], 0, p.bloomView[PostState::kBloomH0], p.nearest, ro, infos[n], writes[n]); ++n;
    WriteImage(p.bloomAddSet[1], 1, p.bloomView[PostState::kBloomM1], p.linear, ro, infos[n], writes[n]); ++n;
    WriteImage(p.gradeSet, 0, p.gradeSourceView, p.nearest, ro, infos[n], writes[n]); ++n;
    WriteImage(p.gradeSet, 1, p.bloomView[PostState::kBloomH1], p.linear, ro, infos[n], writes[n]); ++n;
    WriteImage(p.gradeSet, 2, p.gradeSourceView, p.linear, ro, infos[n], writes[n]); ++n;   // (no table yet)
    g_api.UpdateDescriptorSets(g.device, n, writes, 0, nullptr);
    p.gradeLutView = p.gradeSourceView;
    p.gradeWindow  = g.extent;
    p.gradeScene   = scene;
    p.gradeFormat  = g.sceneFormat;
    Trace("  grade: bloom %ux%u, %ux%u, %ux%u for a scene of %ux%u", e[0].width, e[0].height, e[2].width, e[2].height,
          e[4].width, e[4].height, scene.width, scene.height);
    return true;
}

// One bloom pass: from the image the set reads into bloom image `to` (all of it).
void BloomPass(VkCommandBuffer cmd, VkPipeline pipeline, VkPipelineLayout layout, VkDescriptorSet set, int to,
               const float push[8])
{
    RecordPass(cmd, p.bloom[to], p.bloomView[to], pipeline, layout, set, push, 32, p.bloomExtent[to]);
}

} // namespace

// (R10.4) The scene's rendering scope has ended and the stencil holds the outlines' marks (VK8_SetOutlines): the
// marks blurred into the outlines' image, that blended over the scene image outside them (post_outline_blur.frag,
// post_outline.frag).  Before the anti-aliasing passes, which take the scene with its outlines.
void vk8::PostOutlines(VkCommandBuffer cmd)
{
    if (!g.outlineMarks || g.depthFormat == VK_FORMAT_D32_SFLOAT || g.stencilSampleView == VK_NULL_HANDLE || !InitPost())
        return;
    if (!EnsureOutlineTarget()) return;
    if (p.outlineBlurPipeline == VK_NULL_HANDLE)
        p.outlineBlurPipeline = CreatePostPipeline(p.outlineBlurFrag, p.layout, kOutlineFormat, false);
    if (p.outlinePipeline == VK_NULL_HANDLE)
        p.outlinePipeline = CreatePostPipeline(p.outlineFrag, p.layout2, g.sceneFormat, false, true);
    if (p.outlineBlurPipeline == VK_NULL_HANDLE || p.outlinePipeline == VK_NULL_HANDLE) return;

    const VkExtent2D scene = g.frameScaled ? g.renderExtent : g.extent;
    // the blurred image's part (in window pixels, whatever the render scale)
    const float k = (float)g.extent.height / kOutlineHeight;
    const float scale = std::max(1.5f, kOutlineScale * k), distance = std::max(1.5f, kOutlineDistance * k);
    VkExtent2D area;
    area.width  = std::max(1u, std::min(g.extent.width, (uint32_t)std::ceil((float)g.extent.width / scale)));
    area.height = std::max(1u, std::min(g.extent.height, (uint32_t)std::ceil((float)g.extent.height / scale)));
    const float rs = (float)scene.width / (float)g.extent.width;
    if (!p.outlineTraced) {
        p.outlineTraced = true;
        Trace("  outlines: marks 0x%02x, scene %ux%u, blurred %ux%u, samples %.2f px away", g.outlineMarks, scene.width,
              scene.height, area.width, area.height, distance);
    }

    // the stencil read by both passes
    const VkImageAspectFlags depthAspect = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
    ImageBarrier(cmd, g.depthImage, depthAspect, 0, 1, 1,
                 VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    // 1. the marks blurred
    float blur[8] = {};
    blur[0] = (float)scene.width / (float)area.width;
    blur[1] = (float)scene.height / (float)area.height;
    blur[2] = (float)scene.width;
    blur[3] = (float)scene.height;
    blur[4] = distance * rs;
    blur[5] = kOutlineStrength;
    RecordPass(cmd, p.outlineImage, p.outlineView, p.outlineBlurPipeline, p.layout, p.outlineBlurSet, blur, sizeof(blur), area);

    // 2. over the scene image, which the scene's scope has just written
    ImageBarrier(cmd, g.sceneImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo color = {};
    color.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color.imageView   = g.sceneView;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp      = VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri = {};
    ri.sType                = VK_STRUCTURE_TYPE_RENDERING_INFO;
    ri.renderArea.extent    = scene;
    ri.layerCount           = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments    = &color;
    g_api.CmdBeginRendering(cmd, &ri);
    g_api.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p.outlinePipeline);
    g_api.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p.layout2, 0, 1, &p.outlineSet, 0, nullptr);
    VkViewport vp = {};
    vp.width = (float)scene.width; vp.height = (float)scene.height; vp.maxDepth = 1.0f;
    g_api.CmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D sc = {};
    sc.extent = scene;
    g_api.CmdSetScissor(cmd, 0, 1, &sc);
    float over[8] = {};
    over[0] = (float)area.width / (float)scene.width;
    over[1] = (float)area.height / (float)scene.height;
    over[2] = 1.0f / (float)p.outlineExtent.width;
    over[3] = 1.0f / (float)p.outlineExtent.height;
    over[4] = (float)area.width;
    over[5] = (float)area.height;
    over[6] = IsSrgb(g.sceneFormat) || SceneLinearFrame() ? 0.0f : 1.0f;   // (R11: a frame drawn in linear colours)
    g_api.CmdPushConstants(cmd, p.layout2, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(over), over);
    g_api.CmdDraw(cmd, 3, 1, 0, 0);
    g_api.CmdEndRendering(cmd);
    g.boundPipeline = VK_NULL_HANDLE;
    g.boundSet      = VK_NULL_HANDLE;

    // the depth buffer back as the passes after this take it (temporal AA, the interface's scope)
    ImageBarrier(cmd, g.depthImage, depthAspect, 0, 1, 1,
                 VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
}

// (CustomSageEngine) VK8_CopySceneDepth: whether the depth buffer can be copied into `dst` (its pipeline and set made; outside a
// frame's commands), then the copy itself, outside any rendering scope: the rectangle of the depth buffer at (x, y),
// width x height pixels, into the top left of `dst` (z / w, as the depth buffer holds it). The depth buffer is a depth
// attachment before and after; `dst` rests in SHADER_READ_ONLY_OPTIMAL as render targets do.
bool vk8::PostDepthCopyReady(const Texture& dst)
{
    if (g.depthSampleView == VK_NULL_HANDLE || dst.format != VK_FORMAT_R32_SFLOAT || !InitPost()) return false;
    if (p.depthCopyPipeline == VK_NULL_HANDLE)
        p.depthCopyPipeline = CreatePostPipeline(p.depthCopyFrag, p.layout, VK_FORMAT_R32_SFLOAT, false);
    if (p.depthCopyPipeline == VK_NULL_HANDLE) return false;
    if (p.depthCopyBound != g.depthSampleView) {
        // (the depth buffer was made again: the set may still be in use by the last frame)
        if (g.frameSerial) WaitFrame(g.frameSerial, 2000000000ull);
        VkDescriptorImageInfo ii;
        VkWriteDescriptorSet  w;
        WriteImage(p.depthCopySet, 0, g.depthSampleView, p.nearest, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, ii, w);
        g_api.UpdateDescriptorSets(g.device, 1, &w, 0, nullptr);
        p.depthCopyBound = g.depthSampleView;
    }
    return true;
}

void vk8::PostCopyDepth(VkCommandBuffer cmd, const Texture& dst, int x, int y, unsigned width, unsigned height)
{
    const VkImageAspectFlags depthAspect = VK_IMAGE_ASPECT_DEPTH_BIT |
        (DepthHasStencil() ? (VkImageAspectFlags)VK_IMAGE_ASPECT_STENCIL_BIT : 0u);
    ImageBarrier(cmd, g.depthImage, depthAspect, 0, 1, 1,
                 VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    VkExtent2D area;
    area.width  = std::max(1u, std::min(width, dst.width));
    area.height = std::max(1u, std::min(height, dst.height));
    const int32_t push[8] = { x, y, (int32_t)area.width, (int32_t)area.height };
    RecordPass(cmd, dst.image, dst.view, p.depthCopyPipeline, p.layout, p.depthCopySet, push, sizeof(push), area);
    ImageBarrier(cmd, g.depthImage, depthAspect, 0, 1, 1,
                 VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
}

// (R10.5) The scene's grade (VK8_SetSceneGrade): the bloom from a copy of the scene, then the scene image written
// again from the copy -- linear, plus the bloom, Red Alert 3's resolve curve, the lookup table.
void vk8::PostGrade(VkCommandBuffer cmd)
{
    if (!g.gradeFrame || !InitPost() || !InitGrade()) return;
    const VkExtent2D scene = g.frameScaled ? g.renderExtent : g.extent;
    if (!EnsureGradeTargets(cmd, scene)) return;
    // the lookup table (any texture of the device: an RA3 asset made into one by the caller)
    Texture* lut = g.grade.lut && g.grade.lutSize >= 2 ? SampledTexture(TextureFromHandle(g.grade.lut)) : nullptr;
    if (lut && lut->height != lut->width * lut->width) lut = nullptr;
    const VkImageView lutView = lut ? lut->view : p.gradeSourceView;
    if (lutView != p.gradeLutView) {
        if (g.frameSerial) WaitFrame(g.frameSerial, 2000000000ull);
        VkDescriptorImageInfo ii;
        VkWriteDescriptorSet w;
        WriteImage(p.gradeSet, 2, lutView, p.linear, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, ii, w);
        g_api.UpdateDescriptorSets(g.device, 1, &w, 0, nullptr);
        p.gradeLutView = lutView;
    }
    if (p.bloomDownPipeline == VK_NULL_HANDLE) p.bloomDownPipeline = CreatePostPipeline(p.bloomDownFrag, p.layout, kBloomFormat, false);
    if (p.bloomBlurPipeline == VK_NULL_HANDLE) p.bloomBlurPipeline = CreatePostPipeline(p.bloomBlurFrag, p.layout, kBloomFormat, false);
    if (p.bloomAddPipeline == VK_NULL_HANDLE) p.bloomAddPipeline = CreatePostPipeline(p.bloomAddFrag, p.layout2, kBloomFormat, false);
    if (p.gradePipeline == VK_NULL_HANDLE) p.gradePipeline = CreatePostPipeline(p.gradeFrag, p.gradeLayout, g.sceneFormat, false);
    if (!p.bloomDownPipeline || !p.bloomBlurPipeline || !p.bloomAddPipeline || !p.gradePipeline) return;
    const bool srgb = IsSrgb(g.sceneFormat);
    // (R11) the scene's colours are linear: an sRGB image decodes them, a frame drawn in linear colours (VK8_SetHdrScene)
    const bool linear = srgb || SceneLinearFrame();
    const bool bloom = g.grade.bloomIntensity > 0.0f;
    if (!p.gradeTraced) {
        p.gradeTraced = true;
        Trace("  grade: exposure %.2f, bloom %.2f, lookup table %s (%u) at %.2f, curve %u", g.grade.exposure, g.grade.bloomIntensity,
              lut ? "yes" : "no", g.grade.lutSize, g.grade.lutBlend, g.grade.curve);
    }

    // the scene copied (its part of the image)
    ImageBarrier(cmd, g.sceneImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    ImageBarrier(cmd, p.gradeSource, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageCopy region = {};
    region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.srcSubresource.layerCount = 1;
    region.dstSubresource = region.srcSubresource;
    region.extent = { scene.width, scene.height, 1 };
    g_api.CmdCopyImage(cmd, g.sceneImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       p.gradeSource, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    ImageBarrier(cmd, p.gradeSource, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    ImageBarrier(cmd, g.sceneImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

    using S = PostState;
    if (bloom) {
        auto down = [&](VkDescriptorSet set, VkExtent2D from, VkExtent2D fromImage, int to, float halfKernel, float mode) {
            const VkExtent2D t = p.bloomExtent[to];
            const float push[8] = { (float)from.width / (float)t.width, (float)from.height / (float)t.height,
                                    1.0f / (float)fromImage.width, 1.0f / (float)fromImage.height,
                                    halfKernel, mode, (float)from.width, (float)from.height };
            BloomPass(cmd, p.bloomDownPipeline, p.layout, set, to, push);
        };
        auto blur = [&](int from, int to, bool vertical) {
            const VkExtent2D e = p.bloomExtent[from];
            const float push[8] = { 1.0f, 1.0f, 1.0f / (float)e.width, 1.0f / (float)e.height,
                                    vertical ? 0.0f : 1.0f, vertical ? 1.0f : 0.0f, (float)e.width, (float)e.height };
            BloomPass(cmd, p.bloomBlurPipeline, p.layout, p.bloomSet[from], to, push);
        };
        auto add = [&](int sum, int level, int smaller, int to) {
            const VkExtent2D a = p.bloomExtent[level], b = p.bloomExtent[smaller];
            const float push[8] = { (float)b.width / (float)a.width, (float)b.height / (float)a.height,
                                    1.0f / (float)b.width, 1.0f / (float)b.height, (float)b.width, (float)b.height, 0, 0 };
            BloomPass(cmd, p.bloomAddPipeline, p.layout2, p.bloomAddSet[sum], to, push);
        };
        // the bright parts at the largest size: a box over as many scene pixels as one of its pixels covers
        // (Red Alert 3's DownsampleInitial: half the kernel 1..5)
        const float ratio = (float)scene.width / (float)p.bloomExtent[S::kBloomH0].width;
        const float halfKernel = (float)(std::max(0, std::min(4, (int)(ratio / 2.0f - 0.5f))) + 1);
        down(p.gradeSourceSet, scene, g.extent, S::kBloomH0, halfKernel, linear ? 2.0f : 1.0f);
        down(p.bloomSet[S::kBloomH0], p.bloomExtent[S::kBloomH0], p.bloomExtent[S::kBloomH0], S::kBloomM0, 2.0f, 0.0f);
        down(p.bloomSet[S::kBloomM0], p.bloomExtent[S::kBloomM0], p.bloomExtent[S::kBloomM0], S::kBloomL0, 2.0f, 0.0f);
        blur(S::kBloomL0, S::kBloomL1, false);
        blur(S::kBloomL1, S::kBloomL0, true);
        add(0, S::kBloomM0, S::kBloomL0, S::kBloomM1);
        blur(S::kBloomM1, S::kBloomM0, false);
        blur(S::kBloomM0, S::kBloomM1, true);
        add(1, S::kBloomH0, S::kBloomM1, S::kBloomH1);
        blur(S::kBloomH1, S::kBloomH0, false);
        blur(S::kBloomH0, S::kBloomH1, true);
    }

    // the scene image written again
    VkRenderingAttachmentInfo color = {};
    color.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color.imageView   = g.sceneView;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp      = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri = {};
    ri.sType                = VK_STRUCTURE_TYPE_RENDERING_INFO;
    ri.renderArea.extent    = scene;
    ri.layerCount           = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments    = &color;
    g_api.CmdBeginRendering(cmd, &ri);
    g_api.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p.gradePipeline);
    g_api.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p.gradeLayout, 0, 1, &p.gradeSet, 0, nullptr);
    VkViewport vp = {};
    vp.width = (float)scene.width; vp.height = (float)scene.height; vp.maxDepth = 1.0f;
    g_api.CmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D sc = {};
    sc.extent = scene;
    g_api.CmdSetScissor(cmd, 0, 1, &sc);
    const VkExtent2D h = p.bloomExtent[S::kBloomH1];
    const float push[16] = {
        (float)h.width / (float)scene.width, (float)h.height / (float)scene.height, 1.0f / (float)h.width, 1.0f / (float)h.height,
        (float)h.width, (float)h.height, bloom ? g.grade.bloomIntensity : 0.0f, g.grade.exposure > 0.0f ? g.grade.exposure : 1.0f,
        lut ? (float)g.grade.lutSize : 0.0f, std::max(0.0f, std::min(1.0f, g.grade.lutBlend)), (float)std::min(2u, g.grade.curve), 0.0f,
        linear ? 0.0f : 1.0f, srgb ? 1.0f : 0.0f, 0.0f, 0.0f };
    g_api.CmdPushConstants(cmd, p.gradeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), push);
    g_api.CmdDraw(cmd, 3, 1, 0, 0);
    g_api.CmdEndRendering(cmd);
    g.boundPipeline = VK_NULL_HANDLE;
    g.boundSet      = VK_NULL_HANDLE;
}

// Frame start (command buffer begun, scene rendering not yet): temporal AA
// targets and this frame's jitter.
void vk8::PostBeginFrame(VkCommandBuffer cmd)
{
    p.taaFrame = false;
    p.smaaFrame = false;
    p.velocityFrame = false;
    p.velocityShown = false;
    const bool wasUpscaled = p.upscaleFrame;
    const VK8_Upscaler wasUpscaler = p.upscaler;
    p.upscaleFrame = false;
    p.fgFrame = false;
    p.fgPrepared = false;
    if (g.streamline) SlBeginFrame();   // Streamline counts frames whatever the upscaler
    {
        LARGE_INTEGER now, freq;
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&freq);
        if (p.lastFrameStart.QuadPart != 0 && freq.QuadPart > 0)
            p.frameMs = (float)((double)(now.QuadPart - p.lastFrameStart.QuadPart) * 1000.0 / (double)freq.QuadPart);
        p.lastFrameStart = now;
    }
    g.motionPass = false;
    g.jitter[0] = g.jitter[1] = 0.0f;
    g.frameScaled = false;
    g.renderExtent = g.extent;
    // Give the memory of a mode no longer used back.
    if (g.aaMode != VK8_AA_TAA && p.taaExtent.width != 0) DestroyTaaTargets();
    if (g.aaMode != VK8_AA_SMAA && p.smaaExtent.width != 0) DestroySmaaTargets();
    if (g.aaMode == VK8_AA_SMAA) {
        if (InitPost() && EnsureSmaaTargets()) {
            p.smaaFrame = true;
        } else {
            g.aaMode = VK8_AA_FXAA;
        }
        return;
    }
    if (g.aaMode != VK8_AA_TAA) return;
    if (g.depthSampleView == VK_NULL_HANDLE || !InitPost()) {
        Trace("  temporal AA unavailable (depth buffer cannot be sampled); FXAA instead");
        g.aaMode = VK8_AA_FXAA;
        return;
    }
    if (!EnsureTaaTargets(cmd)) {
        g.aaMode = VK8_AA_FXAA;
        return;
    }
    if (VelocityWanted()) {
        if (EnsureVelocityTarget(cmd)) {
            p.velocityFrame = true;
            p.velocityShown = Tuning().mvDebug > 0.5f;
        }
    } else if (p.velocityExtent.width != 0) {
        DestroyVelocityTarget();
    }
    // FSR or DLSS in place of the TAA pass (they need the motion vectors).
    const VK8_Upscaler wanted = (VK8_Upscaler)VK8_GetUpscaler();
    if (p.velocityFrame &&
        ((wanted == VK8_UPSCALER_FSR && FsrPrepare()) || (wanted == VK8_UPSCALER_DLSS && DlssAvailable())) &&
        EnsureUpscaleOutput(cmd)) {
        p.upscaleFrame = true;
        p.upscaler = wanted;
    } else {
        if (p.upscaleExtent.width != 0) DestroyUpscaleOutput();
        p.upscaler = VK8_UPSCALER_TAAU;
    }
    if (p.upscaleFrame != wasUpscaled || p.upscaler != wasUpscaler) p.upscaleHistory = false;
    // Frame generation's inputs (depth, motion vectors) and the hudless copy.
    const bool frameGen = FgActive() || DlssgActive();
    p.fgFrame = frameGen && p.velocityFrame && EnsureHudless();
    if (!frameGen && p.hudless != VK_NULL_HANDLE) DestroyHudless();
    p.taaFrame = true;
    g.motionPass = g.enabledFeatures.independentBlend == VK_TRUE;
    // Render scale: the scene is drawn smaller and the TAA pass brings it up.
    if (g.renderScale < 0.999f) {
        g.renderExtent.width  = std::max(1u, (uint32_t)((float)g.extent.width * g.renderScale + 0.5f));
        g.renderExtent.height = std::max(1u, (uint32_t)((float)g.extent.height * g.renderScale + 0.5f));
        g.frameScaled = g.renderExtent.width < g.extent.width || g.renderExtent.height < g.extent.height;
        if (!g.frameScaled) g.renderExtent = g.extent;
    }
    // DLSS picks its mode from the scale and keeps the size inside the mode's range.
    if (p.upscaleFrame && p.upscaler == VK8_UPSCALER_DLSS) {
        VkExtent2D render = g.renderExtent;
        if (DlssPrepare(g.extent, g.renderScale, &render)) {
            g.renderExtent = render;
            g.frameScaled  = render.width < g.extent.width || render.height < g.extent.height;
            if (!g.frameScaled) g.renderExtent = g.extent;
        } else {
            p.upscaleFrame = false;   // TAA this frame, TAAU from now on (DLSS is off)
            p.upscaler = VK8_UPSCALER_TAAU;
            p.upscaleHistory = false;
        }
    }
    // Every window pixel should be met by samples over a cycle: the smaller the
    // scene, the more jitter positions (8 per scene pixel's area).
    unsigned phases = kJitterPhases;
    if (g.frameScaled) {
        const float area = ((float)g.renderExtent.width / (float)g.extent.width) *
                           ((float)g.renderExtent.height / (float)g.extent.height);
        phases = std::min(64u, (unsigned)std::ceil((float)kJitterPhases / area));
    }
    const unsigned phase = 1 + (p.jitterIndex++ % phases);
    g.jitter[0] = Halton(phase, 2) - 0.5f;
    g.jitter[1] = Halton(phase, 3) - 0.5f;
    if (p.upscaleFrame) {
        // FSR's own jitter sequence for this render / window size.
        const int fsrPhases = FsrJitterPhases(g.renderExtent.width, g.extent.width);
        float x = 0.0f, y = 0.0f;
        if (fsrPhases > 0 && FsrJitterOffset((int)(p.fsrJitterIndex++ % (unsigned)fsrPhases), fsrPhases, &x, &y)) {
            g.jitter[0] = x;
            g.jitter[1] = y;
        }
    }
}

// The scene's rendering scope has ended.  Records the temporal AA pass when it
// runs; returns whether a full-screen pass (RecordPostProcess) is to put the
// result on the swapchain image instead of the plain copy.
bool vk8::PostSceneEnded(VkCommandBuffer cmd)
{
    p.mode = kPostNone;
    if (p.taaFrame) p.mode = kPostTaa;
    else if (p.smaaFrame) p.mode = kPostSmaa;
    else if (g.aaMode == VK8_AA_FXAA && InitPost()) p.mode = kPostFxaa;

    if (p.mode != kPostNone) {
        // The scene image is sampled from here on.
        ImageBarrier(cmd, g.sceneImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        if (g.motionPass) {
            ImageBarrier(cmd, g.motionImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                         VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                         VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        }
        if (p.mode == kPostTaa && !RecordTaa(cmd)) p.mode = kPostCopy;
        if (p.mode == kPostSmaa && !RecordSmaa(cmd)) p.mode = kPostCopy;
    }

    // This frame's camera is the next frame's previous one.
    p.previous = p.camera;
    p.camera.valid = false;
    return p.mode != kPostNone;
}

// Inside the swapchain rendering scope: the full-screen pass that writes every pixel.
void vk8::RecordPostProcess(VkCommandBuffer cmd)
{
    VkPipeline*     pipeline = nullptr;
    VkShaderModule  fragment = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    float           push[8] = {};
    uint32_t        pushBytes = 0;
    VkPipelineLayout layout = p.layout;
    if (p.mode == kPostSmaa) {
        pipeline = &p.smaaBlendPipeline;
        fragment = p.smaaBlend;
        set      = p.smaaBlendSet;
        layout   = p.layout2;
        push[0]  = 1.0f / (float)g.extent.width;
        push[1]  = 1.0f / (float)g.extent.height;
        pushBytes = 16;
    } else if (p.mode == kPostFxaa) {
        BindSceneView();
        pipeline = &p.fxaaPipeline;
        fragment = p.fxaa;
        set      = p.sceneSet;
        FxaaParams params = {};
        params.rcpFrame[0]      = 1.0f / (float)g.extent.width;
        params.rcpFrame[1]      = 1.0f / (float)g.extent.height;
        params.subpixel         = 0.75f;
        params.edgeThreshold    = 0.166f;
        params.edgeThresholdMin = 0.0833f;
        std::memcpy(push, &params, sizeof(params));
        pushBytes = sizeof(params);
    } else if (p.mode == kPostTaa && p.velocityShown) {
        // debug: the full motion vectors instead of the picture
        pipeline = &p.velocityViewPipeline;
        fragment = p.velocityViewFrag;
        set      = p.velocityViewSet;
        layout   = p.layout2;
        const VkExtent2D scene = g.frameScaled ? g.renderExtent : g.extent;
        push[0]  = (float)scene.width / (float)g.extent.width;
        push[1]  = (float)scene.height / (float)g.extent.height;
        push[2]  = (float)g.extent.width;
        push[3]  = (float)g.extent.height;
        pushBytes = 16;
    } else if (p.mode == kPostTaa || p.mode == kPostCopy) {
        pipeline = &p.resolvePipeline;
        fragment = p.resolve;
        if (p.mode == kPostTaa && p.upscaleFrame) {
            set = p.upscaleSet;
            // FSR sharpened already; DLSS does not sharpen.
            push[0] = p.upscaler == VK8_UPSCALER_DLSS ? Tuning().dlssSharpen : 0.0f;
        } else if (p.mode == kPostTaa) {
            set = p.resolveSet[p.shown];
            push[0] = Tuning().sharpen;
            // Render scale: sharpen more the smaller the scene was drawn.
            if (g.frameScaled) push[0] = std::min(1.0f, push[0] + (1.0f - (float)g.renderExtent.width / (float)g.extent.width));
        } else {
            BindSceneView();
            set = p.sceneSet;
        }
        pushBytes = sizeof(ResolveParams);
    } else {
        return;
    }
    if (*pipeline == VK_NULL_HANDLE) *pipeline = CreatePostPipeline(fragment, layout, g.swapchainFormat, true);
    if (*pipeline == VK_NULL_HANDLE) return;
    static bool s_tracedView = false;
    if (p.velocityShown && !s_tracedView) {
        s_tracedView = true;
        Trace("  showing the motion vectors (VK8_MV_DEBUG)");
    }

    g_api.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, *pipeline);
    g_api.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
    VkViewport vp = {};
    vp.width = (float)g.extent.width; vp.height = (float)g.extent.height; vp.maxDepth = 1.0f;
    g_api.CmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D sc = {};
    sc.extent = g.extent;
    g_api.CmdSetScissor(cmd, 0, 1, &sc);
    g_api.CmdPushConstants(cmd, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, pushBytes, push);
    g_api.CmdDraw(cmd, 3, 1, 0, 0);

    // The fixed-function draws that follow bind their own pipeline and set.
    g.boundPipeline = VK_NULL_HANDLE;
    g.boundSet      = VK_NULL_HANDLE;
}

void vk8::DestroyPostPipelines()
{
    if (g.device == VK_NULL_HANDLE || !g_api.DestroyPipeline) return;
    VkPipeline* all[] = { &p.fxaaPipeline, &p.resolvePipeline, &p.taaPipeline,
                          &p.smaaEdgePipeline, &p.smaaWeightPipeline, &p.smaaBlendPipeline,
                          &p.velocityPipeline, &p.velocityViewPipeline, &p.outlineBlurPipeline, &p.outlinePipeline,
                          &p.bloomDownPipeline, &p.bloomBlurPipeline, &p.bloomAddPipeline, &p.gradePipeline,
                          &p.depthCopyPipeline };
    for (VkPipeline* pl : all) {
        if (*pl != VK_NULL_HANDLE) { g_api.DestroyPipeline(g.device, *pl, nullptr); *pl = VK_NULL_HANDLE; }
    }
}

// The swapchain-sized images (resize, shutdown).  Called with no frame on the GPU.
void vk8::DestroyPostTargets()
{
    if (g.device == VK_NULL_HANDLE) return;
    DestroyTaaTargets();
    DestroySmaaTargets();
    DestroyUpscaleOutput();
    FsrDestroy();
    DlssRelease();
    DestroyHudless();
    DestroyTarget(p.outlineImage, p.outlineView, p.outlineMemory);
    p.outlineExtent  = { 0, 0 };
    p.outlineStencil = VK_NULL_HANDLE;   // the depth buffer is recreated too
    DestroyGradeTargets();
    p.boundView = VK_NULL_HANDLE;   // the scene image may be recreated as well
    p.depthCopyBound = VK_NULL_HANDLE;
}

void vk8::DestroyPostResources()
{
    if (g.device == VK_NULL_HANDLE) return;
    DestroyPostPipelines();
    DestroyPostTargets();
    if (p.linear != VK_NULL_HANDLE) g_api.DestroySampler(g.device, p.linear, nullptr);
    if (p.nearest != VK_NULL_HANDLE) g_api.DestroySampler(g.device, p.nearest, nullptr);
    if (p.pool != VK_NULL_HANDLE) g_api.DestroyDescriptorPool(g.device, p.pool, nullptr);
    if (p.layout != VK_NULL_HANDLE) g_api.DestroyPipelineLayout(g.device, p.layout, nullptr);
    if (p.taaLayout != VK_NULL_HANDLE) g_api.DestroyPipelineLayout(g.device, p.taaLayout, nullptr);
    if (p.setLayout != VK_NULL_HANDLE) g_api.DestroyDescriptorSetLayout(g.device, p.setLayout, nullptr);
    if (p.taaSetLayout != VK_NULL_HANDLE) g_api.DestroyDescriptorSetLayout(g.device, p.taaSetLayout, nullptr);
    if (p.layout2 != VK_NULL_HANDLE) g_api.DestroyPipelineLayout(g.device, p.layout2, nullptr);
    if (p.set2Layout != VK_NULL_HANDLE) g_api.DestroyDescriptorSetLayout(g.device, p.set2Layout, nullptr);
    if (p.gradePool != VK_NULL_HANDLE) g_api.DestroyDescriptorPool(g.device, p.gradePool, nullptr);
    if (p.gradeLayout != VK_NULL_HANDLE) g_api.DestroyPipelineLayout(g.device, p.gradeLayout, nullptr);
    if (p.set3Layout != VK_NULL_HANDLE) g_api.DestroyDescriptorSetLayout(g.device, p.set3Layout, nullptr);
    VkShaderModule* modules[] = { &p.vertex, &p.fxaa, &p.taa, &p.resolve, &p.smaaEdges, &p.smaaWeights, &p.smaaBlend,
                                  &p.velocityFrag, &p.velocityViewFrag, &p.outlineBlurFrag, &p.outlineFrag,
                                  &p.bloomDownFrag, &p.bloomBlurFrag, &p.bloomAddFrag, &p.gradeFrag, &p.depthCopyFrag };
    for (VkShaderModule* m : modules) {
        if (*m != VK_NULL_HANDLE) g_api.DestroyShaderModule(g.device, *m, nullptr);
    }
    p = PostState();
}

extern "C" void VK8_SetAntiAliasing(int mode)
{
    g.aaMode = (mode >= VK8_AA_FXAA && mode <= VK8_AA_SMAA) ? mode : VK8_AA_NONE;
}

extern "C" int VK8_GetAntiAliasing(void)
{
    return g.aaMode;
}

extern "C" void VK8_SetRenderScale(float scale)
{
    if (!(scale > 0.0f)) scale = 1.0f;   // (NaN too)
    g.renderScale = std::min(1.0f, std::max(0.33f, scale));
}

extern "C" void VK8_SetUpscaler(int upscaler)
{
    g.upscaler = (upscaler >= VK8_UPSCALER_TAAU && upscaler <= VK8_UPSCALER_DLSS) ? upscaler : VK8_UPSCALER_TAAU;
}

extern "C" int VK8_GetUpscaler(void)
{
    return VK8_UpscalerAvailable(g.upscaler) ? g.upscaler : VK8_UPSCALER_TAAU;
}

extern "C" int VK8_UpscalerAvailable(int upscaler)
{
    switch (upscaler) {
        case VK8_UPSCALER_TAAU: return 1;
        case VK8_UPSCALER_FSR:  return g.depthSampleable && FsrAvailable() ? 1 : 0;
        case VK8_UPSCALER_DLSS: return g.depthSampleable && DlssAvailable() ? 1 : 0;
        default:                return 0;
    }
}

// --- frame generation -------------------------------------------------------------
bool vk8::PostHudlessWanted()
{
    return p.fgPrepared && p.hudless != VK_NULL_HANDLE;
}

void vk8::PostCopyHudless(VkCommandBuffer cmd, VkImage swapImage)
{
    ImageBarrier(cmd, swapImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    // Its last contents were read when the previous frame was presented.
    ImageBarrier(cmd, p.hudless, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageCopy region = {};
    region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.srcSubresource.layerCount = 1;
    region.dstSubresource = region.srcSubresource;
    region.extent = { g.extent.width, g.extent.height, 1 };
    g_api.CmdCopyImage(cmd, swapImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       p.hudless, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    ImageBarrier(cmd, p.hudless, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    ImageBarrier(cmd, swapImage, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1,
                 VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    p.hudlessSerial = g.frameSerial + 1;
    if (DlssgActive()) SlHudless(cmd, p.hudlessImage);
}

const UpscaleImage* vk8::PostHudlessImage(uint64_t serial)
{
    return (p.hudless != VK_NULL_HANDLE && p.hudlessSerial == serial) ? &p.hudlessImage : nullptr;
}

extern "C" void VK8_SetFrameGeneration(int mode)
{
    g.frameGen = (mode >= VK8_FRAMEGEN_OFF && mode <= VK8_FRAMEGEN_DLSS) ? mode : VK8_FRAMEGEN_OFF;
    // Switched on after the swapchain was made: FSR's swapchain at the next frame.
    if (g.ready && g.frameGen == VK8_FRAMEGEN_FSR && !FgSwapchainActive() && FgSwapchainWanted())
        g.swapchainStale = true;
}

extern "C" int VK8_GetFrameGeneration(void)
{
    return FgActive() ? VK8_FRAMEGEN_FSR : DlssgActive() ? VK8_FRAMEGEN_DLSS : VK8_FRAMEGEN_OFF;
}

extern "C" int VK8_FrameGenerationAvailable(int mode)
{
    switch (mode) {
        case VK8_FRAMEGEN_OFF: return 1;
        case VK8_FRAMEGEN_FSR:  return g.depthSampleable && FgAvailable() ? 1 : 0;
        case VK8_FRAMEGEN_DLSS: return g.depthSampleable && DlssgAvailable() ? 1 : 0;
        default:                return 0;
    }
}

extern "C" unsigned VK8_DisplayedFrameCount(void)
{
    return FgSwapchainActive() ? FgDisplayedFrames() : g.presentCount;
}

extern "C" float VK8_GetRenderScale(void)
{
    return g.renderScale;
}

extern "C" int VK8_AntiAliasingAvailable(int mode)
{
    switch (mode) {
        case VK8_AA_NONE:
        case VK8_AA_FXAA:
        case VK8_AA_SMAA:  return 1;
        case VK8_AA_TAA:   return g.depthSampleable ? 1 : 0;
        case VK8_AA_MSAA2: return MsaaUsable(2) ? 1 : 0;
        case VK8_AA_MSAA4: return MsaaUsable(4) ? 1 : 0;
        case VK8_AA_MSAA8: return MsaaUsable(8) ? 1 : 0;
        default:           return 0;
    }
}

extern "C" int VK8_WantsMotion(void)
{
    return g.aaMode == VK8_AA_TAA ? 1 : 0;
}

extern "C" void VK8_SetSceneCamera(const float view[16], const float projection[16],
                                   int viewportX, int viewportY, int viewportWidth, int viewportHeight)
{
    if (!view || !projection || viewportWidth <= 0 || viewportHeight <= 0) {
        p.camera.valid = false;
        return;
    }
    double v[16], pr[16];
    for (int i = 0; i < 16; ++i) { v[i] = view[i]; pr[i] = projection[i]; }
    Multiply(v, pr, p.camera.viewProj);
    std::memcpy(p.camera.view, v, sizeof(v));
    std::memcpy(p.camera.projection, pr, sizeof(pr));
    p.camera.viewport[0] = viewportX;
    p.camera.viewport[1] = viewportY;
    p.camera.viewport[2] = viewportWidth;
    p.camera.viewport[3] = viewportHeight;
    // D3D-style projection (row vectors, depth 0..1): [5] = cot(fovY / 2), and
    // depth = ([10] z + [14]) / ([11] z) with [11] = +1 (left-handed, D3DX ...LH)
    // or -1 (right-handed, as W3D's camera looks down -z):
    //   LH: n = -[14] / [10],  f = [14] / (1 - [10])
    //   RH: n =  [14] / [10],  f = [14] / (1 + [10])
    if (projection[5] > 0.0f) p.camera.fovY = 2.0f * std::atan(1.0f / projection[5]);
    const float m22 = projection[10], m32 = projection[14];
    const bool rightHanded = projection[11] < 0.0f;
    const float farDen = rightHanded ? 1.0f + m22 : 1.0f - m22;
    if (m22 != 0.0f && farDen != 0.0f) {
        const float n = rightHanded ? m32 / m22 : -m32 / m22;
        const float f = m32 / farDen;
        if (n > 0.0f && f > n) {
            p.camera.zNear = n;
            p.camera.zFar  = f;
        }
    }
    p.camera.valid = true;
}
