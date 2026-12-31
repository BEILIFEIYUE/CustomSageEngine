// ---------------------------------------------------------------------------
// vk8_gputimer.cpp -- CustomSageEngine (R7.8 (4)): the GPU's time of a frame and of
// parts of it, with timestamp queries; for the game's -perfReport.
//
// Off until VK8_GpuTimerEnable(1).  Then each frame's command buffer writes a
// timestamp where it begins (BeginFrame), one at each VK8_GpuMark the game makes
// while the frame is open (a part begins or ends), and one before it ends
// (PresentImpl).  Each frame slot has a query pool and a set of marks of its own:
// with frames in flight the CPU records a frame while the GPU still runs the last
// one, and the pool of a slot is only read and reset when its previous frame
// finished (BeginFrame waited for it).  A part's time is the time between its
// begin and its end mark (the same part twice in a frame: added up); the frame's,
// the time between the first and the last timestamp.  A timestamp is written when
// the work recorded before it is done (all stages), so a part's time is how long
// the GPU took to get through what was recorded in it.  A part that begins
// before the frame is open (the frame opens at its first draw) begins with the
// frame: its mark waits and is written right after the frame's first timestamp
// (nothing was recorded in between); an end while no frame is open (after the
// present) is not written.
//
// Not on a queue without timestamps (timestampValidBits 0): then nothing is
// measured.  Also the CPU's wait when a frame opens: for a swapchain image and
// for the slot's previous frame (BeginFrame).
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
bool        s_tried   = false;         // the pools were tried for (made or not)
VkQueryPool s_pool[kMaxSlots] = {};
double      s_nsPerTick = 1.0;
uint64_t    s_validMask = ~0ull;

// parts begun while no frame was open: written when the next one opens
const uint32_t kMaxWaiting = 16;

// One frame slot's timestamps: what is being recorded into the slot, and the last
// frame recorded there (on the GPU until the slot is waited for at the next use).
struct SlotTimer {
    Mark     marks[kMaxMarks];
    uint32_t count = 0;
    bool     recorded = false;
    uint32_t recordedCount = 0;
    Mark     recordedMarks[kMaxMarks];
    unsigned drawsAtStart = 0;
    unsigned recordedDraws = 0;
    int      waiting[kMaxWaiting];
    uint32_t waitingCount = 0;
    double   waitMs = 0.0;
    double   recordedWaitMs = 0.0;
};
SlotTimer s_slots[kMaxSlots];
int s_lastEnded = -1;                   // slot whose frame ended last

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
    for (unsigned s = 0; s < kMaxSlots; ++s) {
        if (g_api.CreateQueryPool(g.device, &ci, nullptr, &s_pool[s]) != VK_SUCCESS) {
            s_pool[s] = VK_NULL_HANDLE;
            Trace("  GPU timer: no query pool");
            return false;
        }
    }
    Trace("  GPU timer: %u timestamps a frame in %u pools, %.2f ns a tick, %u bits", kMaxMarks, (unsigned)kMaxSlots, s_nsPerTick, bits);
    return true;
}

double Ms(uint64_t from, uint64_t to)
{
    const uint64_t ticks = (to - from) & s_validMask;
    return (double)ticks * s_nsPerTick / 1.0e6;
}

// The slot's last frame's timestamps (it is finished: its frame was waited for).
void ReadRecorded(unsigned slot)
{
    SlotTimer& t = s_slots[slot];
    if (!t.recorded || t.recordedCount < 2 || s_pool[slot] == VK_NULL_HANDLE) return;
    t.recorded = false;
    uint64_t stamps[kMaxMarks];
    if (g_api.GetQueryPoolResults(g.device, s_pool[slot], 0, t.recordedCount, sizeof(stamps), stamps, sizeof(uint64_t),
                                  VK_QUERY_RESULT_64_BIT) != VK_SUCCESS)
        return;
    for (int p = 0; p < kMaxParts; ++p) s_partMs[p] = -1.0;
    // each end with the last begin of its part before it that is not ended yet
    uint32_t open[kMaxMarks];
    uint32_t opened = 0;
    for (uint32_t i = 0; i < t.recordedCount; ++i) {
        const Mark& m = t.recordedMarks[i];
        if (m.part < 0 || m.part >= kMaxParts) continue;
        if (m.begin) {
            open[opened++] = i;
            continue;
        }
        for (uint32_t k = opened; k-- > 0;) {
            if (t.recordedMarks[open[k]].part != m.part) continue;
            if (s_partMs[m.part] < 0.0) s_partMs[m.part] = 0.0;
            s_partMs[m.part] += Ms(stamps[open[k]], stamps[i]);
            for (uint32_t j = k; j + 1 < opened; ++j) open[j] = open[j + 1];
            --opened;
            break;
        }
    }
    s_frameMs     = Ms(stamps[0], stamps[t.recordedCount - 1]);
    s_frameDraws  = t.recordedDraws;
    s_frameWaitMs = t.recordedWaitMs;
    s_fresh       = true;
    s_lastEnded   = (int)slot;
}

void Write(SlotTimer& t, VkQueryPool pool, VkCommandBuffer cmd, int part, bool begin)
{
    if (!pool || t.count >= kMaxMarks) return;
    g_api.CmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, pool, t.count);
    t.marks[t.count].part  = part;
    t.marks[t.count].begin = begin;
    ++t.count;
}

} // namespace

namespace vk8 {

void GpuTimerWaited(double ms)
{
    s_slots[g.frameSlot].waitMs = ms;
}

void GpuTimerFrameBegin(VkCommandBuffer cmd)
{
    SlotTimer& t = s_slots[g.frameSlot];
    t.count = 0;
    if (!s_enabled) return;
    if (!s_tried && !MakePool()) return;
    VkQueryPool pool = s_pool[g.frameSlot];
    if (pool == VK_NULL_HANDLE) return;
    ReadRecorded(g.frameSlot);
    // (outside the frame's rendering scope: BeginScenePass comes after)
    g_api.CmdResetQueryPool(cmd, pool, 0, kMaxMarks);
    t.drawsAtStart = g.drawCount;
    Write(t, pool, cmd, -1, true);
    for (uint32_t i = 0; i < t.waitingCount; ++i) Write(t, pool, cmd, t.waiting[i], true);
    t.waitingCount = 0;
}

void GpuTimerFrameEnd(VkCommandBuffer cmd)
{
    SlotTimer& t = s_slots[g.frameSlot];
    VkQueryPool pool = s_pool[g.frameSlot];
    if (!s_enabled || pool == VK_NULL_HANDLE || t.count == 0) {
        t.count = 0;
        return;
    }
    if (t.count >= kMaxMarks) --t.count;   // (the last one makes room for the frame's end)
    Write(t, pool, cmd, -1, false);
    memcpy(t.recordedMarks, t.marks, sizeof(Mark) * t.count);
    t.recordedCount = t.count;
    t.recordedDraws = g.drawCount - t.drawsAtStart;
    t.recordedWaitMs = t.waitMs;
    t.recorded = true;
    t.count = 0;
}

void GpuTimerDestroy()
{
    for (unsigned s = 0; s < kMaxSlots; ++s) {
        if (s_pool[s] != VK_NULL_HANDLE && g_api.DestroyQueryPool) g_api.DestroyQueryPool(g.device, s_pool[s], nullptr);
        s_pool[s] = VK_NULL_HANDLE;
        s_slots[s] = SlotTimer();
    }
    s_tried = false;
    s_lastEnded = -1;
    s_fresh = false;
}

} // namespace vk8

extern "C" void VK8_GpuTimerEnable(int on)
{
    s_enabled = on != 0;
}

extern "C" void VK8_GpuMark(int part, int begin)
{
    if (!s_enabled) return;
    SlotTimer& t = s_slots[g.frameOpen ? g.frameSlot : (g.ready ? g.nextSlot : 0)];
    if (!g.frameOpen || t.count == 0 || g.frameCmd == VK_NULL_HANDLE) {
        // (a part that begins before the frame opens: with its start)
        if (begin && t.waitingCount < kMaxWaiting) t.waiting[t.waitingCount++] = part;
        return;
    }
    VkQueryPool pool = s_pool[g.frameSlot];
    if (pool == VK_NULL_HANDLE) return;
    if (t.count + 1 >= kMaxMarks) return;   // (room for the frame's end)
    Write(t, pool, g.frameCmd, part, begin != 0);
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
