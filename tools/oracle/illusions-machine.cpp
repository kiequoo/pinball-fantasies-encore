// A Pinball Illusions table started by the original's program in the referee's machine (the reference the native start-up is checked against), written to a file:
// encore-illusions-machine <game folder> <table> <out> [players]. ENCORE_PLAYON=<frames> goes on playing with the flippers mashed (and ENCORE_DRIVERLOG=1 then prints
// what the game asks of the sound driver, ENCORE_CHECK / ENCORE_REPLACE as for the other referee tools).
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <vector>

namespace encore {
std::vector<unsigned char> illusionsSnapshotMachine(const std::filesystem::path& folder, int table, const std::filesystem::path& cacheDir, int players);
}

int main(int argc, char** argv) {
  if (argc < 4) { std::fprintf(stderr, "usage: encore-illusions-machine <game folder> <table> <out> [players]\n"); return 2; }
  try {
    const auto bytes = encore::illusionsSnapshotMachine(argv[1], std::atoi(argv[2]), {}, argc > 4 ? std::atoi(argv[4]) : 1);
    std::FILE* f = std::fopen(argv[3], "wb");
    std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
    std::fprintf(stderr, "%zu bytes\n", bytes.size());
  } catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
