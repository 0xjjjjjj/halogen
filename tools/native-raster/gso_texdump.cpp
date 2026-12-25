// [tmp] gso: decode a T4/T8 texture + CT32 CLUT from a 4 MiB VRAM dump with the vendor GSMem readers
#include "runtime/gs/ps2_gs_memory.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
int main(int argc, char **argv)
{
    if (argc < 9) { std::fprintf(stderr, "vram tbp tbw psm w h cbp out.ppm\n"); return 1; }
    GSMem::InitLookupTables();
    std::vector<uint8_t> v(4u << 20);
    FILE *f = std::fopen(argv[1], "rb"); std::fread(v.data(), 1, v.size(), f); std::fclose(f);
    unsigned tbp = std::atoi(argv[2]), tbw = std::atoi(argv[3]), psm = std::atoi(argv[4]);
    unsigned w = std::atoi(argv[5]), h = std::atoi(argv[6]), cbp = std::atoi(argv[7]);
    uint32_t pal[256];
    for (unsigned i = 0; i < 256; ++i)
    {
        unsigned j = psm == 20 ? i : ((i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1));
        pal[i] = psm == 20 ? GSMem::ReadCT32(v.data(), cbp, 1, j % 8, j / 8) : GSMem::ReadCT32(v.data(), cbp, 1, j % 16, j / 16);
    }
    FILE *o = std::fopen(argv[8], "wb"); std::fprintf(o, "P6\n%u %u\n255\n", w, h);
    for (unsigned y = 0; y < h; ++y)
        for (unsigned x = 0; x < w; ++x)
        {
            unsigned idx = psm == 20 ? GSMem::ReadP4(v.data(), tbp, tbw, x, y) : GSMem::ReadP8(v.data(), tbp, tbw, x, y);
            uint32_t c = pal[idx & 255];
            unsigned char px[3] = {(unsigned char)c, (unsigned char)(c >> 8), (unsigned char)(c >> 16)};
            std::fwrite(px, 1, 3, o);
        }
    std::fclose(o);
}
