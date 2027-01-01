#pragma once
#include <filesystem>
#include <vector>

namespace encore {

/// Pinball Illusions, played by our own engine in a window of its own: the table's start-up and then our own routines (src/engine/illusions), with no machine.
/// `folder` has ILLUSION.EXE in it. `cacheDir` is not used (the start-up takes a twentieth of a second).
int playIllusionsNative(const std::filesystem::path& folder, int table = 1, const std::filesystem::path& cacheDir = {});

/// What the original's start-up leaves of a table, made with no machine (src/engine/illusions/NativeStart): a snapshot of the program's memory and the card, for the
/// engine. Throws if the table does not start.
std::vector<unsigned char> illusionsSnapshot(const std::filesystem::path& folder, int table, const std::filesystem::path& cacheDir, int players = 1);

}  // namespace encore
