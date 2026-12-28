// Hook profile loader (item 31d): HALOGEN_PROFILE=path compares the named hook
// addresses in a `tools/sigdb.py profile ELF` JSON against the hard-coded
// constants they would replace. Off unless the env var is set; logs only.
#pragma once

namespace profile
{
void loadAndReport();
}
