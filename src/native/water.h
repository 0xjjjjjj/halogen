// Water sim buffer init (item 50): native smoothPatch, FPLOG token water (docs/native-render.md)
#pragma once

class PS2Runtime;

namespace nativewater
{
    // HALOGEN_NATIVE_WATER=1|0|check; default 1 with HALOGEN_HOSTCLOCK set and HALOGEN_DET unset
    void install(PS2Runtime &runtime);
}
