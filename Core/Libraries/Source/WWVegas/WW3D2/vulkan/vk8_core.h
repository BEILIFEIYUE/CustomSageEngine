#pragma once
// ---------------------------------------------------------------------------
// vk8_core -- the Vulkan backend behind the engine's render device (gfx/gfx.h).
//
// The device (gfx/) talks to this module through a flat C API, so it does not
// have to know about Vulkan types.  Everything here is implemented in
// vk8_core.cpp, vk8_draw.cpp, vk8_texture.cpp and vk8_program.cpp.
//
// Lifetime contract:
//   VK8_Init() -> { VK8_Clear() / VK8_DrawPrimitives() ... VK8_Present() }*
//              -> VK8_Resize()* -> VK8_Shutdown()
//   VK8_Init() may be called again after Shutdown; repeated Init while already
//   initialised for the same window/size is a no-op.
//
// Frames are opened lazily: the first Clear or Draw after a Present acquires a
// swapchain image and begins recording; Present submits and presents it.  A
// Present with nothing recorded still presents a cleared frame.
// ---------------------------------------------------------------------------
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Backbuffer format hint passed to VK8_Init. Keeps GFXFORMAT knowledge in the
// stub layer where it belongs.
typedef enum VK8_FormatHint {
    VK8_FORMAT_AUTO = 0,
    VK8_FORMAT_BGRA8 = 1,
    VK8_FORMAT_RGBA8 = 2,
    VK8_FORMAT_BGRA8_SRGB = 3,
    VK8_FORMAT_RGBA8_SRGB = 4
} VK8_FormatHint;

// Snapshot of the chosen physical device. Mirrors the subset of
// VkPhysicalDeviceProperties / VkPhysicalDeviceLimits that the D3D8 cap and
// adapter-identifier emulation needs.
typedef struct VK8_DeviceInfo {
    unsigned valid;                 // 1 when a LIVE device exists; 0 for the
                                    // pre-device VK8_ProbeDeviceInfo snapshot
    unsigned limitsValid;           // 0 if the limits-layout canary failed

    unsigned apiVersion;
    unsigned driverVersion;
    unsigned vendorID;
    unsigned deviceID;
    unsigned deviceType;            // 1 integrated, 2 discrete, 3 virtual, 4 cpu
    char     deviceName[256];       // supplied by the driver, NUL terminated
    char     driverName[64];

    // VkPhysicalDeviceLimits, forwarded verbatim
    unsigned maxImageDimension2D;
    unsigned maxImageDimensionCube;
    unsigned maxImageDimension3D;
    unsigned maxVertexInputAttributes;
    unsigned maxVertexInputBindings;
    unsigned maxVertexInputAttributeOffset;
    unsigned maxVertexInputBindingStride;
    unsigned maxFragmentOutputAttachments;
    unsigned maxColorAttachments;
    unsigned maxViewportWidth;
    unsigned maxViewportHeight;
    unsigned maxBoundDescriptorSets;
    unsigned maxPerStageDescriptorSamplers;
    unsigned maxDescriptorSetSamplers;
    unsigned maxComputeWorkGroupInvocations;
    unsigned maxMemoryAllocationCount;
    unsigned minUniformBufferOffsetAlignment;
    unsigned minStorageBufferOffsetAlignment;
    unsigned framebufferColorSampleCounts;
    unsigned sampledImageColorSampleCounts;
    unsigned maxSampleCount;                 // derived from the flags above
    float    maxSamplerAnisotropy;
    float    maxSamplerLodBias;
    float    maxPointSize;
    float    timestampPeriod;
} VK8_DeviceInfo;

// Window/swapchain geometry, used to emulate GetAdapterDisplayMode / EnumAdapterModes.
typedef struct VK8_DisplayInfo {
    unsigned width;
    unsigned height;
    unsigned refreshHz;
    unsigned swapchainImageCount;
    unsigned presentMode;           // VkPresentModeKHR
    unsigned surfaceFormat;         // VkFormat
    unsigned sceneFormat;           // VkFormat of the 3D scene's image (CustomSageEngine, R11: VK8_SetHdrScene)
} VK8_DisplayInfo;

// --- availability / lifecycle ---------------------------------------------
int  VK8_Available(void);                                   // vulkan-1.dll loadable?
int  VK8_Init(void* hwnd, unsigned width, unsigned height, VK8_FormatHint hint);
int  VK8_IsReady(void);
void VK8_Shutdown(void);

// --- frame loop -----------------------------------------------------------
int  VK8_Resize(unsigned width, unsigned height);
int  VK8_Present(void);                                     // 1 on success

// The 3D scene is drawn into an off-screen image; the user interface goes
// straight onto the swapchain image afterwards.  VK8_EndScene marks the switch:
// the scene is copied (later: post-processed) onto the swapchain image, and
// later draws in the frame land on top of it with the same depth buffer.
// Without a call the switch happens at VK8_Present.
void VK8_EndScene(void);

// (CustomSageEngine, R11) The 3D scene drawn into an image of 16-bit floats instead of the
// window's format: linear colours, blended in linear space, kept above 1 (Red Alert 3's
// HDR frame target). A frame whose program draws give linear colours says so with
// VK8_SceneGrade.sceneLinear; its grade turns them into the screen's. Other frames keep
// the screen's colours in it, copied as they are. Set before VK8_Init; when the device
// cannot, the window's format is used (VK8_DisplayInfo.sceneFormat tells).
void VK8_SetHdrScene(int on);

// Anti-aliasing of the 3D scene (applied at VK8_EndScene; the interface is not affected).
typedef enum VK8_AntiAliasing {
    VK8_AA_NONE  = 0,
    VK8_AA_FXAA  = 1,
    VK8_AA_MSAA2 = 2,
    VK8_AA_MSAA4 = 3,
    VK8_AA_MSAA8 = 4,
    VK8_AA_TAA   = 5,     // temporal: jittered frames blended into a reprojected history
    VK8_AA_SMAA  = 6      // morphological: edges found in the image, staircases rebuilt as lines
} VK8_AntiAliasing;
void VK8_SetAntiAliasing(int mode);     // VK8_AntiAliasing; unsupported values mean none
int  VK8_GetAntiAliasing(void);
int  VK8_AntiAliasingAvailable(int mode);   // 1 when the mode works on this device (after VK8_Init)

// Render scale (CustomSageEngine): the 3D scene is drawn at this fraction of the window's
// size and the upscaler brings it up to the window's size.  0.33 .. 1 (1 = the
// window's size).  Only with VK8_AA_TAA (the upscalers replace TAA); the other
// modes draw the scene at the window's size.  Can change between frames.  The
// interface is always drawn at the window's size.
void  VK8_SetRenderScale(float scale);
float VK8_GetRenderScale(void);

// The upscaler used with VK8_AA_TAA: TAAU (built in, always available), FSR,
// DLSS.  One that is not available on this device falls back to TAAU.
typedef enum VK8_Upscaler {
    VK8_UPSCALER_TAAU = 0,
    VK8_UPSCALER_FSR  = 1,
    VK8_UPSCALER_DLSS = 2
} VK8_Upscaler;
void VK8_SetUpscaler(int upscaler);
int  VK8_GetUpscaler(void);              // the one in use
int  VK8_UpscalerAvailable(int upscaler);

// Frame generation (CustomSageEngine): a frame made up between every two the game draws,
// with VK8_AA_TAA.  FSR 3 replaces the swapchain with its own (it paces the
// presents); asked for before VK8_Init it is ready from the start, later it
// takes effect with the next swapchain.  Can be switched off and on between
// frames.  Unavailable ones are simply off.
typedef enum VK8_FrameGeneration {
    VK8_FRAMEGEN_OFF  = 0,
    VK8_FRAMEGEN_FSR  = 1,
    VK8_FRAMEGEN_DLSS = 2
} VK8_FrameGeneration;
void     VK8_SetFrameGeneration(int mode);
int      VK8_GetFrameGeneration(void);              // the one in use
int      VK8_FrameGenerationAvailable(int mode);
unsigned VK8_DisplayedFrameCount(void);             // frames shown, made up ones included

// Where the game is in its frame (CustomSageEngine), for low latency and DLSS frame
// generation (they need to know when the simulation and the drawing happen):
// SIMULATION_START before the input is read for the next frame, RENDER_START
// when its drawing begins.  The present marks the rest itself.  With low
// latency on, SIMULATION_START is where the driver makes the game wait.
typedef enum VK8_FrameMarker {
    VK8_MARKER_SIMULATION_START = 0,
    VK8_MARKER_RENDER_START     = 1
} VK8_FrameMarker;
void VK8_SetFrameMarker(int marker);

// Low latency (CustomSageEngine): the driver delays the start of each frame
// (VK8_MARKER_SIMULATION_START) so it begins as late as the GPU allows -- the
// input is fresher when drawn and less work waits for the GPU.  NVIDIA Reflex
// (through Streamline when it runs, else VK_NV_low_latency2) or AMD Anti-Lag 2
// (VK_AMD_anti_lag); BOOST (Reflex only) also keeps the GPU's clocks up.  DLSS
// frame generation keeps it at least ON; with FSR frame generation it is off.
// Can change between frames.
typedef enum VK8_LowLatency {
    VK8_LOWLATENCY_OFF   = 0,
    VK8_LOWLATENCY_ON    = 1,
    VK8_LOWLATENCY_BOOST = 2
} VK8_LowLatency;
void        VK8_SetLowLatency(int mode);
int         VK8_GetLowLatency(void);              // the mode in effect
int         VK8_LowLatencyAvailable(int mode);
const char* VK8_LowLatencyTechnique(void);        // "Reflex", "Anti-Lag 2", or "" (none on this GPU)

// DLSS and DLSS frame generation need NVIDIA Streamline, which can only start
// with the renderer (VK8_Init, when one of them is chosen).  1 when it is not
// running now but would start with the next game start: an NVIDIA GPU, its DLLs
// next to the game, not switched off.
int VK8_StreamlineAfterRestart(void);

// The main 3D camera of this frame, for temporal anti-aliasing: its D3D view and
// projection matrices (row-major, row vectors) and the viewport it draws into
// (pixels).  Call once per frame before VK8_EndScene; a frame without a call
// starts the history afresh.
void VK8_SetSceneCamera(const float view[16], const float projection[16],
                        int viewportX, int viewportY, int viewportWidth, int viewportHeight);

// Clears colour, depth and/or stencil (VK8_CLEAR_* flags).  `rects` are window
// rectangles already clipped to the viewport; with count 0 the whole target is
// cleared.  A whole-target clear before anything was drawn this frame becomes
// the render pass clear (free); otherwise it is an explicit clear.
#define VK8_CLEAR_COLOR   1u
#define VK8_CLEAR_DEPTH   2u
#define VK8_CLEAR_STENCIL 4u
typedef struct VK8_Rect { int x, y; unsigned width, height; } VK8_Rect;
void VK8_Clear(unsigned flags, unsigned d3dColorArgB, float z, unsigned stencil,
               const VK8_Rect* rects, unsigned count);

// --- textures ---------------------------------------------------------------
// Opaque handle to a sampled 2D image with a full mip chain.  0 = none.
typedef unsigned long long VK8_Texture;

typedef enum VK8_TextureFormat {
    VK8_TEXFMT_BGRA8 = 1,       // B,G,R,A bytes == GFXFMT_A8R8G8B8 in memory
    VK8_TEXFMT_BC1   = 2,       // GFXFMT_DXT1
    VK8_TEXFMT_BC2   = 3,       // GFXFMT_DXT2 / DXT3
    VK8_TEXFMT_BC3   = 4,       // GFXFMT_DXT4 / DXT5
    VK8_TEXFMT_RGBA16F = 5,     // half floats R, G, B, A (D3DFMT_A16B16G16R16F; HDR environment maps)
    VK8_TEXFMT_RGBA32F = 6      // floats R, G, B, A (D3DFMT_A32B32G32R32F)
} VK8_TextureFormat;

int         VK8_SupportsBC(void);           // block-compressed formats sampleable?
VK8_Texture VK8_CreateTexture(unsigned width, unsigned height, unsigned levels, unsigned format);
// Replaces one mip level.  `data` is tightly packed: rows of pixels (BGRA8) or
// rows of 4x4 blocks (BC formats).
int         VK8_UploadTexture(VK8_Texture texture, unsigned level, const void* data, size_t bytes);
// Released once no in-flight frame can still be using it.
void        VK8_DestroyTexture(VK8_Texture texture);
// A cube map (size x size faces, D3D face order +X, -X, +Y, -Y, +Z, -Z), sampled by the
// cube samplers of shader programs; uploaded face by face, level by level.
VK8_Texture VK8_CreateCubeTexture(unsigned size, unsigned levels, unsigned format);
int         VK8_UploadTextureFace(VK8_Texture texture, unsigned face, unsigned level, const void* data, size_t bytes);

// --- render to texture --------------------------------------------------------
// A texture that can be drawn into and sampled: the scene's colour format, one
// mip level, transparent black at first.  Uploads into it are ignored.
VK8_Texture VK8_CreateRenderTarget(unsigned width, unsigned height);
// The same in another format: VK8_RTFMT_SCENE (the scene's colour format, as above),
// VK8_RTFMT_R32F (one 32-bit float: depth for shadow maps) or VK8_RTFMT_SCENE_SRGB (the
// scene's format, sRGB-encoded: linear colours drawn into it are encoded, and sampling it
// gives linear colours back; VK8_CopySceneColor copies the scene's gamma-space pixels into
// it as they are, so that sampling decodes them; (R11) a scene of floats, VK8_SetHdrScene:
// the window's 8-bit format, sRGB-encoded, the scene's linear colours encoded as copied).  Only shader programs draw into R32F and
// SCENE_SRGB targets; VK8_RTFMT_RGBA16F holds four 16-bit floats (signed values: the water's
// wave displacement), also for shader programs only.
#define VK8_RTFMT_SCENE      0
#define VK8_RTFMT_R32F       1
#define VK8_RTFMT_SCENE_SRGB 2
#define VK8_RTFMT_RGBA16F    3
VK8_Texture VK8_CreateRenderTargetFormat(unsigned width, unsigned height, unsigned format);
// A depth buffer for drawing into textures (the device's depth format), at least
// as large as the textures; sampleable (its depth) where the format allows.
VK8_Texture VK8_CreateDepthTarget(unsigned width, unsigned height);
// Following draws and clears go into `color` until VK8_SetRenderTarget(0, 0)
// goes back to the scene / the window (VK8_EndScene and VK8_Present do too).
// depth: a depth target; VK8_MAIN_DEPTH: the window's depth buffer, shared with
// the scene as D3D8 does (only for a target of the window's size, else as 0);
// 0: a depth buffer of the target's size kept for it.  A target keeps its pixels
// until cleared (D3D8).  1 on success; on failure draws keep going where they went.
#define VK8_MAIN_DEPTH (~0ull)
int         VK8_SetRenderTarget(VK8_Texture color, VK8_Texture depth);
// (R11.3) While drawing into the render target set now: what is drawn in window pixels (viewports, screen-space
// vertices, clears' rectangles) lands on `scale` of its pixels for each (a target `scale` times the window's size:
// supersampled).  1 (the default) as before; back to 1 when the target is left.
void        VK8_SetRenderTargetScale(float scale);
// A rectangle of the scene drawn so far (window pixels; null: all of it; resolved,
// without the interface) copied into the top left of a render target; the scene goes
// on afterwards.  Only between scene draws (not while drawing into a render target).
// 1 on success.
int         VK8_CopySceneColor(VK8_Texture dst, const VK8_Rect* windowRect);
// (CustomSageEngine) The same rectangle of the scene's depth buffer (z / w as it holds it: 0 near .. 1 far) into the top
// left of a VK8_RTFMT_R32F target: for passes that rebuild the world position of each pixel (Red Alert 3's depth
// tint and caustics below the water).  0 when the device cannot sample its depth buffer.
int         VK8_CopySceneDepth(VK8_Texture dst, const VK8_Rect* windowRect);
// The size in the scene's pixels this frame of a rectangle of the window (smaller while
// a render scale is set), for a target that VK8_CopySceneColor fills.  1 on success.
int         VK8_GetSceneSize(unsigned windowWidth, unsigned windowHeight, unsigned* width, unsigned* height);

// --- selection outlines (CustomSageEngine, R10.4) -----------------------------------------
// Red Alert 3 outlines what is selected and what the mouse is over with a glow around
// it (not over it).  The scene's draws mark those pixels in the stencil buffer, in the
// bits of VK8_OUTLINE_MASK (a shader program draw with stencilRef one of the values
// below, stencilPass REPLACE, stencilWriteMask VK8_OUTLINE_MASK); VK8_SetOutlines says
// this frame has some.  At VK8_EndScene, before anti-aliasing, the marked pixels are
// filled with their colours (selected: orange-yellow, under the mouse: white, under
// the mouse to be attacked: red), blurred into an image a few times smaller than the
// window and that blended over the scene where nothing is marked (vk8_post.cpp).
// Nothing happens without a stencil buffer.
#define VK8_OUTLINE_SELECTED 0x40u
#define VK8_OUTLINE_HOVER    0x80u
#define VK8_OUTLINE_ATTACK   0xC0u
#define VK8_OUTLINE_MASK     0xC0u
void        VK8_SetOutlines(unsigned marked);

// --- the scene's grade (CustomSageEngine, R10.5) --------------------------------------------
// Red Alert 3's picture goes through its post effects before it reaches the screen
// (its PostFX_Bloom and PostFX_LookupTable, as its maps set them): a glow of the bright
// parts added (bloom), its resolve curve from linear colours to the screen's in place
// of the plain gamma curve (6c (1 + c / 6) / (1 + 6c), after the exposure), and a
// colour lookup table blended in.  At VK8_EndScene, after the outlines, before the
// anti-aliasing.  Set every frame it applies (before VK8_EndScene); null: none.
typedef struct VK8_SceneGrade {
    float       exposure;       // the linear colours are multiplied by it first (1)
    float       bloomIntensity; // 0: no bloom
    VK8_Texture lut;            // 0: none; a 2D BGRA texture of size x size*size: the slices of a size^3
                                // table one under the other (red across, green down a slice, blue the slice)
    unsigned    lutSize;
    float       lutBlend;       // 0..1
    unsigned    curve;          // from linear colours to the screen's: VK8_GRADE_RESOLVE (Red Alert 3's resolve
                                // curve), VK8_GRADE_LINEAR (none: linear colours shown as they are), VK8_GRADE_GAMMA
    unsigned    sceneLinear;    // (R11) 1: this frame's scene draws gave linear colours (VK8_SetHdrScene's image);
                                // 0: the screen's colours (gamma), turned back into linear ones first
} VK8_SceneGrade;
#define VK8_GRADE_RESOLVE 0u
#define VK8_GRADE_LINEAR  1u
#define VK8_GRADE_GAMMA   2u
void        VK8_SetSceneGrade(const VK8_SceneGrade* grade);

// --- drawing ----------------------------------------------------------------
// The D3D8 layer resolves FVF codes, primitive types and handles into these
// plain values.  Render-state and texture-stage values keep their D3D8
// numbering (GFXCMP_*, GFXBLEND_*, GFXTOP_*, GFXTA_*, ...): the shaders emulate
// D3D8's fixed-function pipeline, so its vocabulary is the natural one here.
typedef enum VK8_PositionType {
    VK8_POSITION_XYZ    = 0,    // object space, transformed by `wvp`
    VK8_POSITION_XYZRHW = 1     // already in window pixels (GFXFVF_XYZRHW)
} VK8_PositionType;

#define VK8_MAX_TEXCOORDS 4
#define VK8_MAX_STAGES    4

typedef struct VK8_VertexLayout {
    unsigned stride;                            // bytes per vertex
    unsigned positionType;                      // VK8_PositionType; position is at offset 0
    int      diffuseOffset;                     // GFXCOLOR, -1 if absent
    int      specularOffset;                    // GFXCOLOR, -1 if absent
    unsigned normalOffset;                      // 3 floats; 0 = no normal (position is at 0)
    int      texCoordOffset[VK8_MAX_TEXCOORDS]; // -1 if absent
    unsigned texCoordSize[VK8_MAX_TEXCOORDS];   // floats per set, 1..4
    unsigned boneIndexOffset;                   // 4 bytes, blend matrix index in byte 0; 0 = none
} VK8_VertexLayout;

typedef enum VK8_Topology {
    VK8_TOPOLOGY_POINT_LIST     = 0,
    VK8_TOPOLOGY_LINE_LIST      = 1,
    VK8_TOPOLOGY_LINE_STRIP     = 2,
    VK8_TOPOLOGY_TRIANGLE_LIST  = 3,
    VK8_TOPOLOGY_TRIANGLE_STRIP = 4,
    VK8_TOPOLOGY_TRIANGLE_FAN   = 5
} VK8_Topology;

typedef enum VK8_CullMode {
    VK8_CULL_NONE = 0,          // GFXCULL_NONE
    VK8_CULL_CW   = 1,          // GFXCULL_CW:  clockwise (as seen on screen) is removed
    VK8_CULL_CCW  = 2           // GFXCULL_CCW: counter-clockwise is removed (D3D default)
} VK8_CullMode;

typedef struct VK8_Viewport {
    unsigned x, y, width, height;   // window pixels
    float    minZ, maxZ;
} VK8_Viewport;

// Fixed-function vertex lighting (GFXRS_LIGHTING), in camera space: the D3D8
// layer has already moved light positions and directions through the view matrix.
#define VK8_MAX_LIGHTS 8

typedef struct VK8_Light {
    unsigned type;                  // GFXLIGHT_POINT 1, SPOT 2, DIRECTIONAL 3
    float    diffuse[4], specular[4], ambient[4];   // r, g, b, a
    float    position[3];           // camera space (point, spot)
    float    range;
    float    direction[3];          // camera space, towards where the light shines (spot, directional)
    float    falloff;
    float    attenuation[3];        // constant, linear, quadratic
    float    theta, phi;            // spot cone angles in radians
} VK8_Light;

typedef struct VK8_Lighting {
    unsigned enabled;               // GFXRS_LIGHTING (and the vertices have positions to light)
    unsigned lightCount;            // enabled lights, packed at the front of `lights`
    unsigned colorVertex;           // GFXRS_COLORVERTEX
    unsigned diffuseSource, ambientSource, specularSource, emissiveSource;   // GFXMCS_*
    unsigned localViewer;           // GFXRS_LOCALVIEWER
    float    globalAmbient[4];      // GFXRS_AMBIENT
    float    matDiffuse[4], matAmbient[4], matSpecular[4], matEmissive[4];   // GFXMATERIAL
    float    matPower;
    VK8_Light lights[VK8_MAX_LIGHTS];
} VK8_Lighting;

// Fixed-function pipeline state, D3D8 numbering throughout.
typedef struct VK8_RenderState {
    unsigned cullMode;              // VK8_CullMode
    unsigned fillMode;              // GFXFILL_*
    unsigned zEnable;               // GFXZB_* (0 = off)
    unsigned zWriteEnable;
    unsigned zFunc;                 // GFXCMP_*
    int      zBias;                 // GFXRS_ZBIAS, 0..16 (program draws: 4 depth units per step)
    unsigned alphaBlendEnable;
    unsigned srcBlend, destBlend;   // GFXBLEND_*
    unsigned blendOp;               // GFXBLENDOP_*
    unsigned alphaTestEnable;
    unsigned alphaFunc;             // GFXCMP_*
    unsigned alphaRef;              // 0..255
    unsigned colorWriteMask;        // GFXCOLORWRITEENABLE_* bits
    unsigned stencilEnable;
    unsigned stencilFunc;           // GFXCMP_*
    unsigned stencilRef, stencilMask, stencilWriteMask;
    unsigned stencilFail, stencilZFail, stencilPass;   // GFXSTENCILOP_*
    unsigned textureFactor;         // GFXCOLOR
    unsigned specularEnable;
    // (CustomSageEngine, R7.7) the alpha channel's own blend factors (GFXBLEND_*; 0: the colour's, as D3D8):
    // drawing into a texture that is drawn again later (premultiplied alpha: ONE, INVSRCALPHA)
    unsigned srcBlendAlpha, destBlendAlpha;
} VK8_RenderState;

typedef struct VK8_TextureStage {
    VK8_Texture texture;            // 0 = nothing bound
    unsigned colorOp, colorArg0, colorArg1, colorArg2;     // GFXTOP_* / GFXTA_*
    unsigned alphaOp, alphaArg0, alphaArg1, alphaArg2;
    unsigned resultArg;             // GFXTA_CURRENT or GFXTA_TEMP
    unsigned texCoordIndex;         // which texture coordinate set (low bits of GFXTSS_TEXCOORDINDEX)
    unsigned texCoordGen;           // GFXTSS_TCI_* >> 16: 0 = the set above, 1 = camera space normal,
                                    // 2 = camera space position, 3 = camera space reflection vector
    unsigned transformFlags;        // GFXTSS_TEXTURETRANSFORMFLAGS: GFXTTFF_COUNTn (0 = off) | PROJECTED (256)
    float    transform[16];         // GFXTS_TEXTUREn, row-major, tc' = tc * M (used when transformFlags != 0)
    unsigned addressU, addressV;    // GFXTADDRESS_*
    unsigned magFilter, minFilter, mipFilter;   // GFXTEXF_*
    unsigned maxAnisotropy;
    unsigned maxMipLevel;
    float    mipLodBias;
} VK8_TextureStage;

// --- GPU buffers ------------------------------------------------------------------
// Vertex/index data kept in device memory, for data that does not change every
// frame: draws read it in place instead of copying it into the upload ring.
typedef unsigned long long VK8_Buffer;      // 0 = none

VK8_Buffer VK8_CreateBuffer(size_t bytes);
// Copies data into the buffer.  Waits for the frames already submitted (they may
// read the buffer), so the new contents are seen by every draw recorded after.
int        VK8_UploadBuffer(VK8_Buffer buffer, size_t offset, const void* data, size_t bytes);
// Freed once the GPU is done with the frames that may use it.
void       VK8_DestroyBuffer(VK8_Buffer buffer);
// The serial of the frame being recorded (frames submitted so far + 1).
unsigned long long VK8_FrameSerial(void);

typedef struct VK8_DrawCall {
    VK8_VertexLayout layout;
    unsigned topology;          // VK8_Topology

    // Vertex data, starting at the first vertex the draw touches.  The data is
    // copied into the frame's upload ring, so the caller may change it as soon
    // as this returns (D3D8 Lock/Unlock semantics).
    const void* vertices;
    unsigned    vertexCount;

    // Index data; indexSize 0 means a non-indexed draw of vertexCount vertices.
    const void* indices;
    unsigned    indexCount;
    unsigned    indexSize;      // 0, 2 or 4
    int         baseVertex;     // added to every index (vertex 0 == vertices[0])

    // Optional: the vertices / indices are in GPU buffers.  When set, they are
    // read from there (byte offset of vertex 0 / of the first index) and
    // `vertices` / `indices` are not used.
    VK8_Buffer  vertexBuffer;
    size_t      vertexBufferOffset;
    VK8_Buffer  indexBuffer;
    size_t      indexBufferOffset;

    float        wvp[16];       // world*view*projection, row-major, v' = v * M
    float        worldView[16]; // world*view, row-major (camera space for texture coordinate generation)
    VK8_Viewport viewport;

    // Indexed vertex blending (D3D8 INDEXEDVERTEXBLENDENABLE with one matrix per
    // vertex): with layout.boneIndexOffset set, a vertex is first transformed by
    // blendMatrices[index] (row-major 4x4, row vectors), then by wvp / worldView,
    // which then hold view*projection / view.  The matrices are copied at draw time.
    const float* blendMatrices;
    unsigned     blendMatrixCount;

    // Temporal anti-aliasing: where a moving object's vertices were in the
    // previous frame.  VK8_MOTION_TRANSFORM: motionWvp is the previous world *
    // this frame's view * projection.  VK8_MOTION_BLEND: prevBlendMatrices are
    // the previous frame's blend matrices (blendMatrixCount of them).  0: the
    // object did not move.
    unsigned     motion;
    float        motionWvp[16];
    const float* prevBlendMatrices;

    VK8_RenderState  state;
    VK8_TextureStage stages[VK8_MAX_STAGES];
    VK8_Lighting     lighting;
} VK8_DrawCall;

int VK8_DrawPrimitives(const VK8_DrawCall* call);           // 1 on success

#define VK8_MOTION_TRANSFORM 1u
#define VK8_MOTION_BLEND     2u

// Whether draws should carry their motion (VK8_DrawCall::motion): temporal
// anti-aliasing is on.
int VK8_WantsMotion(void);

// --- shader programs ----------------------------------------------------------
// A vertex + fragment shader pair given as SPIR-V, used for Red Alert 3's effects
// (tools/ra3shaders converts them).  The interface the shaders must follow:
//   set 0, binding 0          uniform buffer of float4 "registers" (both stages)
//   set 0, binding 1 + n      combined image sampler n (both stages)
//   vertex inputs             the locations given in VK8_ProgramAttribute
// Clip space is D3D's: the vertex shader must flip Y (DXC -fvk-invert-y).
typedef unsigned long long VK8_Program;

// (0.6: 32; CC4's object effects have up to 19)
#define VK8_MAX_PROGRAM_SAMPLERS   32
#define VK8_MAX_PROGRAM_ATTRIBUTES 16
#define VK8_MAX_PROGRAM_CONSTANTS  8

typedef enum VK8_SamplerKind {
    VK8_SAMPLER_2D   = 0,
    VK8_SAMPLER_CUBE = 1,       // nothing (or a 2D texture) bound -> a grey cube
    VK8_SAMPLER_3D   = 2        // not supported yet: binds nothing
} VK8_SamplerKind;

typedef enum VK8_AttributeFormat {
    VK8_ATTR_FLOAT1 = 1, VK8_ATTR_FLOAT2 = 2, VK8_ATTR_FLOAT3 = 3, VK8_ATTR_FLOAT4 = 4,
    VK8_ATTR_UBYTE4N = 5,       // 4 bytes, 0..255 -> 0..1 (in memory order)
    VK8_ATTR_UBYTE4  = 6,       // 4 bytes, 0..255 as floats (GFXDECLTYPE_UBYTE4)
    VK8_ATTR_D3DCOLOR = 7       // 4 bytes B, G, R, A in memory -> R, G, B, A 0..1 (D3DDECLTYPE_D3DCOLOR)
} VK8_AttributeFormat;

typedef struct VK8_ProgramAttribute {
    unsigned location;
    unsigned format;            // VK8_AttributeFormat
    unsigned offset;            // inside a vertex
} VK8_ProgramAttribute;

// An input the vertices do not have: the same value for every vertex.
typedef struct VK8_ProgramConstant {
    unsigned location;
    float    value[4];
} VK8_ProgramConstant;

typedef struct VK8_ProgramSampler {
    VK8_Texture texture;        // 0 = white (2D) / grey (cube)
    unsigned addressU, addressV, addressW;      // GFXTADDRESS_*
    unsigned magFilter, minFilter, mipFilter;   // GFXTEXF_*
    unsigned maxAnisotropy;
} VK8_ProgramSampler;

typedef struct VK8_ProgramDraw {
    VK8_Program program;
    unsigned    topology;       // VK8_Topology

    unsigned    stride;
    unsigned    attributeCount;
    VK8_ProgramAttribute attributes[VK8_MAX_PROGRAM_ATTRIBUTES];
    unsigned    constantCount;
    VK8_ProgramConstant  constants[VK8_MAX_PROGRAM_CONSTANTS];

    const void* vertices;       // copied, like VK8_DrawCall
    unsigned    vertexCount;
    const void* indices;
    unsigned    indexCount;
    unsigned    indexSize;      // 0, 2 or 4
    int         baseVertex;
    VK8_Buffer  vertexBuffer;   // optional GPU buffers, like VK8_DrawCall
    size_t      vertexBufferOffset;
    VK8_Buffer  indexBuffer;
    size_t      indexBufferOffset;

    const float* registers;     // registerCount float4s
    unsigned     registerCount;

    VK8_ProgramSampler samplers[VK8_MAX_PROGRAM_SAMPLERS];   // the program's samplerCount are used

    VK8_Viewport    viewport;
    VK8_RenderState state;      // cull, depth, blend and colour write; alpha test is the shader's job
} VK8_ProgramDraw;

// samplerKinds: samplerCount VK8_SamplerKind values (binding 1 + n).
VK8_Program VK8_CreateProgram(const void* vertexSpirv, size_t vertexBytes,
                              const void* fragmentSpirv, size_t fragmentBytes,
                              unsigned samplerCount, const unsigned* samplerKinds);
void        VK8_DestroyProgram(VK8_Program program);
int         VK8_DrawProgram(const VK8_ProgramDraw* draw);      // 1 on success

// The shader program functions as one table (used by the RA3 renderer).
typedef struct VK8_ProgramApi {
    unsigned    size;           // sizeof(VK8_ProgramApi)
    int         (*IsReady)(void);
    int         (*SupportsBC)(void);
    int         (*GetDisplayInfo)(VK8_DisplayInfo* out);
    VK8_Texture (*CreateTexture)(unsigned width, unsigned height, unsigned levels, unsigned format);
    int         (*UploadTexture)(VK8_Texture texture, unsigned level, const void* data, size_t bytes);
    void        (*DestroyTexture)(VK8_Texture texture);
    VK8_Program (*CreateProgram)(const void*, size_t, const void*, size_t, unsigned, const unsigned*);
    void        (*DestroyProgram)(VK8_Program program);
    int         (*DrawProgram)(const VK8_ProgramDraw* draw);
    void        (*Clear)(unsigned flags, unsigned d3dColorArgB, float z, unsigned stencil,
                         const VK8_Rect* rects, unsigned count);
    const char* (*LastError)(void);
    VK8_Buffer  (*CreateBuffer)(size_t bytes);
    int         (*UploadBuffer)(VK8_Buffer buffer, size_t offset, const void* data, size_t bytes);
    void        (*DestroyBuffer)(VK8_Buffer buffer);
    VK8_Texture (*CreateRenderTarget)(unsigned width, unsigned height);
    VK8_Texture (*CreateDepthTarget)(unsigned width, unsigned height);
    int         (*SetRenderTarget)(VK8_Texture color, VK8_Texture depth);
    VK8_Texture (*CreateCubeTexture)(unsigned size, unsigned levels, unsigned format);
    int         (*UploadTextureFace)(VK8_Texture texture, unsigned face, unsigned level, const void* data, size_t bytes);
    int         (*CopySceneColor)(VK8_Texture dst, const VK8_Rect* windowRect);
    int         (*GetSceneSize)(unsigned windowWidth, unsigned windowHeight, unsigned* width, unsigned* height);
    VK8_Texture (*CreateRenderTargetFormat)(unsigned width, unsigned height, unsigned format);
    void        (*SetOutlines)(unsigned marked);    // (R10.4)
    void        (*SetSceneGrade)(const VK8_SceneGrade* grade);   // (R10.5)
    int         (*CopySceneDepth)(VK8_Texture dst, const VK8_Rect* windowRect);   // (CustomSageEngine)
} VK8_ProgramApi;

const VK8_ProgramApi* VK8_GetProgramApi(void);

// --- frame capture (tests) --------------------------------------------------
// Requests a copy of the next presented frame.  After that Present returns,
// VK8_ReadCapturedPixel reads it back as 0xAARRGGBB.
void VK8_RequestCapture(void);
// (R7.8 (6)) the next presented frame saved as VK8_DUMP_DIR\<name>.bmp (default: the current directory)
void VK8_DumpNextFrame(const char* name);
// (V2) the writer of a dump named <name>.jpg (the program's JPEG writer: 24-bit RGB rows, top down); nonzero: written
typedef int (*VK8_DumpWriter)(const char* path, int width, int height, const unsigned char* rgb);
void VK8_SetDumpWriter(VK8_DumpWriter writer);
int  VK8_CaptureSize(unsigned* width, unsigned* height);    // 0 if nothing captured
int  VK8_ReadCapturedPixel(unsigned x, unsigned y, unsigned* argb);

// --- statistics -----------------------------------------------------------
// (R7.8 (5)) what the renderer holds now, to see that it does not grow (long runs)
typedef struct VK8_MemoryStats {
    unsigned           textures;          // live textures (render targets included)
    unsigned           retiredTextures;   // released, waiting for the GPU to finish with them
    unsigned           buffers;           // vertex / index buffers
    unsigned           blocks;            // device memory blocks of the texture and buffer allocator
    unsigned long long blockBytes;        // their size
    unsigned long long usedBytes;         // what is in use in them
    unsigned           pipelines;         // pipelines of the fixed-function draws
    unsigned           programs;          // shader programs
    unsigned           programPipelines;  // their pipelines
    unsigned           descriptorPools;   // of both
} VK8_MemoryStats;
int VK8_GetMemoryStats(VK8_MemoryStats* out);   // 1 when filled
// (R7.8 (4)) the GPU's time of frames and of their parts (timestamps; for -perfReport): off until enabled.
// VK8_GpuMark: a part (0..31) begins or ends in the frame being recorded (outside a frame: nothing).
// VK8_GpuTimerTake: the last finished frame's times, once (0: none new): partMs[part] in milliseconds (< 0:
// not marked), the whole frame's, its draw calls, and how long the CPU waited when it opened (for the frame
// before it on the GPU, for a swapchain image).
void VK8_GpuTimerEnable(int on);
void VK8_GpuMark(int part, int begin);
int  VK8_GpuTimerTake(double* partMs, int parts, double* frameMs, unsigned* draws, double* waitMs);
unsigned VK8_PresentCount(void);
unsigned VK8_AcquireFailCount(void);
unsigned VK8_RecreateCount(void);
unsigned VK8_DrawCount(void);           // draws recorded since VK8_Init
unsigned VK8_DroppedDrawCount(void);    // draws skipped (no pipeline, ring full...)
unsigned VK8_TextureCount(void);        // live textures

// --- introspection --------------------------------------------------------
int         VK8_GetDeviceInfo(VK8_DeviceInfo* out);

// Same snapshot, but also works BEFORE VK8_Init: it creates a throwaway instance
// purely to enumerate physical devices and read their properties, then caches
// the result.  Needed because GfxWrapper::Create_Device() asks for the D3D8 caps
// before it creates the device, so VK8_GetDeviceInfo would still have nothing to
// report at that point and every limits-derived capability would fall back to a
// default.  Returns 1 and fills *out (with `valid` left 0, since no device
// exists yet) on success; caches, so calling it repeatedly is cheap.
int         VK8_ProbeDeviceInfo(VK8_DeviceInfo* out);

int         VK8_GetDisplayInfo(VK8_DisplayInfo* out);
const char* VK8_LastError(void);
const char* VK8_Diagnostics(void);                          // multi-line, static buffer
const char* VK8_InitTrace(void);                            // step-by-step init log

#ifdef __cplusplus
}
#endif
