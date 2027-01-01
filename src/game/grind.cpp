// Function grind runtime: override registry, install switch, and the per-call trace recorder.
#include "halogen_grind.h"
#include "grind_trace.h"
#include "../native/profile.h"

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <fstream>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <string>
#include <sys/mman.h>
#include <unistd.h>

// m_eeCycle has no public getter; reading it here avoids touching headers the generated code uses.
#define private public
#include "runtime/ee_scheduler.h"
#undef private

namespace halogen::grind {

std::vector<Override> &overrides()
{
    static std::vector<Override> list;
    return list;
}

const Override *findOverride(uint32_t address)
{
    for (const Override &o : overrides())
        if (o.address == address)
            return &o;
    return nullptr;
}

static bool tableSlot(uint32_t address, uint32_t &slot)
{
    if (address < g_ps2RecompiledFunctionTableBase || address >= g_ps2RecompiledFunctionTableEnd ||
        (address & 3u) != 0u)
        return false;
    slot = (address - g_ps2RecompiledFunctionTableBase) >> 2;
    return true;
}

static std::map<uint32_t, GameFn> &generatedSnapshot()
{
    static std::map<uint32_t, GameFn> snap;
    return snap;
}

GameFn generatedFunction(uint32_t address)
{
    auto &snap = generatedSnapshot();
    if (auto it = snap.find(address); it != snap.end())
        return it->second;
    uint32_t slot = 0;
    return tableSlot(address, slot) ? g_ps2RecompiledFunctionTable[slot] : nullptr;
}

uint64_t eeCycles(PS2Runtime &runtime)
{
    return runtime.eeScheduler().m_eeCycle;
}

void resetIopBatch(PS2Runtime &runtime)
{
    runtime.eeScheduler().m_iopPendingEeCycles = 0;
}

ShadowMemory &ShadowMemory::instance()
{
    static ShadowMemory s;
    return s;
}

static struct sigaction g_prevSegv;
static struct sigaction g_prevBus; // macOS reports PROT_NONE touches as SIGBUS

// mprotect works on host pages: 4 KB on x86 Linux, 16 KB on Apple Silicon.
static uint32_t hostPage()
{
    static const uint32_t hp = std::max<uint32_t>(kPage, static_cast<uint32_t>(sysconf(_SC_PAGESIZE)));
    return hp;
}

static void segvHandler(int sig, siginfo_t *info, void *uc)
{
    ShadowMemory &sh = ShadowMemory::instance();
    uint8_t *addr = static_cast<uint8_t *>(info->si_addr);
    if (sh.base && addr >= sh.base && addr < sh.base + kShadowSize && sh.onFault(addr))
        return;
    const struct sigaction &prev = sig == SIGSEGV ? g_prevSegv : g_prevBus;
    if (prev.sa_flags & SA_SIGINFO)
    {
        if (prev.sa_sigaction)
            prev.sa_sigaction(sig, info, uc);
        return;
    }
    if (prev.sa_handler == SIG_DFL || prev.sa_handler == SIG_IGN)
    {
        signal(sig, SIG_DFL);
        raise(sig);
        return;
    }
    prev.sa_handler(sig);
}

bool ShadowMemory::init()
{
    if (base)
        return true;
    void *p = mmap(nullptr, kShadowSize, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (p == MAP_FAILED)
        return false;
    base = static_cast<uint8_t *>(p);
    struct sigaction sa {};
    sa.sa_sigaction = segvHandler;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, &g_prevSegv);
#ifdef __APPLE__
    sigaction(SIGBUS, &sa, &g_prevBus);
#endif
    return true;
}

bool ShadowMemory::onFault(uint8_t *addr)
{
    const uint32_t hp = hostPage();
    const uint32_t hoff = static_cast<uint32_t>(addr - base) & ~(hp - 1u);
    const uint32_t touched = static_cast<uint32_t>(addr - base) & ~(kPage - 1u);
    if (mprotect(base + hoff, hp, PROT_READ | PROT_WRITE) != 0)
        return false;
    // A host page holds hp / kPage trace pages; all of them open together.
    for (uint32_t off = hoff; off < hoff + hp; off += kPage)
    {
        // Replay has no source: a touched page outside the trace is zeroed and reported.
        if (source)
            std::memcpy(base + off, source + off, kPage);
        else
        {
            std::memset(base + off, 0, kPage);
            if (off == touched)
                outside.push_back(off);
        }
        pages.push_back(off);
    }
    return true;
}

void ShadowMemory::reset()
{
    const uint32_t hp = hostPage();
    for (uint32_t off : pages)
        mprotect(base + (off & ~(hp - 1u)), hp, PROT_NONE);
    pages.clear();
    outside.clear();
}

void ShadowMemory::mapPage(uint32_t off, const uint8_t *data)
{
    const uint32_t hp = hostPage();
    const uint32_t hoff = off & ~(hp - 1u);
    const bool open = std::any_of(pages.begin(), pages.end(),
                                  [&](uint32_t p) { return (p & ~(hp - 1u)) == hoff; });
    if (!open)
    {
        mprotect(base + hoff, hp, PROT_READ | PROT_WRITE);
        // Trace pages sharing this host page that the trace lacks must not keep an old call's bytes.
        if (hp != kPage)
            std::memset(base + hoff, 0, hp);
    }
    std::memcpy(base + off, data, kPage);
    pages.push_back(off);
}

namespace {

struct TraceTarget {
    uint32_t address = 0;
    GameFn fn = nullptr;
    uint32_t seen = 0;
    uint32_t recorded = 0;
    FILE *out = nullptr;
};

std::map<uint32_t, TraceTarget> g_targets;
uint32_t g_traceN = 32;
bool g_inTrace = false;
uint8_t g_scratchBefore[kScratchSize];

bool shouldRecord(const TraceTarget &t)
{
    if (t.recorded >= g_traceN)
        return false;
    // First half of the budget goes to the first calls, the rest to every 61st call for variety.
    return t.seen <= g_traceN / 2 || (t.seen % 61u) == 0u;
}

void traceWrapper(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    auto it = g_targets.find(ctx->pc);
    if (it == g_targets.end())
    {
        std::cerr << "[grind] trace wrapper hit for unknown pc 0x" << std::hex << ctx->pc << std::dec << "\n";
        std::abort();
    }
    TraceTarget &t = it->second;
    ++t.seen;
    if (g_inTrace)
    {
        // Nested inside an active trace: run on the outer shadow so the callee
        // sees (and modifies) the same memory the traced function is working on.
        // Replay runs the callee on shadow memory too, so the recording has to match.
        t.fn(ShadowMemory::instance().base, ctx, runtime);
        return;
    }
    if (!shouldRecord(t))
    {
        t.fn(rdram, ctx, runtime);
        return;
    }

    ShadowMemory &sh = ShadowMemory::instance();
    g_inTrace = true;
    sh.reset();
    sh.source = rdram;

    static TraceCallHeader hdr;
    hdr = TraceCallHeader{};
    hdr.seq = t.seen;
    hdr.vsync = static_cast<uint32_t>(runtime->eeScheduler().currentVSyncTick());
    std::memcpy(static_cast<void *>(&hdr.before), ctx, sizeof(R5900Context));
    uint8_t *scratch = runtime->memory().getScratchpad();
    if (scratch)
        std::memcpy(g_scratchBefore, scratch, kScratchSize);
    const uint32_t ra = GPR_U32(ctx, 31);
    const uint64_t c0 = eeCycles(*runtime);

    t.fn(sh.base, ctx, runtime);

    hdr.cycles = eeCycles(*runtime) - c0;
    std::memcpy(static_cast<void *>(&hdr.after), ctx, sizeof(R5900Context));
    if (scratch && std::memcmp(g_scratchBefore, scratch, kScratchSize) != 0)
        hdr.flags |= kFlagScratchpadWrite;
    if (ctx->pc != ra)
        hdr.flags |= kFlagNotReturned;
    hdr.pageCount = static_cast<uint32_t>(sh.pages.size());

    // rdram still holds the pre-image; write both images, then apply the function's byte writes.
    std::fwrite(&hdr, sizeof(hdr), 1, t.out);
    for (uint32_t off : sh.pages)
    {
        uint8_t *post = sh.base + off;
        uint8_t *real = rdram + off;
        std::fwrite(&off, sizeof(off), 1, t.out);
        std::fwrite(real, 1, kPage, t.out);
        std::fwrite(post, 1, kPage, t.out);
        for (uint32_t i = 0; i < kPage; ++i)
            if (post[i] != real[i])
                real[i] = post[i];
    }
    std::fflush(t.out);
    sh.source = nullptr;
    sh.reset();
    g_inTrace = false;
    ++t.recorded;
    if (t.recorded >= g_traceN)
    {
        std::cerr << "[grind] trace 0x" << std::hex << t.address << std::dec << ": " << t.recorded
                  << " calls recorded (of " << t.seen << " seen)\n";
    }
}

void installRecorder()
{
    const char *list = std::getenv("HALOGEN_TRACE_FUNCS");
    if (!list || !*list)
        return;
    if (const char *n = std::getenv("HALOGEN_TRACE_N"))
        g_traceN = static_cast<uint32_t>(std::max(1, std::atoi(n)));
    const char *dirEnv = std::getenv("HALOGEN_TRACE_DIR");
    const std::string dir = dirEnv ? dirEnv : "../oracle/traces";
    std::filesystem::create_directories(dir);
    if (!ShadowMemory::instance().init())
    {
        std::cerr << "[grind] shadow mmap failed; tracing disabled\n";
        return;
    }
    const std::string s(list);
    size_t pos = 0;
    while (pos < s.size())
    {
        size_t comma = s.find(',', pos);
        if (comma == std::string::npos)
            comma = s.size();
        const std::string tok = s.substr(pos, comma - pos);
        pos = comma + 1;
        if (tok.empty())
            continue;
        const uint32_t addr = static_cast<uint32_t>(std::strtoul(tok.c_str(), nullptr, 0));
        uint32_t slot = 0;
        GameFn fn = generatedFunction(addr);
        if (!tableSlot(addr, slot) || !fn)
        {
            std::cerr << "[grind] no generated function at " << tok << "\n";
            continue;
        }
        const std::string name = dir + "/" + tok + ".bin";
        // Never truncate an existing trace that already holds recorded calls: a later batch
        // whose run does not call the function would otherwise clobber good data with a
        // header-only file (this lost 7 traces before the guard). HALOGEN_TRACE_OVERWRITE=1
        // re-records anyway.
        {
            std::ifstream probe(name, std::ios::binary | std::ios::ate);
            const std::streamoff have = probe.tellg();
            if (have > static_cast<std::streamoff>(sizeof(TraceFileHeader)) &&
                std::getenv("HALOGEN_TRACE_OVERWRITE") == nullptr)
            {
                std::cerr << "[grind] keeping existing trace " << tok << " (" << have
                          << " bytes, has calls); HALOGEN_TRACE_OVERWRITE=1 re-records\n";
                continue;
            }
        }
        FILE *f = std::fopen(name.c_str(), "wb");
        if (!f)
        {
            std::cerr << "[grind] cannot open " << name << "\n";
            continue;
        }
        TraceFileHeader fh{};
        fh.address = addr;
        fh.ctxSize = sizeof(R5900Context);
        std::fwrite(&fh, sizeof(fh), 1, f);
        std::fflush(f);
        TraceTarget &t = g_targets[addr];
        t.address = addr;
        t.fn = fn;
        t.out = f;
        // Snapshot the pre-wrapper entry: overrides that tail-call generatedFunction(addr)
        // must keep reaching the generated code, not the trace wrapper (pc would not match).
        generatedSnapshot()[addr] = fn;
        g_ps2RecompiledFunctionTable[slot] = traceWrapper;
        std::cerr << "[grind] tracing 0x" << std::hex << addr << std::dec << " -> " << name << "\n";
    }
}

} // namespace

void install(PS2Runtime &runtime)
{
    auto &snap = generatedSnapshot();
    for (const Override &o : overrides())
    {
        uint32_t slot = 0;
        if (tableSlot(o.address, slot))
            snap[o.address] = g_ps2RecompiledFunctionTable[slot];
    }
    const char *genOnly = std::getenv("HALOGEN_GENERATED_ONLY");
    if (genOnly && std::atoi(genOnly) != 0)
    {
        std::cerr << "[grind] HALOGEN_GENERATED_ONLY=1: " << overrides().size() << " overrides skipped\n";
    }
    else
    {
        // [tmp] HALOGEN_GRIND_SKIP=0xADDR,0xADDR leaves those overrides on the generated code.
        std::map<uint32_t, bool> skip;
        if (const char *sk = std::getenv("HALOGEN_GRIND_SKIP"))
        {
            const std::string s(sk);
            size_t pos = 0;
            while (pos < s.size())
            {
                size_t comma = s.find(',', pos);
                if (comma == std::string::npos)
                    comma = s.size();
                const std::string tok = s.substr(pos, comma - pos);
                pos = comma + 1;
                if (!tok.empty())
                    skip[static_cast<uint32_t>(std::strtoul(tok.c_str(), nullptr, 0))] = true;
            }
        }
        size_t n = 0, unresolved = 0;
        for (const Override &o : overrides())
        {
            if (skip.count(o.address))
                continue;
            // item 56: install only where the signature and the exact body verify (CoN-exact code)
            const uint32_t at = profile::overrideAt(o.address);
            if (at != o.address)
            {
                ++unresolved;
                continue;
            }
            n += runtime.replaceFunction(at, o.fn) ? 1 : 0;
        }
        std::cerr << "[grind] " << n << " game-function overrides installed";
        if (unresolved)
            std::cerr << ", " << unresolved << " skipped (not verified at their address)";
        std::cerr << "\n";
    }
    // Tracing records the generated function even when an override is installed.
    installRecorder();
}

} // namespace halogen::grind
