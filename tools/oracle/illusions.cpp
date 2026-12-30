// encore-oracle-illusions: the referee for Pinball Illusions (docs/own-engine.md, docs/illusions.md). Runs ILLUSION.386 from the
// game's own ILLUSION.EXE in a machine of ours and says what it asks of it: every service call, with its registers.
//
//   encore-oracle-illusions <game folder> [instructions] [--png <file>]     (the screen, when the run ends)
#include <cstdio>
#include <cstdlib>

#include <cstring>
#include <vector>

#include "IllusionsMachine.h"
#include "core/Png.h"

int main(int argc, char** argv) {
  if (argc < 2) {
    std::puts("usage: encore-oracle-illusions <game folder, with ILLUSION.EXE> [instructions]");
    return 2;
  }
  try {
    oracle32::IllusionsMachine machine(argv[1], {});
    machine.load();
    machine.run(argc > 2 && argv[2][0] != '-' ? std::strtoull(argv[2], nullptr, 10) : 10'000'000);
    if (std::getenv("ENCORE_WHERE")) {
      std::fprintf(stderr, "crtc:");
      for (int i = 0; i < 0x19; i++) std::fprintf(stderr, " %02x", machine.vga.crtc[i]);
      std::fprintf(stderr, "\nseq:");
      for (int i = 0; i < 5; i++) std::fprintf(stderr, " %02x", machine.vga.seq[i]);
      std::fprintf(stderr, "\ngc:");
      for (int i = 0; i < 9; i++) std::fprintf(stderr, " %02x", machine.vga.gc[i]);
      std::fprintf(stderr, "\n");
    }
    for (int i = 2; i + 1 < argc; i++)
      if (!std::strcmp(argv[i], "--png")) {
        const int height = 400;
        const auto picture = machine.vga.picture(height);
        std::vector<encore::u8> rgb(static_cast<std::size_t>(320) * height * 3);
        for (std::size_t p = 0; p < picture.size() && p * 3 < rgb.size(); p++)
          for (int c = 0; c < 3; c++) rgb[p * 3 + static_cast<std::size_t>(c)] = static_cast<encore::u8>(machine.vga.dac[picture[p] * 3 + static_cast<std::size_t>(c)] * 255 / 63);
        encore::writeRgbPng(argv[i + 1], rgb.data(), 320, height);
      }
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }
}
