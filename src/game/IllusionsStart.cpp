// What the original's start-up leaves of a Pinball Illusions table, made with no machine: the program's image, a model of the DOS extender and our own routines run in
// the order the original's start-up runs them (src/engine/illusions/NativeStart, docs/illusions.md). It takes a twentieth of a second, so nothing is kept.
#include <filesystem>
#include <stdexcept>
#include <vector>

#include "data/PmaxLibrary.h"
#include "engine/illusions/NativeStart.h"
#include "game/IllusionsPlayer.h"

namespace encore {

std::vector<unsigned char> illusionsSnapshot(const std::filesystem::path& folder, int table, const std::filesystem::path&, int players) {
  if (players < 0 || players > 4) players = 1;  // (0: the start screen, where a game is asked for)
  if (table < 1 || table > 4) table = 1;
  auto library = PmaxLibrary::open(folder);
  if (!library) throw std::runtime_error("illusions: the game's library cannot be opened");
  return illusions::nativeSnapshot(*library, table, players);
}

}  // namespace encore
