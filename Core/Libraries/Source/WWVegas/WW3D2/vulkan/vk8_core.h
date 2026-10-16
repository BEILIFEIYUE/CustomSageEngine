#pragma once
// ---------------------------------------------------------------------------
// vk8_core -- the real Vulkan backend behind the D3D8 translation surface.
//
// The D3D8 stub layer (vulkan_d3d8_stub.*) talks to this module through a flat
// C ABI so the auto-generated stub code does not have to know about C++ or
// Vulkan types.  Everything here is implemented in vk8_core.cpp.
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

// Backbuffer format hint passed to VK8_Init. Keeps D3DFORMAT knowledge in the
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
} VK8_DisplayInfo;

// --- availability / lifecycle ---------------------------------------------
int  VK8_Available(void);                                   // vulkan-1.dll loadable?
int  VK8_Init(void* hwnd, unsigned width, unsigned height, VK8_FormatHint hint);
int  VK8_IsReady(void);
void VK8_Shutdown(void);

// --- frame loop -----------------------------------------------------------
int  VK8_Resize(unsigned width, unsigned height);
void VK8_SetClearColor(unsigned d3dColorArgB);
int  VK8_Present(void);                                     // 1 on success

// Clears the colour target.  Before anything was drawn this frame the colour
// becomes the render pass clear value (free); afterwards it is a real clear.
void VK8_Clear(unsigned d3dColorArgB);

// --- drawing ----------------------------------------------------------------
// The D3D8 layer resolves FVF codes, primitive types and render states into
// these plain values, so this module stays free of D3D8 types.
typedef enum VK8_PositionType {
    VK8_POSITION_XYZ    = 0,    // object space, transformed by `wvp`
    VK8_POSITION_XYZRHW = 1     // already in window pixels (D3DFVF_XYZRHW)
} VK8_PositionType;

typedef struct VK8_VertexLayout {
    unsigned stride;            // bytes per vertex
    unsigned positionType;      // VK8_PositionType; position is always at offset 0
    int      diffuseOffset;     // byte offset of the D3DCOLOR diffuse, -1 if absent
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
    VK8_CULL_NONE = 0,          // D3DCULL_NONE
    VK8_CULL_CW   = 1,          // D3DCULL_CW:  clockwise (as seen on screen) is removed
    VK8_CULL_CCW  = 2           // D3DCULL_CCW: counter-clockwise is removed (D3D default)
} VK8_CullMode;

typedef struct VK8_Viewport {
    unsigned x, y, width, height;   // window pixels
    float    minZ, maxZ;
} VK8_Viewport;

typedef struct VK8_DrawCall {
    VK8_VertexLayout layout;
    unsigned topology;          // VK8_Topology
    unsigned cullMode;          // VK8_CullMode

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

    float        wvp[16];       // world*view*projection, row-major, v' = v * M
    VK8_Viewport viewport;
} VK8_DrawCall;

int VK8_DrawPrimitives(const VK8_DrawCall* call);           // 1 on success

// --- frame capture (tests) --------------------------------------------------
// Requests a copy of the next presented frame.  After that Present returns,
// VK8_ReadCapturedPixel reads it back as 0xAARRGGBB.
void VK8_RequestCapture(void);
int  VK8_CaptureSize(unsigned* width, unsigned* height);    // 0 if nothing captured
int  VK8_ReadCapturedPixel(unsigned x, unsigned y, unsigned* argb);

// --- statistics -----------------------------------------------------------
unsigned VK8_PresentCount(void);
unsigned VK8_AcquireFailCount(void);
unsigned VK8_RecreateCount(void);
unsigned VK8_DrawCount(void);           // draws recorded since VK8_Init
unsigned VK8_DroppedDrawCount(void);    // draws skipped (no pipeline, ring full...)

// --- introspection --------------------------------------------------------
int         VK8_GetDeviceInfo(VK8_DeviceInfo* out);

// Same snapshot, but also works BEFORE VK8_Init: it creates a throwaway instance
// purely to enumerate physical devices and read their properties, then caches
// the result.  Needed because DX8Wrapper::Create_Device() asks for the D3D8 caps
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
