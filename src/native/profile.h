// Guest address profile (items 31d-31f, 56): recipes from tools/sigdb.py, resolved in the ELF.
#pragma once

#include <cstdint>

namespace profile
{
// Reads profiles/<ELF>.json, HALOGEN_PROFILE=<path> or the built-in CoN profile; logs "ok N/N".
void loadAndReport(const char *elfPath);

// Resolved address (or immediate) of a registry entry; 0 when unresolved, so the feature stays off.
uint32_t addr(const char *name);

// Install address of a grind override given its reference (CoN) address; 0 means do not install.
uint32_t overrideAt(uint32_t refAddr);

// One line after the hook modules installed: lookups made, resolved, unresolved, unknown.
void reportUse();

bool active();
} // namespace profile
