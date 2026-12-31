#include "halogen_gs_dump.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <iostream>

namespace halogen::host {

void GsDumpWriter::w_(const void *data, size_t n)
{
  if (buffer_)
  {
    const uint8_t *p = static_cast<const uint8_t *>(data);
    buf_.insert(buf_.end(), p, p + n);
  }
  else
    std::fwrite(data, 1, n, f_);
}

void GsDumpWriter::buildPriv(const halogen_gs_regs &g)
{
  std::memset(privBlob_, 0, sizeof(privBlob_));
  const uint64_t slots[15] = {g.pmode,    g.smode1,  g.smode2, g.srfsh,   g.synch1,
                              g.synch2,   g.syncv,   g.dispfb1, g.display1, g.dispfb2,
                              g.display2, g.extbuf,  g.extdata, g.extwrite, g.bgcolor};
  for (int i = 0; i < 15; ++i)
    std::memcpy(privBlob_ + 16 * i, &slots[i], 8);
  // paraLLEl only knows three scanout video formats; a guest SMODE1 that decodes
  // to none of them yields "Unknown video format" and no scanout at all, so map
  // it to NTSC-analog (documented presentation-mapping choice, round-5 item 4).
  const uint32_t cmod = static_cast<uint32_t>(g.smode1 >> 13) & 3u;
  const uint32_t lc = static_cast<uint32_t>(g.smode1 >> 3) & 0x7fu;
  const bool interlaced = (g.smode2 & 1u) != 0u;
  const bool known = (lc == 32u && (cmod == 2u || cmod == 3u || (cmod == 0u && !interlaced))) ||
                     (lc == 22u && cmod == 0u);
  if (!known)
  {
    const uint64_t smode1 = (2ull << 13) | (32ull << 3); // CMOD_NTSC|LC_ANALOG
    std::memcpy(privBlob_ + 16, &smode1, 8);
  }
}

bool GsDumpWriter::open(const char *path, const halogen_gs_regs *regs, bool buffer)
{
  if (regs) regs_ = *regs;
  buffer_ = buffer;
  f_ = std::fopen(path, "wb");
  if (!f_) return false;
  if (buffer_) buf_.reserve(1u << 20);
  // Canonical layout per the replayer's parser and generator
  // (/mnt/c/parallel-gs/dump/gs_dump_parser.cpp): magic, header_size =
  // sizeof(DumpHeader), DumpHeader, then a FIXED register-state block - the
  // parser never consults state_size. The block is version u32 + 14 regs +
  // dummy + 15x13 ctx regs + rgbaq/st + uv/fog + XYZ + GIFReg dummies +
  // transfer XY = 1732 B at state version 8 (a v9 block adds the 61 B the
  // parser skips). A short block shifts VRAM / gif paths / internal_q / priv,
  // and paraLLEl replays a misread zeroed priv state: black scanout with VRAM
  // full of content (r6.39h, 2026-12-31).
  const uint32_t magic = 0xFFFFFFFFu;
  const uint32_t headerSize = 36; // DumpHeader only, no serial area
  std::fwrite(&magic, 4, 1, f_);
  std::fwrite(&headerSize, 4, 1, f_);
  const uint32_t stateSize = 1732u + 4u * 1024u * 1024u + 80u + 4u + 8192u;
  const uint32_t h[9] = {9, stateSize, 0, 0, 0, 0, 0, 0, 0}; // ver,state_size,ser_off,ser_sz,crc,shot*
  std::fwrite(h, 4, 9, f_);
  const uint32_t ver = 8; // register-state version: the parser skips 61 B only at >= 9
  std::fwrite(&ver, 4, 1, f_);
  static const char zero[1728] = {0};
  w_(zero, sizeof(zero));
  // VRAM (4 MB) + gif paths (4 x (16 B tag + 4 B reg)), then internal_q, then priv (8192 B).
  static std::vector<uint8_t> zeros;
  if (zeros.empty()) zeros.assign(4u * 1024u * 1024u + 80u, 0);
  w_(zeros.data(), zeros.size());
  const float iq = 1.0f;
  std::fwrite(&iq, 4, 1, f_);
  buildPriv(regs_);
  std::memcpy(lastPriv_, privBlob_, sizeof(lastPriv_));
  w_(privBlob_, 8192u);
  // r6.39h: repeat the priv state as an explicit PrivRegisters packet right
  // after the header block. With only the open-time blob the replayer's first
  // vsync reported "Unknown video format" and yielded no scanout (verified
  // 2026-12-31: cal5 lost stamp 3300, cal6 with this packet kept all 8).
  {
    const uint8_t pt = 3;
    w_(&pt, 1);
    w_(privBlob_, 8192u);
  }
  std::cerr << "[host] gs dump open " << path << " pmode=" << regs_.pmode << " smode1="
            << regs_.smode1 << " dispfb1=" << regs_.dispfb1 << std::dec << std::endl;
  return true;
}

void GsDumpWriter::setRegs(const halogen_gs_regs *regs)
{
  if (regs) regs_ = *regs;
}

void GsDumpWriter::setFrameList(const std::vector<uint64_t> &list)
{
  list_ = list;
  std::sort(list_.begin(), list_.end());
}

static uint64_t dumpMs()
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

void GsDumpWriter::packet(const uint8_t *data, uint32_t size, uint32_t frame,
                          uint32_t frameLo, uint32_t frameHi, uint8_t path)
{
  if (!f_) return;
  if (!list_.empty())
  { // r6.39h sparse mode: listed stamps only
    if (!std::binary_search(list_.begin(), list_.end(), static_cast<uint64_t>(frame)))
    {
      // close the open listed frame at the first transfer of a later stamp: every
      // listed frame then ends with its own Vsync (one PNG per entry in the replay)
      if (lastFrame_ != 0xFFFFFFFFull && lastFrame_ != closedF_ && frame > lastFrame_)
      {
        const uint8_t vs[2] = {1, 0};
        w_(vs, 2);
        ++nVsyncs_;
        closedF_ = lastFrame_;
        // std::dec first: vendor logs can leave std::hex sticky on stderr
        std::cerr << "[gvh] gs dump closed f=" << std::dec << lastFrame_ << " ms=" << dumpMs()
                  << std::endl;
      }
      return;
    }
    if (lastFrame_ == 0xFFFFFFFFull || lastFrame_ != frame)
      std::cerr << "[gvh] gs capture f=" << std::dec << frame << " ms=" << dumpMs() << std::endl;
  }
  else if (frame < frameLo || frame >= frameHi)
    return;
  if (lastFrame_ != 0xFFFFFFFFull && lastFrame_ != frame)
  {
    const uint8_t vs[2] = {1, 0}; // Vsync packet, field 0
    w_(vs, 2);
    ++nVsyncs_;
    buildPriv(regs_);
    if (std::memcmp(privBlob_, lastPriv_, sizeof(lastPriv_)) != 0)
    {
      const uint8_t pt = 3; // priv update: byte + 8192 B, no size field
      w_(&pt, 1);
      w_(privBlob_, 8192u);
      std::memcpy(lastPriv_, privBlob_, sizeof(lastPriv_));
      ++nPriv_;
    }
  }
  lastFrame_ = frame;
  uint8_t hdr[6];
  hdr[0] = 0; // Transfer
  hdr[1] = path; // the GIF path the vendor observed the transfer on
  // Exact size, no 16 B padding: the parser reads exactly `size` bytes and
  // truncates to whole GIF tags, so pad words would arrive as zero tags.
  hdr[2] = (uint8_t)(size & 0xff);
  hdr[3] = (uint8_t)((size >> 8) & 0xff);
  hdr[4] = (uint8_t)((size >> 16) & 0xff);
  hdr[5] = (uint8_t)((size >> 24) & 0xff);
  w_(hdr, 6);
  w_(data, size);
  ++nTransfers_;
}

GsDumpWriter::~GsDumpWriter()
{
  close();
}

void GsDumpWriter::close()
{
  if (!f_) return;
  if (!list_.empty() && lastFrame_ != 0xFFFFFFFFull && lastFrame_ != closedF_)
  { // clean exit: close the last listed frame so its PNG is replayed
    const uint8_t vs[2] = {1, 0};
    w_(vs, 2);
    ++nVsyncs_;
    closedF_ = lastFrame_;
    std::cerr << "[gvh] gs dump closed f=" << lastFrame_ << " (close) ms=" << dumpMs() << std::dec
              << std::endl;
  }
  if (buffer_ && !buf_.empty())
  {
    std::fwrite(buf_.data(), 1, buf_.size(), f_);
    buf_.clear();
  }
  std::fclose(f_);
  f_ = nullptr;
  std::cerr << "[host] gs dump closed: transfers=" << nTransfers_ << " vsyncs=" << nVsyncs_
            << " priv=" << nPriv_ << std::dec << std::endl;
}

} // namespace halogen::host
