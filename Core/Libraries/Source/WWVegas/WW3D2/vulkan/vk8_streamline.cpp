// ---------------------------------------------------------------------------
// vk8_streamline.cpp -- NVIDIA DLSS (super resolution, DLAA) through Streamline.
//
// Streamline (SDK 2.14.16, MIT; the DLLs are fetched by
// scripts/win64/fetch-upscalers.py and copied next to the game) is loaded at
// run time from the game's folder, after its NVIDIA signature is checked.
// Without it -- or without an NVIDIA GPU -- DLSS is simply not offered.
//
// Streamline's "manual hooking" integration for Vulkan: the instance and the
// device are made through sl.interposer.dll's vkGetInstanceProcAddr /
// vkGetDeviceProcAddr, which hand out vulkan-1.dll's functions except for the
// few Streamline needs to see (instance / device / swapchain creation and
// present); its vkCreateInstance / vkCreateDevice add the extensions, features
// and queues its features need.  So Streamline has to be started before the
// instance is created (SlStartup, from VK8_Init) -- and since that costs a few
// seconds, only when DLSS is the upscaler chosen at start-up.
//
// DLSS reads the scene at the render size -- colour, depth and the full motion
// vectors (vk8_post.cpp) -- with our jitter, and writes the window-sized storage
// image vk8_post.cpp shows.  Streamline moves the images into the layouts DLSS
// needs and back to the ones given here.
// ---------------------------------------------------------------------------
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

#include "vk8_internal.h"

#include <sl.h>
#include <sl_consts.h>
#include <sl_dlss.h>
#include <sl_dlss_g.h>
#include <sl_reflex.h>
#include <sl_pcl.h>
#include <sl_security.h>

using namespace vk8;

namespace {

struct SlState {
    bool                      disabled = false;     // not in this process (SlDisable, VK8_STREAMLINE=0)
    HMODULE                   module = nullptr;      // sl.interposer.dll
    bool                      initialised = false;   // slInit succeeded, slShutdown not yet called
    PFN_vkGetInstanceProcAddr gipa = nullptr;
    PFN_vkGetDeviceProcAddr   gdpa = nullptr;

    PFun_slInit*               init = nullptr;
    PFun_slShutdown*           shutdown = nullptr;
    PFun_slIsFeatureSupported* isFeatureSupported = nullptr;
    PFun_slGetFeatureFunction* getFeatureFunction = nullptr;
    PFun_slGetNewFrameToken*   getNewFrameToken = nullptr;
    PFun_slSetConstants*       setConstants = nullptr;
    PFun_slSetTagForFrame*     setTagForFrame = nullptr;
    PFun_slEvaluateFeature*    evaluateFeature = nullptr;
    PFun_slFreeResources*      freeResources = nullptr;

    PFun_slDLSSGetOptimalSettings* dlssGetOptimalSettings = nullptr;
    PFun_slDLSSSetOptions*         dlssSetOptions = nullptr;
    PFun_slDLSSGSetOptions*        dlssgSetOptions = nullptr;
    PFun_slDLSSGGetState*          dlssgGetState = nullptr;
    PFun_slReflexSetOptions*       reflexSetOptions = nullptr;
    PFun_slReflexSleep*            reflexSleep = nullptr;
    PFun_slReflexGetState*         reflexGetState = nullptr;
    PFun_slPCLSetMarker*           pclSetMarker = nullptr;

    bool             dlss = false;                   // the GPU and driver can do DLSS
    bool             dlssFailed = false;             // a DLSS call failed: not used again
    bool             dlssg = false;                  // ... DLSS frame generation (Reflex on with it)
    bool             dlssgFailed = false;
    bool             dlssgOn = false;                // the mode DLSS-G was last given
    unsigned         dlssgFrames = 0, dlssgOffFrames = 0;
    bool             pcl = false;                    // latency markers can be set
    bool             reflex = false;                 // Reflex can be used (its functions are there)
    int              lowLatency = VK8_LOWLATENCY_OFF;   // asked for (VK8_SetLowLatency)
    int              reflexMode = -1;                // the VK8_LowLatency mode Reflex was last given
    uint32_t         reflexOnSince = 0;              // the frame it was switched on in
    // The frame: Streamline's token for it, the markers set for it.
    sl::FrameToken*  frame = nullptr;
    uint32_t         frameIndex = 0;
    bool             framePresented = true;          // the token was presented: the next frame needs a new one
    bool             simEnded = false, renderStarted = false;
    bool             constantsSet = false;           // slSetConstants called for this frame
    bool             dlssgInputs = false;            // DLSS-G's depth / motion vectors tagged for this frame
    bool             dlssgHudless = false;           // ... and the picture without the interface
    sl::DLSSMode     mode = sl::DLSSMode::eOff;      // the options DLSS was last given
    VkExtent2D       modeOutput = { 0, 0 };
    VkExtent2D       renderMin = { 0, 0 }, renderMax = { 0, 0 }, renderOptimal = { 0, 0 };
    bool             resources = false;              // DLSS may hold resources (DlssRelease frees them)
    unsigned         evaluations = 0;
    unsigned         resets = 0;
    bool             verboseLog = false;             // VK8_SL_LOG=1: Streamline's info messages too
};
SlState s;

const sl::Feature kFeatures[] = { sl::kFeatureDLSS, sl::kFeatureDLSS_G, sl::kFeatureReflex };

// Streamline's warnings and errors, into our log (its info messages with VK8_SL_LOG=1).
void SlLog(sl::LogType type, const char* message)
{
    if (!message || (type == sl::LogType::eInfo && !s.verboseLog)) return;
    char text[600];
    std::snprintf(text, sizeof(text), "%s", message);
    size_t n = std::strlen(text);
    while (n > 0 && (text[n - 1] == '\n' || text[n - 1] == '\r')) text[--n] = 0;
    Trace("  SL %s: %s", type == sl::LogType::eError ? "error" : type == sl::LogType::eWarn ? "warning" : "info", text);
}

template <typename T>
bool Resolve(const char* name, T*& out)
{
    out = reinterpret_cast<T*>(reinterpret_cast<void*>(GetProcAddress(s.module, name)));
    return out != nullptr;
}

// An environment switch: 0 / 1, or -1 when not set.
int EnvSwitch(const char* name)
{
    char b[8] = {};
    if (GetEnvironmentVariableA(name, b, sizeof(b)) == 0) return -1;
    return b[0] == '0' ? 0 : 1;
}

// The folder of the game's executable, with a trailing backslash.
bool GameFolder(wchar_t* out, size_t size)
{
    const DWORD n = GetModuleFileNameW(nullptr, out, (DWORD)size);
    if (n == 0 || n >= size) return false;
    wchar_t* slash = wcsrchr(out, L'\\');
    if (!slash) return false;
    slash[1] = 0;
    return true;
}

bool LoadInterposer()
{
    if (s.module) return true;
    wchar_t folder[MAX_PATH] = {}, path[MAX_PATH] = {};
    if (!GameFolder(folder, MAX_PATH)) return false;
    std::swprintf(path, MAX_PATH, L"%lssl.interposer.dll", folder);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
        Trace("  Streamline: sl.interposer.dll not next to the game (scripts/win64/fetch-upscalers.py); no DLSS");
        return false;
    }
    // Only NVIDIA's signed module is loaded (Streamline's own advice).
    if (!sl::security::verifyEmbeddedSignature(path)) {
        Trace("  Streamline: sl.interposer.dll is not signed by NVIDIA; not used");
        return false;
    }
    s.module = LoadLibraryW(path);
    if (!s.module) {
        Trace("  Streamline: sl.interposer.dll could not be loaded (%lu)", GetLastError());
        return false;
    }
    bool ok = Resolve("slInit", s.init) && Resolve("slShutdown", s.shutdown) &&
              Resolve("slIsFeatureSupported", s.isFeatureSupported) &&
              Resolve("slGetFeatureFunction", s.getFeatureFunction) &&
              Resolve("slGetNewFrameToken", s.getNewFrameToken) &&
              Resolve("slSetConstants", s.setConstants) &&
              Resolve("slSetTagForFrame", s.setTagForFrame) &&
              Resolve("slEvaluateFeature", s.evaluateFeature) &&
              Resolve("slFreeResources", s.freeResources);
    s.gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(reinterpret_cast<void*>(GetProcAddress(s.module, "vkGetInstanceProcAddr")));
    s.gdpa = reinterpret_cast<PFN_vkGetDeviceProcAddr>(reinterpret_cast<void*>(GetProcAddress(s.module, "vkGetDeviceProcAddr")));
    if (!ok || !s.gipa || !s.gdpa) {
        Trace("  Streamline: sl.interposer.dll lacks expected entry points; not used");
        FreeLibrary(s.module);
        s.module = nullptr;
        return false;
    }
    return true;
}

// Is the GPU Vulkan will pick an NVIDIA one?  (The device probe's choice, which
// is the renderer's: a discrete GPU first.)
bool NvidiaGpu()
{
    VK8_DeviceInfo info = {};
    if (!VK8_ProbeDeviceInfo(&info)) return false;
    return info.vendorID == 0x10DE;
}

void ToFloat4x4(const float m[16], sl::float4x4& out)
{
    static_assert(sizeof(sl::float4x4) == sizeof(float) * 16, "sl::float4x4 is 16 floats");
    std::memcpy(&out, m, sizeof(float) * 16);
}

sl::Resource Image(const UpscaleImage& im, VkImageLayout layout)
{
    sl::Resource r(sl::ResourceType::eTex2d, (void*)im.image, (void*)im.memory, (void*)im.view, (uint32_t)layout);
    r.width        = g.extent.width;
    r.height       = g.extent.height;
    r.nativeFormat = (uint32_t)im.format;
    r.mipLevels    = 1;
    r.arrayLayers  = 1;
    r.flags        = 0;   // VkImageCreateFlags
    r.usage        = (uint32_t)im.usage;
    return r;
}

// DLSS's mode for a render scale: the nearest of its fixed ratios.
sl::DLSSMode ModeForScale(float scale)
{
    if (scale >= 0.999f) return sl::DLSSMode::eDLAA;
    struct { float ratio; sl::DLSSMode mode; } const modes[] = {
        { 1.0f / 3.0f, sl::DLSSMode::eUltraPerformance },
        { 0.5f,        sl::DLSSMode::eMaxPerformance },
        { 0.58f,       sl::DLSSMode::eBalanced },
        { 2.0f / 3.0f, sl::DLSSMode::eMaxQuality },
    };
    sl::DLSSMode best = sl::DLSSMode::eMaxQuality;
    float bestDist = 10.0f;
    for (const auto& m : modes) {
        const float d = std::fabs(m.ratio - scale);
        if (d < bestDist) { bestDist = d; best = m.mode; }
    }
    return best;
}

const char* ModeName(sl::DLSSMode m)
{
    switch (m) {
    case sl::DLSSMode::eDLAA:             return "DLAA";
    case sl::DLSSMode::eMaxQuality:       return "quality";
    case sl::DLSSMode::eBalanced:         return "balanced";
    case sl::DLSSMode::eMaxPerformance:   return "performance";
    case sl::DLSSMode::eUltraPerformance: return "ultra performance";
    default:                              return "off";
    }
}

// The DLSS calls are third-party code in our frame: a fault turns DLSS off.
sl::Result GuardedEvaluate(VkCommandBuffer cmd, const sl::ResourceTag* tags, uint32_t numTags)
{
    sl::Result rc = sl::Result::eErrorInvalidParameter;
    VK8_SEH_TRY {
        const sl::ViewportHandle viewport(0u);
        rc = s.setTagForFrame(*s.frame, viewport, tags, numTags, reinterpret_cast<sl::CommandBuffer*>(cmd));
        if (rc == sl::Result::eOk) {
            const sl::BaseStructure* inputs[] = { &viewport };
            rc = s.evaluateFeature(sl::kFeatureDLSS, *s.frame, inputs, 1, reinterpret_cast<sl::CommandBuffer*>(cmd));
        }
    }
    VK8_SEH_EXCEPT("DLSS") {
        rc = sl::Result::eErrorInvalidParameter;
    }
    return rc;
}

sl::Result GuardedTag(VkCommandBuffer cmd, const sl::ResourceTag* tags, uint32_t numTags)
{
    sl::Result rc = sl::Result::eErrorInvalidParameter;
    VK8_SEH_TRY {
        rc = s.setTagForFrame(*s.frame, sl::ViewportHandle(0u), tags, numTags, reinterpret_cast<sl::CommandBuffer*>(cmd));
    }
    VK8_SEH_EXCEPT("Streamline tags") {
        rc = sl::Result::eErrorInvalidParameter;
    }
    return rc;
}

void Marker(sl::PCLMarker marker)
{
    if (!s.pcl || !s.frame) return;
    VK8_SEH_TRY {
        s.pclSetMarker(marker, *s.frame);
    }
    VK8_SEH_EXCEPT("Streamline marker") {
        s.pcl = false;
    }
}

// A new frame token (the frame's index in Streamline's markers and constants).
void NewFrame()
{
    s.frame = nullptr;
    sl::FrameToken* token = nullptr;
    const uint32_t index = ++s.frameIndex;
    if (s.getNewFrameToken(token, &index) == sl::Result::eOk) s.frame = token;
    s.framePresented = false;
    s.simEnded = s.renderStarted = false;
    s.constantsSet = s.dlssgInputs = s.dlssgHudless = false;
}

// Reflex's mode: the one asked for, at least on with DLSS frame generation.
void ApplyReflex()
{
    if (!s.reflex) return;
    int mode = s.lowLatency;
    // (Also while DLSS-G is still on: it is switched off first, Reflex a frame later.)
    if (mode == VK8_LOWLATENCY_OFF &&
        ((s.dlssg && !s.dlssgFailed && g.frameGen == VK8_FRAMEGEN_DLSS) || s.dlssgOn))
        mode = VK8_LOWLATENCY_ON;
    if (mode == s.reflexMode) return;
    sl::ReflexOptions options = {};
    options.mode = mode == VK8_LOWLATENCY_BOOST ? sl::ReflexMode::eLowLatencyWithBoost :
                   mode == VK8_LOWLATENCY_ON    ? sl::ReflexMode::eLowLatency : sl::ReflexMode::eOff;
    sl::Result rc = sl::Result::eErrorInvalidParameter;
    VK8_SEH_TRY {
        rc = s.reflexSetOptions(options);
    }
    VK8_SEH_EXCEPT("Reflex options") {
        rc = sl::Result::eErrorInvalidParameter;
    }
    if (mode != VK8_LOWLATENCY_OFF && s.reflexMode <= VK8_LOWLATENCY_OFF) s.reflexOnSince = s.frameIndex;
    s.reflexMode = mode;
    Trace("  Reflex (Streamline): %s (%d)", mode == VK8_LOWLATENCY_BOOST ? "on + boost" : mode ? "on" : "off", (int)rc);
}

void SetDlssgMode(bool on)
{
    if (!s.dlssgSetOptions || on == s.dlssgOn) return;
    sl::DLSSGOptions options = {};
    options.mode = on ? sl::DLSSGMode::eOn : sl::DLSSGMode::eOff;
    options.numFramesToGenerate = 1;
    // Kept while off: it is off in every frame without the 3D scene (menus, loading).
    options.flags = sl::DLSSGFlags::eRetainResourcesWhenOff;
    sl::Result rc = sl::Result::eErrorInvalidParameter;
    VK8_SEH_TRY {
        rc = s.dlssgSetOptions(sl::ViewportHandle(0u), options);
    }
    VK8_SEH_EXCEPT("DLSS-G options") {
        rc = sl::Result::eErrorInvalidParameter;
    }
    if (rc != sl::Result::eOk) {
        Trace("  DLSS frame generation: setting the mode failed (%d); off", (int)rc);
        s.dlssgFailed = true;
        return;
    }
    s.dlssgOn = on;
    Trace("  DLSS frame generation %s (frame %u)", on ? "on" : "off", s.frameIndex);
}

} // namespace

bool vk8::SlStartup()
{
    g.streamline = false;
    if (s.disabled) return false;
    // Streamline costs seconds at start-up (NVIDIA's NGX looks the GPU over):
    // only when DLSS or DLSS frame generation is chosen (choosing them later
    // takes a restart),
    // or VK8_STREAMLINE=1; never with VK8_STREAMLINE=0.
    const int force = EnvSwitch("VK8_STREAMLINE");
    if (force == 0) {
        Trace("  Streamline: off (VK8_STREAMLINE=0)");
        s.disabled = true;
        return false;
    }
    if (force != 1 && g.upscaler != VK8_UPSCALER_DLSS && g.frameGen != VK8_FRAMEGEN_DLSS) return false;
    if (!NvidiaGpu()) {
        Trace("  Streamline: not an NVIDIA GPU; no DLSS");
        return false;
    }
    if (!LoadInterposer()) { s.disabled = true; return false; }

    {
        char b[8] = {};
        s.verboseLog = GetEnvironmentVariableA("VK8_SL_LOG", b, sizeof(b)) > 0 && b[0] == '1';
    }
    wchar_t folder[MAX_PATH] = {};
    GameFolder(folder, MAX_PATH);
    const wchar_t* pluginPaths[] = { folder };

    sl::Preferences pref = {};
    pref.showConsole       = false;
    pref.logLevel          = sl::LogLevel::eDefault;
    pref.pathsToPlugins    = pluginPaths;
    pref.numPathsToPlugins = 1;
    pref.pathToLogsAndData = nullptr;              // no log file
    pref.logMessageCallback = SlLog;
    // We restore our own command buffer state after DLSS; we drive the
    // instance / device / present ourselves; no downloads from the internet.
    pref.flags             = sl::PreferenceFlags::eDisableCLStateTracking | sl::PreferenceFlags::eUseManualHooking |
                             sl::PreferenceFlags::eUseFrameBasedResourceTagging;
    pref.featuresToLoad    = kFeatures;
    pref.numFeaturesToLoad = (uint32_t)(sizeof(kFeatures) / sizeof(kFeatures[0]));
    pref.engine            = sl::EngineType::eCustom;
    pref.engineVersion     = "CustomSageEngine vk8";
    pref.projectId         = "6f1c3a2e-8b4d-4e59-9a7c-2d0e5b8f41c3";
    pref.renderAPI         = sl::RenderAPI::eVulkan;

    sl::Result rc = sl::Result::eErrorInvalidParameter;
    VK8_SEH_TRY {
        rc = s.init(pref, sl::kSDKVersion);
    }
    VK8_SEH_EXCEPT("slInit") {
        rc = sl::Result::eErrorInvalidParameter;
    }
    if (rc != sl::Result::eOk) {
        Trace("  Streamline: slInit failed (%d); no DLSS", (int)rc);
        s.disabled = true;
        return false;
    }
    s.initialised = true;

    // From here the renderer's instance and device go through Streamline.
    g_api.gipa = s.gipa;
    g_api.gdpa = s.gdpa;
    g_api.CreateInstance = reinterpret_cast<PFN_vkCreateInstance>(s.gipa(VK_NULL_HANDLE, "vkCreateInstance"));
    if (!g_api.CreateInstance) {
        SlShutdown();
        s.disabled = true;
        return false;
    }
    g.streamline = true;
    return true;
}

void vk8::SlDisable()
{
    s.disabled = true;
}

void vk8::SlDeviceReady()
{
    s.dlss = false;
    if (!g.streamline || !s.initialised) return;
    sl::AdapterInfo adapter = {};
    adapter.vkPhysicalDevice = (void*)g.physicalDevice;
    const sl::Result rc = s.isFeatureSupported(sl::kFeatureDLSS, adapter);
    if (rc != sl::Result::eOk) {
        Trace("  DLSS: not supported on this GPU / driver (%d)", (int)rc);
        return;
    }
    void* fn = nullptr;
    if (s.getFeatureFunction(sl::kFeatureDLSS, "slDLSSGetOptimalSettings", fn) == sl::Result::eOk)
        s.dlssGetOptimalSettings = reinterpret_cast<PFun_slDLSSGetOptimalSettings*>(fn);
    fn = nullptr;
    if (s.getFeatureFunction(sl::kFeatureDLSS, "slDLSSSetOptions", fn) == sl::Result::eOk)
        s.dlssSetOptions = reinterpret_cast<PFun_slDLSSSetOptions*>(fn);
    if (!s.dlssGetOptimalSettings || !s.dlssSetOptions) {
        Trace("  DLSS: the DLSS functions are missing; no DLSS");
        return;
    }
    s.dlss = true;
    Trace("  DLSS: available");

    // Latency markers (PCL), Reflex, DLSS frame generation.
    fn = nullptr;
    if (s.isFeatureSupported(sl::kFeaturePCL, adapter) == sl::Result::eOk &&
        s.getFeatureFunction(sl::kFeaturePCL, "slPCLSetMarker", fn) == sl::Result::eOk && fn) {
        s.pclSetMarker = reinterpret_cast<PFun_slPCLSetMarker*>(fn);
        s.pcl = true;
    }
    if (s.isFeatureSupported(sl::kFeatureReflex, adapter) == sl::Result::eOk) {
        fn = nullptr;
        if (s.getFeatureFunction(sl::kFeatureReflex, "slReflexSetOptions", fn) == sl::Result::eOk)
            s.reflexSetOptions = reinterpret_cast<PFun_slReflexSetOptions*>(fn);
        fn = nullptr;
        if (s.getFeatureFunction(sl::kFeatureReflex, "slReflexSleep", fn) == sl::Result::eOk)
            s.reflexSleep = reinterpret_cast<PFun_slReflexSleep*>(fn);
        fn = nullptr;
        if (s.getFeatureFunction(sl::kFeatureReflex, "slReflexGetState", fn) == sl::Result::eOk)
            s.reflexGetState = reinterpret_cast<PFun_slReflexGetState*>(fn);
        s.reflex = s.pcl && s.reflexSetOptions && s.reflexSleep;
    }
    s.reflexMode = -1;
    const sl::Result g_rc = s.isFeatureSupported(sl::kFeatureDLSS_G, adapter);
    if (g_rc == sl::Result::eOk && s.reflex) {
        fn = nullptr;
        if (s.getFeatureFunction(sl::kFeatureDLSS_G, "slDLSSGSetOptions", fn) == sl::Result::eOk)
            s.dlssgSetOptions = reinterpret_cast<PFun_slDLSSGSetOptions*>(fn);
        fn = nullptr;
        if (s.getFeatureFunction(sl::kFeatureDLSS_G, "slDLSSGGetState", fn) == sl::Result::eOk)
            s.dlssgGetState = reinterpret_cast<PFun_slDLSSGGetState*>(fn);
        s.dlssg = s.dlssgSetOptions && s.dlssgGetState;
    }
    // (DLSS frame generation keeps Reflex on: ApplyReflex.)
    Trace("  DLSS frame generation: %s (%d; latency markers %s, Reflex %s)",
          s.dlssg ? "available" : g_rc != sl::Result::eOk ? "not supported on this GPU / system" : "not available",
          (int)g_rc, s.pcl ? "yes" : "no", s.reflex ? "available" : "not available");
    ApplyReflex();
}

void vk8::SlShutdown()
{
    if (s.initialised) {
        DlssRelease();
        VK8_SEH_TRY {
            s.shutdown();
        }
        VK8_SEH_EXCEPT("slShutdown") {
        }
        s.initialised = false;
    }
    s.dlss = false;
    s.dlssg = s.dlssgOn = false;
    s.pcl = s.reflex = false;
    s.reflexMode = -1;
    s.frame = nullptr;
    s.framePresented = true;
    s.mode = sl::DLSSMode::eOff;
    s.modeOutput = { 0, 0 };
    // Back to the loader for whatever is made next (the module stays loaded:
    // the functions resolved through it are still called while tearing down).
    if (g_api.loaderGipa) {
        g_api.gipa = g_api.loaderGipa;
        g_api.gdpa = g_api.loaderGdpa;
        g_api.CreateInstance = g_api.loaderCreateInstance;
    }
    g.streamline = false;
}

void vk8::SlBeginFrame()
{
    if (!s.initialised) return;
    // Normally the frame began with the simulation (VK8_FrameMarker); else here.
    if (s.framePresented || !s.frame) NewFrame();
    if (!s.simEnded) { Marker(sl::PCLMarker::eSimulationEnd); s.simEnded = true; }
    if (!s.renderStarted) { Marker(sl::PCLMarker::eRenderSubmitStart); s.renderStarted = true; }
}

void vk8::SlFrameMarker(int marker)
{
    if (!s.initialised) return;
    switch (marker) {
    case VK8_MARKER_SIMULATION_START:
        if (!s.framePresented && s.frame) {
            // (a frame without a present: its token goes on)
        } else {
            NewFrame();
        }
        // Reflex: wait here, before the input is read, so it is fresher when drawn.
        ApplyReflex();
        if (s.reflex && s.reflexMode != VK8_LOWLATENCY_OFF && s.frame) {
            VK8_SEH_TRY {
                s.reflexSleep(*s.frame);
            }
            VK8_SEH_EXCEPT("Reflex sleep") {
                s.reflex = false;
            }
        }
        Marker(sl::PCLMarker::eSimulationStart);
        break;
    case VK8_MARKER_RENDER_START:
        if (s.framePresented || !s.frame) NewFrame();
        if (!s.simEnded) { Marker(sl::PCLMarker::eSimulationEnd); s.simEnded = true; }
        if (!s.renderStarted) { Marker(sl::PCLMarker::eRenderSubmitStart); s.renderStarted = true; }
        break;
    default:
        break;
    }
}

void vk8::SlSubmitted()
{
    if (!s.initialised || !s.frame) return;
    Marker(sl::PCLMarker::eRenderSubmitEnd);
}

void vk8::SlBeforePresent(bool scene)
{
    if (!s.initialised) return;
    // DLSS frame generation for this frame: only with its inputs (3D scene).
    if (s.dlssg && !s.dlssgFailed) {
        // DLSS-G needs Reflex on from a frame before (frame generation switched on
        // while running: Reflex at once, DLSS-G from the next frame).
        ApplyReflex();
        const bool reflexReady = s.reflexMode > VK8_LOWLATENCY_OFF && s.reflexOnSince < s.frameIndex;
        const bool on = g.frameGen == VK8_FRAMEGEN_DLSS && scene && s.dlssgInputs && s.dlssgHudless && reflexReady;
        SetDlssgMode(on);
        if (s.dlssgOn) ++s.dlssgFrames; else ++s.dlssgOffFrames;
        if ((s.dlssgFrames + s.dlssgOffFrames) % 600 == 0) {
            sl::DLSSGState state = {};
            if (s.dlssgGetState && s.dlssgGetState(sl::ViewportHandle(0u), state, nullptr) == sl::Result::eOk)
                Trace("  DLSS frame generation: %u frames with it, %u without; status %u, %u frames shown last present",
                      s.dlssgFrames, s.dlssgOffFrames, (unsigned)state.status, state.numFramesActuallyPresented);
        }
    }
    Marker(sl::PCLMarker::ePresentStart);
}

void vk8::SlAfterPresent()
{
    if (!s.initialised) return;
    Marker(sl::PCLMarker::ePresentEnd);
    s.framePresented = true;
}

bool vk8::DlssgActive()
{
    return s.initialised && s.dlssg && !s.dlssgFailed && g.frameGen == VK8_FRAMEGEN_DLSS;
}

bool vk8::DlssgAvailable()
{
    return s.initialised && s.dlssg && !s.dlssgFailed;
}

extern "C" int VK8_StreamlineAfterRestart(void)
{
    if (s.initialised || EnvSwitch("VK8_STREAMLINE") == 0) return 0;
    if (g.deviceInfo.vendorID != 0x10DE) return 0;
    wchar_t folder[MAX_PATH] = {}, path[MAX_PATH] = {};
    if (!GameFolder(folder, MAX_PATH)) return 0;
    std::swprintf(path, MAX_PATH, L"%lssl.interposer.dll", folder);
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES ? 1 : 0;
}

// --- Reflex (low latency, vk8_latency.cpp) ----------------------------------------------
void vk8::SlSetLowLatency(int mode)
{
    s.lowLatency = mode;   // (applied at the next simulation start)
}

int vk8::SlLowLatency()
{
    return s.initialised && s.reflex && s.reflexMode > 0 ? s.reflexMode : VK8_LOWLATENCY_OFF;
}

bool vk8::SlReflexAvailable()
{
    return s.initialised && s.reflex;
}

namespace {
// (A leaf: __try needs a function without objects to unwind, C2712.)
sl::Result GuardedReflexState(sl::ReflexState& state)
{
    VK8_SEH_TRY {
        return s.reflexGetState(state);
    }
    VK8_SEH_EXCEPT("Reflex state") {
        return sl::Result::eErrorInvalidParameter;
    }
}
} // namespace

// The driver's measurements of the frames since the last report.
void vk8::SlLatencyReport()
{
    if (!s.initialised || !s.reflex || !s.reflexGetState) return;
    static sl::ReflexState state;
    static uint64_t lastReported = 0;
    state = sl::ReflexState{};
    const sl::Result rc = GuardedReflexState(state);
    if (rc != sl::Result::eOk || !state.latencyReportAvailable) {
        Trace("  latency (Reflex, Streamline): no report (%d)", (int)rc);
        return;
    }
    LatencySamples samples;
    for (const sl::ReflexReport& r : state.frameReport) {
        if (r.frameID <= lastReported) continue;
        samples.Add(r.frameID, r.simStartTime, r.presentStartTime, r.gpuRenderStartTime, r.gpuRenderEndTime);
    }
    if (samples.count) lastReported = samples.lastId;
    samples.Print("Reflex, Streamline", SlLowLatency());
}

void vk8::SlFrameInputs(VkCommandBuffer cmd, const UpscaleInput& in)
{
    if (!s.initialised || !s.frame) return;
    if (!s.constantsSet) {
        sl::Constants c = {};
        ToFloat4x4(in.viewToClip, c.cameraViewToClip);
        ToFloat4x4(in.clipToView, c.clipToCameraView);
        static const float kIdentity[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
        ToFloat4x4(kIdentity, c.clipToLensClip);
        ToFloat4x4(in.clipToPrevClip, c.clipToPrevClip);
        ToFloat4x4(in.prevClipToClip, c.prevClipToClip);
        // Same sense as FSR's (checked: the picture lines up with the full-size one).
        c.jitterOffset = { in.jitter[0], in.jitter[1] };
        c.mvecScale    = { 1.0f, 1.0f };   // the motion vectors are in UV units of the picture
        c.cameraPinholeOffset = { 0.0f, 0.0f };
        c.cameraPos   = { in.cameraPos[0], in.cameraPos[1], in.cameraPos[2] };
        c.cameraUp    = { in.cameraUp[0], in.cameraUp[1], in.cameraUp[2] };
        c.cameraRight = { in.cameraRight[0], in.cameraRight[1], in.cameraRight[2] };
        c.cameraFwd   = { in.cameraFwd[0], in.cameraFwd[1], in.cameraFwd[2] };
        c.cameraNear  = in.cameraNear;
        c.cameraFar   = in.cameraFar;
        c.cameraFOV   = in.fovY;
        c.cameraAspectRatio = in.aspect;
        c.motionVectorsInvalidValue = 0.0f;
        c.depthInverted         = sl::Boolean::eFalse;
        c.cameraMotionIncluded  = sl::Boolean::eTrue;
        c.motionVectors3D       = sl::Boolean::eFalse;
        c.reset                 = in.reset ? sl::Boolean::eTrue : sl::Boolean::eFalse;
        c.orthographicProjection = sl::Boolean::eFalse;
        c.motionVectorsDilated  = sl::Boolean::eFalse;
        c.motionVectorsJittered = sl::Boolean::eFalse;
        sl::Result rc = sl::Result::eErrorInvalidParameter;
        VK8_SEH_TRY {
            rc = s.setConstants(c, *s.frame, sl::ViewportHandle(0u));
        }
        VK8_SEH_EXCEPT("Streamline constants") {
            rc = sl::Result::eErrorInvalidParameter;
        }
        s.constantsSet = rc == sl::Result::eOk;
    }
    if (DlssgActive() && s.constantsSet) {
        // DLSS-G reads them when the frame is presented: the depth buffer is
        // cleared for the interface before then, so it is copied now; the
        // motion vectors stay until the next frame.
        sl::Resource depth    = Image(in.depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        sl::Resource velocity = Image(in.velocity, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        sl::SubresourceRange depthRange = {};
        depthRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        depthRange.levelCount = 1;
        depthRange.layerCount = 1;
        depth.next = &depthRange;
        const sl::Extent scene = { 0, 0, in.render.width, in.render.height };
        const sl::ResourceTag tags[] = {
            sl::ResourceTag(&depth,    sl::kBufferTypeDepth,         sl::ResourceLifecycle::eOnlyValidNow,      &scene),
            sl::ResourceTag(&velocity, sl::kBufferTypeMotionVectors, sl::ResourceLifecycle::eValidUntilPresent, &scene),
        };
        s.dlssgInputs = GuardedTag(cmd, tags, 2) == sl::Result::eOk;
        g.boundPipeline = VK_NULL_HANDLE;   // (a copy may have been recorded)
        g.boundSet      = VK_NULL_HANDLE;
    }
}

void vk8::SlHudless(VkCommandBuffer cmd, const UpscaleImage& hudless)
{
    if (!DlssgActive() || !s.frame || !s.dlssgInputs) return;
    sl::Resource image = Image(hudless, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    const sl::Extent window = { 0, 0, g.extent.width, g.extent.height };
    const sl::ResourceTag tag(&image, sl::kBufferTypeHUDLessColor, sl::ResourceLifecycle::eValidUntilPresent, &window);
    s.dlssgHudless = GuardedTag(cmd, &tag, 1) == sl::Result::eOk;
}

bool vk8::DlssAvailable()
{
    return s.initialised && s.dlss && !s.dlssFailed;
}

bool vk8::DlssPrepare(VkExtent2D output, float renderScale, VkExtent2D* render)
{
    if (!DlssAvailable() || !render) return false;
    const sl::DLSSMode mode = ModeForScale(renderScale);
    if (mode != s.mode || output.width != s.modeOutput.width || output.height != s.modeOutput.height) {
        sl::DLSSOptions options = {};
        options.mode            = mode;
        options.outputWidth     = output.width;
        options.outputHeight    = output.height;
        options.colorBuffersHDR = sl::Boolean::eFalse;   // the picture as the display shows it
        options.useAutoExposure = sl::Boolean::eFalse;
        options.preExposure     = 1.0f;
        options.exposureScale   = 1.0f;
        sl::DLSSOptimalSettings settings = {};
        if (s.dlssGetOptimalSettings(options, settings) != sl::Result::eOk ||
            s.dlssSetOptions(sl::ViewportHandle(0u), options) != sl::Result::eOk) {
            Trace("  DLSS: setting the %s mode for %ux%u failed; DLSS off", ModeName(mode), output.width, output.height);
            s.dlssFailed = true;
            return false;
        }
        s.mode = mode;
        s.modeOutput = output;
        s.renderOptimal = { settings.optimalRenderWidth, settings.optimalRenderHeight };
        s.renderMin = { settings.renderWidthMin, settings.renderHeightMin };
        s.renderMax = { settings.renderWidthMax, settings.renderHeightMax };
        Trace("  DLSS %s for %ux%u: render %ux%u (range %ux%u - %ux%u)", ModeName(mode), output.width, output.height,
              s.renderOptimal.width, s.renderOptimal.height, s.renderMin.width, s.renderMin.height,
              s.renderMax.width, s.renderMax.height);
    }
    VkExtent2D r = *render;
    if (s.mode == sl::DLSSMode::eDLAA) {
        r = output;
    } else if (s.renderMin.width && s.renderMax.width && s.renderMin.height && s.renderMax.height) {
        // Dynamic resolution: our size, inside the mode's range.
        r.width  = std::min(std::max(r.width, s.renderMin.width), s.renderMax.width);
        r.height = std::min(std::max(r.height, s.renderMin.height), s.renderMax.height);
    } else if (s.renderOptimal.width && s.renderOptimal.height) {
        r = s.renderOptimal;
    }
    r.width  = std::min(r.width, output.width);
    r.height = std::min(r.height, output.height);
    *render = r;
    return true;
}

bool vk8::DlssDispatch(VkCommandBuffer cmd, const UpscaleInput& in, const UpscaleImage& output)
{
    if (!DlssAvailable() || !s.frame) return false;

    // The images as they are when DLSS runs; Streamline moves them into the
    // layouts DLSS needs and back.
    sl::Resource color    = Image(in.color, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    sl::Resource depth    = Image(in.depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    sl::Resource velocity = Image(in.velocity, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    sl::Resource out      = Image(output, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    // The depth image also has stencil: DLSS reads the depth aspect.
    sl::SubresourceRange depthRange = {};
    depthRange.aspectMask     = VK_IMAGE_ASPECT_DEPTH_BIT;
    depthRange.baseMipLevel   = 0;
    depthRange.levelCount     = 1;
    depthRange.baseArrayLayer = 0;
    depthRange.layerCount     = 1;
    depth.next = &depthRange;

    // The scene is in the top left part of the window-sized images.
    const sl::Extent scene  = { 0, 0, in.render.width, in.render.height };
    const sl::Extent window = { 0, 0, g.extent.width, g.extent.height };
    const sl::ResourceTag tags[] = {
        sl::ResourceTag(&color,    sl::kBufferTypeScalingInputColor,  sl::ResourceLifecycle::eValidUntilEvaluate, &scene),
        sl::ResourceTag(&depth,    sl::kBufferTypeDepth,              sl::ResourceLifecycle::eValidUntilEvaluate, &scene),
        sl::ResourceTag(&velocity, sl::kBufferTypeMotionVectors,      sl::ResourceLifecycle::eValidUntilEvaluate, &scene),
        sl::ResourceTag(&out,      sl::kBufferTypeScalingOutputColor, sl::ResourceLifecycle::eValidUntilEvaluate, &window),
    };

    // (The frame's constants were set with SlFrameInputs.)
    if (!s.constantsSet) return false;
    const sl::Result rc = GuardedEvaluate(cmd, tags, (uint32_t)(sizeof(tags) / sizeof(tags[0])));
    s.resources = true;
    // DLSS bound its own compute pipelines and descriptor sets.
    g.boundPipeline = VK_NULL_HANDLE;
    g.boundSet      = VK_NULL_HANDLE;
    if (rc != sl::Result::eOk) {
        Trace("  DLSS: evaluation failed (%d); DLSS off", (int)rc);
        s.dlssFailed = true;
        return false;
    }
    if (in.reset) ++s.resets;
    if (s.evaluations % 600 == 599) Trace("  DLSS: %u frames upscaled, %u with the history reset", s.evaluations + 1, s.resets);
    if (++s.evaluations == 1) Trace("  DLSS %s: first frame upscaled (%ux%u -> %ux%u)", ModeName(s.mode),
                                    in.render.width, in.render.height, g.extent.width, g.extent.height);
    return true;
}

void vk8::DlssRelease()
{
    if (!s.initialised || !s.resources) return;
    VK8_SEH_TRY {
        s.freeResources(sl::kFeatureDLSS, sl::ViewportHandle(0u));
    }
    VK8_SEH_EXCEPT("DLSS release") {
    }
    s.resources = false;
}
