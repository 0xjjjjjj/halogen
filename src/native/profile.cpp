// Hook profile loader (item 31d). HALOGEN_PROFILE=path reads the JSON written by
// `tools/sigdb.py profile ELF` and compares every entry with the hard-coded
// constant it would replace, logging "profile ok N/N" or each mismatch/missing
// name. No behaviour change yet: nothing here is ever applied to a hook.
// Game-data rule: profiles hold names and addresses only, never code words.
#include "profile.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
} // namespace

void loadAndReport()
{
    const char *path = std::getenv("HALOGEN_PROFILE");
    if (!path || !*path)
        return;
    std::FILE *f = std::fopen(path, "rb");
    if (!f)
    {
        std::fprintf(stderr, "[profile] cannot open %s\n", path);
        return;
    }
    std::string json;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0)
        json.append(buf, n);
    std::fclose(f);

    constexpr int count = static_cast<int>(sizeof kEntries / sizeof kEntries[0]);
    int ok = 0, problems = 0;
    for (const Entry &e : kEntries)
    {
        uint64_t v = 0;
        if (!lookup(json, e.name, v))
        {
            std::fprintf(stderr, "[profile] missing %s\n", e.name);
            ++problems;
        }
        else if (v > 0xFFFFFFFFull || static_cast<uint32_t>(v) != e.constant)
        {
            std::fprintf(stderr, "[profile] mismatch %s: profile=0x%llx hard-coded=0x%x\n",
                         e.name, static_cast<unsigned long long>(v), e.constant);
            ++problems;
        }
        else
        {
            ++ok;
        }
    }
    if (ok == count)
        std::fprintf(stderr, "[profile] ok %d/%d (%s)\n", ok, count, path);
    else
        std::fprintf(stderr, "[profile] %d/%d ok, %d problem(s) (%s)\n", ok, count, problems, path);
}
} // namespace profile
