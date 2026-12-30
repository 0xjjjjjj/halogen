// [tmp] item 39d: Linux EE-thread sampling profiler (port of hosts/windows/ee_sampler.cpp).
// HALOGEN_FPLOG=..samp.. arms it; the report uses the same [eesamp] format so
// tools/ee_samp_sym.py (ELF mode) can name the keys.
#pragma once

namespace eesamp
{
    void attach(); // call on the EE thread: arm sampling of this thread
    void report(); // stop and print the top functions (exe RVAs / tagged library PCs) to stderr
}
