// Halogen display decode — turns the guest's GS state into RGBA pixels.
//
// Shared by the core (halogen_platform contract) and by halogen-render, so
// there is exactly one implementation of the DISPFB/DISPLAY + interlace rules.
// Core-side code: no OS or graphics-API headers here or in this unit.

#pragma once

#include "ps2_runtime.h"

#include <cstdint>
#include <vector>

namespace halogen::display {

// In interlaced (field) display mode the shown FBP holds only the current
// field; reading the full window height would show it twice.
struct FieldCollapse {
  bool active = false;
  uint32_t fieldRows = 0u;
};

FieldCollapse fieldCollapseFor(const GSRegisters &r);
void lineDoubleField(std::vector<uint8_t> &px, uint32_t w, uint32_t fieldRows,
                     uint32_t &outH);
bool decodeDisplayBuffer(PS2Runtime &runtime, const uint8_t *vram,
                         uint32_t vramSize, std::vector<uint8_t> &outPixels,
                         uint32_t &outW, uint32_t &outH);

// Present-ready frame: Method 1 (host presentation latch), Method 2 (decode the
// buffer DISPFB/DISPLAY names). Right-window probe outputs are optional.
bool extractFrame(PS2Runtime &runtime, std::vector<uint8_t> &outPixels,
                  uint32_t &outW, uint32_t &outH,
                  std::vector<uint8_t> *outRight = nullptr,
                  uint32_t *outRightW = nullptr, uint32_t *outRightH = nullptr);

// Convert a block-interleaved PS2 VRAM snapshot to linear RGBA32.
bool convertVramSnapshotToRgba32(const uint8_t *vram, uint32_t vramSize,
                                 uint32_t fbp, uint32_t fbw, uint8_t psm,
                                 uint32_t width, uint32_t height,
                                 std::vector<uint8_t> &outRgba);

} // namespace halogen::display
