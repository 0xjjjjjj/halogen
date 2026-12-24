#include "halogen_gs_dump.h"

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
  const uint32_t magic = 0xFFFFFFFFu;
  const uint32_t headerSize = 36 + 12; // DumpHeader + serial area
  std::fwrite(&magic, 4, 1, f_);
  std::fwrite(&headerSize, 4, 1, f_);
  const uint32_t h[9] = {9, 425, 36, 12, 0, 0, 0, 0, 0}; // ver,state_size,ser_off,ser_sz,crc,shot*
  std::fwrite(h, 4, 9, f_);
  const char serial[12] = {'S', 'L', 'U', 'S', '-', '2', '0', '5', '6', '5', 0, 0};
  w_(serial, 12);
  const uint32_t ver = 9;
  std::fwrite(&ver, 4, 1, f_);
  static const char zero[421] = {0};
  w_(zero, 421);
  // VRAM (4 MB) + gif paths (4 x 20 B), then internal_q, then priv (8192 B).
  static std::vector<uint8_t> zeros;
  if (zeros.empty()) zeros.assign(4u * 1024u * 1024u + 80u, 0);
  w_(zeros.data(), zeros.size());
  const float iq = 1.0f;
  std::fwrite(&iq, 4, 1, f_);
  buildPriv(regs_);
  std::memcpy(lastPriv_, privBlob_, sizeof(lastPriv_));
  w_(privBlob_, 8192u);
  std::cerr << "[host] gs dump open " << path << " pmode=" << regs_.pmode << " smode1="
            << regs_.smode1 << " dispfb1=" << regs_.dispfb1 << std::dec << std::endl;
  return true;
}

void GsDumpWriter::setRegs(const halogen_gs_regs *regs)
{
  if (regs) regs_ = *regs;
}

void GsDumpWriter::packet(const uint8_t *data, uint32_t size, uint32_t frame,
                          uint32_t frameLo, uint32_t frameHi)
{
  if (!f_ || frame < frameLo || frame >= frameHi) return;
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
  const uint32_t pad = (size + 15u) & ~15u;
  uint8_t hdr[6];
  hdr[0] = 0; // Transfer
  hdr[1] = 0; // gif path 0 for everything (paraLLEl re-routes internally)
  hdr[2] = (uint8_t)(pad & 0xff);
  hdr[3] = (uint8_t)((pad >> 8) & 0xff);
  hdr[4] = (uint8_t)((pad >> 16) & 0xff);
  hdr[5] = (uint8_t)(pad >> 24);
  w_(hdr, 6);
  w_(data, size);
  if (pad > size)
  {
    static const char zpad[15] = {0};
    w_(zpad, pad - size);
  }
  ++nTransfers_;
}

void GsDumpWriter::close()
{
  if (!f_) return;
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
