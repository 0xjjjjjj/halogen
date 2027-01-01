// [tmp] HALOGEN_FPLOG=..samp..: EE-thread sampling profiler from t >= 60 s (item 35)
#pragma once

namespace eesamp
{
    // On the EE thread: duplicate its handle and start sampling; an announce retargets an earlier guess
    void attach(bool announce = false);
    void attachWorker(); // FPLOG token sampvu: on the VU1 worker, sample it instead of the EE
    void attachHost(); // FPLOG token samphost: on the paraLLEl feed (host or feed) thread
    void report(); // stop and print the top functions (exe RVAs) to stderr
    void dumpThreads(const char *why); // [tmp] every other thread's stack (exe RVAs)
}
