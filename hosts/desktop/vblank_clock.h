// Window refresh clock: DXGI WaitForVBlank on the window's monitor, waited on with no lock held.
#pragma once

#include <SDL.h>
#include <SDL_syswm.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <dxgi.h>
#undef near // windef's near/far: gpu_draw.h has a member named near
#undef far
#endif

namespace halogen::host
{

class VblankClock
{
public:
    using clk = std::chrono::steady_clock;

    ~VblankClock() { close(); }

    // The DXGI output showing the window (Optimus: the iGPU's panel); false: no vblank waits here
    bool open(SDL_Window *window)
    {
#ifdef _WIN32
        close();
        SDL_SysWMinfo info;
        SDL_VERSION(&info.version);
        if (!window || !SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_WINDOWS) return false;
        m_window = window;
        m_hwnd = info.info.win.window;
        m_mon = MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST);
        using CreateFn = HRESULT(WINAPI *)(REFIID, void **);
        HMODULE dxgi = LoadLibraryA("dxgi.dll"); // loaded late, like winmm: no import for one call
        auto create = dxgi ? reinterpret_cast<CreateFn>(GetProcAddress(dxgi, "CreateDXGIFactory1")) : nullptr;
        IDXGIFactory1 *factory = nullptr;
        if (!create || FAILED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&factory)))) return false;
        IDXGIAdapter1 *adapter = nullptr;
        for (UINT a = 0; !m_out && factory->EnumAdapters1(a, &adapter) != DXGI_ERROR_NOT_FOUND; ++a)
        {
            IDXGIOutput *out = nullptr;
            for (UINT o = 0; !m_out && adapter->EnumOutputs(o, &out) != DXGI_ERROR_NOT_FOUND; ++o)
            {
                DXGI_OUTPUT_DESC d{};
                if (SUCCEEDED(out->GetDesc(&d)) && d.Monitor == m_mon) m_out = out;
                else out->Release();
            }
            adapter->Release();
        }
        factory->Release();
        m_last = clk::now();
        m_fast = 0;
        return m_out != nullptr;
#else
        (void)window;
        return false;
#endif
    }

    bool active() const { return m_out != nullptr; }

    // Refreshes since the last return (>= 1), or 0 once the clock gave up (waits that never block)
    uint32_t wait(double periodMs)
    {
#ifdef _WIN32
        if (!m_out) return 0;
        if (++m_checks % 240u == 0u && MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST) != m_mon &&
            !open(m_window))
            return 0; // moved to a monitor no DXGI output shows
        const auto t0 = clk::now();
        const double late = std::chrono::duration<double, std::milli>(t0 - m_last).count();
        if (late > periodMs * 0.75)
        { // the pass ran into the next refresh: run that one now (a wait would skip it)
            const uint32_t n = std::max<uint32_t>(1u, uint32_t(late / periodMs + 0.25));
            m_last += std::chrono::nanoseconds(int64_t(n * periodMs * 1e6));
            ++m_lateRuns;
            return n;
        }
        if (FAILED(m_out->WaitForVBlank())) { close(); return 0; }
        const auto t1 = clk::now();
        const double waited = std::chrono::duration<double, std::milli>(t1 - t0).count();
        const double since = std::chrono::duration<double, std::milli>(t1 - m_last).count();
        m_last = t1;
        m_fast = waited < 0.05 && since < periodMs * 0.5 ? m_fast + 1u : 0u; // display off: no scanout
        if (m_fast >= 32u)
        {
            std::fprintf(stderr, "[windows-host] pace: vblank waits do not block; FIFO pacing\n");
            close();
            return 0;
        }
        return std::max<uint32_t>(1u, uint32_t(std::lround(since / periodMs)));
#else
        (void)periodMs;
        return 0;
#endif
    }

    clk::time_point last() const { return m_last; } // when the last wait returned (a refresh)
    uint64_t takeLateRuns() { const uint64_t n = m_lateRuns; m_lateRuns = 0; return n; }

    void close()
    {
#ifdef _WIN32
        if (m_out) m_out->Release();
#endif
        m_out = nullptr;
    }

private:
#ifdef _WIN32
    IDXGIOutput *m_out = nullptr;
    HMONITOR m_mon = nullptr;
    HWND m_hwnd = nullptr;
#else
    void *m_out = nullptr;
#endif
    SDL_Window *m_window = nullptr;
    clk::time_point m_last = clk::now();
    uint32_t m_fast = 0, m_checks = 0;
    uint64_t m_lateRuns = 0;
};

} // namespace halogen::host
