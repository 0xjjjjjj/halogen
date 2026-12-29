// HALOGEN_NATIVE_IOP=1 routes sound RPCs to native services; HALOGEN_IOPSTAT=1 counts them.
#include "ps2_runtime.h"
#include "ps2_syscalls.h"
#include "profile.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <utility>

namespace
{
constexpr uint32_t kBindRpc = 0x2d80a0u; // sceSifBindRpc (recompiled EE sifrpc)
constexpr uint32_t kCallRpc = 0x2d8270u; // sceSifCallRpc
PS2Runtime::RecompiledFunction g_bindGen = nullptr;
PS2Runtime::RecompiledFunction g_callGen = nullptr;
uint32_t g_bindAddr = kBindRpc, g_callAddr = kCallRpc; // item 31e: profile-resolved
std::mutex g_mu;
std::map<uint32_t, uint32_t> g_clientSid;
std::map<std::pair<uint32_t, uint32_t>, uint64_t> g_calls;
std::map<uint32_t, uint64_t> g_binds;
uint64_t g_total = 0;
bool g_stat = false;
bool g_native = false;

bool nativeSid(uint32_t sid)
{
    return sid == 0x000163A5u || sid == 0x80000701u; // HELLO stream driver, SDRDRV
}

void dumpLocked()
{
    std::fprintf(stderr, "[IOPSTAT-EE] calls=%llu\n", static_cast<unsigned long long>(g_total));
    for (const auto &[sid, n] : g_binds)
        std::fprintf(stderr, "[IOPSTAT-EE]  bind sid=0x%08x n=%llu\n", sid, static_cast<unsigned long long>(n));
    for (const auto &[k, n] : g_calls)
        std::fprintf(stderr, "[IOPSTAT-EE]  call sid=0x%08x fn=0x%x n=%llu\n", k.first, k.second,
                     static_cast<unsigned long long>(n));
}

void bindWrap(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (ctx->pc == g_bindAddr)
    {
        std::lock_guard<std::mutex> lock(g_mu);
        const uint32_t client = getRegU32(ctx, 4), sid = getRegU32(ctx, 5);
        if (g_binds[sid]++ == 0 && g_stat)
            std::fprintf(stderr, "[IOPSTAT-EE] first bind sid=0x%08x client=0x%x\n", sid, client);
        g_clientSid[client] = sid;
    }
    g_bindGen(rdram, ctx, rt);
}

void callWrap(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (ctx->pc == g_callAddr)
    {
        uint32_t sid = 0;
        {
            std::lock_guard<std::mutex> lock(g_mu);
            const auto it = g_clientSid.find(getRegU32(ctx, 4));
            sid = it != g_clientSid.end() ? it->second : 0u;
            if (g_stat)
            {
                ++g_calls[{sid, getRegU32(ctx, 5)}];
                if ((++g_total % 5000u) == 0u)
                    dumpLocked();
            }
        }
        // The game's own sifrpc only writes the packet into IOP RAM; the runtime path answers it.
        if (g_native && nativeSid(sid))
        {
            // Return to $ra first: run by the scheduler, pc left at entry repeated the call forever
            ctx->pc = getRegU32(ctx, 31);
            ps2_syscalls::sceSifCallRpc(rdram, ctx, rt);
            return;
        }
    }
    g_callGen(rdram, ctx, rt);
}
} // namespace

void installNativeIop(PS2Runtime &runtime)
{
    const char *native = std::getenv("HALOGEN_NATIVE_IOP");
    g_native = native == nullptr || std::atoi(native) > 0;
    g_stat = std::getenv("HALOGEN_IOPSTAT") != nullptr;
    if (!g_native && !g_stat)
        return;
    const uint32_t bindAddr = profile::addr("sceSifBindRpc", kBindRpc);
    const uint32_t callAddr = profile::addr("sceSifCallRpc", kCallRpc);
    if (!bindAddr || !callAddr)
        return; // profile entry missing: native IOP stays off (addr() logged it)
    if (!runtime.hasFunction(bindAddr) || !runtime.hasFunction(callAddr))
    {
        std::fprintf(stderr, "[native-iop] 0x%x/0x%x not found in ELF; native IOP stays off\n", bindAddr, callAddr);
        return;
    }
    g_bindAddr = bindAddr;
    g_callAddr = callAddr;
    g_bindGen = runtime.lookupFunction(bindAddr);
    g_callGen = runtime.lookupFunction(callAddr);
    runtime.replaceFunction(bindAddr, bindWrap);
    runtime.replaceFunction(callAddr, callWrap);
    std::fprintf(stderr, "[native-iop] sifrpc wrapped native=%d stat=%d\n", g_native ? 1 : 0, g_stat ? 1 : 0);
}
