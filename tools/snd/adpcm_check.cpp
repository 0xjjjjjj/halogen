// ADPCM round trip for src/native/snd/spu2.cpp: encode a test tone, decode with the mixer's decoder.
// Build: g++ -O2 -std=c++20 -Isrc/native/snd tools/snd/adpcm_check.cpp src/native/snd/spu2.cpp
// Usage: adpcm_check              -> SNR of the round trip (exit 1 below 30 dB)
//        adpcm_check in.adpcm out.wav [rate] -> decode raw blocks (e.g. dumped uploads) to mono WAV
#include "spu2.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
const int kF0[5] = {0, 60, 115, 98, 122}, kF1[5] = {0, 0, -52, -55, -60};

// Brute-force encoder: every filter/shift, keep the least squared error (reference quality, slow).
void encodeBlock(const int16_t *in, uint8_t *out, int32_t hist[2], uint8_t flags)
{
    double best = 1e300;
    uint8_t bestBlock[16];
    int32_t bestHist[2] = {0, 0};
    for (int f = 0; f < 5; ++f)
        for (int sh = 0; sh <= 12; ++sh)
        {
            uint8_t b[16] = {};
            b[0] = static_cast<uint8_t>((f << 4) | sh);
            b[1] = flags;
            int32_t h0 = hist[0], h1 = hist[1];
            double err = 0;
            for (int i = 0; i < 28; ++i)
            {
                const int32_t pred = (h0 * kF0[f] + h1 * kF1[f] + 32) >> 6;
                const double want = (static_cast<double>(in[i]) - pred) * (1 << sh) / 4096.0;
                int n = static_cast<int>(std::lround(want));
                n = n < -8 ? -8 : n > 7 ? 7 : n;
                int32_t s = static_cast<int16_t>(static_cast<uint16_t>((n & 15) << 12)) >> sh;
                s += pred;
                s = s < -32768 ? -32768 : s > 32767 ? 32767 : s;
                err += (s - in[i]) * static_cast<double>(s - in[i]);
                h1 = h0;
                h0 = s;
                b[2 + i / 2] |= static_cast<uint8_t>((n & 15) << ((i & 1) * 4));
            }
            if (err < best)
            {
                best = err;
                std::memcpy(bestBlock, b, 16);
                bestHist[0] = h0;
                bestHist[1] = h1;
            }
        }
    std::memcpy(out, bestBlock, 16);
    hist[0] = bestHist[0];
    hist[1] = bestHist[1];
}

void writeWav(const char *path, const std::vector<int16_t> &pcm, uint32_t rate)
{
    std::FILE *f = std::fopen(path, "wb");
    if (!f)
        return;
    const uint32_t bytes = static_cast<uint32_t>(pcm.size() * 2);
    uint8_t h[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
                     0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0};
    const uint32_t riff = 36 + bytes, br = rate * 2;
    std::memcpy(h + 4, &riff, 4);
    std::memcpy(h + 24, &rate, 4);
    std::memcpy(h + 28, &br, 4);
    std::memcpy(h + 40, &bytes, 4);
    std::fwrite(h, 1, 44, f);
    std::fwrite(pcm.data(), 2, pcm.size(), f);
    std::fclose(f);
}
} // namespace

int main(int argc, char **argv)
{
    if (argc >= 3)
    {
        std::FILE *f = std::fopen(argv[1], "rb");
        if (!f)
            return 2;
        std::vector<uint8_t> raw;
        uint8_t blk[16];
        while (std::fread(blk, 1, 16, f) == 16)
            raw.insert(raw.end(), blk, blk + 16);
        std::fclose(f);
        std::vector<int16_t> pcm;
        int32_t hist[2] = {0, 0};
        for (size_t o = 0; o + 16 <= raw.size(); o += 16)
        {
            int16_t s[28];
            snd::decodeAdpcmBlock(&raw[o], s, hist);
            pcm.insert(pcm.end(), s, s + 28);
        }
        writeWav(argv[2], pcm, argc > 3 ? static_cast<uint32_t>(std::atoi(argv[3])) : 48000u);
        std::printf("decoded %zu blocks -> %zu samples\n", raw.size() / 16, pcm.size());
        return 0;
    }
    // 440 Hz + 1250 Hz tone with an envelope, 1 s at 48 kHz.
    const int n = 28 * 1715;
    std::vector<int16_t> in(n), out;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / 48000.0, env = 0.5 + 0.5 * std::sin(2 * M_PI * 1.5 * t);
        in[i] = static_cast<int16_t>(12000 * env * std::sin(2 * M_PI * 440 * t) + 6000 * std::sin(2 * M_PI * 1250 * t));
    }
    std::vector<uint8_t> enc(n / 28 * 16);
    int32_t eh[2] = {0, 0}, dh[2] = {0, 0};
    for (int b = 0; b < n / 28; ++b)
        encodeBlock(&in[b * 28], &enc[b * 16], eh, b == n / 28 - 1 ? 1 : 0);
    double sig = 0, noise = 0;
    for (int b = 0; b < n / 28; ++b)
    {
        int16_t s[28];
        const uint8_t flags = snd::decodeAdpcmBlock(&enc[b * 16], s, dh);
        if (b == n / 28 - 1 && flags != 1)
            return 3;
        for (int i = 0; i < 28; ++i)
        {
            sig += static_cast<double>(in[b * 28 + i]) * in[b * 28 + i];
            noise += static_cast<double>(s[i] - in[b * 28 + i]) * (s[i] - in[b * 28 + i]);
        }
    }
    const double snr = 10 * std::log10(sig / std::max(noise, 1.0));
    std::printf("adpcm round trip: %d blocks, SNR %.1f dB\n", n / 28, snr);
    return snr >= 30.0 ? 0 : 1;
}
