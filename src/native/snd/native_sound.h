// Native sound (item 33): sdremote + HELLO stream driver on a host SPU2, clocked by guest vblanks.
#pragma once

#include <cstdint>

class PS2Runtime;

namespace nativesound
{
using Sink = void (*)(void *user, const int16_t *samples, uint32_t frames);

// HALOGEN_AUDIO=1 (or HALOGEN_AUDIO_WAV=path) turns it on; off leaves every guest path untouched.
bool enabled();
// Installs the hooks; `sink` gets 48 kHz stereo from the EE thread. Returns false when off.
bool install(PS2Runtime &runtime, Sink sink, void *user);
// One-line counters for host logs.
void logStats(const char *tag);
} // namespace nativesound
