// Reference host: boots the halogen core and writes every presented frame as a
// PNG with PS2Recomp's CPU GS backend behind it. No window, no GPU API - this
// is the host a new platform is measured against.

#include "halogen_padscript.h"
#include "halogen_platform.h"
#include "halogen_png.h"

#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <chrono>
#include <thread>
#include <vector>
#include "halogen_game_module.h"

namespace {

struct RefHost
{
  std::filesystem::path outDir;
  // Optional inclusive present-number window to write (PNGs are ~200 KB each).
  uint64_t frameLo = 0, frameHi = ~0ull;
  std::vector<halogen::host::PadScriptEntry> padScript;
  halogen::host::PadScriptState padHeld;
  uint64_t presented = 0;
  uint64_t written = 0;

  // Hold each scripted entry for its hold (default 40 presents), first visible at its frame.
  void applyPad(uint64_t frame) { padHeld = halogen::host::padScriptAdvance(padScript, frame + 1); }
};

void onPresent(void *user, const uint8_t *rgba, uint32_t w, uint32_t h, uint64_t frame)
{
  auto *host = static_cast<RefHost *>(user);
  host->applyPad(frame);
  if (frame < host->frameLo || frame > host->frameHi)
    return;
  // Same stamp convention as halogen-render's dumps: frame_NNNNNN_H.png.
  char name[32];
  std::snprintf(name, sizeof(name), "frame_%06llu_H.png",
                static_cast<unsigned long long>(frame));
  std::filesystem::path path = host->outDir / name;
  if (halogen::host::writePng(path.string(), rgba, w, h))
    ++host->written;
}

void onLog(void *user, const char *msg)
{
  (void)user;
  std::cerr << msg << std::endl;
}

void usage(const char *prog)
{
  std::cerr << "Usage: " << prog << " ELF [--cd-root DIR] [--mc-root DIR]\n"
            << "              [--max-frames N] [--out DIR] [--pad-script SPEC]\n"
            << "              [--load-save CARD:SLOT]  boot into slot 0-3 of folder card CARD\n"
            << "HALOGEN_FPLOG=1 logs engine frames per second every 5 s.\n";
}

} // namespace

int main(int argc, char **argv)
{
#if defined(PS2X_GAME_MODULE_HOST)
  if (!halogenLoadGameModule(argv[0]))
    return 1;
#endif
  std::string elf, cdRoot, mcRoot, outDir, padSpec, framesSpec, loadSave;
  int fps = 30;
  uint64_t maxFrames = 0;
  for (int i = 1; i < argc; ++i)
  {
    const std::string a = argv[i];
    auto next = [&](void) -> const char * { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--cd-root") cdRoot = next();
    else if (a == "--mc-root") mcRoot = next();
    else if (a == "--out") outDir = next();
    else if (a == "--pad-script") padSpec = next();
    else if (a == "--frames") framesSpec = next();
    else if (a == "--load-save") loadSave = next();
    else if (a == "--fps") fps = std::atoi(next());
    else if (a == "--max-frames") maxFrames = std::strtoull(next(), nullptr, 10);
    else if (a == "--help" || a == "-h") { usage(argv[0]); return 0; }
    else if (!a.empty() && a[0] == '-') { usage(argv[0]); return 1; }
    else elf = a;
  }
  if (elf.empty() || outDir.empty())
  {
    usage(argv[0]);
    return 1;
  }
  std::filesystem::create_directories(outDir);

  RefHost host;
  host.outDir = outDir;
  if (!framesSpec.empty())
  {
    const auto dash = framesSpec.find('-');
    if (dash == std::string::npos)
    {
      std::cerr << "bad --frames" << std::endl;
      return 1;
    }
    host.frameLo = std::strtoull(framesSpec.substr(0, dash).c_str(), nullptr, 10);
    host.frameHi = std::strtoull(framesSpec.substr(dash + 1).c_str(), nullptr, 10);
  }
  if (!padSpec.empty() && !halogen::host::parsePadScript(padSpec, host.padScript))
  {
    std::cerr << "bad --pad-script" << std::endl;
    return 1;
  }

  halogen_core_config cfg{};
  cfg.elf_path = elf.c_str();
  cfg.cd_root = cdRoot.empty() ? nullptr : cdRoot.c_str();
  cfg.mc_root = mcRoot.empty() ? nullptr : mcRoot.c_str();
  cfg.max_frames = maxFrames;
  cfg.width = 640;
  cfg.height = 448;
  std::string loadSaveCard;
  if (!loadSave.empty())
  {
    const size_t c = loadSave.rfind(':');
    if (c == std::string::npos || c == 0 || c + 2 != loadSave.size())
    {
      std::cerr << "bad --load-save: expected CARD:SLOT" << std::endl;
      return 1;
    }
    loadSaveCard = loadSave.substr(0, c);
    cfg.load_save_card = loadSaveCard.c_str();
    cfg.load_save_slot = loadSave[c + 1] - '0';
  }

  halogen_host_ops ops{};
  ops.present = &onPresent;
  ops.log = &onLog;

  halogen_core *core = halogen_core_create(&cfg, &ops, &host);
  if (!core)
  {
    std::cerr << "halogen_core_create failed" << std::endl;
    return 1;
  }

  // Pacing: the core does no presentation of its own, so an unpaced host runs
  // ~900 presents/s and its frame stamps race far ahead of the guest. Hosts own
  // pacing; the default matches the ~30 fps halogen-render's EGL loop achieved.
  const uint64_t frameNs = fps > 0 ? 1000000000ull / fps : 0;
  auto frameStart = std::chrono::steady_clock::now();
  halogen_pad_state pad{};
  uint64_t steps = 0;
  const bool fplog = std::getenv("HALOGEN_FPLOG") != nullptr;
  const auto t0 = std::chrono::steady_clock::now();
  auto lastLog = t0;
  uint64_t lastEf = 0, lastPresents = 0;
  while (halogen_core_step(core, &pad, steps * frameNs) == 0)
  {
    pad.buttons = host.padHeld.buttons;
    pad.lx = host.padHeld.axis[0] ? host.padHeld.axis[0] : 1; // the core reads 0 as centre
    pad.ly = host.padHeld.axis[1] ? host.padHeld.axis[1] : 1;
    pad.rx = host.padHeld.axis[2] ? host.padHeld.axis[2] : 1;
    pad.ry = host.padHeld.axis[3] ? host.padHeld.axis[3] : 1;
    ++steps;
    if (fplog && std::chrono::steady_clock::now() - lastLog >= std::chrono::seconds(5))
    {
      const auto now = std::chrono::steady_clock::now();
      const double dt = std::chrono::duration<double>(now - lastLog).count();
      const uint64_t ef = halogen_core_engine_frames(core), pr = halogen_core_frame_count(core);
      std::cerr << "[reference-host] fplog t=" << std::chrono::duration<double>(now - t0).count()
                << " present=" << pr << " ef=" << ef << " efps=" << (ef - lastEf) / dt
                << " pps=" << (pr - lastPresents) / dt << std::endl;
      lastLog = now;
      lastEf = ef;
      lastPresents = pr;
    }
    if (maxFrames && halogen_core_frame_count(core) >= maxFrames)
      break;
    if (frameNs)
    {
      frameStart += std::chrono::nanoseconds(frameNs);
      const auto now = std::chrono::steady_clock::now();
      if (now < frameStart)
        std::this_thread::sleep_until(frameStart);
      else
        frameStart = now; // fell behind: do not bank the debt
    }
  }
  std::cerr << "[reference-host] presents=" << halogen_core_frame_count(core)
            << " written=" << host.written << " error=" << halogen_core_error(core)
            << std::endl;
  halogen_core_destroy(core);
  return 0;
}
