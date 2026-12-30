// HALOGEN_FPLOG token ftdist (item 30): one record per engine frame, printed by the host's fplog.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

namespace ftstat
{
    // Per-frame sums from any thread: ns waits on the EE, counts and bytes
    enum Slot
    {
        TexSyncNs,     // EE: enginetex::sync (frameDone / captureGpu wait for the tap worker)
        TexPubWaitNs,  // EE: tap worker queue over its cap
        GsQueueWaitNs, // tap worker / EE: host GS queue over its cap (onGsTransfer)
        GsBytes,       // bytes queued for the host GS
        Decodes,       // texture decodes (cache misses) on the tap worker
        CaptureNs,     // EE: captureGpu
        FrameEndNs,    // EE: enginedraw frame end (capture or clear, frameDone)
        Count
    };
    inline const char *const kNames[Count] = {"texsync", "pubwait", "gsqwait", "gsMB", "decodes", "capture",
                                              "fend"};
    inline bool on()
    {
        static const bool v = []
        {
            const char *f = std::getenv("HALOGEN_FPLOG");
            return f && std::strstr(f, "ftdist");
        }();
        return v;
    }
    inline std::atomic<uint64_t> g_acc[Count];
    inline void add(Slot s, uint64_t v)
    {
        if (on()) g_acc[s].fetch_add(v, std::memory_order_relaxed);
    }

    // EE sampler (FPLOG samp): busy ns of engine frame n in g_busyRing[n & 63], then g_seq = n + 1
    inline std::atomic<uint64_t> g_seq{0}, g_busyRing[64];
    struct Rec
    {
        uint64_t endNs = 0, dtNs = 0, idleNs = 0; // stamp, since the previous frame, EE idle in it
        uint32_t vblanks = 0, mode30 = 0, lfvb = 0; // guest vblanks in the frame; fullFrameMode; fields
        uint64_t vbLateMaxNs = 0, paceOverMaxNs = 0;  // worst vblank lateness / pacing-wait oversleep
        uint64_t faults = 0;                          // process page faults during the frame (item 45)
        uint64_t slot[Count] = {};
    };
    inline std::mutex g_mu;
    inline std::vector<Rec> g_recs;
    inline void push(const Rec &r)
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (g_recs.size() < (1u << 16)) g_recs.push_back(r);
    }
    inline void take(std::vector<Rec> &out)
    {
        std::lock_guard<std::mutex> lk(g_mu);
        out.insert(out.end(), g_recs.begin(), g_recs.end());
        g_recs.clear();
    }
}
