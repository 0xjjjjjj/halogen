// Implementation extracted verbatim from src/main_headless_render.cpp (round 5
// item 5) so the core and halogen-render share one decode path.
#include "halogen_display.h"

#include "runtime/gs/ps2_gs_psmct32.h"
#include "runtime/gs/ps2_gs_psmct16.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>

namespace halogen::display {

// ---------------------------------------------------------------------------
// Frame extraction helpers
// ---------------------------------------------------------------------------
// In interlaced (field) display mode the GS reads two fields out of one
// display window: the shown FBP holds only the current field (224 rows at
// 640x448i) and the lower half of the window spills into the adjacent
// double buffer, i.e. the previous field. Reading the full display height
// therefore shows the screen twice (bottom half one frame stale). Capture
// must read just the field rows from the displayed FBP and line-double.
FieldCollapse fieldCollapseFor(const GSRegisters& r)
{
    FieldCollapse fc;
    const bool crt1 = (r.pmode & 0x1ull) != 0ull;
    const bool crt2 = (r.pmode & 0x2ull) != 0ull;
    if (!crt1 && !crt2) return fc;
    if ((r.smode2 & 0x1ull) == 0ull) return fc;  // not interlaced

    const uint64_t a = crt2 ? r.dispfb2 : r.dispfb1;  // shown buffer
    const uint32_t fbw = static_cast<uint32_t>((a >> 9u) & 0x3Fu);
    const uint8_t psm  = static_cast<uint8_t>((a >> 15u) & 0x1Fu);
    if (fbw == 0u || psm != GS_PSM_CT32) return fc;

    // Each interlaced field is half the display: DH/2 + 1 (224 rows for
    // dh 446). Derived from the partner FBP instead, the rule breaks the
    // moment the game moves the partner buffer (it does, to FBP 29, a few
    // minutes into the menu screens).
    const uint64_t disp = crt2 ? r.display2 : r.display1;
    const uint32_t dh = static_cast<uint32_t>((disp >> 44u) & 0x7FFu) + 1u;
    fc.fieldRows = (dh >> 1u) + 1u;
    if (fc.fieldRows == 0u) return fc;
    fc.active = true;
    return fc;
}

// Line-double the top fieldRows of a w x (>= fieldRows) RGBA32 buffer into a
// w x (fieldRows * 2) buffer, replacing px and reporting the new height.
void lineDoubleField(std::vector<uint8_t>& px, uint32_t w, uint32_t fieldRows,
                            uint32_t& outH)
{
    const size_t rowBytes = static_cast<size_t>(w) * 4u;
    thread_local std::vector<uint8_t> out; // swaps with px: both keep their capacity
    out.assign(static_cast<size_t>(fieldRows) * 2u * rowBytes, 0u);
    for (uint32_t y = 0u; y < fieldRows; ++y)
    {
        const uint8_t* src = px.data() + static_cast<size_t>(y) * rowBytes;
        std::memcpy(out.data() + static_cast<size_t>(2u * y) * rowBytes, src, rowBytes);
        std::memcpy(out.data() + static_cast<size_t>(2u * y + 1u) * rowBytes, src, rowBytes);
    }
    px.swap(out);
    outH = fieldRows * 2u;
}

// Decode the on-screen region named by the GS DISPFB/DISPLAY registers from a
// raw (block-interleaved) VRAM snapshot into linear RGBA32. The CPU backend
// presents from this same buffer (Method 1), so a Method-2 fallback decodes it
// the same way instead of dumping the raw linear snapshot, which reads the
// block-interleaved local memory as if it were a framebuffer.
bool decodeDisplayBuffer(PS2Runtime& runtime, const uint8_t* vram, uint32_t vramSize,
                                std::vector<uint8_t>& outPixels, uint32_t& outW, uint32_t& outH)
{
    if (!vram || vramSize == 0) return false;

    const GSRegisters& gsRegs = runtime.memory().gs();
    const bool crt1Enabled = (gsRegs.pmode & 0x1ull) != 0ull;
    const bool crt2Enabled = (gsRegs.pmode & 0x2ull) != 0ull;
    const bool useCrt2 = !crt1Enabled && crt2Enabled;
    const uint64_t dispfb  = useCrt2 ? gsRegs.dispfb2  : gsRegs.dispfb1;
    const uint64_t display = useCrt2 ? gsRegs.display2 : gsRegs.display1;

    const uint32_t fbp = static_cast<uint32_t>(dispfb & 0x1FFu);
    uint32_t fbw = static_cast<uint32_t>((dispfb >> 9) & 0x3Fu);
    const uint8_t psm = static_cast<uint8_t>((dispfb >> 15) & 0x1Fu);
    const uint32_t originX = static_cast<uint32_t>((dispfb >> 32) & 0x7FFu);
    const uint32_t originY = static_cast<uint32_t>((dispfb >> 43) & 0x7FFu);

    const uint32_t magh = static_cast<uint32_t>((display >> 23) & 0x0Fu);
    uint32_t width  = (static_cast<uint32_t>((display >> 32) & 0x0FFFu) + 1u) / (magh + 1u);
    uint32_t height = static_cast<uint32_t>((display >> 44) & 0x07FFu) + 1u;
    static uint32_t s_lastW = 640u, s_lastH = 447u;
    if (width < 64u || height < 64u) { width = s_lastW; height = s_lastH; }
    width  = std::min<uint32_t>(width, 640u);
    height = std::min<uint32_t>(height, 448u);

    const FieldCollapse fc = fieldCollapseFor(gsRegs);
    const uint32_t decodeH = fc.active ? fc.fieldRows : height;

    outW = width; outH = height;
    outPixels.assign(width * decodeH * 4u, 0u);
    if (psm != GS_PSM_CT32 && psm != GS_PSM_CT16)
        return true;  // unsupported PSM: black frame, not garbage

    if (fbw == 0u) fbw = (width + 63u) / 64u;
    const uint32_t baseBlock = fbp << 5u;  // DISPFB page -> local-memory block

    for (uint32_t y = 0; y < decodeH; ++y)
    {
        uint8_t* row = outPixels.data() + y * width * 4u;
        for (uint32_t x = 0; x < width; ++x)
        {
            uint8_t* dst = row + x * 4u;
            const uint32_t sx = originX + x;
            const uint32_t sy = originY + y;
            if (psm == GS_PSM_CT32)
            {
                const uint32_t off = GSPSMCT32::addrPSMCT32(baseBlock, fbw, sx, sy);
                if (off + 3u >= vramSize) { dst[3] = 255u; continue; }
                dst[0] = vram[off];
                dst[1] = vram[off + 1u];
                dst[2] = vram[off + 2u];
                dst[3] = vram[off + 3u];
            }
            else  // GS_PSM_CT16 (5-5-5-1)
            {
                const uint32_t off = GSPSMCT16::addrPSMCT16(baseBlock, fbw, sx, sy);
                if (off + 1u >= vramSize) { dst[3] = 255u; continue; }
                const uint32_t color = static_cast<uint32_t>(vram[off]) |
                                       (static_cast<uint32_t>(vram[off + 1u]) << 8u);
                const uint32_t r = color & 31u;
                const uint32_t g = (color >> 5u) & 31u;
                const uint32_t b = (color >> 10u) & 31u;
                dst[0] = static_cast<uint8_t>((r << 3u) | (r >> 2u));
                dst[1] = static_cast<uint8_t>((g << 3u) | (g >> 2u));
                dst[2] = static_cast<uint8_t>((b << 3u) | (b >> 2u));
                dst[3] = 255u;
            }
        }
    }
    if (fc.active)
        lineDoubleField(outPixels, width, fc.fieldRows, outH);
    s_lastW = width; s_lastH = height;
    return true;
}

bool extractFrame(PS2Runtime& runtime, std::vector<uint8_t>& outPixels,
                         uint32_t& outW, uint32_t& outH,
                         std::vector<uint8_t>* outRight,
                         uint32_t* outRightW, uint32_t* outRightH)
{
    // Method 1: Use host presentation frame (handles CRT1/CRT2 merging, field deinterlace)
    runtime.gs().latchHostPresentationFrame();
    if (runtime.gs().copyLatchedHostPresentationFrame(outPixels, outW, outH)) {
        // [tmp] round-2 item 7 A12: FBP columns [640,1280) probe window.
        if (outRight && outRightW && outRightH)
        {
            runtime.gs().copyLatchedHostPresentationRightFrame(*outRight, *outRightW, *outRightH);
            static bool a12Logged = false;
            if (!a12Logged)
            {
                a12Logged = true;
                std::cerr << "[tmp] A12 right window: " << *outRightW << "x" << *outRightH
                          << " size=" << outRight->size() << std::endl;
            }
        }
        // HALOGEN_SCANOUT_FIELD=0: keep all rows. In Kelethin/charcreate the shown FBP 280 holds the
        // whole 448-row frame (the game's downsample), so the collapse line-doubles the top half.
        static const bool collapse = [] {
            const char *e = std::getenv("HALOGEN_SCANOUT_FIELD");
            return !(e && std::atoi(e) == 0);
        }();
        if (collapse)
        {
            const FieldCollapse fc = fieldCollapseFor(runtime.memory().gs());
            if (fc.active && outH >= fc.fieldRows)
                lineDoubleField(outPixels, outW, fc.fieldRows, outH);
        }
        std::cerr << "[debug] copyLatched returned true: " << outW << "x" << outH << " size=" << outPixels.size() << std::endl;
        // Debug: check if the frame has any non-zero content
        static int debugCount = 0;
        if (debugCount++ < 10) {
            uint32_t nz = 0;
            for (size_t i = 0; i < outPixels.size(); i += 4) {
                if (outPixels[i] != 0 || outPixels[i+1] != 0 || outPixels[i+2] != 0) nz++;
            }
            const auto snap = runtime.gs().getDebugSnapshot();
            std::cerr << "[debug] FRAME " << debugCount << ": " << outW << "x" << outH 
                      << " nonZeroPixels=" << nz << "/" << (outPixels.size()/4)
                      << " hasHostFrame=" << snap.hasHostPresentationFrame
                      << " displayFbp=" << snap.hostPresentationDisplayFbp
                      << " sourceFbp=" << snap.hostPresentationSourceFbp
                      << " preferred=" << snap.hasPreferredDisplaySource
                      << " ctx0.fbp=" << snap.ctx[0].frame.fbp
                      << " ctx1.fbp=" << snap.ctx[1].frame.fbp
                      << " ctx0.psm=" << (int)snap.ctx[0].frame.psm
                      << " ctx1.psm=" << (int)snap.ctx[1].frame.psm
                      << " ctx0.fbw=" << snap.ctx[0].frame.fbw
                      << " ctx1.fbw=" << snap.ctx[1].frame.fbw
                      << std::endl;
        }
        return true;
    }

    // Method 2: the CRT is off (or the presentation was empty), so Method 1
    // has nothing to hand back. Decode the buffer the GS DISPFB/DISPLAY
    // registers still name, block-interleaved, so the dump shows the actual
    // frame content instead of a raw linear VRAM copy.
    runtime.gs().refreshDisplaySnapshot();
    uint32_t snapSize = 0;
    const uint8_t* snap = runtime.gs().lockDisplaySnapshot(snapSize);
    if (snap && snapSize > 0) {
        std::cerr << "[debug] Method2: decoding display buffer, snapSize=" << snapSize << std::endl;
        const bool ok = decodeDisplayBuffer(runtime, snap, snapSize, outPixels, outW, outH);
        runtime.gs().unlockDisplaySnapshot();
        return ok;
    }
    runtime.gs().unlockDisplaySnapshot();

    return false;
}

// Convert a block-interleaved PS2 VRAM snapshot to linear RGBA32.
bool convertVramSnapshotToRgba32(const uint8_t* vram, uint32_t vramSize,
                                         uint32_t fbp, uint32_t fbw, uint8_t psm,
                                         uint32_t width, uint32_t height,
                                         std::vector<uint8_t>& outRgba)
{
    if (!vram || vramSize == 0) return false;
    outRgba.resize(width * height * 4);

    const uint32_t baseBytes = fbp * 8192u;
    const uint32_t strideBytes = fbw * 64u * 2u;

    if (psm == 2 /* GS_PSM_CT16 */) {
        for (uint32_t y = 0; y < height && y * 2 * fbw * 64 < vramSize; ++y) {
            uint8_t* dstRow = outRgba.data() + y * width * 4;
            for (uint32_t x = 0; x < width; ++x) {
                const uint32_t srcOff = baseBytes + (y * strideBytes) + (x * 2);
                if (srcOff + 1 >= vramSize) break;
                uint16_t pixel = 0;
                std::memcpy(&pixel, vram + srcOff, sizeof(pixel));
                uint32_t r = pixel & 31u;
                uint32_t g = (pixel >> 5) & 31u;
                uint32_t b = (pixel >> 10) & 31u;
                dstRow[x * 4 + 0] = static_cast<uint8_t>((r << 3) | (r >> 2));
                dstRow[x * 4 + 1] = static_cast<uint8_t>((g << 3) | (g >> 2));
                dstRow[x * 4 + 2] = static_cast<uint8_t>((b << 3) | (b >> 2));
                dstRow[x * 4 + 3] = 255;
            }
        }
        return true;
    }

    if (psm == 0 /* GS_PSM_CT32 */) {
        for (uint32_t y = 0; y < height && y * 4 * fbw * 64 < vramSize; ++y) {
            uint8_t* dstRow = outRgba.data() + y * width * 4;
            for (uint32_t x = 0; x < width; ++x) {
                const uint32_t srcOff = baseBytes + (y * strideBytes / 2) + (x * 4);
                if (srcOff + 3 >= vramSize) break;
                dstRow[x * 4 + 0] = vram[srcOff + 0];
                dstRow[x * 4 + 1] = vram[srcOff + 1];
                dstRow[x * 4 + 2] = vram[srcOff + 2];
                dstRow[x * 4 + 3] = vram[srcOff + 3];
            }
        }
        return true;
    }

    std::fill(outRgba.begin(), outRgba.end(), 0);
    return false;
}

} // namespace halogen::display
