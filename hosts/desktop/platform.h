// Item 39i: the small OS boundary of the desktop host (hosts/desktop).
// Everything here exists only because Windows and POSIX differ; the host code
// itself (main.cpp, gpu_draw*, vblank_clock.h, frame_pacer.h) is shared.
#pragma once

#include <string>

namespace halogen::host
{
    // 1 ms system timer resolution for the run: at the 15.6 ms default the EE's
    // vblank waits overslept by up to 12 ms (item 30 A2). Windows: winmm
    // timeBeginPeriod(1), loaded late so the exe carries no winmm import.
    // POSIX/macOS: no-op (the scheduler already sleeps in 0.5 ms slices there).
    void requestFineTimers();

    // Process private and working-set size in MB, for the FPLOG mem line.
    // Returns false where the platform has no cheap answer (the line prints 0).
    bool processMem(double &privMB, double &wsMB);

    // Environment variable for this process (setEnv replaces any previous value).
    void setEnv(const char *key, const char *value);

    // Absolute path of this executable; empty on failure. Used to find the
    // fixed cards/ folder next to the exe (item 39f).
    std::string executablePath();
}
