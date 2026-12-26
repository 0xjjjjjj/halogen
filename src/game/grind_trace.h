// Trace file layout shared by the recorder (grind.cpp) and the replay test (grind_replay.cpp).
#pragma once

#include <cstdint>
#include <vector>

#include "ps2_runtime.h"

namespace halogen::grind {

constexpr uint32_t kPage = 4096u;
constexpr uint32_t kShadowSize = 32u * 1024u * 1024u;
constexpr uint32_t kScratchSize = 16u * 1024u;
constexpr uint32_t kFlagScratchpadWrite = 1u;
constexpr uint32_t kFlagNotReturned = 2u;

struct TraceFileHeader {
    char magic[8] = {'H', 'G', 'T', 'R', 'A', 'C', 'E', '1'};
    uint32_t address = 0;
    uint32_t ctxSize = 0;
};

// Followed by pageCount records of {uint32 offset, 4096 bytes before, 4096 bytes after}.
struct alignas(16) TraceCallHeader {
    uint32_t seq = 0;
    uint32_t vsync = 0;
    uint32_t flags = 0;
    uint32_t pageCount = 0;
    uint64_t cycles = 0;
    uint64_t pad = 0;
    R5900Context before;
    R5900Context after;
};

struct ShadowMemory {
    uint8_t *base = nullptr;
    const uint8_t *source = nullptr;
    std::vector<uint32_t> pages;
    std::vector<uint32_t> outside;

    static ShadowMemory &instance();
    bool init();
    bool onFault(uint8_t *addr);
    void reset();
    void mapPage(uint32_t off, const uint8_t *data);
};

void resetIopBatch(PS2Runtime &runtime);

} // namespace halogen::grind
