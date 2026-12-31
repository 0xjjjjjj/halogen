// Host side of the game module: find, open, check and install halogen-game (item 47).
#include "ps2_runtime.h"
#include "halogen_game_module.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#endif

#ifndef HALOGEN_GAME_MODULE_FALLBACK_DIR
#define HALOGEN_GAME_MODULE_FALLBACK_DIR ""
#endif

namespace fs = std::filesystem;

namespace
{
#if defined(_WIN32)
constexpr const char *kModuleName = "halogen-game.dll";
#elif defined(__APPLE__)
constexpr const char *kModuleName = "halogen-game.dylib";
#else
constexpr const char *kModuleName = "halogen-game.so";
#endif

fs::path executableDir(const char *argv0)
{
#if defined(_WIN32)
    std::vector<wchar_t> buf(32768);
    const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (n > 0 && n < buf.size())
        return fs::path(std::wstring(buf.data(), n)).parent_path();
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0)
        return fs::weakly_canonical(fs::path(buf)).parent_path();
#else
    std::error_code ec;
    const fs::path self = fs::read_symlink("/proc/self/exe", ec);
    if (!ec)
        return self.parent_path();
#endif
    if (argv0 && *argv0)
        return fs::absolute(fs::path(argv0)).parent_path();
    return fs::current_path();
}

std::vector<fs::path> candidates(const char *argv0)
{
    std::vector<fs::path> out;
    if (const char *env = std::getenv("HALOGEN_GAME_MODULE"); env && *env)
    {
        out.emplace_back(env);
        return out;
    }
    out.push_back(executableDir(argv0) / kModuleName);
    if (*HALOGEN_GAME_MODULE_FALLBACK_DIR)
        out.push_back(fs::path(HALOGEN_GAME_MODULE_FALLBACK_DIR) / kModuleName);
    return out;
}

void *openModule(const fs::path &path, std::string &err)
{
#if defined(_WIN32)
    HMODULE h = LoadLibraryExW(path.wstring().c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!h)
        err = "LoadLibrary error " + std::to_string(GetLastError());
    return reinterpret_cast<void *>(h);
#else
    void *h = dlopen(path.string().c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!h)
        err = dlerror();
    return h;
#endif
}

void *findSymbol(void *module, const char *name)
{
#if defined(_WIN32)
    return reinterpret_cast<void *>(GetProcAddress(reinterpret_cast<HMODULE>(module), name));
#else
    return dlsym(module, name);
#endif
}

bool check(const HalogenGameModuleInfo &info, std::string &err)
{
    char buf[256];
    if (info.abi != HALOGEN_GAME_MODULE_ABI || info.infoSize != sizeof(HalogenGameModuleInfo))
        std::snprintf(buf, sizeof(buf), "module ABI %u (size %u), host wants %u (size %zu)", info.abi,
                      info.infoSize, HALOGEN_GAME_MODULE_ABI, sizeof(HalogenGameModuleInfo));
    else if (info.stdlib != HALOGEN_GAME_MODULE_STDLIB)
        std::snprintf(buf, sizeof(buf), "module C++ library %u, host %u: rebuild with the host's toolchain",
                      info.stdlib, HALOGEN_GAME_MODULE_STDLIB);
    else if (info.contextSize != sizeof(R5900Context) || info.runtimeSize != sizeof(PS2Runtime))
        std::snprintf(buf, sizeof(buf), "layout mismatch: R5900Context %u/%zu, PS2Runtime %u/%zu",
                      info.contextSize, sizeof(R5900Context), info.runtimeSize, sizeof(PS2Runtime));
    else if (!info.table || info.tableSlotCount == 0 || info.tableEnd <= info.tableBase)
        std::snprintf(buf, sizeof(buf), "module has an empty function table");
    else
        return true;
    err = buf;
    return false;
}
} // namespace

bool halogenLoadGameModule(const char *argv0)
{
    std::string tried;
    for (const fs::path &path : candidates(argv0))
    {
        std::error_code ec;
        if (!fs::exists(path, ec))
        {
            tried += "\n  " + path.string() + " (missing)";
            continue;
        }
        std::string err;
        void *module = openModule(path, err);
        if (!module)
        {
            std::fprintf(stderr, "[game-module] cannot load %s: %s\n", path.string().c_str(), err.c_str());
            return false;
        }
        auto entry = reinterpret_cast<HalogenGameModuleInfoFn>(findSymbol(module, HALOGEN_GAME_MODULE_ENTRY));
        const HalogenGameModuleInfo *info = entry ? entry() : nullptr;
        if (!info)
        {
            std::fprintf(stderr, "[game-module] %s has no %s\n", path.string().c_str(), HALOGEN_GAME_MODULE_ENTRY);
            return false;
        }
        if (!check(*info, err))
        {
            std::fprintf(stderr, "[game-module] %s rejected: %s\n", path.string().c_str(), err.c_str());
            return false;
        }
        ps2SetGeneratedFunctionTable(info->tableBase, info->tableEnd, info->tableSlotCount,
                                     reinterpret_cast<PS2Runtime::RecompiledFunction *>(info->table));
        std::fprintf(stderr, "[game-module] %s: %s, %u slots [0x%x, 0x%x), %s\n", path.string().c_str(),
                     *info->game ? info->game : "game", info->tableSlotCount, info->tableBase, info->tableEnd,
                     info->compiler);
        return true;
    }
    std::fprintf(stderr, "[game-module] no %s found; run halogen-setup first. Looked at:%s\n", kModuleName,
                 tried.c_str());
    return false;
}
