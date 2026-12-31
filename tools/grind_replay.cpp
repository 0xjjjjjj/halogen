// Replay test: runs the generated function and its src/game override on every recorded call.
#include "halogen_grind.h"
#include "grind_trace.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include "halogen_game_module.h"

using namespace halogen::grind;

namespace {

struct Page {
    uint32_t off;
    std::vector<uint8_t> pre, post;
};

struct Call {
    TraceCallHeader hdr;
    std::vector<Page> pages;
};

bool loadTrace(const char *path, TraceFileHeader &fh, std::vector<Call> &calls)
{
    FILE *f = std::fopen(path, "rb");
    if (!f)
        return false;
    if (std::fread(&fh, sizeof(fh), 1, f) != 1 || std::memcmp(fh.magic, "HGTRACE1", 8) != 0 ||
        fh.ctxSize != sizeof(R5900Context))
    {
        std::fclose(f);
        std::cerr << "bad trace header (or R5900Context size changed): " << path << "\n";
        return false;
    }
    for (;;)
    {
        auto c = std::make_unique<Call>();
        if (std::fread(static_cast<void *>(&c->hdr), sizeof(TraceCallHeader), 1, f) != 1)
            break;
        bool ok = true;
        for (uint32_t i = 0; i < c->hdr.pageCount && ok; ++i)
        {
            Page p;
            p.pre.resize(kPage);
            p.post.resize(kPage);
            ok = std::fread(&p.off, 4, 1, f) == 1 && std::fread(p.pre.data(), 1, kPage, f) == kPage &&
                 std::fread(p.post.data(), 1, kPage, f) == kPage;
            if (ok)
                c->pages.push_back(std::move(p));
        }
        if (!ok)
            break; // A truncated last record (run killed mid-write) is dropped.
        calls.push_back(std::move(*c));
    }
    std::fclose(f);
    return true;
}

std::string hex(uint64_t v)
{
    char b[32];
    std::snprintf(b, sizeof(b), "0x%llx", static_cast<unsigned long long>(v));
    return b;
}

uint64_t lo64(const __m128i &v) { return static_cast<uint64_t>(_mm_cvtsi128_si64(v)); }

bool sameVec(const __m128i &a, const __m128i &b) { return std::memcmp(&a, &b, 16) == 0; }

std::string floatBits(float f)
{
    uint32_t w;
    std::memcpy(&w, &f, 4);
    return hex(w) + " (" + std::to_string(f) + ")";
}

// Returns an empty string on a match, else the first difference.
std::string runOne(PS2Runtime &rt, GameFn fn, const Call &c, Abi abi, bool checkCycles)
{
    ShadowMemory &sh = ShadowMemory::instance();
    sh.source = nullptr;
    sh.reset();
    for (const Page &p : c.pages)
        sh.mapPage(p.off, p.pre.data());
    alignas(16) static R5900Context ctx;
    std::memcpy(static_cast<void *>(&ctx), &c.hdr.before, sizeof(R5900Context));
    resetIopBatch(rt);
    const uint64_t c0 = eeCycles(rt);
    fn(sh.base, &ctx, &rt);
    const uint64_t cycles = eeCycles(rt) - c0;
    const R5900Context &want = c.hdr.after;

    if (!sh.outside.empty())
        return "touched guest page " + hex(sh.outside.front()) + " that the generated code did not";
    const uint32_t sp = GPR_U32((&c.hdr.before), 29) & PS2_RAM_MASK;
    for (const Page &p : c.pages)
    {
        const uint8_t *got = sh.base + p.off;
        for (uint32_t i = 0; i < kPage; ++i)
        {
            const uint32_t a = p.off + i;
            if (a < sp && a >= sp - 0x2000u)
                continue; // Dead stack below the entry $sp is the generated code's spill area.
            if (got[i] != p.post[i])
                return "memory " + hex(a) + ": got " + hex(got[i]) + " want " + hex(p.post[i]) +
                       " (before " + hex(p.pre[i]) + ")";
        }
    }
    if (ctx.pc != want.pc)
        return "pc: got " + hex(ctx.pc) + " want " + hex(want.pc);
    static const int kSaved[] = {16, 17, 18, 19, 20, 21, 22, 23, 28, 29, 30, 31};
    for (int r : kSaved)
        if (!sameVec(ctx.r[r], want.r[r]))
            return "callee-saved $" + std::to_string(r) + ": got " + hex(lo64(ctx.r[r])) + " want " +
                   hex(lo64(want.r[r]));
    for (int r = 20; r < 32; ++r)
        if (std::memcmp(&ctx.f[r], &want.f[r], 4) != 0)
            return "callee-saved $f" + std::to_string(r) + ": got " + floatBits(ctx.f[r]) + " want " +
                   floatBits(want.f[r]);
    if ((abi == Abi::Int || abi == Abi::Int64) && lo64(ctx.r[2]) != lo64(want.r[2]))
        return "v0: got " + hex(lo64(ctx.r[2])) + " want " + hex(lo64(want.r[2]));
    if (abi == Abi::Int64 && lo64(ctx.r[3]) != lo64(want.r[3]))
        return "v1: got " + hex(lo64(ctx.r[3])) + " want " + hex(lo64(want.r[3]));
    if (abi == Abi::Float && std::memcmp(&ctx.f[0], &want.f[0], 4) != 0)
        return "f0: got " + floatBits(ctx.f[0]) + " want " + floatBits(want.f[0]);
    if (checkCycles && cycles != c.hdr.cycles)
        return "cycles charged: got " + std::to_string(cycles) + " want " + std::to_string(c.hdr.cycles);
    return {};
}

int usage()
{
    std::cerr << "usage: halogen-grind-replay <trace.bin> [--generated-only [--abi void|int|int64|float]]\n"
              << "       halogen-grind-replay --all <trace dir>   (every registered override)\n";
    return 2;
}

PS2Runtime &replayRuntime()
{
    static PS2Runtime rt;
    static bool ready = rt.memory().initialize();
    (void)ready;
    return rt;
}


// Replays one trace file; prints a report and returns true on PASS.
// Returns 1 on PASS, 0 on FAIL, -1 on SKIP (no replayable calls in the trace).
int replayFile(PS2Runtime &rt, const std::string &path, Abi abi, bool generatedOnly,
               uint32_t expectAddress)
{
    TraceFileHeader fh;
    std::vector<Call> calls;
    if (!loadTrace(path.c_str(), fh, calls))
    {
        std::printf("%s: cannot load trace\nFAIL\n", path.c_str());
        return 0;
    }
    if (expectAddress != 0 && fh.address != expectAddress)
    {
        std::printf("%s: trace is for %s\nFAIL\n", path.c_str(), hex(fh.address).c_str());
        return 0;
    }
    const GameFn gen = generatedFunction(fh.address);
    const Override *ov = findOverride(fh.address);
    if (!gen || (!ov && !generatedOnly))
    {
        std::printf("%s: no %s function for %s\nFAIL\n", path.c_str(), gen ? "src/game" : "generated",
                    hex(fh.address).c_str());
        return 0;
    }
    if (ov && !generatedOnly)
        abi = ov->abi;

    size_t checked = 0, skipped = 0, genBad = 0, bad = 0;
    std::string firstGen, firstBad;
    for (const Call &c : calls)
    {
        if (c.hdr.flags != 0)
        {
            ++skipped;
            continue;
        }
        ++checked;
        const std::string g = runOne(rt, gen, c, abi, true);
        if (!g.empty() && genBad++ == 0)
            firstGen = "call #" + std::to_string(c.hdr.seq) + ": " + g;
        if (generatedOnly)
            continue;
        const std::string o = runOne(rt, ov->fn, c, abi, true);
        if (!o.empty() && bad++ == 0)
            firstBad = "call #" + std::to_string(c.hdr.seq) + " (vsync " + std::to_string(c.hdr.vsync) +
                       ", a0=" + hex(GPR_U32((&c.hdr.before), 4)) + "): " + o;
    }
    std::printf("trace %s addr %s: %zu calls checked, %zu skipped (flagged)\n", path.c_str(),
                hex(fh.address).c_str(), checked, skipped);
    if (genBad)
        std::printf("HARNESS: generated code disagrees with its own trace on %zu calls; first: %s\n", genBad,
                    firstGen.c_str());
    if (!generatedOnly)
        std::printf("override %s: %zu mismatches%s%s\n", ov->name, bad, bad ? "; first: " : "", firstBad.c_str());
    if (checked == 0)
    {
        // Header-only or all-flagged trace: nothing replayable, so nothing to verify.
        std::printf("SKIP (no replayable calls)\n");
        return -1;
    }
    const bool pass = genBad == 0 && bad == 0;
    std::printf("%s\n", pass ? "PASS" : "FAIL");
    return pass;
}

} // namespace

int main(int argc, char **argv)
{
#if defined(PS2X_GAME_MODULE_HOST)
    if (!halogenLoadGameModule(argv[0]))
        return 1;
#endif
    if (argc < 2)
        return usage();
    if (!ShadowMemory::instance().init())
        return 2;
    const std::string first = argv[1];
    if (first == "--all")
    {
        if (argc != 3)
            return usage();
        // HALOGEN_REPLAY_ONLY=0x..,0x.. restricts --all to these addresses (triage aid).
        std::vector<uint32_t> onlyAddrs;
        if (const char *e = std::getenv("HALOGEN_REPLAY_ONLY"))
        {
            const char *p = e;
            while (*p)
            {
                onlyAddrs.push_back(static_cast<uint32_t>(std::strtoul(p, const_cast<char **>(&p), 16)));
                if (*p == ',')
                    ++p;
            }
        }
        size_t pass = 0, total = 0, skip = 0;
        std::vector<uint32_t> skipped;
        for (const Override &o : overrides())
        {
            if (!onlyAddrs.empty())
            {
                bool hit = false;
                for (uint32_t a : onlyAddrs)
                    hit |= (a == o.address);
                if (!hit)
                    continue;
            }
            ++total;
            // A fresh runtime per trace: the shared one carries scheduler state (charged
            // cycles, armed timers, time slices) that makes eeCheckpointDue() end loops
            // mid-call, so later traces diverge from their recordings.
            auto rt = std::make_unique<PS2Runtime>();
            if (!rt->memory().initialize())
                return 2;
            const std::string path = std::string(argv[2]) + "/" + hex(o.address) + ".bin";
            const int r = replayFile(*rt, path, o.abi, false, o.address);
            if (r < 0)
            {
                ++skip;
                skipped.push_back(o.address);
            }
            else
                pass += r ? 1 : 0;
        }
        std::printf("ALL: %zu/%zu overrides pass", pass, total - skip);
        if (skip)
        {
            std::printf(", %zu skipped (no replayable calls):", skip);
            for (uint32_t a : skipped)
                std::printf(" %s", hex(a).c_str());
        }
        std::printf("\n");
        return pass == total - skip ? 0 : 1;
    }
    Abi abi = Abi::Int;
    bool generatedOnly = false;
    for (int i = 2; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--abi" && i + 1 < argc)
        {
            const std::string v = argv[++i];
            if (v == "void") abi = Abi::Void;
            else if (v == "int") abi = Abi::Int;
            else if (v == "int64") abi = Abi::Int64;
            else if (v == "float") abi = Abi::Float;
            else return usage();
        }
        else if (a == "--generated-only")
            generatedOnly = true;
        else
            return usage();
    }
    const int r = replayFile(replayRuntime(), first, abi, generatedOnly, 0);
    return r == 1 ? 0 : 1;
}
