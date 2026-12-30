// encore-oracle-illusions: the referee for Pinball Illusions (docs/own-engine.md, docs/illusions.md). Runs ILLUSION.386 from the
// game's own ILLUSION.EXE in a machine of ours and says what it asks of it: every service call, with its registers.
//
//   encore-oracle-illusions <game folder> [instructions]
#include <cstdio>
#include <cstdlib>

#include "IllusionsMachine.h"

int main(int argc, char** argv) {
  if (argc < 2) {
    std::puts("usage: encore-oracle-illusions <game folder, with ILLUSION.EXE> [instructions]");
    return 2;
  }
  try {
    oracle32::IllusionsMachine machine(argv[1], {});
    machine.load();
    machine.run(argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 10'000'000);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }
}
