// ---------------------------------------------------------------------------
// vk8_latency.cpp -- low latency: NVIDIA Reflex and AMD Anti-Lag 2.
//
// The game marks its frame (VK8_SetFrameMarker): the simulation starts before
// the input is read (the game loop), the drawing starts (W3DDisplay::draw); the
// backend marks the submit and the present.  With low latency on, the driver
// makes the game wait at the simulation start, so the frame begins as late as
// the GPU allows: the input is fresher when it is drawn and less work waits in
// the GPU's queue.
//
//  * Streamline running (DLSS chosen at start-up): its Reflex
//    (vk8_streamline.cpp; DLSS frame generation keeps it on).
//  * NVIDIA otherwise: VK_NV_low_latency2 directly.  The swapchain is made for
//    it, each frame has an ID that its submit and present carry, and the
//    markers are set with that ID; vkLatencySleepNV signals a semaphore when
//    the frame should begin.
//  * AMD: VK_AMD_anti_lag (Anti-Lag 2), called before the input is read and
//    before the present.
//
// Not with FSR frame generation: its own thread presents, with its own swapchain.
// Every 600 presents the latency the driver measured is logged (Reflex only).
// ---------------------------------------------------------------------------
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "vk8_internal.h"

using namespace vk8;

namespace {

struct LatencyState {
    // What the device was made with (LatencyDeviceChain).
    bool reflex = false;            // VK_NV_low_latency2 + VK_KHR_present_id (presentId on)
    bool antiLag = false;           // VK_AMD_anti_lag (antiLag on)
    VkPhysicalDevicePresentIdFeaturesKHR presentIdFeature = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR };
    VkPhysicalDeviceAntiLagFeaturesAMD   antiLagFeature   = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ANTI_LAG_FEATURES_AMD };

    PFN_vkSetLatencySleepModeNV setSleepMode = nullptr;
    PFN_vkLatencySleepNV        sleep = nullptr;
    PFN_vkSetLatencyMarkerNV    setMarker = nullptr;
    PFN_vkGetLatencyTimingsNV   getTimings = nullptr;
    PFN_vkAntiLagUpdateAMD      antiLagUpdate = nullptr;

    int mode = VK8_LOWLATENCY_OFF;  // asked for (VK8_SetLowLatency)

    // Reflex: the swapchain made for it, the sleep mode it was given.
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    int            swapchainMode = -1;
    VkSwapchainLatencyCreateInfoNV swapchainInfo = { VK_STRUCTURE_TYPE_SWAPCHAIN_LATENCY_CREATE_INFO_NV };
    VkSemaphore    sleepSemaphore = VK_NULL_HANDLE;   // timeline, signalled by the driver
    uint64_t       sleepValue = 0;
    bool           sleepFailed = false;
    // Anti-Lag: the mode it was given.
    int            antiLagMode = -1;

    // The frame: its ID (Reflex present ID, Anti-Lag frame index), the markers set.
    uint64_t frameId = 0;
    bool     framePresented = true;
    bool     simEnded = false, renderStarted = false;
    VkLatencySubmissionPresentIdNV submitId = { VK_STRUCTURE_TYPE_LATENCY_SUBMISSION_PRESENT_ID_NV };
    VkPresentIdKHR                 presentId = { VK_STRUCTURE_TYPE_PRESENT_ID_KHR };
    uint64_t                       presentIdValue = 0;

    // Statistics.
    unsigned presents = 0;
    unsigned sleeps = 0;            // Reflex waits since the last report
    double   sleepMs = 0.0;         // ... and their time
    uint64_t lastReported = 0;      // highest frame ID already in a report
};
LatencyState L;

double NowMs()
{
    LARGE_INTEGER now, freq;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    return (double)now.QuadPart * 1000.0 / (double)freq.QuadPart;
}

bool HasExtension(const std::vector<VkExtensionProperties>& list, const char* name)
{
    for (const VkExtensionProperties& e : list)
        if (std::strcmp(e.extensionName, name) == 0) return true;
    return false;
}

// Reflex through VK_NV_low_latency2 this frame: our own swapchain, made for it.
bool ReflexDirect()
{
    return L.reflex && !g.streamline && L.swapchain != VK_NULL_HANDLE && L.swapchain == g.swapchain;
}

bool AntiLagDirect()
{
    return L.antiLag && !g.streamline && !FgSwapchainActive();
}

void NewFrame()
{
    ++L.frameId;
    L.framePresented = false;
    L.simEnded = L.renderStarted = false;
}

void Marker(VkLatencyMarkerNV marker)
{
    if (!ReflexDirect()) return;
    VkSetLatencyMarkerInfoNV info = { VK_STRUCTURE_TYPE_SET_LATENCY_MARKER_INFO_NV };
    info.presentID = L.frameId;
    info.marker    = marker;
    L.setMarker(g.device, L.swapchain, &info);
}

// The mode in effect on the direct paths (BOOST is Reflex's only).
int DirectMode()
{
    if (L.mode == VK8_LOWLATENCY_BOOST && !L.reflex) return VK8_LOWLATENCY_ON;
    return L.mode;
}

void ApplyReflexMode()
{
    if (!ReflexDirect() || L.swapchainMode == DirectMode()) return;
    const int mode = DirectMode();
    VkLatencySleepModeInfoNV info = { VK_STRUCTURE_TYPE_LATENCY_SLEEP_MODE_INFO_NV };
    info.lowLatencyMode    = mode != VK8_LOWLATENCY_OFF ? VK_TRUE : VK_FALSE;
    info.lowLatencyBoost   = mode == VK8_LOWLATENCY_BOOST ? VK_TRUE : VK_FALSE;
    info.minimumIntervalUs = 0;
    const VkResult vr = L.setSleepMode(g.device, L.swapchain, &info);
    L.swapchainMode = mode;
    Trace("  Reflex: %s (%d)", mode == VK8_LOWLATENCY_BOOST ? "on + boost" : mode ? "on" : "off", (int)vr);
}

void ApplyAntiLagMode()
{
    if (!L.antiLag) return;
    const int mode = AntiLagDirect() && L.mode != VK8_LOWLATENCY_OFF ? VK8_LOWLATENCY_ON : VK8_LOWLATENCY_OFF;
    if (mode == L.antiLagMode) return;
    if (mode == VK8_LOWLATENCY_OFF) {
        VkAntiLagDataAMD data = { VK_STRUCTURE_TYPE_ANTI_LAG_DATA_AMD };
        data.mode = VK_ANTI_LAG_MODE_OFF_AMD;
        L.antiLagUpdate(g.device, &data);
    }
    L.antiLagMode = mode;
    Trace("  Anti-Lag 2: %s", mode ? "on" : "off");
}

void AntiLagStage(VkAntiLagStageAMD stage)
{
    if (!AntiLagDirect() || L.antiLagMode != VK8_LOWLATENCY_ON) return;
    VkAntiLagPresentationInfoAMD info = { VK_STRUCTURE_TYPE_ANTI_LAG_PRESENTATION_INFO_AMD };
    info.stage      = stage;
    info.frameIndex = L.frameId;
    VkAntiLagDataAMD data = { VK_STRUCTURE_TYPE_ANTI_LAG_DATA_AMD };
    data.mode              = VK_ANTI_LAG_MODE_ON_AMD;
    data.maxFPS            = 0;
    data.pPresentationInfo = &info;
    L.antiLagUpdate(g.device, &data);
}

// Reflex's wait: the driver signals the semaphore when the frame should begin.
void ReflexSleep()
{
    if (!ReflexDirect() || L.swapchainMode == VK8_LOWLATENCY_OFF || L.sleepFailed ||
        L.sleepSemaphore == VK_NULL_HANDLE) return;
    VkLatencySleepInfoNV info = { VK_STRUCTURE_TYPE_LATENCY_SLEEP_INFO_NV };
    info.signalSemaphore = L.sleepSemaphore;
    info.value           = ++L.sleepValue;
    if (L.sleep(g.device, L.swapchain, &info) != VK_SUCCESS) {
        Trace("  Reflex: vkLatencySleepNV failed; no more waits");
        L.sleepFailed = true;
        return;
    }
    VkSemaphoreWaitInfo wait = { VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO };
    wait.semaphoreCount = 1;
    wait.pSemaphores    = &L.sleepSemaphore;
    wait.pValues        = &L.sleepValue;
    // (Never more than a fraction of a second: a frame that waits that long has
    // nothing to gain, and a driver that never signals must not stop the game.)
    const double start = NowMs();
    if (g_api.WaitSemaphores(g.device, &wait, 200000000ull) == VK_TIMEOUT) {
        Trace("  Reflex: the sleep was not signalled within 200 ms; no more waits");
        L.sleepFailed = true;
    }
    ++L.sleeps;
    L.sleepMs += NowMs() - start;
}

// The driver's measurements of the frames since the last report: from the
// simulation start to the end of the GPU's work.
void ReportReflexDirect()
{
    if (!ReflexDirect() || !L.getTimings) return;
    VkGetLatencyMarkerInfoNV info = { VK_STRUCTURE_TYPE_GET_LATENCY_MARKER_INFO_NV };
    L.getTimings(g.device, L.swapchain, &info);
    if (info.timingCount == 0) {
        Trace("  latency (Reflex): no measurements yet");
        return;
    }
    std::vector<VkLatencyTimingsFrameReportNV> reports(info.timingCount);
    for (VkLatencyTimingsFrameReportNV& r : reports) { r = {}; r.sType = VK_STRUCTURE_TYPE_LATENCY_TIMINGS_FRAME_REPORT_NV; }
    info.pTimings = reports.data();
    L.getTimings(g.device, L.swapchain, &info);
    LatencySamples s;
    for (uint32_t i = 0; i < info.timingCount; ++i) {
        const VkLatencyTimingsFrameReportNV& r = reports[i];
        if (r.presentID <= L.lastReported) { ++s.old; continue; }
        s.Add(r.presentID, r.simStartTimeUs, r.presentStartTimeUs, r.gpuRenderStartTimeUs, r.gpuRenderEndTimeUs);
    }
    if (std::getenv("VK8_LATENCY_DEBUG") && info.timingCount > 0) {
        const VkLatencyTimingsFrameReportNV& r = reports[info.timingCount - 1];
        Trace("  latency debug: %u reports, frame %llu: input %llu sim %llu-%llu submit %llu-%llu present %llu-%llu driver %llu-%llu queue %llu-%llu gpu %llu-%llu",
              info.timingCount, (unsigned long long)r.presentID, (unsigned long long)r.inputSampleTimeUs,
              (unsigned long long)r.simStartTimeUs, (unsigned long long)r.simEndTimeUs,
              (unsigned long long)r.renderSubmitStartTimeUs, (unsigned long long)r.renderSubmitEndTimeUs,
              (unsigned long long)r.presentStartTimeUs, (unsigned long long)r.presentEndTimeUs,
              (unsigned long long)r.driverStartTimeUs, (unsigned long long)r.driverEndTimeUs,
              (unsigned long long)r.osRenderQueueStartTimeUs, (unsigned long long)r.osRenderQueueEndTimeUs,
              (unsigned long long)r.gpuRenderStartTimeUs, (unsigned long long)r.gpuRenderEndTimeUs);
    }
    if (s.count) L.lastReported = s.lastId;
    s.Print("Reflex", DirectMode());
    if (L.sleeps)
        Trace("  Reflex: %u waits since the last report, %.2f ms each (frame %llu)", L.sleeps, L.sleepMs / L.sleeps,
              (unsigned long long)L.frameId);
    L.sleeps = 0;
    L.sleepMs = 0.0;
}

} // namespace

// --- shared with vk8_streamline.cpp -----------------------------------------------------
void vk8::LatencySamples::Add(uint64_t id, uint64_t simStart, uint64_t presentStart, uint64_t gpuStart, uint64_t gpuEnd)
{
    if (simStart == 0 || gpuEnd <= simStart || gpuEnd - simStart > 1000000) { ++incomplete; return; }   // (or over a second)
    const double total = (double)(gpuEnd - simStart) / 1000.0;
    totalMs += total;
    maxMs    = std::max(maxMs, total);
    if (presentStart > simStart) cpuMs += (double)(presentStart - simStart) / 1000.0;
    if (gpuEnd > gpuStart && gpuStart != 0) gpuMs += (double)(gpuEnd - gpuStart) / 1000.0;
    ++count;
    lastId = std::max(lastId, id);
}

void vk8::LatencySamples::Print(const char* what, int mode) const
{
    if (count == 0) {
        Trace("  latency (%s): no new measurements (%u already reported, %u incomplete)", what, old, incomplete);
        return;
    }
    Trace("  latency (%s %s): %u frames, simulation start to GPU done %.2f ms (max %.2f), of it CPU to present %.2f ms, GPU %.2f ms",
          what, mode == VK8_LOWLATENCY_BOOST ? "on + boost" : mode ? "on" : "off", count,
          totalMs / count, maxMs, cpuMs / count, gpuMs / count);
}

// --- device and swapchain (vk8_core.cpp) -------------------------------------------------
const void* vk8::LatencyDeviceChain(const void* next, const char** extensions, uint32_t* count, uint32_t max)
{
    L.reflex = L.antiLag = false;
    uint32_t n = 0;
    if (g_api.EnumerateDeviceExtensionProperties(g.physicalDevice, nullptr, &n, nullptr) != VK_SUCCESS || n == 0) return next;
    std::vector<VkExtensionProperties> list(n);
    if (g_api.EnumerateDeviceExtensionProperties(g.physicalDevice, nullptr, &n, list.data()) != VK_SUCCESS) return next;
    list.resize(n);

    // What the device supports of the two features.
    VkPhysicalDevicePresentIdFeaturesKHR presentId = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR };
    VkPhysicalDeviceAntiLagFeaturesAMD   antiLag   = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ANTI_LAG_FEATURES_AMD };
    const bool hasPresentId = HasExtension(list, VK_KHR_PRESENT_ID_EXTENSION_NAME);
    const bool hasAntiLag   = HasExtension(list, VK_AMD_ANTI_LAG_EXTENSION_NAME);
    VkPhysicalDeviceFeatures2 f2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    void** tail = &f2.pNext;
    if (hasPresentId) { *tail = &presentId; tail = &presentId.pNext; }
    if (hasAntiLag)   { *tail = &antiLag;   tail = &antiLag.pNext; }
    g_api.GetPhysicalDeviceFeatures2(g.physicalDevice, &f2);

    const void* chain = next;
    // Reflex directly -- not when Streamline takes part (its Reflex owns the
    // extension; vk8_core.cpp adds VK_KHR_present_id for it).
    if (!g.streamline && HasExtension(list, VK_NV_LOW_LATENCY_2_EXTENSION_NAME) && hasPresentId &&
        presentId.presentId && *count + 2 <= max) {
        extensions[(*count)++] = VK_NV_LOW_LATENCY_2_EXTENSION_NAME;
        extensions[(*count)++] = VK_KHR_PRESENT_ID_EXTENSION_NAME;
        L.presentIdFeature = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR };
        L.presentIdFeature.presentId = VK_TRUE;
        L.presentIdFeature.pNext = const_cast<void*>(chain);
        chain = &L.presentIdFeature;
        L.reflex = true;
    }
    if (hasAntiLag && antiLag.antiLag && *count + 1 <= max) {
        extensions[(*count)++] = VK_AMD_ANTI_LAG_EXTENSION_NAME;
        L.antiLagFeature = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ANTI_LAG_FEATURES_AMD };
        L.antiLagFeature.antiLag = VK_TRUE;
        L.antiLagFeature.pNext = const_cast<void*>(chain);
        chain = &L.antiLagFeature;
        L.antiLag = true;
    }
    return chain;
}

void vk8::LatencyDeviceReady()
{
    if (L.reflex) {
        L.setSleepMode = reinterpret_cast<PFN_vkSetLatencySleepModeNV>(g_api.gdpa(g.device, "vkSetLatencySleepModeNV"));
        L.sleep        = reinterpret_cast<PFN_vkLatencySleepNV>(g_api.gdpa(g.device, "vkLatencySleepNV"));
        L.setMarker    = reinterpret_cast<PFN_vkSetLatencyMarkerNV>(g_api.gdpa(g.device, "vkSetLatencyMarkerNV"));
        L.getTimings   = reinterpret_cast<PFN_vkGetLatencyTimingsNV>(g_api.gdpa(g.device, "vkGetLatencyTimingsNV"));
        VkSemaphoreTypeCreateInfo type = { VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO };
        type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
        type.initialValue  = 0;
        VkSemaphoreCreateInfo sci = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        sci.pNext = &type;
        if (!L.setSleepMode || !L.sleep || !L.setMarker ||
            g_api.CreateSemaphore(g.device, &sci, nullptr, &L.sleepSemaphore) != VK_SUCCESS) {
            L.reflex = false;
            L.sleepSemaphore = VK_NULL_HANDLE;
        }
        L.sleepValue = 0;
    }
    if (L.antiLag) {
        L.antiLagUpdate = reinterpret_cast<PFN_vkAntiLagUpdateAMD>(g_api.gdpa(g.device, "vkAntiLagUpdateAMD"));
        if (!L.antiLagUpdate) L.antiLag = false;
    }
    L.swapchain = VK_NULL_HANDLE;
    L.swapchainMode = L.antiLagMode = -1;
    Trace("  low latency: %s", g.streamline ? "Reflex through Streamline" : L.reflex ? "Reflex (VK_NV_low_latency2)" :
                                L.antiLag ? "Anti-Lag 2 (VK_AMD_anti_lag)" : "none on this GPU");
}

void vk8::LatencyDeviceLost()
{
    if (L.sleepSemaphore != VK_NULL_HANDLE && g.device != VK_NULL_HANDLE)
        g_api.DestroySemaphore(g.device, L.sleepSemaphore, nullptr);
    L.sleepSemaphore = VK_NULL_HANDLE;
    L.swapchain = VK_NULL_HANDLE;
    L.reflex = L.antiLag = false;
    L.setSleepMode = nullptr; L.sleep = nullptr; L.setMarker = nullptr; L.getTimings = nullptr;
    L.antiLagUpdate = nullptr;
}

void vk8::LatencySwapchainInfo(VkSwapchainCreateInfoKHR& sci)
{
    if (!L.reflex || g.streamline) return;
    L.swapchainInfo = { VK_STRUCTURE_TYPE_SWAPCHAIN_LATENCY_CREATE_INFO_NV };
    L.swapchainInfo.latencyModeEnable = VK_TRUE;
    L.swapchainInfo.pNext = sci.pNext;
    sci.pNext = &L.swapchainInfo;
}

void vk8::LatencySwapchainMade(bool forLatency)
{
    L.swapchain = forLatency && L.reflex && !g.streamline ? g.swapchain : VK_NULL_HANDLE;
    L.swapchainMode = -1;     // given to the new swapchain at the next frame
    L.sleepFailed = false;
}

void vk8::LatencySwapchainGone()
{
    L.swapchain = VK_NULL_HANDLE;
}

// --- the frame (vk8_core.cpp) ---------------------------------------------------------------
void vk8::LatencyFrameMarker(int marker)
{
    if (g.streamline || !g.ready) return;
    switch (marker) {
    case VK8_MARKER_SIMULATION_START:
        if (!L.framePresented) {
            // (a frame without a present: its ID goes on)
        } else {
            NewFrame();
        }
        ApplyReflexMode();
        ApplyAntiLagMode();
        ReflexSleep();
        AntiLagStage(VK_ANTI_LAG_STAGE_INPUT_AMD);
        Marker(VK_LATENCY_MARKER_SIMULATION_START_NV);
        Marker(VK_LATENCY_MARKER_INPUT_SAMPLE_NV);
        break;
    case VK8_MARKER_RENDER_START:
        if (L.framePresented) NewFrame();
        if (!L.simEnded) { Marker(VK_LATENCY_MARKER_SIMULATION_END_NV); L.simEnded = true; }
        if (!L.renderStarted) { Marker(VK_LATENCY_MARKER_RENDERSUBMIT_START_NV); L.renderStarted = true; }
        break;
    default:
        break;
    }
}

void vk8::LatencySubmitInfo(VkSubmitInfo2& si)
{
    if (g.streamline) return;
    if (L.framePresented) NewFrame();     // a frame the game did not mark
    if (!ReflexDirect()) return;
    if (!L.renderStarted) { Marker(VK_LATENCY_MARKER_RENDERSUBMIT_START_NV); L.renderStarted = true; }
    L.submitId = { VK_STRUCTURE_TYPE_LATENCY_SUBMISSION_PRESENT_ID_NV };
    L.submitId.presentID = L.frameId;
    L.submitId.pNext = si.pNext;
    si.pNext = &L.submitId;
}

void vk8::LatencySubmitted()
{
    if (g.streamline) return;
    Marker(VK_LATENCY_MARKER_RENDERSUBMIT_END_NV);
}

void vk8::LatencyBeforePresent(VkPresentInfoKHR& pi)
{
    if (g.streamline) return;
    AntiLagStage(VK_ANTI_LAG_STAGE_PRESENT_AMD);
    if (!ReflexDirect()) return;
    Marker(VK_LATENCY_MARKER_PRESENT_START_NV);
    L.presentIdValue = L.frameId;
    L.presentId = { VK_STRUCTURE_TYPE_PRESENT_ID_KHR };
    L.presentId.swapchainCount = 1;
    L.presentId.pPresentIds    = &L.presentIdValue;
    L.presentId.pNext = pi.pNext;
    pi.pNext = &L.presentId;
}

void vk8::LatencyAfterPresent()
{
    if (!g.streamline) {
        Marker(VK_LATENCY_MARKER_PRESENT_END_NV);
        L.framePresented = true;
    }
    if (++L.presents % 600 == 0) {
        if (g.streamline) SlLatencyReport();
        else ReportReflexDirect();
    }
}

// --- API ----------------------------------------------------------------------------------------
extern "C" void VK8_SetFrameMarker(int marker)
{
    if (g.streamline) SlFrameMarker(marker);
    else LatencyFrameMarker(marker);
}

extern "C" void VK8_SetLowLatency(int mode)
{
    L.mode = (mode >= VK8_LOWLATENCY_OFF && mode <= VK8_LOWLATENCY_BOOST) ? mode : VK8_LOWLATENCY_OFF;
    SlSetLowLatency(L.mode);
}

extern "C" int VK8_GetLowLatency(void)
{
    if (g.streamline) return SlLowLatency();
    if (ReflexDirect()) return DirectMode();
    if (AntiLagDirect()) return L.mode != VK8_LOWLATENCY_OFF ? VK8_LOWLATENCY_ON : VK8_LOWLATENCY_OFF;
    return VK8_LOWLATENCY_OFF;
}

extern "C" int VK8_LowLatencyAvailable(int mode)
{
    if (mode == VK8_LOWLATENCY_OFF) return 1;
    if (g.streamline) return SlReflexAvailable() ? 1 : 0;
    if (L.reflex) return 1;
    if (L.antiLag) return mode == VK8_LOWLATENCY_ON ? 1 : 0;
    return 0;
}

extern "C" const char* VK8_LowLatencyTechnique(void)
{
    if (g.streamline) return SlReflexAvailable() ? "Reflex" : "";
    if (L.reflex) return "Reflex";
    if (L.antiLag) return "Anti-Lag 2";
    return "";
}
