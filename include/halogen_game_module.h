// Game module boundary (item 47); design notes in README.md "Bring your own disc".
#pragma once

#include <cstdint>

#define HALOGEN_GAME_MODULE_ABI 1u

// PS2Runtime's layout depends on the C++ standard library, so module and host must agree on it.
#if defined(_LIBCPP_VERSION)
#define HALOGEN_GAME_MODULE_STDLIB 2u
#elif defined(__GLIBCXX__)
#define HALOGEN_GAME_MODULE_STDLIB 1u
#elif defined(_MSC_VER)
#define HALOGEN_GAME_MODULE_STDLIB 3u
#else
#define HALOGEN_GAME_MODULE_STDLIB 0u
#endif

#if defined(_WIN32)
#define HALOGEN_GAME_MODULE_EXPORT extern "C" __declspec(dllexport)
#else
#define HALOGEN_GAME_MODULE_EXPORT extern "C" __attribute__((visibility("default")))
#endif

#define HALOGEN_GAME_MODULE_ENTRY "halogen_game_module_info"

struct HalogenGameModuleInfo
{
    uint32_t abi;         // HALOGEN_GAME_MODULE_ABI
    uint32_t infoSize;    // sizeof(HalogenGameModuleInfo)
    uint32_t stdlib;      // HALOGEN_GAME_MODULE_STDLIB
    uint32_t contextSize; // sizeof(R5900Context)
    uint32_t runtimeSize; // sizeof(PS2Runtime)
    uint32_t tableBase;
    uint32_t tableEnd;
    uint32_t tableSlotCount;
    void *table;          // PS2Runtime::RecompiledFunction[tableSlotCount]
    const char *game;     // ELF name, e.g. "SLUS_205.65"
    const char *elfSha1;  // SHA-1 of the source ELF, "" when unknown
    const char *compiler; // compiler that built the module
};

using HalogenGameModuleInfoFn = const HalogenGameModuleInfo *(*)();

// Loads, checks and installs the module; prints why and returns false on failure.
bool halogenLoadGameModule(const char *argv0);
