// Entry table of the game module: compiled into halogen-game next to the generated code.
#include "ps2_runtime.h"
#include "halogen_game_module.h"

#ifndef HALOGEN_GAME_NAME
#define HALOGEN_GAME_NAME ""
#endif
#ifndef HALOGEN_GAME_ELF_SHA1
#define HALOGEN_GAME_ELF_SHA1 ""
#endif

#if defined(__clang__)
#define HALOGEN_COMPILER_ID "clang " __clang_version__
#elif defined(__GNUC__)
#define HALOGEN_COMPILER_ID "gcc " __VERSION__
#else
#define HALOGEN_COMPILER_ID "unknown"
#endif

HALOGEN_GAME_MODULE_EXPORT const HalogenGameModuleInfo *halogen_game_module_info()
{
    static const HalogenGameModuleInfo info = {
        HALOGEN_GAME_MODULE_ABI,
        sizeof(HalogenGameModuleInfo),
        HALOGEN_GAME_MODULE_STDLIB,
        sizeof(R5900Context),
        sizeof(PS2Runtime),
        g_ps2RecompiledFunctionTableBase,
        g_ps2RecompiledFunctionTableEnd,
        g_ps2RecompiledFunctionTableSlotCount,
        reinterpret_cast<void *>(g_ps2RecompiledFunctionTable),
        HALOGEN_GAME_NAME,
        HALOGEN_GAME_ELF_SHA1,
        HALOGEN_COMPILER_ID,
    };
    return &info;
}
