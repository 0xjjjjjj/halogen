// Native SPU2 (item 33) addressed with libsd ids; ADPCM, pitch, ADSR, volume; no reverb or IRQ.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace snd
{
constexpr uint32_t kSpuRamBytes = 2u * 1024u * 1024u;
constexpr uint32_t kRate = 48000u;

// One 16-byte block to 28 samples; hist[0] = s[-1], hist[1] = s[-2]. Returns the flags byte.
uint8_t decodeAdpcmBlock(const uint8_t *block, int16_t out[28], int32_t hist[2]);

class Spu2
{
public:
    Spu2();
    void reset();

    void setParam(uint32_t id, uint32_t value);
    uint32_t getParam(uint32_t id) const;
    void setSwitch(uint32_t id, uint32_t value);
    uint32_t getSwitch(uint32_t id);
    void setAddr(uint32_t id, uint32_t value);
    uint32_t getAddr(uint32_t id) const;
    void setCoreAttr(uint32_t id, uint32_t value);

    void writeRam(uint32_t byteAddr, const uint8_t *src, size_t bytes);
    [[nodiscard]] const uint8_t *ram() const { return m_ram.data(); }

    // Mixes `frames` interleaved stereo frames at 48 kHz.
    void render(int16_t *out, size_t frames);

    struct Stats
    {
        uint64_t keyOn = 0, keyOff = 0, frames = 0, endFlags = 0;
        uint32_t activeMax = 0;
    };
    [[nodiscard]] const Stats &stats() const { return m_stats; }

private:
    enum class Phase : uint8_t { Off, Attack, Decay, Sustain, Release };

    struct Voice
    {
        uint16_t volL = 0, volR = 0, pitch = 0, adsr1 = 0, adsr2 = 0;
        uint32_t ssa = 0, lsa = 0; // byte addresses
        uint32_t cur = 0;          // byte address of the block being played
        Phase phase = Phase::Off;
        int32_t env = 0;
        uint32_t envCounter = 0;
        uint32_t counter = 0; // 12-bit fractional position inside the decoded block
        int32_t hist[2] = {0, 0};
        int16_t buf[28] = {};
        int16_t prev = 0; // last sample of the previous block, for interpolation
        uint8_t flags = 0;
    };

    struct Core
    {
        std::array<Voice, 24> v{};
        uint32_t endx = 0xFFFFFFu; // idle voices read as ended (the game frees channels on ENDX)
        uint16_t mvolL = 0x3FFF, mvolR = 0x3FFF;
    };

    Voice &voice(uint32_t id) { return m_core[id & 1u].v[((id >> 1) & 0x1Fu) % 24u]; }
    const Voice &voice(uint32_t id) const { return m_core[id & 1u].v[((id >> 1) & 0x1Fu) % 24u]; }
    void keyOn(Voice &v, Core &c, uint32_t index);
    void loadBlock(Voice &v, Core &c, uint32_t index);
    void stepEnvelope(Voice &v);
    int32_t nextSample(Voice &v, Core &c, uint32_t index);

    std::vector<uint8_t> m_ram;
    std::array<Core, 2> m_core{};
    Stats m_stats{};
};
} // namespace snd
