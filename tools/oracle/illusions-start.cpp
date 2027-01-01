// The native start-up of a Pinball Illusions table (src/engine/illusions/NativeStart), written to a file: encore-illusions-start <game folder> <table> <out> [players].
// ENCORE_NATIVE_STOP=<hex entry> stops it at a stage (a39c, b048, b928), for comparing with the machine's snapshot at that point.
#include <cstdio>
#include <cstdlib>
#include <exception>

#include "data/PmaxLibrary.h"
#include "engine/illusions/NativeStart.h"

int main(int argc, char** argv) {
  if (argc < 4) { std::fprintf(stderr, "usage: encore-illusions-start <game folder> <table> <out> [players]\n"); return 2; }
  try {
    auto lib = encore::PmaxLibrary::open(argv[1]);
    if (!lib) { std::fprintf(stderr, "no library\n"); return 1; }
    const auto bytes = encore::illusions::nativeSnapshot(*lib, std::atoi(argv[2]), argc > 4 ? std::atoi(argv[4]) : 1);
    std::FILE* f = std::fopen(argv[3], "wb");
    std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
    std::fprintf(stderr, "%zu bytes\n", bytes.size());
  } catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
