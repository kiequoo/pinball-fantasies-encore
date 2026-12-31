#pragma once
#include <filesystem>
#include <vector>

namespace encore {

/// Pinball Illusions, played: the original's own program run by the machine of tools/oracle (a 386 with the pMAX extender's services,
/// a VGA and a Sound Blaster), in a window of its own. `folder` has ILLUSION.EXE in it. Returns when the window is closed or the
/// game quits (0), or 1 with a message on stderr if it cannot start. See docs/illusions.md.
/// `table` 1 to 4 opens that table at once (as the menu does), 0 leaves it to the game's own table menu.
int playIllusions(const std::filesystem::path& folder, int table = 0);

/// The same, played by our own engine: the machine runs the program's start-up once, to the first ball waiting at the plunger, and from there the
/// table is our own routines (src/engine/illusions) with no machine. What the start-up made is kept in `cacheDir` (made from the player's own files, never shipped).
int playIllusionsNative(const std::filesystem::path& folder, int table = 1, const std::filesystem::path& cacheDir = {});

/// What the original's start-up leaves of a table: the machine runs it (or the cache in `cacheDir` has it) to the first ball waiting at the plunger. A snapshot of
/// the program's memory and the card, for the engine (src/engine/illusions). Throws if the table does not start.
std::vector<unsigned char> illusionsSnapshot(const std::filesystem::path& folder, int table, const std::filesystem::path& cacheDir, int players = 1);

}  // namespace encore
