// [tmp] HALOGEN_FPLOG=..samp..: EE-thread sampling profiler from t >= 60 s (item 35)
#include "ee_sampler.h"
#include "frame_stats.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <string>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <pthread.h>
#include <time.h>

extern "C" void *__emutls_get_address(void *);
namespace ps2host
{
std::chrono::steady_clock::time_point now();
}
#include <unordered_map>
#include <vector>

namespace eesamp
{
namespace
{
    std::atomic<HANDLE> g_ee{nullptr};
    std::atomic<bool> g_stop{false};
    std::unordered_map<uint64_t, uint64_t> g_self, g_incl, g_bself, g_bincl, g_bcaller;
    std::unordered_map<uint64_t, uint64_t> g_sself, g_sincl; // busy samples of engine frames over 16.7 ms
    std::unordered_map<uint64_t, uint64_t> g_pc; // FPLOG token samppc: busy leaf RVAs in the exe
    uint64_t g_samples = 0, g_busy = 0, g_slowBusy = 0, g_slowFrames = 0, g_frames = 0;
    // Busy samples of the engine frame in progress (ftstat::g_seq), folded in once its busy is known
    std::vector<std::vector<uint64_t>> g_pend;
    size_t g_npend = 0;
    uint64_t g_pendSeq = ~0ull;
    void foldPending(uint64_t seq)
    {
        if (g_pendSeq != ~0ull && seq > g_pendSeq && seq - g_pendSeq <= 64u)
        {
            ++g_frames;
            const uint64_t busy = ftstat::g_busyRing[g_pendSeq & 63u].load(std::memory_order_relaxed);
            if (busy > 16'700'000u)
            {
                ++g_slowFrames;
                for (size_t i = 0; i < g_npend; ++i)
                {
                    ++g_slowBusy;
                    ++g_sself[g_pend[i][0]];
                    for (size_t k = 1; k < g_pend[i].size(); ++k) ++g_sincl[g_pend[i][k]];
                }
            }
        }
        g_npend = 0;
        g_pendSeq = seq;
    }
    std::thread g_thread;

    bool wanted()
    {
        const char *f = std::getenv("HALOGEN_FPLOG");
        return f && std::strstr(f, "samp");
    }

    // Key: exe RVA of the function start, or (1 << 63) | module base for code outside the exe.
    uint64_t keyOf(uint64_t pc, uint64_t exeBase, uint64_t exeEnd)
    {
        DWORD64 base = 0;
        if (pc >= exeBase && pc < exeEnd)
        {
            PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(pc, &base, nullptr);
            return rf ? uint64_t(rf->BeginAddress) : (pc - exeBase) | (1ull << 62); // leaf w/o pdata
        }
        HMODULE m = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(pc), &m);
        return (1ull << 63) | uint64_t(reinterpret_cast<uintptr_t>(m));
    }

    void loop()
    {
        using TimeFn = UINT(WINAPI *)(UINT); // winmm loaded late: raylib's PlaySound clashes at link
        HMODULE wm = LoadLibraryA("winmm.dll");
        auto tbp = wm ? reinterpret_cast<TimeFn>(GetProcAddress(wm, "timeBeginPeriod")) : nullptr;
        auto tep = wm ? reinterpret_cast<TimeFn>(GetProcAddress(wm, "timeEndPeriod")) : nullptr;
        if (tbp) tbp(1);
        const uint64_t exeBase = uint64_t(reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr)));
        const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(exeBase);
        const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS64 *>(exeBase + dos->e_lfanew);
        const uint64_t exeEnd = exeBase + nt->OptionalHeader.SizeOfImage;
        const auto t0 = std::chrono::steady_clock::now();
        const uint64_t waitKey = (1ull << 63) | uint64_t(reinterpret_cast<uintptr_t>(GetModuleHandleA("KERNELBASE.dll")));
        void *(*opNew)(std::size_t) = &::operator new; // wrappers: bcaller names their caller instead
        auto key = [&](const void *f) { return keyOf(DWORD64(reinterpret_cast<uintptr_t>(f)), exeBase, exeEnd); };
        const uint64_t skip[5] = {key(reinterpret_cast<const void *>(opNew)),
                                  key(reinterpret_cast<const void *>(&__emutls_get_address)),
                                  key(reinterpret_cast<const void *>(&pthread_getspecific)),
#ifdef __clang__ // llvm-mingw's clock_gettime is a header inline: its address duplicates libpthread's
                                  key(nullptr),
#else
                                  key(reinterpret_cast<const void *>(&clock_gettime)),
#endif
                                  key(reinterpret_cast<const void *>(&ps2host::now))};
        std::vector<uint64_t> keys;
        keys.reserve(64); // no heap call while the EE is suspended (it may hold the heap lock)
        static const int spinUs = std::getenv("HALOGEN_SAMP_US") ? std::atoi(std::getenv("HALOGEN_SAMP_US")) : 0;
        while (!g_stop.load())
        {
            if (spinUs > 0) // HALOGEN_SAMP_US=N: spin N us between samples (finer than Sleep(1))
            {
                const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(spinUs);
                while (std::chrono::steady_clock::now() < until) YieldProcessor();
            }
            else
                Sleep(1);
            HANDLE h = g_ee.load();
            static const int delay = std::getenv("HALOGEN_SAMP_DELAY") ? std::atoi(std::getenv("HALOGEN_SAMP_DELAY")) : 60;
            if (!h || std::chrono::steady_clock::now() - t0 < std::chrono::seconds(delay)) continue;
            const uint64_t seq = ftstat::g_seq.load(std::memory_order_acquire); // the frame this sample is in
            if (SuspendThread(h) == DWORD(-1)) continue;
            CONTEXT c{};
            c.ContextFlags = CONTEXT_FULL;
            if (!GetThreadContext(h, &c)) { ResumeThread(h); continue; }
            keys.clear();
            const DWORD64 rip0 = c.Rip;
            for (int depth = 0; depth < 48 && c.Rip; ++depth)
            {
                keys.push_back(keyOf(c.Rip, exeBase, exeEnd));
                DWORD64 base = 0;
                PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
                if (!rf)
                { // leaf: return address at [rsp]
                    if (c.Rsp & 7) break;
                    c.Rip = *reinterpret_cast<DWORD64 *>(c.Rsp);
                    c.Rsp += 8;
                    continue;
                }
                void *hd = nullptr;
                DWORD64 est = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, rf, &c, &hd, &est, nullptr);
            }
            ResumeThread(h);
            if (keys.empty()) continue;
            ++g_samples;
            ++g_self[keys[0]];
            const uint64_t leaf = keys[0];
            uint64_t caller = 0; // first exe function above a leaf outside the exe (msvcrt, ntdll)
            if (leaf >> 63)
                for (uint64_t k : keys)
                    if (!(k >> 63) && std::find(skip, skip + 5, k) == skip + 5) { caller = k; break; }
            std::sort(keys.begin(), keys.end());
            keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
            for (uint64_t k : keys) ++g_incl[k];
            if (std::binary_search(keys.begin(), keys.end(), waitKey)) continue; // blocked in a wait
            ++g_busy;
            ++g_bself[leaf];
            static const bool pcs = [] { const char *f = std::getenv("HALOGEN_FPLOG"); return f && std::strstr(f, "samppc"); }();
            if (pcs && rip0 >= exeBase && rip0 < exeEnd && g_pc.size() < 65536u) ++g_pc[rip0 - exeBase];
            if (caller) ++g_bcaller[caller];
            for (uint64_t k : keys) ++g_bincl[k];
            if (seq != g_pendSeq) foldPending(seq);
            if (g_pend.size() <= g_npend) g_pend.emplace_back();
            std::vector<uint64_t> &pv = g_pend[g_npend++];
            pv.assign(1, leaf); // leaf, then the unique stack
            pv.insert(pv.end(), keys.begin(), keys.end());
        }
        if (tep) tep(1);
    }

}

    void dumpThreads(const char *why)
    { // [tmp] vu1pgs: every other thread's stack as exe function RVAs (ee_samp_sym.py names them)
        const uint64_t exeBase = uint64_t(reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr)));
        const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(exeBase);
        const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS64 *>(exeBase + dos->e_lfanew);
        const uint64_t exeEnd = exeBase + nt->OptionalHeader.SizeOfImage;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap == INVALID_HANDLE_VALUE) return;
        THREADENTRY32 te{};
        te.dwSize = sizeof(te);
        const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
        std::fprintf(stderr, "[stalldump] %s\n", why);
        for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
        {
            if (te.th32OwnerProcessID != pid || te.th32ThreadID == self) continue;
            HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE,
                                  te.th32ThreadID);
            if (!h) continue;
            uint64_t keys[40];
            int n = 0;
            if (SuspendThread(h) != DWORD(-1))
            {
                CONTEXT c{};
                c.ContextFlags = CONTEXT_FULL;
                if (GetThreadContext(h, &c))
                    for (; n < 40 && c.Rip; ++n)
                    {
                        keys[n] = keyOf(c.Rip, exeBase, exeEnd);
                        DWORD64 base = 0;
                        PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
                        if (!rf)
                        {
                            if (c.Rsp & 7) { ++n; break; }
                            c.Rip = *reinterpret_cast<DWORD64 *>(c.Rsp);
                            c.Rsp += 8;
                            continue;
                        }
                        void *hd = nullptr;
                        DWORD64 est = 0;
                        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, rf, &c, &hd, &est, nullptr);
                    }
                ResumeThread(h);
            }
            CloseHandle(h);
            std::string line;
            for (int i = 0; i < n; ++i)
            {
                char b[24];
                std::snprintf(b, sizeof(b), " %llx", (unsigned long long)keys[i]);
                line += b;
            }
            std::fprintf(stderr, "[stalldump] tid=%lu%s\n", (unsigned long)te.th32ThreadID, line.c_str());
        }
        CloseHandle(snap);
    }

    bool vuOnly() // FPLOG token sampvu / samptap: sample the VU1 / texture tap worker instead of the EE
    {
        const char *f = std::getenv("HALOGEN_FPLOG");
        return f && (std::strstr(f, "sampvu") || std::strstr(f, "samptap"));
    }

    bool hostOnly() // FPLOG token samphost: sample the thread that feeds paraLLEl instead of the EE
    {
        const char *f = std::getenv("HALOGEN_FPLOG");
        return f && std::strstr(f, "samphost");
    }

    void attachHost()
    {
        if (!wanted() || !hostOnly()) return;
        HANDLE h = nullptr;
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h,
                        THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
        if (g_ee.exchange(h)) return;
        g_thread = std::thread(loop);
    }

    void attachWorker()
    {
        if (!wanted() || !vuOnly() || hostOnly()) return;
        HANDLE h = nullptr;
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h,
                        THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
        if (g_ee.exchange(h)) return;
        g_thread = std::thread(loop);
    }

    void attach(bool announce)
    {
        static bool announced = false;
        if (!wanted() || vuOnly() || hostOnly() || announced || (g_ee.load() && !announce)) return;
        announced = announce;
        HANDLE h = nullptr;
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h,
                        THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
        // the tap worker's forwarded transfers can come first; the old handle stays open (one leak)
        if (g_ee.exchange(h)) return;
        g_thread = std::thread(loop);
    }

    static void print(const char *what, const std::unordered_map<uint64_t, uint64_t> &m, size_t n, uint64_t of)
    {
        std::vector<std::pair<uint64_t, uint64_t>> v(m.begin(), m.end());
        std::sort(v.begin(), v.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
        for (size_t i = 0; i < v.size() && i < n; ++i)
        {
            char mod[MAX_PATH] = "";
            if (v[i].first >> 63)
                GetModuleFileNameA(reinterpret_cast<HMODULE>(uintptr_t(v[i].first & ~(1ull << 63))), mod, MAX_PATH);
            std::fprintf(stderr, "[eesamp] %s %.2f%% %llx %s\n", what, 100.0 * double(v[i].second) / double(of),
                         (unsigned long long)v[i].first, mod);
        }
    }

    void report()
    {
        if (!g_ee.load()) return;
        g_stop = true;
        if (g_thread.joinable()) g_thread.join();
        std::fprintf(stderr, "[eesamp] samples=%llu busy=%llu\n", (unsigned long long)g_samples,
                     (unsigned long long)g_busy);
        print("self", g_self, 30, g_samples);
        print("incl", g_incl, 60, g_samples);
        print("bself", g_bself, 100, g_busy);
        static const int npc = std::getenv("HALOGEN_SAMP_NPC") ? std::atoi(std::getenv("HALOGEN_SAMP_NPC")) : 60;
        print("pc", g_pc, size_t(npc), g_busy);
        print("bincl", g_bincl, 200, g_busy);
        print("bcaller", g_bcaller, 60, g_busy);
        std::fprintf(stderr, "[eesamp] slow frames=%llu of %llu busy samples=%llu\n",
                     (unsigned long long)g_slowFrames, (unsigned long long)g_frames, (unsigned long long)g_slowBusy);
        print("sself", g_sself, 60, g_slowBusy ? g_slowBusy : 1);
        print("sincl", g_sincl, 120, g_slowBusy ? g_slowBusy : 1);
    }
}
