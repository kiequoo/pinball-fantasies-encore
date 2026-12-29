#pragma once
// Taking the player's own copy of a game into the folder the game reads it from, from wherever
// it is: a folder, a zip, a disc image, or GOG's installer or the folder it installed (data/Scanner.h).
// What is copied is only what a release's table lists, checked by its contents on the way in and
// again after it is written; a release that is known but not played yet is named and left alone.
#include <filesystem>
#include <string>
#include <vector>

#include "data/Releases.h"

namespace encore {

/// What came of one release found in what was given, in a word for a screen.
enum class ImportOutcome : unsigned char { Imported, AlreadyThere, FolderTaken, NotPlayable, WriteFailed };

struct ImportLine {
  std::string title;
  ImportOutcome outcome = ImportOutcome::Imported;
};

struct ImportResult {
  bool imported = false;  ///< a playable release was written (or was there already, whole)
  bool changed = false;   ///< something new was written: the game's menu is to be made again
  std::string message;    ///< for the player, in plain words, several lines
  std::vector<ImportLine> lines;  ///< one for each release found, short, for the import screen
  std::string closest;    ///< when nothing was found whole: the release it looks like, if any
};

/// Imports what `source` holds into `prefs` (the game's own folder: FANTASY and DREAMS go in it).
/// A folder that already holds something else of the same game is left as it is, and said so.
///
/// `releases` is the table to know them by: the game's own, unless a test brings another.
ImportResult importGame(const std::filesystem::path& source, const std::filesystem::path& prefs,
                        const std::vector<Release>& releases = knownReleases());

}  // namespace encore
