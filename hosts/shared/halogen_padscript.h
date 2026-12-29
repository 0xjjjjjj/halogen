// Host-side scripted input: "1000:CROSS,1600:START,2000:LY=0/120" -> timed pad entries.
// Grammar (comma-separated entries): FRAME:TOKEN[+TOKEN...][/HOLD]
//   TOKEN = a button name (CROSS, START, ...), a stick axis LX=v LY=v RX=v RY=v (0-255, 0x80
//   centre, decimal or 0x hex; LY/RY 0 = up), or SLEFT SRIGHT SUP SDOWN (left stick at full tilt).
//   HOLD = frames the entry is held (default 40). The entry is first visible at FRAME.
// Button names match the contract's HALOGEN_PAD_* bits unless the caller passes its own lookup.
// Host code, so it may use the standard library freely.

#pragma once

#include "halogen_platform.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace halogen::host {

constexpr uint32_t kPadScriptDefaultHold = 40;

struct PadScriptEntry
{
  uint64_t frame = 0;
  uint32_t mask = 0;                         // buttons held (caller's bit convention)
  uint32_t hold = kPadScriptDefaultHold;     // frames held
  uint8_t axisSet = 0;                       // bit i: axis[i] given (0 LX, 1 LY, 2 RX, 3 RY)
  uint8_t axis[4] = {0x80, 0x80, 0x80, 0x80};
  bool fired = false;                        // runtime: press applied
  bool released = false;                     // runtime: hold expired
};

// What the script holds right now: buttons plus the four stick axes.
struct PadScriptState
{
  uint32_t buttons = 0;
  uint8_t axis[4] = {0x80, 0x80, 0x80, 0x80};
};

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

using PadButtonLookup = bool (*)(const std::string &, uint32_t &);

// Stick tokens: "LX=128" style axes and the SLEFT/SRIGHT/SUP/SDOWN shorthands.
inline bool parsePadStickToken(const std::string &tok, PadScriptEntry &e)
{
  std::string upper = tok;
  for (char &c : upper)
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  static const std::pair<const char *, std::pair<uint8_t, uint8_t>> kDirs[] = {
      {"SLEFT", {0x00, 0x80}}, {"SRIGHT", {0xFF, 0x80}},
      {"SUP", {0x80, 0x00}},   {"SDOWN", {0x80, 0xFF}}};
  for (const auto &d : kDirs)
    if (upper == d.first) {
      e.axis[0] = d.second.first;
      e.axis[1] = d.second.second;
      e.axisSet |= 3;
      return true;
    }
  static const char *kAxes[] = {"LX=", "LY=", "RX=", "RY="};
  for (int i = 0; i < 4; ++i) {
    if (upper.compare(0, 3, kAxes[i]) != 0) continue;
    const std::string v = upper.substr(3);
    char *end = nullptr;
    const long n = std::strtol(v.c_str(), &end, 0);
    if (v.empty() || *end != '\0' || n < 0 || n > 255) return false;
    e.axis[i] = static_cast<uint8_t>(n);
    e.axisSet |= static_cast<uint8_t>(1u << i);
    return true;
  }
  return false;
}

// Parses SPEC into OUT, sorted by frame (stable). Returns false (with WHY set) on any bad entry.
inline bool parsePadScript(const std::string &spec, std::vector<PadScriptEntry> &out,
                           PadButtonLookup lookup = parsePadButton, std::string *why = nullptr)
{
  const auto fail = [&](const std::string &msg) {
    if (why) *why = msg;
    return false;
  };
  size_t pos = 0;
  bool any = false;
  while (pos < spec.size()) {
    const size_t comma = spec.find(',', pos);
    const size_t n = comma == std::string::npos ? std::string::npos : comma - pos;
    std::string entry = spec.substr(pos, n);
    pos = comma == std::string::npos ? spec.size() : comma + 1;
    while (!entry.empty() && entry.front() == ' ') entry.erase(entry.begin());
    while (!entry.empty() && entry.back() == ' ') entry.pop_back();
    if (entry.empty()) continue;
    const size_t colon = entry.find(':');
    if (colon == std::string::npos) return fail("missing ':' in entry " + entry);
    char *end = nullptr;
    const long frame = std::strtol(entry.c_str(), &end, 10);
    if (end != entry.c_str() + colon || frame < 0) return fail("bad frame in entry " + entry);
    PadScriptEntry e;
    e.frame = static_cast<uint64_t>(frame);
    std::string body = entry.substr(colon + 1);
    const size_t slash = body.rfind('/');
    if (slash != std::string::npos) {
      const std::string h = body.substr(slash + 1);
      const long hold = std::strtol(h.c_str(), &end, 10);
      if (h.empty() || *end != '\0' || hold <= 0) return fail("bad hold in entry " + entry);
      e.hold = static_cast<uint32_t>(hold);
      body = body.substr(0, slash);
    }
    size_t bpos = 0;
    while (bpos <= body.size()) {
      const size_t plus = body.find('+', bpos);
      const std::string tok =
          body.substr(bpos, plus == std::string::npos ? std::string::npos : plus - bpos);
      bpos = plus == std::string::npos ? body.size() + 1 : plus + 1;
      if (tok.empty()) continue;
      if (parsePadStickToken(tok, e)) continue;
      uint32_t bit = 0;
      if (!lookup(tok, bit)) return fail("unknown button or axis " + tok);
      e.mask |= bit;
    }
    if (e.mask == 0 && e.axisSet == 0) return fail("no buttons in entry " + entry);
    out.push_back(e);
    any = true;
  }
  const auto byFrame = [](const PadScriptEntry &a, const PadScriptEntry &b) {
    return a.frame < b.frame;
  };
  std::stable_sort(out.begin(), out.end(), byFrame);
  return any;
}

// Advances the script to time NOW (present stamp or engine frame) and returns what it holds.
// An entry fires once NOW >= frame and releases on a later call once NOW >= frame + hold, so a
// press survives jumps in NOW (engine frames under turbo pacing) for at least one call. Buttons
// OR together; for each axis the latest-starting held entry that sets it wins, else centre.
// ON_EVENT(entry, pressed) is called for each fire/release.
template <typename OnEvent>
inline PadScriptState padScriptAdvance(std::vector<PadScriptEntry> &entries, uint64_t now,
                                       OnEvent &&onEvent)
{
  PadScriptState st;
  for (PadScriptEntry &e : entries) {
    if (!e.fired) {
      if (now < e.frame) continue;
      e.fired = true;
      onEvent(e, true);
    } else if (!e.released && now >= e.frame + e.hold) {
      e.released = true;
      onEvent(e, false);
    }
    if (e.released) continue;
    st.buttons |= e.mask;
    for (int i = 0; i < 4; ++i)
      if (e.axisSet & (1u << i)) st.axis[i] = e.axis[i];
  }
  return st;
}

inline PadScriptState padScriptAdvance(std::vector<PadScriptEntry> &entries, uint64_t now)
{
  return padScriptAdvance(entries, now, [](const PadScriptEntry &, bool) {});
}

} // namespace halogen::host
