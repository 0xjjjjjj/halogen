// [tmp] item 39d: Linux EE-thread sampling profiler (port of hosts/desktop/ee_sampler.cpp).
// HALOGEN_FPLOG=..samp.. arms it; the report uses the same [eesamp] format so
// tools/ee_samp_sym.py (ELF mode) can name the keys.
#pragma once

namespace eesamp
{
    // item 39i: same signature as the Windows host sampler; announce is Windows-only
    void attach(bool announce = false);
    void report(); // stop and print the top functions (exe RVAs / tagged library PCs) to stderr
}
