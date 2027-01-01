// Guest address profile (items 31d-31f, 56). Mirrors tools/sigreg.py resolve(); no code words here.
#include "profile.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace profile
{
namespace
{
#include HALOGEN_PROFILE_EMBED

struct Entry
{
    std::string name, kind, how, anchor, base;
    uint32_t cached = 0, n = 0, cs = 0, cn = 0, bn = 0;
    int64_t off = 0, off2 = 0;
    uint64_t k = 0, h = 0, c = 0, b = 0;
    bool hasC = false, hasB = false, ret = false;
    uint32_t value = 0;
    bool resolved = false;
    const char *why = "not reached";
};

struct Seg
{
    uint32_t vaddr;
    std::vector<uint32_t> w;
};

std::vector<Entry> g_entries;
std::unordered_map<std::string, size_t> g_byName;
std::unordered_map<uint32_t, size_t> g_grind;
std::vector<Seg> g_segs;
bool g_active = false;
std::set<std::string> g_used, g_usedBad, g_unknown;
constexpr uint32_t kVendorWaterSlot = 0x1c0u; // the vendor native-VU default list's water entry

// The vendor's default list applyWaterSlot may rewrite (vendor ps2_vu1_core.cpp fallback).
constexpr const char *kDefaultNativeVu =
    "0x230,0x220,0x210,0x3ce0,0xf0,0x20,0x10,0x180,0x1d0,0x60,0x160,0xc0,0xb8,0x1c0,0x240,0x170,"
    "0x80,0x120,0x70,0xb0,0x1a0,0x3cf0,0xd0,0x140,0x130,0xa0";

bool immOp(uint32_t op)
{
    return (op >= 0x08 && op <= 0x0e) || op == 0x1a || op == 0x1b || op == 0x1e || op == 0x1f ||
           (op >= 0x20 && op <= 0x2f) || op == 0x31 || op == 0x36 || op == 0x37 || op == 0x39 ||
           op == 0x3e || op == 0x3f;
}
bool writesRt(uint32_t op)
{
    return (op >= 0x08 && op <= 0x0e) || op == 0x1a || op == 0x1b || op == 0x1e || (op >= 0x20 && op <= 0x27) ||
           op == 0x37;
}
uint32_t weak(uint32_t w)
{
    const uint32_t op = w >> 26;
    if (op == 2 || op == 3) return w & 0xFC000000u;
    if (op == 0x0f || immOp(op)) return w & 0xFFFF0000u;
    return w;
}
void maskWindow(const uint32_t *in, uint32_t n, uint32_t *out) // sigreg.mask_v2
{
    uint32_t pending = 0;
    for (uint32_t i = 0; i < n; ++i)
    {
        uint32_t w = in[i];
        const uint32_t op = w >> 26;
        if (op == 2 || op == 3)
        {
            out[i] = w & 0xFC000000u;
            if (op == 3) pending &= ~(1u << 31);
            continue;
        }
        if (op == 0x0f)
        {
            out[i] = w & 0xFFFF0000u;
            pending |= 1u << ((w >> 16) & 31u);
            continue;
        }
        if (immOp(op))
        {
            const uint32_t rs = (w >> 21) & 31u;
            if (rs == 28u || ((pending >> rs) & 1u)) w &= 0xFFFF0000u;
            if (writesRt(op)) pending &= ~(1u << ((w >> 16) & 31u));
            out[i] = w;
            continue;
        }
        if (op == 0) pending &= ~(1u << ((w >> 11) & 31u));
        out[i] = w;
    }
}
uint64_t fnv64(const uint32_t *w, uint32_t n)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t i = 0; i < n; ++i)
        for (int s = 0; s < 32; s += 8) h = (h ^ ((w[i] >> s) & 0xFFu)) * 0x100000001b3ull;
    return h;
}
uint64_t maskedHash(const uint32_t *w, uint32_t n, uint32_t skip = 0)
{
    static std::vector<uint32_t> m; // load-time only, one thread
    if (m.size() < n) m.resize(n);
    maskWindow(w, n, m.data());
    return fnv64(m.data() + skip, n - skip);
}
int32_t sx16(uint32_t v) { return static_cast<int16_t>(v & 0xFFFFu); }
bool isCall(const uint32_t *w) { return w && ((*w >> 26) == 3u || ((*w >> 26) == 0u && (*w & 63u) == 9u)); }
uint32_t jumpTarget(uint32_t site, uint32_t w) { return ((site + 4u) & 0xF0000000u) | ((w & 0x03FFFFFFu) << 2); }

const uint32_t *wordsAt(uint32_t addr, uint32_t n)
{
    for (const Seg &s : g_segs)
    {
        if (addr < s.vaddr || (addr & 3u)) continue;
        const uint64_t o = (addr - s.vaddr) / 4u;
        if (o + n <= s.w.size()) return s.w.data() + o;
    }
    return nullptr;
}

bool readFile(const std::string &path, std::string &out)
{
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return true;
}

bool readElfCode(const char *path, std::vector<Seg> &segs) // executable PT_LOAD segments
{
    std::string blob;
    if (!path || !readFile(path, blob) || blob.size() < 52 || std::memcmp(blob.data(), "\x7f" "ELF", 4) != 0)
        return false;
    auto u32 = [&](size_t o) { uint32_t v = 0; if (o + 4 <= blob.size()) std::memcpy(&v, blob.data() + o, 4); return v; };
    auto u16 = [&](size_t o) { uint16_t v = 0; if (o + 2 <= blob.size()) std::memcpy(&v, blob.data() + o, 2); return v; };
    const uint32_t phoff = u32(28), phent = u16(42), phnum = u16(44);
    for (uint32_t i = 0; i < phnum; ++i)
    {
        const size_t p = phoff + size_t(i) * phent;
        if (u32(p) != 1u || !(u32(p + 24) & 1u)) continue;
        const uint32_t off = u32(p + 4), vaddr = u32(p + 8), filesz = u32(p + 16);
        if (size_t(off) + filesz > blob.size()) continue;
        Seg s{vaddr, std::vector<uint32_t>(filesz / 4u)};
        std::memcpy(s.w.data(), blob.data() + off, s.w.size() * 4u);
        segs.push_back(std::move(s));
    }
    return !segs.empty();
}

bool parseProfile(const std::string &json, std::vector<Entry> &out) // the one-object-per-line format
{
    size_t p = json.find("\"entries\"");
    if (p == std::string::npos) return false;
    while ((p = json.find('{', p)) != std::string::npos)
    {
        const size_t end = json.find('}', p);
        if (end == std::string::npos) break;
        Entry e;
        size_t q = p + 1;
        while (true)
        {
            const size_t k0 = json.find('"', q);
            if (k0 == std::string::npos || k0 > end) break;
            const size_t k1 = json.find('"', k0 + 1);
            const std::string key = json.substr(k0 + 1, k1 - k0 - 1);
            size_t v = json.find(':', k1) + 1;
            while (json[v] == ' ') ++v;
            std::string sval;
            int64_t ival = 0;
            if (json[v] == '"')
            {
                const size_t v1 = json.find('"', v + 1);
                sval = json.substr(v + 1, v1 - v - 1);
                q = v1 + 1;
            }
            else
            {
                char *e2 = nullptr;
                ival = std::strtoll(json.c_str() + v, &e2, 10);
                q = size_t(e2 - json.c_str());
            }
            const uint64_t hex = sval.empty() ? 0 : std::strtoull(sval.c_str(), nullptr, 16);
            if (key == "name") e.name = sval;
            else if (key == "kind") e.kind = sval;
            else if (key == "how") e.how = sval;
            else if (key == "anchor") e.anchor = sval;
            else if (key == "base") e.base = sval;
            else if (key == "addr") e.cached = uint32_t(ival);
            else if (key == "n") e.n = uint32_t(ival);
            else if (key == "cs") e.cs = uint32_t(ival);
            else if (key == "cn") e.cn = uint32_t(ival);
            else if (key == "bn") e.bn = uint32_t(ival);
            else if (key == "off") e.off = ival;
            else if (key == "off2") e.off2 = ival;
            else if (key == "ret") e.ret = ival != 0;
            else if (key == "k") e.k = hex;
            else if (key == "h") e.h = hex;
            else if (key == "c") { e.c = hex; e.hasC = true; }
            else if (key == "b") { e.b = hex; e.hasB = true; }
        }
        if (!e.name.empty()) out.push_back(std::move(e));
        p = end + 1;
    }
    return !out.empty();
}

const Entry *entry(const std::string &name)
{
    const auto it = g_byName.find(name);
    return it == g_byName.end() ? nullptr : &g_entries[it->second];
}

void scan() // sig/raw func entries: weak key filter, then the full window hash
{
    std::unordered_map<uint64_t, std::vector<size_t>> byKey;
    for (size_t i = 0; i < g_entries.size(); ++i)
    {
        Entry &e = g_entries[i];
        if (e.kind == "func" && (e.how == "sig" || e.how == "raw") && e.n >= 4) byKey[e.k].push_back(i);
    }
    std::vector<int> hits(g_entries.size(), 0);
    std::vector<uint32_t> mask;
    for (const Seg &s : g_segs)
    {
        const size_t n = s.w.size();
        for (size_t i = 0; i + 4 <= n; ++i)
        {
            const uint32_t k4[4] = {weak(s.w[i]), weak(s.w[i + 1]), weak(s.w[i + 2]), weak(s.w[i + 3])};
            const auto it = byKey.find(fnv64(k4, 4));
            if (it == byKey.end()) continue;
            for (size_t idx : it->second)
            {
                Entry &e = g_entries[idx];
                if (i + e.n > n) continue;
                const uint64_t h = e.how == "raw" ? fnv64(&s.w[i], e.n) : maskedHash(&s.w[i], e.n);
                if (h != e.h) continue;
                if (hits[idx]++ == 0) e.value = s.vaddr + uint32_t(i) * 4u;
            }
        }
    }
    for (size_t i = 0; i < g_entries.size(); ++i)
    {
        Entry &e = g_entries[i];
        if (e.kind != "func" || (e.how != "sig" && e.how != "raw")) continue;
        e.resolved = hits[i] == 1;
        e.why = hits[i] == 0 ? "no signature match" : (hits[i] > 1 ? "signature matches more than once" : "");
    }
}

uint32_t anchorOf(const Entry &e, bool &ok)
{
    const Entry *a = entry(e.anchor);
    ok = a && a->resolved;
    return ok ? a->value : 0u;
}

void decode(Entry &e, uint32_t gp, bool haveGp) // every anchored non-func recipe
{
    bool ok = false;
    const uint32_t base = anchorOf(e, ok);
    if (!ok) { e.why = "anchor unresolved"; return; }
    if (e.hasC)
    {
        const uint32_t *w = wordsAt(base, e.cs / 4u + e.cn);
        if (!w || maskedHash(w, e.cs / 4u + e.cn, e.cs / 4u) != e.c) { e.why = "context differs"; return; }
    }
    if (e.how == "rel")
    {
        e.value = base + uint32_t(e.off);
        if (e.ret && !isCall(wordsAt(e.value - 8u, 1))) { e.why = "no jal before the return address"; return; }
        e.resolved = true;
        return;
    }
    const uint32_t *p1 = wordsAt(base + uint32_t(e.off), 1);
    if (!p1) { e.why = "outside code"; return; }
    const uint32_t w1 = *p1;
    if (e.how == "imm")
    {
        if (!immOp(w1 >> 26)) { e.why = "not an immediate op"; return; }
        e.value = w1 & 0xFFFFu;
        e.resolved = true;
        return;
    }
    if (e.how == "gp")
    {
        if (!haveGp || ((w1 >> 21) & 31u) != 28u) { e.why = "not gp-based"; return; }
        e.value = gp + uint32_t(sx16(w1));
        e.resolved = true;
        return;
    }
    const uint32_t *p2 = wordsAt(base + uint32_t(e.off2), 1);
    if (!p2) { e.why = "outside code"; return; }
    const uint32_t w2 = *p2;
    if (e.how == "abs")
    {
        if ((w1 >> 26) != 0x0fu || ((w2 >> 21) & 31u) != ((w1 >> 16) & 31u)) { e.why = "lui pair broken"; return; }
        const uint32_t hi = (w1 & 0xFFFFu) << 16;
        e.value = (w2 >> 26) == 0x0du ? (hi | (w2 & 0xFFFFu)) : hi + uint32_t(sx16(w2));
        e.resolved = true;
        return;
    }
    if (e.how == "gpadd")
    {
        if (!haveGp || ((w1 >> 21) & 31u) != 28u || ((w2 >> 21) & 31u) != ((w1 >> 16) & 31u))
        {
            e.why = "gp base pair broken";
            return;
        }
        e.value = gp + uint32_t(sx16(w1)) + uint32_t(sx16(w2));
        e.resolved = true;
        return;
    }
    e.why = "unsupported recipe";
}

void resolveAll()
{
    scan();
    for (Entry &e : g_entries)
    {
        if (e.kind != "func" || e.how != "call") continue;
        bool ok = false;
        const uint32_t base = anchorOf(e, ok);
        const uint32_t *w = ok ? wordsAt(base + uint32_t(e.off), 1) : nullptr;
        if (!w || ((*w >> 26) != 2u && (*w >> 26) != 3u)) { e.why = "anchor unresolved or no jump"; continue; }
        e.value = jumpTarget(base + uint32_t(e.off), *w);
        e.resolved = true;
    }
    uint32_t gp = 0;
    bool haveGp = false;
    if (auto it = g_byName.find("_gp"); it != g_byName.end())
    {
        decode(g_entries[it->second], 0, false);
        haveGp = g_entries[it->second].resolved;
        gp = g_entries[it->second].value;
    }
    for (Entry &e : g_entries)
    {
        if (e.kind == "func" || e.name == "_gp" || !e.base.empty()) continue;
        if (e.how == "slot") { e.value = e.cached; e.resolved = true; continue; }
        decode(e, gp, haveGp);
    }
    for (Entry &e : g_entries)
    {
        if (e.base.empty()) continue;
        const Entry *b = entry(e.base);
        e.resolved = b && b->resolved;
        e.value = e.resolved ? b->value + uint32_t(e.off) : 0u;
        e.why = e.resolved ? "" : "base unresolved";
    }
    for (Entry &e : g_entries) // grind: the override's body must be this exact code
    {
        if (!e.hasB || !e.resolved) continue;
        const uint32_t *w = wordsAt(e.value, e.bn);
        if (!w || fnv64(w, e.bn) != e.b) { e.resolved = false; e.why = "function body differs"; }
    }
}

void trustCache()
{
    for (Entry &e : g_entries)
    {
        e.value = e.cached;
        e.resolved = true;
    }
}

std::string defaultPath(const std::string &elfName) // profiles/<ELF>.json from the cwd upward
{
    std::error_code ec;
    std::filesystem::path base = std::filesystem::current_path(ec);
    for (int up = 0; up < 4 && !base.empty(); ++up)
    {
        const std::filesystem::path candidate = base / "profiles" / (elfName + ".json");
        if (std::filesystem::exists(candidate, ec)) return candidate.string();
        base = base.parent_path();
    }
    return {};
}

// When the profile's water slot differs from the vendor default, rewrite HALOGEN_NATIVE_VU.
void applyWaterSlot()
{
    const Entry *e = entry("vuWaterProgram");
    if (!e || !e->resolved || e->value == kVendorWaterSlot) return;
    const char *nv = std::getenv("HALOGEN_NATIVE_VU");
    const std::string list = nv ? nv : kDefaultNativeVu;
    if (list == "0") return;
    std::string out;
    bool replaced = false;
    size_t i = 0;
    while (i < list.size())
    {
        const size_t j = list.find(',', i);
        const std::string tok = list.substr(i, (j == std::string::npos ? list.size() : j) - i);
        if (!replaced && std::strtoul(tok.c_str(), nullptr, 0) == kVendorWaterSlot)
        {
            char hex[16];
            std::snprintf(hex, sizeof hex, "0x%x", e->value);
            out += hex;
            replaced = true;
        }
        else
        {
            out += tok;
        }
        if (j == std::string::npos) break;
        out += ',';
        i = j + 1;
    }
    if (!replaced) return;
    std::fprintf(stderr, "[profile] water slot -> 0x%x (HALOGEN_NATIVE_VU rewritten)\n", e->value);
#ifdef _WIN32
    _putenv_s("HALOGEN_NATIVE_VU", out.c_str()); // mingw has no setenv
#else
    setenv("HALOGEN_NATIVE_VU", out.c_str(), 1);
#endif
}
} // namespace

bool active() { return g_active; }

void loadAndReport(const char *elfPath)
{
    if (g_active) return;
    const auto t0 = std::chrono::steady_clock::now();
    const std::string elfName = elfPath ? std::filesystem::path(elfPath).filename().string() : std::string();
    const char *env = std::getenv("HALOGEN_PROFILE");
    const bool off = env && (std::strcmp(env, "off") == 0 || std::strcmp(env, "0") == 0);
    std::string path = env && *env && !off ? std::string(env) : defaultPath(elfName);
    std::string json;
    if (!path.empty() && !readFile(path, json))
    {
        std::fprintf(stderr, "[profile] cannot open %s; using the built-in profile\n", path.c_str());
        path.clear();
    }
    if (path.empty())
    {
        json = kEmbeddedProfile;
        path = "built-in SLUS_205.65 profile";
    }
    if (!parseProfile(json, g_entries))
    {
        std::fprintf(stderr, "[profile] %s: no entries; every hook stays off\n", path.c_str());
        return;
    }
    for (size_t i = 0; i < g_entries.size(); ++i)
    {
        g_byName[g_entries[i].name] = i;
        if (g_entries[i].name.rfind("g_", 0) == 0) g_grind[uint32_t(std::strtoul(g_entries[i].name.c_str() + 2, nullptr, 16))] = i;
    }
    g_active = true;
    const bool haveElf = !off && readElfCode(elfPath, g_segs);
    if (haveElf) resolveAll();
    else trustCache();
    g_segs.clear();
    g_segs.shrink_to_fit();
    applyWaterSlot();

    int ok = 0, sig = 0, call = 0, derived = 0, slot = 0, moved = 0;
    std::string bad;
    int nbad = 0;
    for (const Entry &e : g_entries)
    {
        if (!e.resolved)
        {
            if (++nbad <= 6) bad += (bad.empty() ? "" : ", ") + e.name + " (" + e.why + ")";
            continue;
        }
        ++ok;
        moved += e.value != e.cached;
        if (e.how == "sig" || e.how == "raw") ++sig;
        else if (e.how == "call") ++call;
        else if (e.how == "slot") ++slot;
        else ++derived;
    }
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    const int count = int(g_entries.size());
    std::fprintf(stderr, "[profile] %s: ", path.c_str());
    if (ok == count) std::fprintf(stderr, "ok %d/%d", ok, count);
    else std::fprintf(stderr, "%d/%d resolved, %d unresolved: %s%s", ok, count, nbad, bad.c_str(), nbad > 6 ? ", ..." : "");
    if (haveElf)
        std::fprintf(stderr, " (signature %d, call %d, derived %d, vu slot %d; hard-coded 0; %d moved from cache; %lld ms)\n",
                     sig, call, derived, slot, moved, ms);
    else
        std::fprintf(stderr, " (cached addresses, not verified: %s; hard-coded 0)\n", off ? "HALOGEN_PROFILE=off" : "ELF unreadable");
}

uint32_t addr(const char *name)
{
    const Entry *e = entry(name);
    if (!e)
    {
        if (g_unknown.insert(name).second) std::fprintf(stderr, "[profile] %s is not a profile entry; feature off\n", name);
        return 0;
    }
    if (!e->resolved)
    {
        if (g_usedBad.insert(name).second) std::fprintf(stderr, "[profile] %s unresolved (%s); feature off\n", name, e->why);
        return 0;
    }
    g_used.insert(name);
    return e->value;
}

uint32_t overrideAt(uint32_t refAddr)
{
    const auto it = g_grind.find(refAddr);
    if (it == g_grind.end()) return 0;
    const Entry &e = g_entries[it->second];
    return e.resolved ? e.value : 0u;
}

void reportUse()
{
    std::fprintf(stderr, "[profile] lookups: %zu entries used, %zu unresolved, %zu unknown, 0 hard-coded\n",
                 g_used.size(), g_usedBad.size(), g_unknown.size());
}
} // namespace profile
