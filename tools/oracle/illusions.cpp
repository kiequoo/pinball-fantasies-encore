// encore-oracle-illusions: the referee for Pinball Illusions (docs/own-engine.md, docs/illusions.md). Runs ILLUSION.386 from the
// game's own ILLUSION.EXE in a machine of ours and says what it asks of it: every service call, with its registers.
//
//   encore-oracle-illusions <game folder> [instructions] [--png <file>] [--keys <frame>:<scancode>,...]     (the screen, when the run ends)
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
    for (int i = 2; i + 1 < argc; i++)
      if (!std::strcmp(argv[i], "--keys"))  // ticks and scancodes (hex, bit 7 set for a key going up), as the other referees take them
        for (const char* p = argv[i + 1]; *p;) {
          char* end = nullptr;
          const unsigned long tick = std::strtoul(p, &end, 10);
          if (*end != ':') break;
          const unsigned long code = std::strtoul(end + 1, &end, 16);
          machine.key(tick, static_cast<encore::u8>(code));
          p = *end == ',' ? end + 1 : end;
        }
    machine.run(argc > 2 && argv[2][0] != '-' ? std::strtoull(argv[2], nullptr, 10) : 10'000'000);
    machine.summary();
    if (std::getenv("ENCORE_WHERE")) {
      std::fprintf(stderr, "eflags %08x (IF %d) at %04x:%08x, pit armed %d\n", machine.cpu.eflags, (machine.cpu.eflags >> 9) & 1, machine.cpu.sel[1], machine.cpu.eip, 0);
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
        const auto pic = machine.picture();
        const int width = pic.width, height = pic.height;
        const auto& rgb = pic.rgb;
        encore::writeRgbPng(argv[i + 1], rgb.data(), width, height);
      }
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }
}
