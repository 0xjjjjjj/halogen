#include "spu2.h"

#include <algorithm>
#include <cstring>

namespace snd
{
namespace
{
constexpr int32_t kF0[5] = {0, 60, 115, 98, 122};
constexpr int32_t kF1[5] = {0, 0, -52, -55, -60};

int16_t clamp16(int32_t v)
{
    return static_cast<int16_t>(std::clamp(v, -32768, 32767));
}

// libsd volume word: bit 15 clear = fixed volume (15-bit signed, doubled); sweep modes play full.
int32_t fixedVolume(uint16_t v)
{
    if (v & 0x8000u)
        return 0x7FFF;
    return static_cast<int16_t>(static_cast<uint16_t>(v << 1));
}
} // namespace

uint8_t decodeAdpcmBlock(const uint8_t *block, int16_t out[28], int32_t hist[2])
{
    const uint32_t shift = block[0] & 0x0Fu;
    const uint32_t filter = std::min<uint32_t>((block[0] >> 4) & 0x0Fu, 4u);
    const int32_t f0 = kF0[filter], f1 = kF1[filter];
    for (int i = 0; i < 28; ++i)
    {
        const uint8_t byte = block[2 + i / 2];
        const uint32_t nib = (i & 1) ? (byte >> 4) : (byte & 0x0Fu);
        int32_t s = static_cast<int16_t>(static_cast<uint16_t>(nib << 12));
        s >>= std::min<uint32_t>(shift, 12u);
        s += (hist[0] * f0 + hist[1] * f1 + 32) >> 6;
        const int16_t c = clamp16(s);
        hist[1] = hist[0];
        hist[0] = c;
        out[i] = c;
    }
    return block[1];
}

Spu2::Spu2() : m_ram(kSpuRamBytes, 0u)
{
}

void Spu2::reset()
{
    std::fill(m_ram.begin(), m_ram.end(), 0u);
    m_core = {};
}

void Spu2::setParam(uint32_t id, uint32_t value)
{
    const uint32_t p = (id >> 8) & 0xFFu;
    const uint16_t v16 = static_cast<uint16_t>(value);
    if (id & 0x80u) // core (master) parameters
    {
        Core &c = m_core[id & 1u];
        if (p == 0x09u)
            c.mvolL = v16;
        else if (p == 0x0Au)
            c.mvolR = v16;
        return;
    }
    Voice &v = voice(id);
    switch (p)
    {
    case 0: v.volL = v16; break;
    case 1: v.volR = v16; break;
    case 2: v.pitch = v16; break;
    case 3: v.adsr1 = v16; break;
    case 4: v.adsr2 = v16; break;
    case 5: v.env = v16 & 0x7FFFu; break;
    default: break;
    }
}

uint32_t Spu2::getParam(uint32_t id) const
{
    const uint32_t p = (id >> 8) & 0xFFu;
    if (id & 0x80u)
    {
        const Core &c = m_core[id & 1u];
        return p == 0x09u ? c.mvolL : p == 0x0Au ? c.mvolR : 0u;
    }
    const Voice &v = voice(id);
    switch (p)
    {
    case 0: return v.volL;
    case 1: return v.volR;
    case 2: return v.pitch;
    case 3: return v.adsr1;
    case 4: return v.adsr2;
    case 5: return static_cast<uint32_t>(v.env);
    case 6: return static_cast<uint32_t>(fixedVolume(v.volL) * v.env >> 15) & 0xFFFFu;
    case 7: return static_cast<uint32_t>(fixedVolume(v.volR) * v.env >> 15) & 0xFFFFu;
    default: return 0u;
    }
}

void Spu2::keyOn(Voice &v, Core &c, uint32_t index)
{
    v.cur = v.ssa & (kSpuRamBytes - 1u) & ~0xFu;
    v.phase = Phase::Attack;
    v.env = 0;
    v.envCounter = 0;
    v.counter = 0;
    v.hist[0] = v.hist[1] = 0;
    v.prev = 0;
    c.endx &= ~(1u << index);
    loadBlock(v, c, index);
    ++m_stats.keyOn;
}

void Spu2::setSwitch(uint32_t id, uint32_t value)
{
    Core &c = m_core[id & 1u];
    const uint32_t sw = (id >> 8) & 0xFFu;
    for (uint32_t i = 0; i < 24u; ++i)
    {
        if (!(value & (1u << i)))
            continue;
        Voice &v = c.v[i];
        if (sw == 0x15u)
            keyOn(v, c, i);
        else if (sw == 0x16u && v.phase != Phase::Off)
        {
            v.phase = Phase::Release;
            v.envCounter = 0;
            ++m_stats.keyOff;
        }
    }
    if (sw == 0x17u)
        c.endx = value & 0xFFFFFFu;
}

uint32_t Spu2::getSwitch(uint32_t id)
{
    const Core &c = m_core[id & 1u];
    const uint32_t sw = (id >> 8) & 0xFFu;
    if (sw == 0x17u)
        return c.endx;
    return 0u;
}

void Spu2::setAddr(uint32_t id, uint32_t value)
{
    const uint32_t a = (id >> 8) & 0xFFu;
    Voice &v = voice(id);
    const uint32_t addr = value & (kSpuRamBytes - 1u) & ~0xFu;
    if (a == 0x20u)
        v.ssa = addr;
    else if (a == 0x21u)
        v.lsa = addr;
}

uint32_t Spu2::getAddr(uint32_t id) const
{
    const uint32_t a = (id >> 8) & 0xFFu;
    const Voice &v = voice(id);
    if (a == 0x20u)
        return v.ssa;
    if (a == 0x21u)
        return v.lsa;
    if (a == 0x22u)
        return v.cur;
    return 0u;
}

void Spu2::setCoreAttr(uint32_t id, uint32_t value)
{
    (void)id;
    (void)value;
}

void Spu2::writeRam(uint32_t byteAddr, const uint8_t *src, size_t bytes)
{
    for (size_t i = 0; i < bytes; ++i)
        m_ram[(byteAddr + i) & (kSpuRamBytes - 1u)] = src[i];
}

void Spu2::loadBlock(Voice &v, Core &c, uint32_t index)
{
    const uint8_t *b = m_ram.data() + v.cur;
    v.flags = b[1];
    if (v.flags & 4u)
        v.lsa = v.cur; // loop-start flag
    decodeAdpcmBlock(b, v.buf, v.hist);
    (void)c;
    (void)index;
}

// Envelope rate R (7 bits) per the PS1/PS2 SPU rules: counter-paced steps, exponential variants.
static void envTick(int32_t &level, uint32_t &counter, uint32_t rate, bool decreasing, bool exponential)
{
    const int32_t shift = static_cast<int32_t>(rate >> 2), stepIdx = static_cast<int32_t>(rate & 3u);
    int32_t step = decreasing ? (-8 + stepIdx) : (7 - stepIdx);
    step = step * (1 << std::max(0, 11 - shift));
    uint32_t inc = 0x8000u >> std::max(0, shift - 11);
    if (exponential)
    {
        if (decreasing)
            step = (step * level) >> 15;
        else if (level >= 0x6000)
        {
            if (shift < 10)
                step >>= 2;
            else if (shift >= 11)
                inc >>= 2;
            else
            {
                step >>= 1;
                inc >>= 1;
            }
        }
    }
    counter += std::max<uint32_t>(inc, 1u);
    if (counter & 0x8000u)
    {
        counter = 0;
        level = std::clamp(level + step, 0, 0x7FFF);
    }
}

void Spu2::stepEnvelope(Voice &v)
{
    switch (v.phase)
    {
    case Phase::Attack:
        envTick(v.env, v.envCounter, (v.adsr1 >> 8) & 0x7Fu, false, (v.adsr1 & 0x8000u) != 0u);
        if (v.env >= 0x7FFF)
        {
            v.env = 0x7FFF;
            v.phase = Phase::Decay;
            v.envCounter = 0;
        }
        break;
    case Phase::Decay:
    {
        envTick(v.env, v.envCounter, ((v.adsr1 >> 4) & 0x0Fu) << 2, true, true);
        const int32_t sustain = static_cast<int32_t>(((v.adsr1 & 0x0Fu) + 1u) * 0x800u);
        if (v.env <= sustain)
        {
            v.phase = Phase::Sustain;
            v.envCounter = 0;
        }
        break;
    }
    case Phase::Sustain:
        envTick(v.env, v.envCounter, (v.adsr2 >> 6) & 0x7Fu, (v.adsr2 & 0x4000u) != 0u, (v.adsr2 & 0x8000u) != 0u);
        break;
    case Phase::Release:
        envTick(v.env, v.envCounter, (v.adsr2 & 0x1Fu) << 2, true, (v.adsr2 & 0x20u) != 0u);
        if (v.env <= 0)
        {
            v.env = 0;
            v.phase = Phase::Off;
        }
        break;
    case Phase::Off:
        break;
    }
}

int32_t Spu2::nextSample(Voice &v, Core &c, uint32_t index)
{
    const uint32_t pos = v.counter >> 12, frac = v.counter & 0xFFFu;
    const int32_t s0 = pos == 0 ? v.prev : v.buf[pos - 1];
    const int32_t s1 = v.buf[std::min<uint32_t>(pos, 27u)];
    const int32_t s = s0 + (((s1 - s0) * static_cast<int32_t>(frac)) >> 12);
    v.counter += std::min<uint32_t>(v.pitch, 0x3FFFu);
    while ((v.counter >> 12) >= 28u)
    {
        v.counter -= 28u << 12;
        v.prev = v.buf[27];
        if (v.flags & 1u) // loop end: ENDX, then repeat from LSA or stop
        {
            c.endx |= 1u << index;
            ++m_stats.endFlags;
            if (v.flags & 2u)
                v.cur = v.lsa;
            else
            {
                v.phase = Phase::Off;
                v.env = 0;
                return s;
            }
        }
        else
            v.cur = (v.cur + 16u) & (kSpuRamBytes - 1u);
        loadBlock(v, c, index);
    }
    return s;
}

void Spu2::render(int16_t *out, size_t frames)
{
    for (size_t f = 0; f < frames; ++f)
    {
        int32_t l = 0, r = 0;
        uint32_t active = 0;
        for (uint32_t ci = 0; ci < 2u; ++ci)
        {
            Core &c = m_core[ci];
            int32_t cl = 0, cr = 0;
            for (uint32_t i = 0; i < 24u; ++i)
            {
                Voice &v = c.v[i];
                if (v.phase == Phase::Off)
                    continue;
                ++active;
                const int32_t s = nextSample(v, c, i);
                stepEnvelope(v);
                if (v.phase == Phase::Off) // released: hardware decodes on to an end flag
                    c.endx |= 1u << i;
                const int32_t e = (s * v.env) >> 15;
                cl += (e * fixedVolume(v.volL)) >> 15;
                cr += (e * fixedVolume(v.volR)) >> 15;
            }
            l += (cl * fixedVolume(c.mvolL)) >> 15;
            r += (cr * fixedVolume(c.mvolR)) >> 15;
        }
        out[2 * f] = clamp16(l);
        out[2 * f + 1] = clamp16(r);
        m_stats.activeMax = std::max(m_stats.activeMax, active);
    }
    m_stats.frames += frames;
}
} // namespace snd
