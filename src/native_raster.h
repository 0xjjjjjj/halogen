// Round-2 item 4 (2026-12-21): the offline rasteriser (tools/native-raster/
// i7_world.py) ported into the port, observe-only. The vendor GS pushes every
// accepted packed-GIF transfer here; one PNG per captured frame stamp is
// written next to the GS output at Present time. Mapping B: screen x = buffer
// x / 2 (item 1 PROVISIONAL). See docs/QUEUE.md item 4.
#ifndef HALOGEN_NATIVE_RASTER_H
#define HALOGEN_NATIVE_RASTER_H

#include <cstdint>

namespace halogen::native_raster
{
// Called by the vendor GS hook (weak symbol in gs_frontend.cpp) once per
// transfer, before anything else touches it. Observes only.
void observeTransfer(const uint8_t *data, uint32_t sizeBytes, uint32_t frame,
                     uint32_t ofx, uint32_t ofy);

// Rasterise every packet stamped `frame` and write DIR/frame_%06d.png.
// Called once per Present for the stamp that just completed.
void endFrame(uint32_t frame, const char *dir);

// Output directory override (null = /tmp/nr).
void setDir(const char *dir);
}

#endif
