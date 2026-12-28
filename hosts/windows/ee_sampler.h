// [tmp] HALOGEN_FPLOG=..samp..: EE-thread sampling profiler from t >= 60 s (item 35)
#pragma once

namespace eesamp
{
    void attach(); // on the EE thread: duplicate its handle and start sampling
    void report(); // stop and print the top functions (exe RVAs) to stderr
}
