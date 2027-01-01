// HALOGEN_TEST_GODMODE (item 39g): the player does not die.
//
// The engine's player records live in the `player` array (CoN 0x408600, 4 records of
// 0x5db0 bytes; docs/game-knowledge.md section 4). playerRegenerateHealth__6Player
// (0x1a3180) shows the layout: a float current health at +0xac clamped to the float
// maximum at +0xb0 (energy at +0xc4/+0xc8). Each HUD frame the hook stores max
// back over cur for every record with max > 0 BEFORE calling HUDRunFrame - the
// function can yield mid-function, so the heal must not wait for it to return -
// which keeps the HUD gauge full and the player alive. Records of unused players stay at
// max == 0 and are skipped. HALOGEN_TEST_GODMODE=2 also refills energy (mana).
// HALOGEN_TEST_TELEPORT=x,y,z: player 1 (player1Object +0x10) moved there at HUD frames 60-62.
#include "test_godmode.h"

#include "profile.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace godmode
{
namespace
{
constexpr int kPlayers = 4;

PS2Runtime::RecompiledFunction g_orig = nullptr;
uint32_t g_hudAddr = 0; // HUDRunFrame__Fv (profile)
uint32_t g_players = 0; // `player`, docs/game-knowledge.md (profile)
uint32_t g_stride = 0, g_curHp = 0, g_maxHp = 0, g_curMp = 0, g_maxMp = 0; // player record layout (profile)
bool g_god = false, g_log = false, g_mana = false; // g_mana: =2 also refills energy (spell tests)
uint64_t g_calls = 0, g_heals = 0;
uint64_t g_lastLogVb = ~0ull;
uint32_t g_player1 = 0; // player1Object (profile), the record the FPLOG ppos token reads
bool g_tele = false;
float g_telePos[3] = {};

float f32(const uint8_t *ram, uint32_t a)
{
    float v;
    std::memcpy(&v, ram + a, 4);
    return v;
}

void st32f(uint8_t *ram, uint32_t a, float v) { std::memcpy(ram + a, &v, 4); }

// Returns true when any record was healed.
bool sweep(uint8_t *rdram)
{
    bool healed = false;
    for (int i = 0; i < kPlayers; ++i) {
        const uint32_t rec = g_players + uint32_t(i) * g_stride;
        const float maxHp = f32(rdram, rec + g_maxHp);
        const float curHp = f32(rdram, rec + g_curHp);
        if (maxHp > 0.0f && curHp < maxHp) {
            if (g_god) { st32f(rdram, rec + g_curHp, maxHp); ++g_heals; }
            healed = true;
        }
        const float maxMp = f32(rdram, rec + g_maxMp);
        if (g_mana && maxMp > 0.0f && f32(rdram, rec + g_curMp) < maxMp) st32f(rdram, rec + g_curMp, maxMp);
    }
    return healed;
}

void hudRunFrame(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (g_god) sweep(rdram); // idempotent pure-RDRAM heal; safe before the draw, immune to a mid-function yield
    if (g_tele && g_calls >= 60 && g_calls < 63)
    {
        uint32_t obj;
        std::memcpy(&obj, rdram + g_player1, 4);
        if (obj && obj < 0x2000000u - 0x20u)
        {
            std::memcpy(rdram + obj + 0x10u, g_telePos, sizeof(g_telePos));
            if (g_calls == 60)
                std::fprintf(stderr, "[godmode] teleport player 1 (0x%x) to %.1f,%.1f,%.1f\n", obj, g_telePos[0],
                             g_telePos[1], g_telePos[2]);
        }
    }
    g_orig(rdram, ctx, rt);
    ++g_calls;
    const uint64_t vb = rt->memory().gs().vsyncTick.load(std::memory_order_relaxed);
    if (g_log && (vb - g_lastLogVb >= 300 || g_lastLogVb == ~0ull)) {
        g_lastLogVb = vb;
        std::fprintf(stderr, "[godmode] v=%llu calls=%llu heals=%llu",
                     (unsigned long long)vb, (unsigned long long)g_calls,
                     (unsigned long long)g_heals);
        for (int i = 0; i < kPlayers; ++i) {
            const uint32_t rec = g_players + uint32_t(i) * g_stride;
            std::fprintf(stderr, " p%d=%.1f/%.1f", i, f32(rdram, rec + g_curHp), f32(rdram, rec + g_maxHp));
        }
        std::fprintf(stderr, "\n");
    }
}

} // namespace

void install(PS2Runtime &runtime)
{
    const char *god = std::getenv("HALOGEN_TEST_GODMODE");
    g_god = god && (god[0] == '1' || god[0] == '2');
    g_mana = god && god[0] == '2';
    const char *fpl = std::getenv("HALOGEN_FPLOG");
    g_log = fpl && std::strstr(fpl, "health") != nullptr;
    if (const char *t = std::getenv("HALOGEN_TEST_TELEPORT"))
    {
        g_player1 = profile::addr("player1Object");
        g_tele = g_player1 && std::sscanf(t, "%f,%f,%f", &g_telePos[0], &g_telePos[1], &g_telePos[2]) == 3;
        if (!g_tele) std::fprintf(stderr, "[godmode] HALOGEN_TEST_TELEPORT=%s: expected x,y,z; off\n", t);
    }
    if (!g_god && !g_log && !g_tele) return;

    const uint32_t hud = profile::addr("HUDRunFrame");
    g_players = profile::addr("player");
    g_stride = profile::addr("playerStride");
    g_curHp = profile::addr("playerCurHp");
    g_maxHp = profile::addr("playerMaxHp");
    g_curMp = profile::addr("playerCurMp");
    g_maxMp = profile::addr("playerMaxMp");
    if (!hud || !runtime.hasFunction(hud) || !g_players || !g_stride || !g_curHp || !g_maxHp || !g_curMp || !g_maxMp) {
        std::fprintf(stderr, "[godmode] HUDRunFrame 0x%x or the player layout not available; god mode off\n", hud);
        return;
    }
    g_hudAddr = hud;
    g_orig = runtime.lookupFunction(hud);
    runtime.registerFunction(hud, hudRunFrame);
    std::fprintf(stderr, "[godmode] HUDRunFrame 0x%x hooked (god=%d log=%d teleport=%d), player array 0x%x\n",
                 hud, int(g_god), int(g_log), int(g_tele), g_players);
}

} // namespace godmode
