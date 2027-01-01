// HALOGEN_TEST_GODMODE (item 39g): test-only switch, default off, never in launchers.
// Keeps every initialised player record's health at its maximum each HUD frame, so the
// player cannot die in a fight; HALOGEN_FPLOG=...health also logs cur/max periodically
// with the switch off (for the "without it the player dies" comparison run).
// HALOGEN_TEST_TELEPORT=x,y,z (test-only as well) moves player 1 there a second into play.
#pragma once

class PS2Runtime;

namespace godmode
{
// Installs the HUDRunFrame hook when HALOGEN_TEST_GODMODE is set, or the passive
// health logger when HALOGEN_FPLOG contains "health". Nothing otherwise.
void install(PS2Runtime &runtime);
} // namespace godmode
