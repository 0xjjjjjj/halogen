// Hook profile loader (items 31d/31e). HALOGEN_PROFILE=<path> reads the JSON
// written by `tools/sigdb.py profile ELF`; "off"/"0" disables it; unset searches
// profiles/<ELF name>.json from the working directory upward (so a run started
// in build-render/ finds the repo's profiles/). 31d logged mismatches only;
// 31e makes every hook take its address from the loaded profile through addr()
// and keeps the hard-coded constant when no profile is loaded.
// Game-data rule: profiles hold names and addresses only, never code words.
#include "profile.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

namespace profile
{
namespace
{
struct Entry
{
    const char *name;
    uint32_t constant; // the hard-coded address this entry would replace
};

// Must stay in sync with src/native/engine_draw.cpp, src/load_save.cpp,
// src/native/native_iop.cpp, src/native/fps_mode.cpp, src/native/draw_distance.cpp
// and the vendor native-VU default list (water). sigdb.py PROFILE_HOOKS mirrors
// this table.
constexpr Entry kEntries[] = {
    {"drawAddToList", 0x15eb80u},         // engine_draw.cpp kDrawAddToList
    {"drawWaitFinished", 0x15faa0u},      // engine_draw.cpp kDrawWaitFinished
    {"runFrontEnd", 0x1c8098u},           // load_save.cpp kRunFrontEnd
    {"runBrowser", 0x253f40u},            // load_save.cpp kRunBrowser
    {"MC_LoadGameBrowser", 0x25ad38u},    // load_save.cpp kLoadGameBrowser
    {"sceSifBindRpc", 0x2d80a0u},         // native_iop.cpp kBindRpc
    {"sceSifCallRpc", 0x2d8270u},         // native_iop.cpp kCallRpc
    {"engineFrameEnd", 0x190a48u},        // fps_mode.cpp kFrameEnd
    {"worldTransformFrustum", 0x177a48u}, // draw_distance.cpp kTransform
    {"vuWaterProgram", 0x1c0u},           // vendor ps2_vu1_core.cpp native-list default (water)
};

// Item 31f: guest DATA addresses, resolved by sigdb.py from the instruction
// each anchor function materialises (gp-relative offsets or absolute lui pairs;
// _gp/_end come from the ELF symtab). Must stay in sync with sigdb.py's
// PROFILE_DATA + SYMBOL_DATA; read through addrOr() at install time.
constexpr Entry kDataEntries[] = {
    {"engineDisable30fps", 0x48441cu},    // fps_mode.cpp kDisable30
    {"fullFrameMode", 0x4843e4u},         // fps_mode.cpp kFullFrameMode
    {"trippleBufferMode", 0x4843e0u},     // fps_mode.cpp kTripleBuffer
    {"videoModeMirror", 0x484474u},       // fps_mode.cpp kModeMirror
    {"switchToHalfCounter", 0x48446cu},   // fps_mode.cpp kSwitchToHalf
    {"menuNm", 0x484ba0u},                // load_save.cpp kMenuNm
    {"menu", 0x484ba4u},                  // load_save.cpp kMenu
    {"attemptLoadGame", 0x486af0u},       // load_save.cpp kAttemptLoadGame
    {"browserSlot", 0x486c48u},           // load_save.cpp kBrowserSlot
    {"sortedDir", 0x7f7d40u},             // load_save.cpp kSortedDir
    {"frustumPlanes", 0x6eb9b0u},         // draw_distance.cpp kPlanes
    {"_gp", 0x4879f0u},                   // main_headless_stubs.cpp $gp
    {"_end", 0x8ec91cu},                  // main_headless_stubs.cpp SetupHeap base
};

// The vendor's default list this file may rewrite (must match the fallback in
// vendor/PS2Recomp/ps2xRuntime/src/lib/vu/ps2_vu1_core.cpp).
constexpr const char *kDefaultNativeVu =
    "0x230,0x220,0x210,0x3ce0,0xf0,0x20,0x10,0x180,0x1d0,0x60,0x160,0xc0,0xb8,0x1c0,0x240,0x170,"
    "0x80,0x120,0x70,0xb0,0x1a0,0x3cf0,0xd0,0x140,0x130,0xa0";

std::string g_json; // loaded profile text; empty when no profile is active
bool g_active = false;

// Minimal flat-JSON lookup: "name": <decimal integer>. sigdb.py writes decimal.
bool lookup(const std::string &json, const char *name, uint64_t &value)
{
    const std::string key = std::string("\"") + name + "\"";
    size_t p = json.find(key);
    if (p == std::string::npos)
        return false;
    p = json.find(':', p + key.size());
    if (p == std::string::npos)
        return false;
    const char *start = json.c_str() + p + 1;
    char *end = nullptr;
    const unsigned long long v = std::strtoull(start, &end, 10);
    if (end == start)
        return false;
    value = v;
    return true;
}

bool readFile(const std::string &path, std::string &out)
{
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (!f)
        return false;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0)
        out.append(buf, n);
    std::fclose(f);
    return true;
}

// The default search: profiles/<ELF name>.json from the working directory and
// each of its parents (a run in build-render/ reaches the repo root's
// profiles/ through ".."). Returns the first path that exists.
std::string defaultPath(const char *elfName)
{
    if (!elfName || !*elfName)
        return {};
    std::error_code ec;
    std::filesystem::path base = std::filesystem::current_path(ec);
    for (int up = 0; up < 4 && !base.empty(); ++up)
    {
        const std::filesystem::path candidate = base / "profiles" / (std::string(elfName) + ".json");
        if (std::filesystem::exists(candidate, ec))
            return candidate.string();
        base = base.parent_path();
    }
    return {};
}

// Item 31e, water slot: when the profile's VU program differs from the vendor
// default entry (0x1c0), rewrite HALOGEN_NATIVE_VU with the new value. The
// vendor reads the env lazily at the first XGKICK, so this runs early enough.
void applyWaterSlot()
{
    uint64_t v = 0;
    if (!lookup(g_json, "vuWaterProgram", v) || v > 0xFFFFFFFFu || static_cast<uint32_t>(v) == kEntries[9].constant)
        return; // absent or unchanged: the vendor default stays
    const char *nv = std::getenv("HALOGEN_NATIVE_VU");
    const std::string list = nv ? nv : kDefaultNativeVu;
    if (list == "0")
        return; // interpreter mode: no native list to rewrite
    std::string out;
    bool replaced = false;
    size_t i = 0;
    while (i < list.size())
    {
        const size_t j = list.find(',', i);
        const std::string tok = list.substr(i, (j == std::string::npos ? list.size() : j) - i);
        if (!replaced && std::strtoul(tok.c_str(), nullptr, 0) == static_cast<unsigned long>(v))
        {
            char hex[16];
            std::snprintf(hex, sizeof hex, "0x%llx", static_cast<unsigned long long>(v));
            out += hex;
            replaced = true;
        }
        else
        {
            out += tok;
        }
        if (j == std::string::npos)
            break;
        out += ',';
        i = j + 1;
    }
    if (!replaced)
    {
        std::fprintf(stderr, "[profile] water slot 0x%llx not in the native list; left as is\n",
                     static_cast<unsigned long long>(v));
        return;
    }
    std::fprintf(stderr, "[profile] water slot -> 0x%llx (HALOGEN_NATIVE_VU rewritten)\n",
                 static_cast<unsigned long long>(v));
#ifdef _WIN32
    _putenv_s("HALOGEN_NATIVE_VU", out.c_str()); // mingw has no setenv
#else
    setenv("HALOGEN_NATIVE_VU", out.c_str(), 1);
#endif
}
} // namespace

bool active() { return g_active; }

void loadAndReport(const char *elfName)
{
    if (g_active)
        return;
    std::string path;
    const char *env = std::getenv("HALOGEN_PROFILE");
    if (env && *env)
    {
        if (std::strcmp(env, "off") == 0 || std::strcmp(env, "0") == 0)
            return; // explicitly disabled
        path = env;
    }
    else
    {
        path = defaultPath(elfName);
        if (path.empty())
            return; // no profile found: hard-coded constants everywhere
    }
    if (!readFile(path, g_json))
    {
        std::fprintf(stderr, "[profile] cannot open %s\n", path.c_str());
        return;
    }
    g_active = true;
    applyWaterSlot();

    int ok = 0, problems = 0;
    // Two flat arrays: hooks, then data (31f); sizes taken from the arrays
    // themselves, not through pointers.
    const int counts[] = {static_cast<int>(sizeof kEntries / sizeof kEntries[0]),
                          static_cast<int>(sizeof kDataEntries / sizeof kDataEntries[0])};
    const Entry *const tables[] = {kEntries, kDataEntries};
    int count = 0;
    for (int c : counts)
        count += c;
    for (int ti = 0; ti < 2; ++ti)
    {
        const Entry *t = tables[ti];
        const int n = counts[ti];
        for (int i = 0; i < n; ++i)
        {
            const Entry &e = t[i];
            uint64_t v = 0;
            if (!lookup(g_json, e.name, v))
            {
                std::fprintf(stderr, "[profile] missing %s\n", e.name);
                ++problems;
            }
            else if (v > 0xFFFFFFFFull || static_cast<uint32_t>(v) != e.constant)
            {
                // A mismatch is not an error any more: with a profile loaded the
                // hooks use the profile's address (item 31e; data in 31f).
                std::fprintf(stderr, "[profile] mismatch %s: profile=0x%llx hard-coded=0x%x (using profile)\n",
                             e.name, static_cast<unsigned long long>(v), e.constant);
                ++problems;
            }
            else
            {
                ++ok;
            }
        }
    }
    std::fprintf(stderr, "[profile] using %s: ", path.c_str());
    if (ok == count)
        std::fprintf(stderr, "ok %d/%d\n", ok, count);
    else
        std::fprintf(stderr, "%d/%d ok, %d problem(s)\n", ok, count, problems);
}

uint32_t addr(const char *name, uint32_t fallback)
{
    if (!g_active)
        return fallback;
    uint64_t v = 0;
    if (!lookup(g_json, name, v) || v == 0 || v > 0xFFFFFFFFull)
    {
        std::fprintf(stderr, "[profile] %s not found in profile; hook stays off\n", name);
        return 0;
    }
    return static_cast<uint32_t>(v);
}

uint32_t addrOr(const char *name, uint32_t fallback)
{
    if (!g_active)
        return fallback;
    uint64_t v = 0;
    if (!lookup(g_json, name, v) || v == 0 || v > 0xFFFFFFFFull)
    {
        std::fprintf(stderr, "[profile] %s not found in profile; using hard-coded 0x%x\n", name, fallback);
        return fallback;
    }
    return static_cast<uint32_t>(v);
}
} // namespace profile
