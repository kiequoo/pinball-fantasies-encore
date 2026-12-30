// encore-illusions-play <game folder>: Pinball Illusions' original program in a window (src/game/IllusionsPlayer.cpp), without the rest of the app.
#include <cstdio>

#include "game/IllusionsPlayer.h"

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: encore-illusions-play <folder with ILLUSION.EXE>\n");
    return 2;
  }
  return encore::playIllusions(argv[1]);
}
