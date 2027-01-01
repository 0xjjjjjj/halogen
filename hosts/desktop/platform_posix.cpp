// Item 39i: Linux/macOS side of the desktop host's platform boundary.
#include "platform.h"

#include <cstdlib>
#include <string>

#ifndef __APPLE__
#include <unistd.h> // readlink, sysconf
#endif

#ifdef __APPLE__
#include <mach-o/dyld.h> // _NSGetExecutablePath
#include <mach/mach.h>   // task_info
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
        // phys_footprint is Activity Monitor's "Memory" (private); resident_size the working set
        task_vm_info_data_t vm{};
        mach_msg_type_number_t n = TASK_VM_INFO_COUNT;
        if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&vm), &n) != KERN_SUCCESS)
            return false;
        privMB = double(vm.phys_footprint) / 1048576.0;
        wsMB = double(vm.resident_size) / 1048576.0;
        return true;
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
