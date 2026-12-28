// frame_pacer.h on synthetic rates; g++ -O2 -std=c++20 -I hosts/windows tools/pace_sim.cpp
#include "frame_pacer.h"

#include <random>

int main()
{
    struct Case { const char *name; double ms, jitter; };
    const Case cases[] = {{"30fps jitter 3ms", 33.37, 3.0}, {"16fps 62ms (3/4)", 62.0, 4.0},
                          {"60fps", 16.68, 1.0},           {"50fps", 20.0, 1.0},
                          {"30fps jitter 0.5ms", 33.33, 0.5}, {"27fps (2/3 mix)", 37.0, 3.0}};
    for (const Case &c : cases)
    {
        halogen::host::FramePacer p;
        std::mt19937 rng(1);
        std::normal_distribution<double> nd(0.0, c.jitter);
        const double refresh = 16.683; // ms; 2 minutes of refreshes
        long k = 0;
        double next = 5.0;
        for (int t = 1; t <= 60 * 120; ++t)
        {
            unsigned n = 0;
            while (next <= t * refresh) ++n, ++k, next = 5.0 + k * c.ms + nd(rng);
            p.tick(n > 0, n);
        }
        char a[128], b[128];
        p.naive.format(a, sizeof a, refresh);
        p.paced.format(b, sizeof b, refresh);
        std::printf("%-20s hold=%u naive %s | paced %s drops=%llu\n", c.name, p.hold(), a, b,
                    (unsigned long long)p.dropped());
    }
}
