// [tmp] item 39d: Linux port of the Windows EE sampler (hosts/desktop/ee_sampler.cpp).
// HALOGEN_FPLOG=..samp.. : a sampler thread pthread_kills the EE thread with SIGRTMIN
// every ~1 ms once the start delay has passed (HALOGEN_SAMP_DELAY seconds, default 60;
// HALOGEN_SAMP_INTERVAL_US overrides the 1 ms cadence). The handler runs on an alternate
// stack, reads RIP/RSP/RAX from the signal ucontext and walks the interrupted stack with
// libgcc's _Unwind_Backtrace (.eh_frame CFI - the generated code has no frame pointers).
// The sampler thread aggregates, so the handler stays allocation-free.
// Report: same [eesamp] lines as Windows (self/incl/bself/bincl/bcaller). Keys are the
// exe RVA (pc - load base; matches `nm` VAs of the PIE) or, for PCs outside the exe,
// pc | (1<<63) with the module path printed after the key. tools/ee_samp_sym.py names them.
// Blocked samples (leaf in a library and RAX == -EINTR, i.e. the signal interrupted a
// blocking syscall) count in samples/self/incl but not in the busy* maps - the Linux
// stand-in for Windows' KERNELBASE waitKey. Note: unlike Windows (SuspendThread does not
// wake the target), each kill briefly wakes a sleeping EE thread; SA_RESTART keeps wait
// durations intact and the overhead is ~tens of us per sample on the sampled thread.
#include "ee_sampler.h"

#if !defined(__linux__)
// No SIGRTMIN, /proc/self/maps or gettid off Linux (macOS): the sampler is a warning no-op.
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace eesamp
{
    void attach(bool announce) // item 39i: announce is Windows-only; ignored here
    {
        (void)announce;
        const char *v = std::getenv("HALOGEN_FPLOG");
        if (v && std::strstr(v, "samp"))
            std::fprintf(stderr, "[eesamp] WARNING: the EE sampler is Linux-only; not arming\n");
    }
    void attachWorker() {} // FPLOG sampvu (item 51): Windows-only; macOS links the no-op
    void attachHost() {}   // FPLOG samphost: Windows-only
    void dumpThreads(const char *) {} // FPLOG stalldump: Windows-only
    void report() {}
}
#else // __linux__

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <string>
#include <thread>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <fstream>
#include <unordered_map>
#include <vector>

#include <unwind.h> // _Unwind_Backtrace, _Unwind_GetIP (libgcc_s, linked via libstdc++)

namespace eesamp
{
namespace
{
    constexpr int kMaxFrames = 64;

    std::atomic<bool> g_armed{false};
    std::atomic<bool> g_stop{false};
    std::thread g_sampler; // static storage: never destroyed mid-run (no ~thread terminate)

    pthread_t g_ee = 0;
    uint64_t g_exeLo = 0, g_exeHi = 0;   // main-ELF mapping span; RVA = pc - g_exeLo
    uint64_t g_vdsoLo = 0, g_vdsoHi = 0; // [vdso] mapping: its own tag, dladdr knows nothing of it
    struct sigaction g_oldSa;
    bool g_haveOld = false;
    char g_altStack[65536];

    // One-sample handshake: handler (EE thread) fills g_buf, sampler thread consumes.
    struct RawSample
    {
        uint64_t keys[kMaxFrames];
        int n = 0;
        bool blocked = false;
    };
    RawSample g_buf;
    std::atomic<bool> g_req{false};  // a kill is in flight / unwinding not yet done
    std::atomic<bool> g_have{false}; // a finished sample waits to be consumed
    int g_eeTid = 0; // [tmp] item 39d: EE tid, for the /proc liveness check in loop()

    uint64_t g_samples = 0, g_busy = 0; // sampler-thread only
    std::unordered_map<uint64_t, uint64_t> g_self, g_incl, g_bself, g_bincl, g_bcaller;

    bool wanted()
    {
        const char *f = std::getenv("HALOGEN_FPLOG");
        return f && std::strstr(f, "samp");
    }

    uint64_t keyOf(uint64_t pc)
    {
        if (pc >= g_exeLo && pc < g_exeHi)
            return pc - g_exeLo; // exe RVA == nm VA for a PIE
        if (pc >= g_vdsoLo && pc < g_vdsoHi)
            return pc | (1ull << 62); // vDSO: named "[vdso]" at report time
        return pc | (1ull << 63); // other library: absolute pc, module-relative at report time
    }

    // ---- handler side (allocation-free) ----

    int g_traceN = 0;
    int g_traceCap = kMaxFrames;
    uint64_t *g_traceOut = nullptr;

    static _Unwind_Reason_Code traceFn(_Unwind_Context *ctx, void *)
    {
        if (g_traceN < g_traceCap)
            g_traceOut[g_traceN] = _Unwind_GetIP(ctx);
        ++g_traceN;
        return _URC_NO_REASON;
    }

    static void collect(uint64_t *trace, int cap, int &traceN)
    {
        g_traceOut = trace;
        g_traceCap = cap;
        g_traceN = 0;
        _Unwind_Backtrace(traceFn, nullptr);
        traceN = g_traceN;
    }

    extern "C" void handler(int, siginfo_t *, void *ucp)
    {
        if (g_stop.load(std::memory_order_relaxed))
            return;
        auto *uc = static_cast<ucontext_t *>(ucp);
        const uint64_t rip = uc->uc_mcontext.gregs[REG_RIP];
        const long rax = static_cast<long>(uc->uc_mcontext.gregs[REG_RAX]);
        if (rip == 0)
        { // nothing usable; keep the handshake moving
            g_req.store(false, std::memory_order_release);
            return;
        }

        uint64_t trace[kMaxFrames];
        int traceN = 0;
        collect(trace, kMaxFrames, traceN);

        // Frame 0 is the interrupted pc itself. _Unwind_Backtrace's trace starts inside
        // the handler and crosses the signal trampoline; skip everything up to and
        // including the first frame equal to the interrupted rip - what follows is the
        // true caller chain. Fallback if no match: drop the two known frames.
        int from = 2;
        for (int i = 0; i < traceN; ++i)
            if (trace[i] == rip)
            {
                from = i + 1;
                break;
            }

        int n = 0;
        g_buf.keys[n++] = keyOf(rip);
        for (int i = from; i < traceN && n < kMaxFrames; ++i)
            if (trace[i]) // the unwinder can report a zero IP for a frame it cannot place
                g_buf.keys[n++] = keyOf(trace[i]);
        g_buf.n = n;
        // Blocked in a wait: leaf outside the exe and the signal interrupted a syscall
        // (kernel left RAX = -EINTR before running the handler).
        g_buf.blocked = (g_buf.keys[0] >> 63) && rax == -4;
        g_req.store(false, std::memory_order_release);
        g_have.store(true, std::memory_order_release);
    }

    // ---- sampler thread ----

    void consume()
    {
        const int n = g_buf.n;
        const bool blocked = g_buf.blocked;
        if (n <= 0)
            return;
        ++g_samples;
        const uint64_t leaf = g_buf.keys[0];
        ++g_self[leaf];

        uint64_t caller = 0; // first exe function above a library leaf
        if (leaf >> 63)
            for (int i = 1; i < n; ++i)
                if (!(g_buf.keys[i] >> 63))
                {
                    caller = g_buf.keys[i];
                    break;
                }

        std::sort(g_buf.keys, g_buf.keys + n);
        auto last = std::unique(g_buf.keys, g_buf.keys + n);
        for (auto *k = g_buf.keys; k < last; ++k)
            ++g_incl[*k];

        if (blocked)
            return;
        ++g_busy;
        ++g_bself[leaf];
        if (caller)
            ++g_bcaller[caller];
        for (auto *k = g_buf.keys; k < last; ++k)
            ++g_bincl[*k];
    }

    void loop()
    {
        const auto t0 = std::chrono::steady_clock::now();
        long delayS = 60;
        if (const char *e = std::getenv("HALOGEN_SAMP_DELAY"))
            delayS = std::atol(e);
        long intervalUs = 1000;
        if (const char *e = std::getenv("HALOGEN_SAMP_INTERVAL_US"))
            intervalUs = std::atol(e);
        const auto delay = std::chrono::milliseconds(delayS * 1000L);
        const auto interval = std::chrono::microseconds(intervalUs > 0 ? intervalUs : 1000);

        auto reqSince = t0;
        auto lastAlive = t0; // [tmp] item 39d: EE liveness check interval
        while (!g_stop.load(std::memory_order_relaxed))
        {
            if (g_have.exchange(false, std::memory_order_acq_rel))
            {
                consume();
            }
            else if (std::chrono::steady_clock::now() - t0 >= delay)
            {
                if (!g_req.load(std::memory_order_acquire))
                {
                    g_req.store(true, std::memory_order_relaxed);
                    reqSince = std::chrono::steady_clock::now();
                    if (pthread_kill(g_ee, SIGRTMIN) != 0)
                        g_req.store(false, std::memory_order_relaxed); // dead thread
                }
                else if (std::chrono::steady_clock::now() - reqSince > std::chrono::milliseconds(10))
                {
                    g_req.store(false, std::memory_order_relaxed); // handler never ran; do not wedge
                }
            }
            // [tmp] item 39d: the EE thread can exit mid-run (e.g. a load-save run
            // hits a missing target and halogen's Stop policy ends the scheduler; see
            // docs/PARKING.md). pthread_kill on a gone-but-unjoined thread still
            // returns 0, so check /proc once a second and stop with what we have.
            if (std::chrono::steady_clock::now() - lastAlive >= std::chrono::seconds(1))
            {
                lastAlive = std::chrono::steady_clock::now();
                const std::string statusPath = "/proc/self/task/" + std::to_string(g_eeTid) + "/status";
                std::ifstream alive(statusPath);
                if (!alive)
                {
                    std::fprintf(stderr,
                                 "[eesamp] EE thread %d exited at t=%llds; sampler stopping with %llu samples\n",
                                 g_eeTid,
                                 (long long)std::chrono::duration_cast<std::chrono::seconds>(
                                     std::chrono::steady_clock::now() - t0).count(),
                                 (unsigned long long)g_samples);
                    break;
                }
            }
            std::this_thread::sleep_for(interval);
        }
    }

    // Find the main-ELF mapping span: the /proc/self/maps line containing selfProbe(),
    // then min/max over all lines with the same pathname.
    bool findExeRange()
    {
        // A function of this TU: its address pins the main-ELF mapping span.
        const uintptr_t here = reinterpret_cast<uintptr_t>(&findExeRange);
        std::ifstream maps("/proc/self/maps");
        std::string line;
        std::string exePath;
        bool found = false;
        while (std::getline(maps, line))
        {
            const auto dash = line.find('-');
            if (dash == std::string::npos)
                continue;
            const uint64_t lo = std::strtoull(line.c_str(), nullptr, 16);
            const uint64_t hi = std::strtoull(line.c_str() + dash + 1, nullptr, 16);
            if (here < lo || here >= hi)
                continue;
            const auto sp1 = line.find(' ');
            const auto sp2 = line.rfind(' ');
            if (sp2 == std::string::npos || sp2 + 1 >= line.size())
                return false;
            exePath = line.substr(sp2 + 1);
            while (!exePath.empty() && (exePath.back() == '\n' || exePath.back() == '\r'))
                exePath.pop_back();
            found = true;
            break;
        }
        if (!found || exePath.empty())
            return false;
        g_exeLo = ~0ull;
        g_exeHi = 0;
        maps.clear();
        maps.seekg(0);
        while (std::getline(maps, line))
        {
            const auto sp2 = line.rfind(' ');
            if (sp2 == std::string::npos)
                continue;
            std::string path = line.substr(sp2 + 1);
            while (!path.empty() && (path.back() == '\n' || path.back() == '\r'))
                path.pop_back();
            const auto dash = line.find('-');
            const uint64_t lo = std::strtoull(line.c_str(), nullptr, 16);
            const uint64_t hi = std::strtoull(line.c_str() + dash + 1, nullptr, 16);
            if (path == exePath)
            {
                g_exeLo = std::min(g_exeLo, lo);
                g_exeHi = std::max(g_exeHi, hi);
            }
            else if (path == "[vdso]")
            {
                const uint64_t cur = g_vdsoLo ? g_vdsoLo : ~uint64_t(0);
                g_vdsoLo = std::min(cur, lo);
                g_vdsoHi = std::max(g_vdsoHi, hi);
            }
        }
        return g_exeLo < g_exeHi;
    }

} // namespace

    void attach(bool announce) // item 39i: announce is Windows-only; ignored here
    {
        (void)announce;
        bool expected = false;
        if (!g_armed.compare_exchange_strong(expected, true))
            return;
        if (!wanted())
        {
            g_armed.store(false);
            return;
        }
        if (!findExeRange())
        {
            std::fprintf(stderr, "[eesamp] WARNING: cannot locate the exe in /proc/self/maps; not arming\n");
            g_armed.store(false);
            return;
        }
        g_ee = pthread_self();
        g_eeTid = (int)syscall(SYS_gettid); // [tmp] item 39d

        // Alternate stack so the handler runs even near a stack guard page.
        stack_t ss{};
        ss.ss_sp = g_altStack;
        ss.ss_size = sizeof(g_altStack);
        ss.ss_flags = 0;
        sigaltstack(&ss, nullptr);

        struct sigaction sa{};
        sa.sa_sigaction = handler;
        sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART;
        sigemptyset(&sa.sa_mask);
        if (sigaction(SIGRTMIN, &sa, &g_oldSa) != 0)
        {
            std::fprintf(stderr, "[eesamp] WARNING: sigaction(SIGRTMIN) failed; not arming\n");
            g_armed.store(false);
            return;
        }
        g_haveOld = true;

        // Prewarm the unwinder's FDE caches (first _Unwind_Find_FDE walks are the only
        // ones that could allocate; do it here, outside the handler).
        for (int i = 0; i < 3; ++i)
        {
            uint64_t trace[8];
            int tn = 0;
            collect(trace, 8, tn);
        }

        std::fprintf(stderr, "[eesamp] armed on EE tid %ld (exe rva base %llx-%llx, delay %lds)\n",
                     static_cast<long>(syscall(SYS_gettid)),
                     (unsigned long long)g_exeLo, (unsigned long long)g_exeHi,
                     [] { const char *e = std::getenv("HALOGEN_SAMP_DELAY"); return e ? std::atol(e) : 60L; }());
        g_sampler = std::thread(loop);
    }

    void print(const char *what, const std::unordered_map<uint64_t, uint64_t> &m, size_t n, uint64_t of)
    {
        if (of == 0)
            return;
        std::vector<std::pair<uint64_t, uint64_t>> v(m.begin(), m.end());
        std::sort(v.begin(), v.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
        for (size_t i = 0; i < v.size() && i < n; ++i)
        {
            char mod[512] = "";
            uint64_t key = v[i].first;
            if (key >> 63) // library: emit the module-relative RVA so the tool can nm -D it
            {
                Dl_info di{};
                const uintptr_t pc = static_cast<uintptr_t>(key & ~(1ull << 63));
                if (dladdr(reinterpret_cast<void *>(pc), &di) && di.dli_fname && di.dli_fbase)
                {
                    std::snprintf(mod, sizeof(mod), "%s", di.dli_fname);
                    key = (pc - reinterpret_cast<uintptr_t>(di.dli_fbase)) | (1ull << 63);
                }
                else
                {
                    std::snprintf(mod, sizeof(mod), "?");
                }
            }
            else if (key >> 62)
            {
                std::snprintf(mod, sizeof(mod), "[vdso]");
            }
            std::fprintf(stderr, "[eesamp] %s %.2f%% %llx %s\n", what,
                         100.0 * double(v[i].second) / double(of),
                         (unsigned long long)key, mod);
        }
    }

    void report()
    {
        if (!g_armed.load())
            return;
        g_stop.store(true);
        if (g_sampler.joinable())
            g_sampler.join();
        if (g_haveOld)
        {
            sigaction(SIGRTMIN, &g_oldSa, nullptr);
            g_haveOld = false;
        }
        std::fprintf(stderr, "[eesamp] samples=%llu busy=%llu\n",
                     (unsigned long long)g_samples, (unsigned long long)g_busy);
        print("self", g_self, 30, g_samples);
        print("incl", g_incl, 60, g_samples);
        print("bself", g_bself, 100, g_busy);
        print("bincl", g_bincl, 200, g_busy);
        print("bcaller", g_bcaller, 60, g_busy);
    }
    void attachWorker() {} // FPLOG sampvu (item 51) samples the worker on Windows only
    void attachHost() {}   // FPLOG samphost: Windows-only
    void dumpThreads(const char *) {} // FPLOG stalldump: Windows-only
}
#endif // __linux__

// [tmp] item 39l: every entry declared in the shared hosts/shared/eesamp.h must have a
// definition above, or any binary linking this file fails to link here. The Linux
// halogen-desktop link broke twice (2026-12-31, 2027-01-01) on a declaration with no
// non-Windows definition and nothing caught it until a user built the host; this makes
// the same omission fail the build of every target that links the sampler.
namespace eesamp
{
namespace
{
    struct AllDefined
    {
        void (*attach)(bool);
        void (*attachWorker)();
        void (*attachHost)();
        void (*report)();
        void (*dumpThreads)(const char *);
    };
    [[maybe_unused]] const AllDefined kAllDefined = { &attach, &attachWorker, &attachHost, &report, &dumpThreads };
}
}
