// PCSX2-format (.gs v9) dump writer for hosts. Ported from the round-5 item 4
// probe in src/main_headless_render.cpp so any host that receives the core's GS
// stream can hand it to an external renderer (paraLLEl-GS on Windows).

#pragma once

#include "halogen_platform.h"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace halogen::host {

class GsDumpWriter
{
public:
  // Opens the dump and writes header + VRAM + initial priv state from regs.
  // buffer=true keeps everything in memory until close(): a run that writes
  // hundreds of MB through FILE* while the guest executes slows the guest down
  // (measured: the same pad script reached character creation at stamp ~5200
  // with buffering and was still on the front-end menus at 7400 without it).
  bool open(const char *path, const halogen_gs_regs *regs, bool buffer = true);
  // Call before forwarding a frame's transfers so priv updates stay in step.
  void setRegs(const halogen_gs_regs *regs);
  // r6.39h opt-in sparse mode: when the list is non-empty, only transfers of the
  // listed frame stamps are written (the [frameLo, frameHi) window is ignored) and
  // a Vsync closes the last listed frame once a later frame shows up or close().
  void setFrameList(const std::vector<uint64_t> &list);
  // One GIF transfer; emits a vsync (and any priv update) when the frame stamp
  // changes. Frames outside [frameLo, frameHi) are skipped entirely.
  void packet(const uint8_t *data, uint32_t size, uint32_t frame,
              uint32_t frameLo, uint32_t frameHi, uint8_t path = 0);
  void close();
  ~GsDumpWriter();
  bool buffering() const { return buffer_; }
  uint64_t bytes() const { return buf_.size(); }
  uint64_t transfers() const { return nTransfers_; }
  uint64_t vsyncs() const { return nVsyncs_; }

private:
  void w_(const void *data, size_t n);
  void buildPriv(const halogen_gs_regs &g);
  FILE *f_ = nullptr;
  bool buffer_ = true;
  std::vector<uint8_t> buf_;
  uint8_t privBlob_[8192] = {0};
  uint8_t lastPriv_[240] = {0};
  uint64_t lastFrame_ = 0xFFFFFFFFull;
  uint64_t nTransfers_ = 0, nVsyncs_ = 0, nPriv_ = 0;
  halogen_gs_regs regs_{};
  std::vector<uint64_t> list_;
  uint64_t closedF_ = 0; // listed frame already closed by a later stamp (0 = none)
};

} // namespace halogen::host
