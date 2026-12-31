// ---------------------------------------------------------------------------
// vk8_gputimer.cpp -- CustomSageEngine (R7.8 (4)): the GPU's time of a frame and of
// parts of it, with timestamp queries; for the game's -perfReport.
//
// Off until VK8_GpuTimerEnable(1).  Then each frame's command buffer writes a
// timestamp where it begins (BeginFrame), one at each VK8_GpuMark the game makes
// while the frame is open (a part begins or ends), and one before it ends
// (PresentImpl).  Only one frame is on the GPU at a time (BeginFrame waits for
// the previous one), so its timestamps are read when the next frame begins,
// before they are reset for it.  A part's time is the time between its begin
// and its end mark (the same part twice in a frame: added up); the frame's, the
// time between the first and the last timestamp.  A timestamp is written when
// the work recorded before it is done (all stages), so a part's time is how
// long the GPU took to get through what was recorded in it.  A part that begins
// before the frame is open (the frame opens at its first draw) begins with the
// frame: its mark waits and is written right after the frame's first timestamp
// (nothing was recorded in between); an end while no frame is open (after the
// present) is not written.
//
// Not on a queue without timestamps (timestampValidBits 0): then nothing is
// measured.  Also the CPU's wait when a frame opens: for the previous frame to
// finish on the GPU and for a swapchain image (BeginFrame).
// ---------------------------------------------------------------------------
#include <cstring>

#include "vk8_internal.h"

namespace {
using namespace vk8;

const uint32_t kMaxMarks = 160;        // timestamps a frame
const int      kMaxParts = 32;

struct Mark {
    int  part;      // -1: the frame's start / end
    bool begin;
};

bool        s_enabled = false;
bool        s_tried   = false;         // the pool was tried for (made or not)
VkQueryPool s_pool    = VK_NULL_HANDLE;
double      s_nsPerTick = 1.0;
uint64_t    s_validMask = ~0ull;

Mark     s_marks[kMaxMarks];
uint32_t s_count  = 0;                 // timestamps of the frame being recorded
bool     s_recorded = false;           // the last frame's are on the GPU (to be read)
uint32_t s_recordedCount = 0;
Mark     s_recordedMarks[kMaxMarks];
unsigned s_drawsAtStart = 0;
unsigned s_recordedDraws = 0;
// parts begun while no frame was open: written when the next one opens
const uint32_t kMaxWaiting = 16;
int      s_waiting[kMaxWaiting];
uint32_t s_waitingCount = 0;

// the CPU's wait when the frame opened: the one being recorded, the one on the GPU
double s_waitMs = 0.0;
double s_recordedWaitMs = 0.0;

// the last frame read
bool   s_fresh = false;
double s_frameWaitMs = 0.0;
double s_partMs[kMaxParts];
double s_frameMs = -1.0;
unsigned s_frameDraws = 0;

bool MakePool()
{
    s_tried = true;
    uint32_t families = 0;
    g_api.GetPhysicalDeviceQueueFamilyProperties(g.physicalDevice, &families, nullptr);
    if (g.queueFamily >= families) return false;
    VkQueueFamilyProperties* props = new VkQueueFamilyProperties[families];
    g_api.GetPhysicalDeviceQueueFamilyProperties(g.physicalDevice, &families, props);
    const uint32_t bits = props[g.queueFamily].timestampValidBits;
    delete[] props;
    VkPhysicalDeviceProperties dp = {};
    g_api.GetPhysicalDeviceProperties(g.physicalDevice, &dp);
    if (bits == 0 || dp.limits.timestampPeriod <= 0.0f) {
        Trace("  GPU timer: the queue has no timestamps");
        return false;
    }
    s_nsPerTick = dp.limits.timestampPeriod;
    s_validMask = bits >= 64 ? ~0ull : ((1ull << bits) - 1ull);

    VkQueryPoolCreateInfo ci = {};
    ci.sType      = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    ci.queryType  = VK_QUERY_TYPE_TIMESTAMP;
    ci.queryCount = kMaxMarks;
    if (g_api.CreateQueryPool(g.device, &ci, nullptr, &s_pool) != VK_SUCCESS) {
        s_pool = VK_NULL_HANDLE;
        Trace("  GPU timer: no query pool");
        return false;
    }
    Trace("  GPU timer: %u timestamps a frame, %.2f ns a tick, %u bits", kMaxMarks, s_nsPerTick, bits);
    return true;
}

double Ms(uint64_t from, uint64_t to)
{
    const uint64_t ticks = (to - from) & s_validMask;
    return (double)ticks * s_nsPerTick / 1.0e6;
}

// The last frame's timestamps (it is finished: BeginFrame waited for it).
void ReadRecorded()
{
    if (!s_recorded || s_recordedCount < 2) return;
    s_recorded = false;
    uint64_t stamps[kMaxMarks];
    if (g_api.GetQueryPoolResults(g.device, s_pool, 0, s_recordedCount, sizeof(stamps), stamps, sizeof(uint64_t),
                                  VK_QUERY_RESULT_64_BIT) != VK_SUCCESS)
        return;
    for (int p = 0; p < kMaxParts; ++p) s_partMs[p] = -1.0;
    // each end with the last begin of its part before it that is not ended yet
    uint32_t open[kMaxMarks];
    uint32_t opened = 0;
    for (uint32_t i = 0; i < s_recordedCount; ++i) {
        const Mark& m = s_recordedMarks[i];
        if (m.part < 0 || m.part >= kMaxParts) continue;
        if (m.begin) {
            open[opened++] = i;
            continue;
        }
        for (uint32_t k = opened; k-- > 0;) {
            if (s_recordedMarks[open[k]].part != m.part) continue;
            if (s_partMs[m.part] < 0.0) s_partMs[m.part] = 0.0;
            s_partMs[m.part] += Ms(stamps[open[k]], stamps[i]);
            for (uint32_t j = k; j + 1 < opened; ++j) open[j] = open[j + 1];
            --opened;
            break;
        }
    }
    s_frameMs    = Ms(stamps[0], stamps[s_recordedCount - 1]);
    s_frameDraws = s_recordedDraws;
    s_frameWaitMs = s_recordedWaitMs;
    s_fresh      = true;
}

void Write(VkCommandBuffer cmd, int part, bool begin)
{
    if (s_count >= kMaxMarks) return;
    g_api.CmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, s_pool, s_count);
    s_marks[s_count].part  = part;
    s_marks[s_count].begin = begin;
    ++s_count;
}

} // namespace

namespace vk8 {

void GpuTimerWaited(double ms)
{
    s_waitMs = ms;
}

void GpuTimerFrameBegin(VkCommandBuffer cmd)
{
    s_count = 0;
    if (!s_enabled) return;
    if (!s_tried && !MakePool()) return;
    if (s_pool == VK_NULL_HANDLE) return;
    ReadRecorded();
    // (outside the frame's rendering scope: BeginScenePass comes after)
    g_api.CmdResetQueryPool(cmd, s_pool, 0, kMaxMarks);
    s_drawsAtStart = g.drawCount;
    Write(cmd, -1, true);
    for (uint32_t i = 0; i < s_waitingCount; ++i) Write(cmd, s_waiting[i], true);
    s_waitingCount = 0;
}

void GpuTimerFrameEnd(VkCommandBuffer cmd)
{
    if (!s_enabled || s_pool == VK_NULL_HANDLE || s_count == 0) {
        s_count = 0;
        return;
    }
    if (s_count >= kMaxMarks) --s_count;   // (the last one makes room for the frame's end)
    Write(cmd, -1, false);
    memcpy(s_recordedMarks, s_marks, sizeof(Mark) * s_count);
    s_recordedCount = s_count;
    s_recordedDraws = g.drawCount - s_drawsAtStart;
    s_recordedWaitMs = s_waitMs;
    s_recorded = true;
    s_count = 0;
}

void GpuTimerDestroy()
{
    if (s_pool != VK_NULL_HANDLE && g_api.DestroyQueryPool) g_api.DestroyQueryPool(g.device, s_pool, nullptr);
    s_pool = VK_NULL_HANDLE;
    s_tried = false;
    s_recorded = false;
    s_count = 0;
}

} // namespace vk8

extern "C" void VK8_GpuTimerEnable(int on)
{
    s_enabled = on != 0;
}

extern "C" void VK8_GpuMark(int part, int begin)
{
    if (!s_enabled) return;
    if (!g.frameOpen || s_count == 0 || g.frameCmd == VK_NULL_HANDLE) {
        // (a part that begins before the frame opens: with its start)
        if (begin && s_waitingCount < kMaxWaiting) s_waiting[s_waitingCount++] = part;
        return;
    }
    if (s_pool == VK_NULL_HANDLE) return;
    if (s_count + 1 >= kMaxMarks) return;   // (room for the frame's end)
    Write(g.frameCmd, part, begin != 0);
}

extern "C" int VK8_GpuTimerTake(double* partMs, int parts, double* frameMs, unsigned* draws, double* waitMs)
{
    if (!s_fresh) return 0;
    s_fresh = false;
    for (int p = 0; partMs && p < parts; ++p) partMs[p] = p < kMaxParts ? s_partMs[p] : -1.0;
    if (frameMs) *frameMs = s_frameMs;
    if (draws) *draws = s_frameDraws;
    if (waitMs) *waitMs = s_frameWaitMs;
    return 1;
}
