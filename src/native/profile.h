// Hook profile loader (items 31d/31e): names and addresses of a game's hooks,
// written by `tools/sigdb.py profile ELF`. Source: HALOGEN_PROFILE=<path>, or
// "off" to disable; unset searches profiles/<ELF name>.json from the working
// directory upward (the run command's cwd reaches the repo root that way).
// 31e: hooks take their addresses from the loaded profile through addr(); no
// profile keeps the hard-coded constants.
#pragma once

#include <cstdint>

namespace profile
{
// Load the profile for elfName (basename of the game ELF, e.g. "SLUS_205.65")
// and report every entry against its hard-coded constant ("[profile] ok N/N").
void loadAndReport(const char *elfName = nullptr);

// Address a hook should be installed at: the profile's value when a profile is
// loaded, the hard-coded fallback otherwise. When a profile is loaded but the
// entry is missing or unusable it logs "not found" and returns 0; callers must
// then keep that hook off instead of installing at 0.
uint32_t addr(const char *name, uint32_t fallback);

// Like addr(), but for guest DATA addresses (item 31f): a profile loaded but
// the entry missing or unusable logs and keeps the hard-coded fallback instead
// of disabling the feature (the constant is right for CoN; only a foreign
// profile would differ, and it carries its own value).
uint32_t addrOr(const char *name, uint32_t fallback);

bool active();
} // namespace profile
