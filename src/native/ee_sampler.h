// [tmp] item 39d: Linux EE-thread sampling profiler (port of hosts/desktop/ee_sampler.cpp).
// HALOGEN_FPLOG=..samp.. arms it; the report uses the same [eesamp] format so
// tools/ee_samp_sym.py (ELF mode) can name the keys.
// Item 39l: the declarations live in the shared hosts/shared/eesamp.h (all four
// entries, Windows-only included) so this file cannot forget one; the check array
// at the bottom of ee_sampler.cpp enforces it at link time.
#include "../../hosts/shared/eesamp.h"
