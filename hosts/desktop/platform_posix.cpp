// Item 39i: Linux/macOS side of the desktop host's platform boundary.
#include "platform.h"

#include <cstdlib>
#include <string>

#ifndef __APPLE__
#include <unistd.h> // readlink, sysconf
#endif

#ifdef __APPLE__
#include <mach-o/dyld.h> // _NSGetExecutablePath
#endif

namespace halogen::host
{
    void requestFineTimers()
    {
        // No Windows-style timer resolution on POSIX: the EE scheduler's waits
        // already sleep in 0.5 ms high-res slices (item 30 A2, vendor HostWait).
    }

    bool processMem(double &privMB, double &wsMB)
    {
#ifdef __APPLE__
        return false; // TODO 39i: task_vm_info phys_footprint; the mem line prints 0 on macOS for now
#else
        // /proc/self/statm field 2: resident pages. RSS stands in for both the
        // private and the working-set figure (no private-bytes counter here).
        FILE *f = std::fopen("/proc/self/statm", "r");
        if (!f)
            return false;
        unsigned long size = 0, resident = 0;
        const int ok = std::fscanf(f, "%lu %lu", &size, &resident) == 2;
        std::fclose(f);
        if (!ok)
            return false;
        const double mb = double(resident) * double(sysconf(_SC_PAGESIZE)) / 1048576.0;
        privMB = wsMB = mb;
        return true;
#endif
    }

    void setEnv(const char *key, const char *value)
    {
        ::setenv(key, value, 1);
    }

    std::string executablePath()
    {
#ifdef __APPLE__
        char buf[1024];
        uint32_t size = sizeof(buf);
        if (_NSGetExecutablePath(buf, &size) != 0)
            return {};
        return buf;
#else
        char buf[4096];
        const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
        if (n <= 0)
            return {};
        buf[n] = '\0';
        return buf;
#endif
    }
}
