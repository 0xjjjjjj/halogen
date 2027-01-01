// Item 39i: Windows side of the desktop host's platform boundary.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>  // PROCESS_MEMORY_COUNTERS_EX (type only; K32GetProcessMemoryInfo is loaded at runtime)

#include <cstdio>
#include <string>

namespace halogen::host
{
    void requestFineTimers()
    {
        using TimeFn = UINT(WINAPI *)(UINT); // winmm loaded late: raylib's PlaySound clashes at link
        HMODULE wm = LoadLibraryA("winmm.dll");
        auto tbp = wm ? reinterpret_cast<TimeFn>(GetProcAddress(wm, "timeBeginPeriod")) : nullptr;
        const UINT rc = tbp ? tbp(1) : UINT(-1);
        std::fprintf(stderr, "[windows-host] timer resolution 1 ms: %s\n", rc == 0 ? "ok" : "failed");
    }

    bool processMem(double &privMB, double &wsMB)
    {
        PROCESS_MEMORY_COUNTERS_EX pm{};
        pm.cb = sizeof(pm);
        using Pmi = BOOL(WINAPI *)(HANDLE, PROCESS_MEMORY_COUNTERS *, DWORD); // kernel32 since Windows 7: no psapi
        static const auto pmi = reinterpret_cast<Pmi>(
            reinterpret_cast<void *>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32GetProcessMemoryInfo")));
        if (!pmi || !pmi(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&pm), sizeof(pm)))
            return false;
        privMB = double(pm.PrivateUsage) / 1048576.0;
        wsMB = double(pm.WorkingSetSize) / 1048576.0;
        return true;
    }

    void setEnv(const char *key, const char *value)
    {
        _putenv_s(key, value);
    }

    std::string executablePath()
    {
        char mod[MAX_PATH] = {};
        if (!GetModuleFileNameA(nullptr, mod, MAX_PATH))
            return {};
        return mod;
    }
}
