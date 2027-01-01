// --load-save CARD:SLOT: the title menu's own Load Saved Game, with the browser answered by slot.
#include "load_save.h"
#include "native/profile.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>

using fs_path = std::filesystem::path;

namespace halogen::load_save {
namespace {

constexpr uint32_t kRunFrontEnd = 0x1c8098;      // runFrontEnd__Fv, once per front-end frame
constexpr uint32_t kRunBrowser = 0x253f40;       // runBrowser__FPUs: 0 busy, 1 picked, <0 back
constexpr uint32_t kLoadGameBrowser = 0x25ad38;  // MC_LoadGameBrowser__Fii(pad, fromTitle)
constexpr uint32_t kMenuNm = 0x484ba0;           // menuNm: front-end screen id
constexpr uint32_t kMenu = 0x484ba4;             // menu: current menu definition
constexpr uint32_t kAttemptLoadGame = 0x486af0;  // attemptLoadGame (byte)
constexpr uint32_t kBrowserSlot = 0x486c48;      // browserSlot: index into sortedDir
constexpr uint32_t kSortedDir = 0x7f7d40;        // sortedDir: 10 sceMcTblGetDir (64 bytes)
constexpr uint32_t kDirEntries = 10, kDirEntrySize = 64, kDirName = 0x20;
// slotInfoHeaders: per sortedDir entry, 0x70 bytes, the save's level name first. runBrowser
// (0x254668) ignores CROSS on a "gameComplete" save (an end-of-game save, not loadable here).
constexpr uint32_t kSlotInfoHeaders = 0x8d0c08, kSlotInfoSize = 0x70;
constexpr uint32_t kTitleMenuNm = 0, kTitleMenu = 0x4286e0;  // the title main menu (Start New Game...)
// Item 31f: the data addresses above are resolved from the profile at install
// time (anchor instructions in runFrontEnd/runBrowser); constants stay as
// fallback. kTitleMenu is a data-table value with no code reference and stays
// a constant (docs/engine-signatures.md).
uint32_t g_menuNm = kMenuNm;
uint32_t g_menu = kMenu;
uint32_t g_attemptLoadGame = kAttemptLoadGame;
uint32_t g_browserSlot = kBrowserSlot;
uint32_t g_sortedDir = kSortedDir;

PS2Runtime::RecompiledFunction g_runFrontEnd = nullptr;
PS2Runtime::RecompiledFunction g_runBrowser = nullptr;
uint32_t g_loadGameBrowserAddr = kLoadGameBrowser, g_runFrontEndAddr = kRunFrontEnd;
std::string g_slotName;
enum class State { WaitTitle, CallBrowser, WaitBrowser, Done } g_state = State::WaitTitle;
uint32_t g_callerRa = 0; // runFrontEnd's return address while MC_LoadGameBrowser runs
int g_stableCalls = 0;
uint32_t g_lastNm = 0xffffffffu, g_lastMenu = 0;
// Play-mode report (item 37): after the pick, the first 120 vblanks with all three flags clear.
constexpr uint32_t kFrontEndRunning = 0x483f30;  // frontEndRunning (int)
constexpr uint32_t kGameLevelLoading = 0x484cd4; // gameLevelLoading (int)
constexpr uint32_t kLoadScreenRunning = 0x4866cc; // coreLoadingScreenRunning (byte)
constexpr uint32_t kLevelName = 0x34b660;        // levelName: the zone the main loop loads next
uint32_t g_lastFlags = 0xffffffffu;
uint64_t g_clearSince = 0;
bool g_playReported = false, g_sawLoading = false;

uint64_t tick(PS2Runtime *rt) { return rt->memory().gs().vsyncTick.load(std::memory_order_relaxed); }

uint32_t rd32(const uint8_t *rdram, uint32_t a)
{
    uint32_t v;
    std::memcpy(&v, rdram + a, 4);
    return v;
}

// The slot file's sortedDir index once the browser lists it (and its header), else false.
bool pickSlot(uint8_t *rdram, PS2Runtime *rt)
{
    for (uint32_t i = 0; i < kDirEntries; ++i) {
        const char *name = reinterpret_cast<const char *>(rdram + g_sortedDir + i * kDirEntrySize + kDirName);
        if (strncmp(name, g_slotName.c_str(), 32) != 0) continue;
        const char *level = reinterpret_cast<const char *>(rdram + kSlotInfoHeaders + i * kSlotInfoSize);
        static int waitHeader = 0; // headers fill after the list; pick anyway after 300 calls
        if (level[0] == 0 && ++waitHeader < 300) return false;
        if (strncmp(level, "gameComplete", 13) == 0) {
            std::cerr << "[load-save] v=" << tick(rt) << " " << g_slotName << " is a gameComplete save: the game's"
                      << " browser does not load these (runBrowser 0x254668); not picked" << std::endl;
            g_state = State::Done;
            return false;
        }
        std::cerr << "[load-save] v=" << tick(rt) << " browser lists " << g_slotName << " at " << i << ": picked" << std::endl;
        std::memcpy(rdram + g_browserSlot, &i, 4);
        g_state = State::Done;
        return true;
    }
    return false;
}

// Hooks act at entry only: generated code yields mid-function, so "after the call" is not after it
void runFrontEnd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (g_state == State::CallBrowser) {
        // MC_LoadGameBrowser returned here; then as the menu entry: attemptLoadGame, rest of frame
        SET_GPR_U32(ctx, 31, g_callerRa);
        rdram[g_attemptLoadGame] = 1;
        g_state = State::WaitBrowser;
    }
    if (g_state == State::WaitTitle) {
        const uint32_t nm = rd32(rdram, g_menuNm), menu = rd32(rdram, g_menu);
        if (nm != g_lastNm || menu != g_lastMenu) {
            std::cerr << "[load-save] v=" << tick(rt) << " menuNm=" << nm << " menu=0x" << std::hex << menu
                      << std::dec << std::endl;
            g_lastNm = nm;
            g_lastMenu = menu;
            g_stableCalls = 0;
        }
        if (nm == kTitleMenuNm && menu == kTitleMenu && ++g_stableCalls >= 30) {
            std::cerr << "[load-save] v=" << tick(rt) << " title menu up: MC_LoadGameBrowser(0, 1)" << std::endl;
            g_callerRa = GPR_U32(ctx, 31);
            SET_GPR_U32(ctx, 4, 0);
            SET_GPR_U32(ctx, 5, 1);
            SET_GPR_U32(ctx, 31, g_runFrontEndAddr); // guest-level call, returns to this entry
            ctx->pc = g_loadGameBrowserAddr;
            g_state = State::CallBrowser;
            return;
        }
    }
    g_runFrontEnd(rdram, ctx, rt);
}

void runBrowser(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (g_state == State::WaitBrowser && pickSlot(rdram, rt)) {
        SET_GPR_S32(ctx, 2, 1); // picked: return 1 as CROSS on the entry does
        ctx->pc = GPR_U32(ctx, 31);
        return;
    }
    g_runBrowser(rdram, ctx, rt);
}

} // namespace

void poll(const uint8_t *rdram, PS2Runtime *rt)
{
    if (g_state != State::Done || g_playReported || g_slotName.empty()) return;
    const uint32_t fe = rd32(rdram, kFrontEndRunning) != 0, ll = rd32(rdram, kGameLevelLoading) != 0;
    const uint32_t ls = rdram[kLoadScreenRunning] != 0;
    const uint32_t flags = fe | (ll << 1) | (ls << 2);
    const uint64_t v = tick(rt);
    if (flags != g_lastFlags) {
        std::cerr << "[load-save] v=" << v << " frontEnd=" << fe << " levelLoading=" << ll << " loadScreen=" << ls
                  << std::endl;
        g_lastFlags = flags;
        g_clearSince = v;
    }
    if (flags != 0) {
        g_sawLoading = g_sawLoading || ll || ls;
        return;
    }
    if (!g_sawLoading || v < g_clearSince + 120) return;
    char zone[33] = {};
    std::memcpy(zone, rdram + kLevelName, 32);
    std::cerr << "[load-save] play mode v=" << g_clearSince << " (clear since)" << (zone[0] ? " pending " : "")
              << zone << std::endl;
    g_playReported = true;
}

bool parse(const std::string &arg, std::string &card, int &slot)
{
    const size_t c = arg.rfind(':');
    if (c == std::string::npos || c == 0 || c + 2 != arg.size()) return false;
    slot = arg[c + 1] - '0';
    card = arg.substr(0, c);
    return slot >= 0 && slot <= 3;
}

void install(PS2Runtime &runtime, int slot)
{
    g_slotName = "BASLUS-20565_slot" + std::to_string(slot);
    const uint32_t fe = profile::addr("runFrontEnd", kRunFrontEnd);
    const uint32_t rb = profile::addr("runBrowser", kRunBrowser);
    const uint32_t gb = profile::addr("MC_LoadGameBrowser", kLoadGameBrowser);
    if (!fe || !rb || !gb)
        return; // profile entry missing: load-save stays off (addr() logged it)
    if (!runtime.hasFunction(fe) || !runtime.hasFunction(rb) || !runtime.hasFunction(gb))
    {
        std::fprintf(stderr, "[load-save] 0x%x/0x%x/0x%x not found in ELF; load-save stays off\n", fe, rb, gb);
        return;
    }
    g_menuNm = profile::addrOr("menuNm", kMenuNm);
    g_menu = profile::addrOr("menu", kMenu);
    g_attemptLoadGame = profile::addrOr("attemptLoadGame", kAttemptLoadGame);
    g_browserSlot = profile::addrOr("browserSlot", kBrowserSlot);
    g_sortedDir = profile::addrOr("sortedDir", kSortedDir);
    g_runFrontEnd = runtime.lookupFunction(fe);
    g_runBrowser = runtime.lookupFunction(rb);
    g_loadGameBrowserAddr = gb;
    g_runFrontEndAddr = fe;
    runtime.registerFunction(fe, runFrontEnd);
    runtime.registerFunction(rb, runBrowser);
}

std::string copyCard(const std::string &card)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(fs::path(card) / "mc0", ec)) {
        std::cerr << "[load-save] " << card << " has no mc0/" << std::endl;
        return "";
    }
    // create_directory fails on an existing name, so a random suffix plus retry is mkdtemp without POSIX.
    std::string tmpl;
    std::random_device rd;
    for (int tries = 0; tmpl.empty() && tries < 16; ++tries) {
        char suffix[16];
        std::snprintf(suffix, sizeof(suffix), "%08x", static_cast<unsigned>(rd()));
        const fs::path dir = fs::temp_directory_path(ec) / ("halogen-ls-" + std::string(suffix));
        if (!ec && fs::create_directory(dir, ec) && !ec) tmpl = dir.string();
    }
    if (tmpl.empty()) return "";
    // Entry by entry (fs::copy recursive copied nothing on mingw), then the file times: the
    // browser shows them, and adding files changes a folder's time.
    const fs::path src(card);
    size_t files = 0;
    for (int pass = 0; pass < 2 && !ec; ++pass) {
        for (auto it = fs::recursive_directory_iterator(src, ec); !ec && it != fs::recursive_directory_iterator();
             it.increment(ec)) {
            const fs::path dst = fs::path(tmpl) / it->path().lexically_relative(src);
            if (pass == 1) { // best effort: Windows refuses folder times (permission denied)
                std::error_code tec;
                fs::last_write_time(dst, fs::last_write_time(it->path(), tec), tec);
            } else if (it->is_directory(ec))
                fs::create_directories(dst, ec);
            else if (!ec && fs::copy_file(it->path(), dst, fs::copy_options::overwrite_existing, ec))
                ++files;
            if (ec) std::cerr << "[load-save] " << it->path().string() << ": " << ec.message() << std::endl;
        }
    }
    if (ec || files == 0) {
        std::cerr << "[load-save] copy of " << card << " failed (" << files << " files)" << std::endl;
        removeCard(tmpl);
        return "";
    }
    std::cerr << "[load-save] card " << card << " -> " << tmpl << " (" << files << " files)" << std::endl;
    return tmpl;
}

namespace {

// Byte-compare two small files; missing/unreadable source counts as "different".
bool sameFile(const fs_path &a, const fs_path &b, std::error_code &ec)
{
    std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
    if (!fa || !fb) { ec = std::make_error_code(std::errc::no_such_file_or_directory); return false; }
    char bufa[8192], bufb[8192];
    for (;;) {
        fa.read(bufa, sizeof(bufa)); fb.read(bufb, sizeof(bufb));
        const std::streamsize na = fa.gcount(), nb = fb.gcount();
        if (na != nb || std::memcmp(bufa, bufb, size_t(na)) != 0) { ec.clear(); return false; }
        if (na == 0) { ec.clear(); return true; }
    }
}

} // namespace

std::string syncSaved(const std::string &card, const std::string &copy)
{
    namespace fs = std::filesystem;
    static bool pathPrinted = false;
    if (card.empty() || copy.empty()) return "";
    std::string base = card;
    while (!base.empty() && (base.back() == '/' || base.back() == '\\')) base.pop_back();
    const fs::path dest(base + "-saved");
    std::error_code ec;
    fs::create_directories(dest, ec);
    if (ec) {
        std::cerr << "[load-save] cannot create " << dest.string() << ": " << ec.message() << std::endl;
        return "";
    }
    size_t copied = 0, total = 0;
    for (auto it = fs::recursive_directory_iterator(fs::path(copy),
                                                    fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const fs::path rel = it->path().lexically_relative(copy);
        const fs::path dst = dest / rel;
        if (it->is_directory(ec)) {
            fs::create_directories(dst, ec);
        } else if (it->is_regular_file(ec)) {
            ++total;
            std::error_code cec;
            if (sameFile(it->path(), dst, cec)) continue; // already identical in dest
            const fs::path parent = dst.parent_path();
            if (!fs::exists(parent, ec)) fs::create_directories(parent, ec);
            if (ec) { std::cerr << "[load-save] " << dst.string() << ": " << ec.message() << std::endl; continue; }
            fs::copy_file(it->path(), dst, fs::copy_options::overwrite_existing, cec);
            if (cec)
                std::cerr << "[load-save] " << it->path().string() << " -> " << dst.string() << ": "
                          << cec.message() << std::endl;
            else
                ++copied;
        }
    }
    if (!pathPrinted && !ec) {
        std::cerr << "[load-save] saves persist: " << dest.string() << " (" << copied << "/" << total
                  << " files written this sync)" << std::endl;
        pathPrinted = true;
    }
    if (ec) return "";
    return dest.string();
}

void removeCard(const std::string &copy)
{
    namespace fs = std::filesystem;
    // Only ever a copyCard() result: refuse anything that is not a halogen-ls-* folder.
    if (copy.empty() || fs::path(copy).filename().string().rfind("halogen-ls-", 0) != 0) return;
    std::error_code ec;
    fs::remove_all(copy, ec);
    std::cerr << "[load-save] removed " << copy << (ec ? " (failed: " + ec.message() + ")" : "") << std::endl;
}

} // namespace halogen::load_save
