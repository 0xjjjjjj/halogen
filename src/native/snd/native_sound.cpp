#include "native_sound.h"
#include "../profile.h"

#include "ps2_runtime.h"
#include "ps2x/iop/hello_hook.h"
#include "runtime/ee_scheduler.h"
#include "spu2.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace nativesound
{
namespace
{
constexpr uint32_t kTickFirst = 480u;         // HELLO SetAlarm(10000 us)
constexpr uint32_t kTick = 288u;              // HELLO re-arms its alarm at 6000 us
constexpr uint32_t kStreams = 3u, kQueue = 32u;
constexpr uint32_t kSpuBase = 0x5010u; // HELLO's per-stream 4 KB SPU buffers

PS2Runtime *g_rt = nullptr;
PS2Runtime::RecompiledFunction g_origRemote = nullptr, g_origTrans = nullptr;
void (*g_prevVblank)(uint64_t) = nullptr;
Sink g_sink = nullptr;
void *g_sinkUser = nullptr;
snd::Spu2 g_spu;
bool g_trace = false;
uint64_t g_acc = 0;
uint32_t g_tickLeft = 0;

struct Counters
{
    uint64_t vblanks = 0, ticks = 0, refills = 0, underruns = 0, transBytes = 0, voiceTrans = 0;
    uint64_t batches = 0, helloCalls = 0, adds = 0;
    double sumSq = 0.0;
    uint64_t sqFrames = 0;
} g_n;

// HELLO.IRX state, field for field (stream struct is 0x230 bytes in the IRX).
struct Entry
{
    uint32_t w2 = 0;
    int32_t stereoSrc = 0;
    int32_t bytesLeft = 0;
    int32_t resetPlayed = 0;
};
struct Stream
{
    uint32_t buffer = 0, size = 0, write = 0, read = 0, lastHalf = 0, played = 0;
    int32_t volume = 0, target = 0, scale = 0;
    uint32_t flags = 0;
    std::array<Entry, kQueue> que{};
    int32_t count = 0;
    uint32_t ready = 0;
};
struct Hello
{
    std::array<Stream, kStreams> s{};
    bool timerOn = false, forceVolume = true;
    uint32_t stereoEnable = 1;
    const uint32_t voice[kStreams] = {0u, 2u, 3u};
    const uint32_t pitch[kStreams] = {0x1000u, 0x7FEu, 0x7FEu};
    std::array<uint8_t, 0x1000> zero{};
    std::array<uint8_t, 0x800> chunk{};
} g_h;

uint32_t voiceId(uint32_t v)
{
    return (v << 1) + 0x27u; // core 1, voice 19 + v
}

void voiceTransFromIop(uint32_t iop, uint32_t spu, uint32_t size)
{
    std::vector<uint8_t> tmp(size);
    if (g_rt->readIopMemory(iop & 0x1FFFFFu, tmp.data(), size))
        g_spu.writeRam(spu, tmp.data(), size);
    g_n.transBytes += size;
    ++g_n.voiceTrans;
}

void helloSetVolumes()
{
    for (uint32_t s = 0; s < kStreams; ++s)
    {
        Stream &st = g_h.s[s];
        if (st.target == st.volume && !g_h.forceVolume)
            continue;
        if (st.target < st.volume)
            st.volume = std::max(st.volume - 0x20, st.target);
        else if (st.target > st.volume)
            st.volume = std::min(st.volume + (s == 0 ? 0x40 : 0xC0), st.target);
        const uint32_t v = static_cast<uint32_t>((st.volume * st.scale) >> 8) & 0xFFFFu;
        const uint32_t id = voiceId(g_h.voice[s]);
        if (st.flags & 2u) // stereo stream: two voices
        {
            const bool split = g_h.stereoEnable != 0u;
            g_spu.setParam(id | 0x000u, v);
            g_spu.setParam(id | 0x100u, split ? 0u : v);
            g_spu.setParam((id + 2u) | 0x000u, split ? 0u : v);
            g_spu.setParam((id + 2u) | 0x100u, v);
        }
        else
        {
            g_spu.setParam(id | 0x000u, v);
            g_spu.setParam(id | 0x100u, v);
        }
    }
    g_h.forceVolume = false;
}

// One HELLO alarm: volume ramps, then at most one 0x800-byte half refilled from the IOP ring.
void helloAlarm()
{
    ++g_n.ticks;
    helloSetVolumes();
    static constexpr uint32_t kOrder[kStreams] = {1u, 0u, 2u};
    for (const uint32_t s : kOrder)
    {
        Stream &st = g_h.s[s];
        const uint32_t base = kSpuBase + (s << 12);
        const uint32_t id = voiceId(g_h.voice[s]);
        const uint32_t nax = g_spu.getAddr(0x2240u | id);
        uint32_t avail = st.size ? (st.write - st.read + st.size) % st.size : 0u;
        if (st.flags & 1u)
            avail = 0x100000u;
        const bool fake = (st.flags & 2u) && st.count > 0 && st.que[0].stereoSrc == 0;
        const bool stereo = (st.flags & 2u) != 0u;
        const uint32_t chunk = fake ? 0x400u : 0x800u;
        if (!st.ready && avail >= chunk)
            st.ready = 1;
        const uint32_t half = (nax - base) > 0x800u && static_cast<int32_t>(nax - base) > 0 ? 1u : 0u;
        if (half == st.lastHalf)
            continue;
        if (avail < chunk)
        {
            if (st.ready)
                ++g_n.underruns;
            st.ready = 0;
        }
        uint8_t *buf = g_h.chunk.data();
        if (st.ready)
        {
            const uint32_t n = fake ? 0x400u : 0x800u;
            std::vector<uint8_t> src(n);
            for (uint32_t off = 0; off < n;) // the ring may wrap inside a chunk
            {
                const uint32_t pos = (st.read + off) % st.size;
                const uint32_t take = std::min(n - off, st.size - pos);
                g_rt->readIopMemory((st.buffer + pos) & 0x1FFFFFu, src.data() + off, take);
                off += take;
            }
            std::memcpy(buf, src.data(), n);
            if (fake)
                std::memcpy(buf + 0x400, src.data(), 0x400);
        }
        else
        {
            std::memset(buf, 0, 0x800);
        }
        for (uint32_t b = 0; b < 0x800u; b += 16u)
            buf[b + 1] = static_cast<uint8_t>((buf[b + 1] & ~7u) | 2u);
        if (stereo)
        {
            g_spu.setAddr(0x2140u | id, half ? base : base + 0x800u);
            g_spu.setAddr(0x2140u | (id + 2u), half ? base + 0x400u : base + 0xC00u);
            buf[0x3F1] = static_cast<uint8_t>((buf[0x3F1] & ~7u) | 3u);
            buf[0x7F1] = static_cast<uint8_t>((buf[0x7F1] & ~7u) | 3u);
        }
        else if (half)
            buf[1] = static_cast<uint8_t>((buf[1] & ~7u) | 6u);
        else
            buf[0x7F1] = static_cast<uint8_t>((buf[0x7F1] & ~7u) | 3u);
        g_spu.writeRam(half ? base : base + 0x800u, buf, 0x800u);
        ++g_n.refills;
        if (st.ready)
        {
            Entry &e = st.que[0];
            if (e.resetPlayed & 1)
            {
                st.played = 0;
                e.resetPlayed &= ~1;
            }
            st.read = (st.read + chunk) % st.size;
            st.played += chunk;
            e.bytesLeft -= static_cast<int32_t>(chunk);
            if (e.bytesLeft <= 0 && st.count > 0)
            {
                for (int32_t i = 0; i + 1 < st.count; ++i)
                    st.que[i] = st.que[i + 1];
                --st.count;
            }
        }
        st.lastHalf = half;
        break;
    }
}

void helloInit()
{
    for (uint32_t i = 0; i < 5u; ++i)
        g_spu.setSwitch(0x1601u, 1u << (19u + i));
    static constexpr uint32_t kVoiceStream[5] = {0u, 0u, 1u, 2u, 2u};
    for (uint32_t i = 0; i < 5u; ++i)
    {
        const uint32_t id = (i << 1) + 0x27u, s = kVoiceStream[i];
        g_spu.setParam(id, 0x3FFFu);
        g_spu.setParam(id | 0x100u, 0x3FFFu);
        g_spu.setParam(id | 0x200u, g_h.pitch[s]);
        g_spu.setAddr(id | 0x2040u, kSpuBase + (s << 12));
        g_spu.setAddr(id | 0x2140u, kSpuBase + (s << 12));
        g_spu.setParam(id | 0x300u, 0xFFu);
        g_spu.setParam(id | 0x400u, 0x1FC0u);
    }
    g_h.zero.fill(0);
    for (uint32_t b = 0; b < 0x1000u; b += 16u)
        g_h.zero[b + 1] = 2u;
    g_h.zero[1] = 6u;
    g_h.zero[0xFF1] = 3u;
    for (uint32_t s = 0; s < kStreams; ++s)
    {
        g_spu.writeRam(kSpuBase + (s << 12), g_h.zero.data(), 0x1000u);
        g_h.s[s].target = 0x3FFF;
        g_h.s[s].volume = 0;
        g_h.s[s].scale = 0x100;
    }
    g_h.s[0].flags |= 2u;
    g_h.s[2].flags |= 2u;
    g_spu.setSwitch(0x1501u, 0x1Fu << 19u);
    g_h.forceVolume = true;
    g_h.timerOn = true;
    g_tickLeft = kTickFirst;
}

void helloHook(uint32_t function, const uint32_t w[4], uint32_t status[12])
{
    ++g_n.helloCalls;
    Stream *st = w[0] < kStreams ? &g_h.s[w[0]] : nullptr;
    const uint32_t fn = function & 0xFFF0u;
    if (g_trace && fn != 0x50u)
        std::fprintf(stderr, "[snd] hello vb=%llu fn=0x%x w=%08x %08x %08x %08x\n",
                     static_cast<unsigned long long>(g_n.vblanks), function, w[0], w[1], w[2], w[3]);
    switch (fn)
    {
    case 0x10:
        status[0] = g_spu.getParam(0x527u);
        break;
    case 0x20:
        helloInit();
        break;
    case 0x30:
        if (st)
        {
            *st = Stream{};
            st->buffer = w[1];
            st->size = w[2];
        }
        break;
    case 0x40:
        if (st && st->size)
        {
            ++g_n.adds;
            st->write = (st->write + w[1]) % st->size;
            if (st->count < static_cast<int32_t>(kQueue))
            {
                Entry &e = st->que[static_cast<size_t>(st->count++)];
                e.w2 = w[2];
                e.stereoSrc = static_cast<int16_t>(w[3] & 0xFFFFu);
                e.bytesLeft = static_cast<int32_t>(w[1]);
                e.resetPlayed = static_cast<int16_t>(w[3] >> 16);
            }
        }
        break;
    case 0x50:
        for (uint32_t s = 0; s < kStreams; ++s)
        {
            status[s * 4u + 0u] = g_h.s[s].write;
            status[s * 4u + 1u] = g_h.s[s].read;
            status[s * 4u + 2u] = static_cast<uint32_t>(g_h.s[s].volume);
            status[s * 4u + 3u] = g_h.s[s].played;
        }
        break;
    case 0x60:
        if (st && st->size)
        {
            st->write = (st->write + 0x7FFu) & ~0x7FFu;
            st->read = st->write % st->size;
            st->played = 0;
            st->count = 0;
        }
        break;
    case 0x70:
        if (st)
            st->target = static_cast<int32_t>(w[1]);
        break;
    case 0x80:
        g_h.stereoEnable = w[0];
        for (uint32_t s = 0; s < kStreams; ++s)
            g_h.s[s].scale = static_cast<int32_t>(w[s + 1u]);
        g_h.forceVolume = true;
        break;
    case 0xA0:
    case 0xB0:
        g_h.timerOn = false;
        break;
    case 0xC0:
        g_h.timerOn = true;
        g_tickLeft = kTickFirst;
        break;
    default:
        break;
    }
}

uint32_t arg(R5900Context *ctx, int reg)
{
    return getRegU32(ctx, reg);
}

void procBatch(uint32_t batch, uint32_t returns, uint32_t num)
{
    ++g_n.batches;
    std::vector<uint8_t> raw(static_cast<size_t>(num) * 8u);
    if (!num || !g_rt->readIopMemory(batch & 0x1FFFFFu, raw.data(), raw.size()))
        return;
    for (uint32_t i = 0; i < num; ++i)
    {
        uint16_t func, entry;
        uint32_t value;
        std::memcpy(&func, &raw[i * 8u], 2);
        std::memcpy(&entry, &raw[i * 8u + 2u], 2);
        std::memcpy(&value, &raw[i * 8u + 4u], 4);
        uint32_t ret = 0;
        if (g_trace && func == 2u && ((entry >> 8) == 0x15u || (entry >> 8) == 0x16u))
            std::fprintf(stderr, "[snd] %s vb=%llu core=%u mask=%06x\n", (entry >> 8) == 0x15u ? "kon" : "koff",
                         static_cast<unsigned long long>(g_n.vblanks), entry & 1u, value);
        switch (func)
        {
        case 1: g_spu.setParam(entry, value); break;
        case 2: g_spu.setSwitch(entry, value); break;
        case 3: g_spu.setAddr(entry, value); break;
        case 4: g_spu.setCoreAttr(entry, value); break;
        case 0x10: ret = g_spu.getParam(entry); break;
        case 0x12: ret = g_spu.getSwitch(entry); break;
        case 0x13: ret = g_spu.getAddr(entry); break;
        default: break;
        }
        if (returns && func >= 0x10u)
            g_rt->writeIopMemory((returns + i * 4u) & 0x1FFFFFu, &ret, 4u);
    }
}

void sdRemote(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    const uint32_t cmd = arg(ctx, 5), a0 = arg(ctx, 6), a1 = arg(ctx, 7);
    const uint32_t a2 = arg(ctx, 8), a3 = arg(ctx, 9), a4 = arg(ctx, 10);
    if (g_trace && cmd != 0x8040u && cmd != 0x80F0u)
        std::fprintf(stderr, "[snd] sd vb=%llu cmd=0x%x %08x %08x %08x %08x %08x\n",
                     static_cast<unsigned long long>(g_n.vblanks), cmd, a0, a1, a2, a3, a4);
    switch (cmd)
    {
    case 0x8010: g_spu.setParam(a0, a1); break;
    case 0x8020: setReturnU32(ctx, g_spu.getParam(a0)); ctx->pc = getRegU32(ctx, 31); return;
    case 0x8030: g_spu.setSwitch(a0, a1); break;
    case 0x8040: setReturnU32(ctx, g_spu.getSwitch(a0)); ctx->pc = getRegU32(ctx, 31); return;
    case 0x8050: g_spu.setAddr(a0, a1); break;
    case 0x8060: setReturnU32(ctx, g_spu.getAddr(a0)); ctx->pc = getRegU32(ctx, 31); return;
    case 0x8070: g_spu.setCoreAttr(a0, a1); break;
    case 0x80B0: procBatch(a0, a1, a2); break;
    case 0x80D0:
        if ((a1 & 3u) == 0u) // write to SPU2 RAM
            voiceTransFromIop(a2, a3, a4);
        break;
    default: break;
    }
    g_origRemote(rdram, ctx, rt); // the stub keeps the return values the game already sees
}

void sdTransToIop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    const uint32_t src = arg(ctx, 4), dst = arg(ctx, 5), size = arg(ctx, 6);
    if (size && size <= 0x100000u && (src & 0x1FFFFFFu) + size <= PS2_RAM_SIZE)
        rt->writeIopMemory(dst & 0x1FFFFFu, rdram + (src & 0x1FFFFFFu), size);
    g_origTrans(rdram, ctx, rt);
}

// The game sizes its stream rings from this; answer with the largest block the IOP heap can give.
void queryMaxFree(uint8_t *, R5900Context *ctx, PS2Runtime *rt)
{
    uint32_t lo = 0, hi = 0x200000u;
    while (hi - lo > 0x100u)
    {
        const uint32_t mid = (lo + hi) / 2u;
        const uint32_t a = rt->allocateIopMemory(mid, 64u);
        if (a)
        {
            rt->freeIopMemory(a);
            lo = mid;
        }
        else
            hi = mid;
    }
    std::fprintf(stderr, "[snd] sceSifQueryMaxFreeMemSize -> 0x%x\n", lo);
    setReturnU32(ctx, lo);
    ctx->pc = getRegU32(ctx, 31);
}

void renderFrames(uint32_t frames)
{
    static std::vector<int16_t> buf;
    buf.resize(static_cast<size_t>(frames) * 2u);
    uint32_t done = 0;
    while (done < frames)
    {
        uint32_t n = frames - done;
        if (g_h.timerOn)
            n = std::min(n, g_tickLeft);
        g_spu.render(buf.data() + done * 2u, n);
        done += n;
        if (g_h.timerOn)
        {
            g_tickLeft -= n;
            if (g_tickLeft == 0u)
            {
                helloAlarm();
                g_tickLeft = kTick;
            }
        }
    }
    for (uint32_t i = 0; i < frames * 2u; ++i)
        g_n.sumSq += static_cast<double>(buf[i]) * buf[i];
    g_n.sqFrames += frames;
    if (g_sink)
        g_sink(g_sinkUser, buf.data(), frames);
}

void onVblank(uint64_t tick)
{
    if (g_prevVblank)
        g_prevVblank(tick);
    ++g_n.vblanks;
    g_acc += 48000ull * 1001ull; // NTSC field rate 60000/1001 Hz
    const uint32_t frames = static_cast<uint32_t>(g_acc / 60000ull);
    g_acc %= 60000ull;
    renderFrames(frames);
    if ((g_n.vblanks % 600u) == 0u)
        logStats("snd");
}

// HALOGEN_AUDIO_WAV=path (halogen-render): 48 kHz stereo WAV, header kept valid while it grows.
struct Wav
{
    std::FILE *f = nullptr;
    uint32_t bytes = 0;
    void header()
    {
        uint8_t h[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
                         0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0};
        const auto put = [&](int at, uint32_t v) { std::memcpy(h + at, &v, 4); };
        put(4, 36u + bytes);
        put(24, snd::kRate);
        put(28, snd::kRate * 4u);
        put(40, bytes);
        std::fseek(f, 0, SEEK_SET);
        std::fwrite(h, 1, sizeof(h), f);
        std::fseek(f, 0, SEEK_END);
    }
} g_wav;

void wavSink(void *, const int16_t *s, uint32_t frames)
{
    if (!g_wav.f)
        return;
    std::fwrite(s, 4, frames, g_wav.f);
    g_wav.bytes += frames * 4u;
    if ((g_wav.bytes & 0xFFFFFu) < frames * 4u)
        g_wav.header();
}
} // namespace

bool enabled()
{
    const char *a = std::getenv("HALOGEN_AUDIO");
    const char *w = std::getenv("HALOGEN_AUDIO_WAV");
    return (a && std::atoi(a) > 0) || (w && *w);
}

bool install(PS2Runtime &runtime, Sink sink, void *user)
{
    if (!enabled())
        return false;
    // sceSdRemote (runtime stub today), sceSdTransToIOP (halogen noop + dump), and the sysmem query
    const uint32_t sdRemoteAddr = profile::addr("sceSdRemote"), sdTransAddr = profile::addr("sceSdTransToIOP");
    const uint32_t queryMaxFreeAddr = profile::addr("sceSifQueryMaxFreeMemSize");
    if (!sdRemoteAddr || !sdTransAddr || !runtime.hasFunction(sdRemoteAddr) || !runtime.hasFunction(sdTransAddr))
    {
        std::fprintf(stderr, "[snd] sdremote not found; sound stays off\n");
        return false;
    }
    g_rt = &runtime;
    g_trace = std::getenv("HALOGEN_SND_TRACE") != nullptr;
    g_origRemote = runtime.lookupFunction(sdRemoteAddr);
    g_origTrans = runtime.lookupFunction(sdTransAddr);
    runtime.replaceFunction(sdRemoteAddr, sdRemote);
    runtime.replaceFunction(sdTransAddr, sdTransToIop);
    if (queryMaxFreeAddr && runtime.hasFunction(queryMaxFreeAddr))
        runtime.replaceFunction(queryMaxFreeAddr, queryMaxFree);
    ps2x::iop::setHelloHook(helloHook);
    const char *wav = std::getenv("HALOGEN_AUDIO_WAV");
    if (wav && *wav && (g_wav.f = std::fopen(wav, "wb")) != nullptr)
    {
        g_wav.header();
        g_sink = wavSink;
        g_sinkUser = nullptr;
    }
    else
    {
        g_sink = sink;
        g_sinkUser = user;
    }
    g_prevVblank = g_eeVblankHostHook;
    g_eeVblankHostHook = onVblank;
    std::fprintf(stderr, "[snd] native sound on (wav=%s)\n", g_wav.f ? wav : "-");
    return true;
}

void logStats(const char *tag)
{
    const snd::Spu2::Stats &s = g_spu.stats();
    const double rms = g_n.sqFrames ? std::sqrt(g_n.sumSq / (2.0 * g_n.sqFrames)) : 0.0;
    std::fprintf(stderr,
                 "[%s] frames=%llu vb=%llu kon=%llu koff=%llu voicesMax=%u ticks=%llu refills=%llu "
                 "under=%llu adds=%llu batches=%llu vtrans=%llu/%lluB rms=%.0f\n",
                 tag, (unsigned long long)s.frames, (unsigned long long)g_n.vblanks, (unsigned long long)s.keyOn,
                 (unsigned long long)s.keyOff, s.activeMax, (unsigned long long)g_n.ticks,
                 (unsigned long long)g_n.refills, (unsigned long long)g_n.underruns, (unsigned long long)g_n.adds,
                 (unsigned long long)g_n.batches, (unsigned long long)g_n.voiceTrans,
                 (unsigned long long)g_n.transBytes, rms);
    g_n.sumSq = 0.0;
    g_n.sqFrames = 0;
    if (g_wav.f)
        g_wav.header();
}
} // namespace nativesound
