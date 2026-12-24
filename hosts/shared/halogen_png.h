// Minimal RGBA8 -> PNG writer for hosts (zlib deflate, no image library).
// Host-side code: allowed to use platform libraries; the core is not.

#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <cstring>
#include <zlib.h>

namespace halogen::host {

inline bool writePng(const std::string &path, const uint8_t *rgba, uint32_t w,
                     uint32_t h)
{
  if (w == 0 || h == 0) return false;
  FILE *f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  std::fwrite(sig, 1, 8, f);

  auto chunk = [&](const char *type, const std::vector<uint8_t> &data) {
    const uint32_t len = static_cast<uint32_t>(data.size());
    uint8_t hdr[8];
    hdr[0] = (uint8_t)(len >> 24); hdr[1] = (uint8_t)(len >> 16);
    hdr[2] = (uint8_t)(len >> 8);  hdr[3] = (uint8_t)len;
    std::memcpy(hdr + 4, type, 4);
    std::fwrite(hdr, 1, 8, f);
    if (!data.empty()) std::fwrite(data.data(), 1, data.size(), f);
    uint32_t crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, reinterpret_cast<const Bytef *>(hdr + 4), 4);
    if (!data.empty()) crc = crc32(crc, data.data(), (uInt)data.size());
    uint8_t tail[4];
    tail[0] = (uint8_t)(crc >> 24); tail[1] = (uint8_t)(crc >> 16);
    tail[2] = (uint8_t)(crc >> 8);  tail[3] = (uint8_t)crc;
    std::fwrite(tail, 1, 4, f);
  };

  std::vector<uint8_t> ihdr(13);
  auto put = [&](size_t off, uint32_t v) {
    ihdr[off] = (uint8_t)(v >> 24); ihdr[off + 1] = (uint8_t)(v >> 16);
    ihdr[off + 2] = (uint8_t)(v >> 8); ihdr[off + 3] = (uint8_t)v;
  };
  put(0, w); put(4, h);
  ihdr[8] = 8;  // bit depth
  ihdr[9] = 6;  // colour type RGBA
  chunk("IHDR", ihdr);

  // One deflate stream of stored/filtered scanlines.
  std::vector<uint8_t> raw;
  raw.reserve((static_cast<size_t>(w) + 1) * h);
  for (uint32_t y = 0; y < h; ++y) {
    raw.push_back(0); // filter: none
    raw.insert(raw.end(), rgba + static_cast<size_t>(y) * w * 4,
               rgba + static_cast<size_t>(y + 1) * w * 4);
  }
  uLongf dstLen = compressBound(static_cast<uLong>(raw.size()));
  std::vector<uint8_t> comp(dstLen);
  if (compress2(comp.data(), &dstLen, raw.data(), (uLong)raw.size(), 6) != Z_OK) {
    std::fclose(f);
    return false;
  }
  comp.resize(dstLen);
  chunk("IDAT", comp);
  chunk("IEND", {});
  std::fclose(f);
  return true;
}

} // namespace halogen::host
