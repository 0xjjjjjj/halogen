// Host-side scripted input: "1000:CROSS,1600:START" -> (frame, buttons).
// Button names match the contract's HALOGEN_PAD_* bits. Host code, so it may
// use the standard library freely.

#pragma once

#include "halogen_platform.h"

#include <cctype>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace halogen::host {

// Each press is held for holdFrames presents and first visible at its frame.
inline bool parsePadButton(const std::string &name, uint32_t &mask)
{
  static const std::pair<const char *, uint32_t> kButtons[] = {
      {"SELECT", HALOGEN_PAD_SELECT}, {"L3", HALOGEN_PAD_L3}, {"R3", HALOGEN_PAD_R3},
      {"START", HALOGEN_PAD_START},   {"UP", HALOGEN_PAD_DUP}, {"RIGHT", HALOGEN_PAD_DRIGHT},
      {"DOWN", HALOGEN_PAD_DDOWN},    {"LEFT", HALOGEN_PAD_DLEFT}, {"L2", HALOGEN_PAD_L2},
      {"R2", HALOGEN_PAD_R2},         {"L1", HALOGEN_PAD_L1},       {"R1", HALOGEN_PAD_R1},
      {"TRIANGLE", HALOGEN_PAD_TRIANGLE}, {"CIRCLE", HALOGEN_PAD_CIRCLE},
      {"CROSS", HALOGEN_PAD_CROSS},   {"SQUARE", HALOGEN_PAD_SQUARE}};
  std::string upper = name;
  for (char &c : upper)
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  for (const auto &b : kButtons)
    if (upper == b.first) { mask = b.second; return true; }
  return false;
}

inline bool parsePadScript(const std::string &spec,
                           std::vector<std::pair<uint64_t, uint32_t>> &out)
{
  size_t pos = 0;
  bool any = false;
  while (pos < spec.size()) {
    const size_t comma = spec.find(',', pos);
    std::string entry = spec.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
    pos = comma == std::string::npos ? spec.size() : comma + 1;
    while (!entry.empty() && entry.front() == ' ') entry.erase(entry.begin());
    while (!entry.empty() && entry.back() == ' ') entry.pop_back();
    if (entry.empty()) continue;
    const size_t colon = entry.find(':');
    if (colon == std::string::npos) return false;
    const long frame = std::strtol(entry.substr(0, colon).c_str(), nullptr, 10);
    if (frame < 0) return false;
    uint32_t mask = 0;
    size_t bpos = colon + 1;
    while (bpos <= entry.size()) {
      const size_t plus = entry.find('+', bpos);
      const std::string btn =
          entry.substr(bpos, plus == std::string::npos ? std::string::npos : plus - bpos);
      bpos = plus == std::string::npos ? entry.size() + 1 : plus + 1;
      if (btn.empty()) continue;
      uint32_t bit = 0;
      if (!parsePadButton(btn, bit)) return false;
      mask |= bit;
    }
    if (mask == 0) return false;
    out.emplace_back(static_cast<uint64_t>(frame), mask);
    any = true;
  }
  return any;
}

} // namespace halogen::host
