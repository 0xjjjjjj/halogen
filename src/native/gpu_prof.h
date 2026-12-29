// HALOGEN_GPU_PROF=1: EE-thread time per GPU-draw stage, printed every 64 engine frames.
#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace gpuprof
{
    enum Stage { Feed, DrawState, Tap2d, Decode, EmitCol, Capture, Take2d, Image, TexWait, Count };
    inline std::atomic<uint64_t> g_ns[Count];
    inline std::atomic<uint64_t> g_calls[Count];
    // 2: also capture every engine frame as a host would (halogen-render has no GPU host); 3: capture only
    inline int level()
    {
        static const int v = std::getenv("HALOGEN_GPU_PROF") ? std::atoi(std::getenv("HALOGEN_GPU_PROF")) : 0;
        return v;
    }
    inline bool on() { return level() == 1 || level() == 2; }
    inline uint64_t now()
    {
        return static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
                .count());
    }
    struct Scope
    {
        Stage s;
        uint64_t t0;
        explicit Scope(Stage st) : s(st), t0(on() ? now() : 0) {}
        ~Scope()
        {
            if (!t0) return;
            g_ns[s] += now() - t0;
            ++g_calls[s];
        }
    };
    // Engine frame end: every 64 frames print ms and calls per engine frame, then reset
    inline void frameEnd()
    {
        static uint64_t frames = 0;
        if (!on() || (++frames & 63u)) return;
        static const char *names[Count] = {"feed", "drawState", "tap2d", "decode", "emitCol", "capture", "take2d", "image", "texWait"};
        std::fprintf(stderr, "[gpuprof] ms/frame:");
        for (int i = 0; i < Count; ++i)
            std::fprintf(stderr, " %s=%.2f(%llu)", names[i], double(g_ns[i].exchange(0)) / 64e6,
                         static_cast<unsigned long long>(g_calls[i].exchange(0) / 64u));
        std::fprintf(stderr, "\n");
    }
}
