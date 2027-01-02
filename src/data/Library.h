#pragma once
// What games the player has installed: the one place that answers "which games can be played",
// so that boot and the menu do not name a game. A game is installed when its folder holds a
// release the engine plays (data/GameVersion, data/Releases).
#include <filesystem>
#include <optional>

#include "data/GameFiles.h"

namespace encore {

enum class GameId : unsigned char { Fantasies, Dreams, Dreams2, Illusions };

struct Library {
  std::optional<GameFiles> fantasies;           ///< Pinball Fantasies' 1994 files (FANTASY)
  std::optional<std::filesystem::path> dreams;  ///< Pinball Dreams' folder (DREAMS)
  /// Pinball Dreams 2's folder (DREAMS2): a release of its own, found only when it was imported (from GOG's Pinball Dreams
  /// Deluxe), never made from Pinball Dreams' files.
  std::optional<std::filesystem::path> dreams2;
  /// Pinball Illusions' folder (ILLUSIONS, with ILLUSION.EXE): played by our own engine (engine/illusions).
  std::optional<std::filesystem::path> illusions;

  bool has(GameId game) const {
    return game == GameId::Fantasies ? fantasies.has_value()
           : game == GameId::Dreams    ? dreams.has_value()
           : game == GameId::Dreams2   ? dreams2.has_value()
                                       : illusions.has_value();
  }
  bool empty() const { return !fantasies && !dreams && !dreams2 && !illusions; }
};

/// Pinball Dreams' folder: `explicitDir` (--dreams) as given, else a DREAMS folder holding PD.EXE
/// beside `fantasiesDir` (when there is one) or in `preferences`, where an import puts it.
std::optional<std::filesystem::path> findDreams(const std::optional<std::filesystem::path>& explicitDir,
                                                const std::filesystem::path& fantasiesDir,
                                                const std::filesystem::path& preferences);

/// Pinball Dreams 2's folder: a DREAMS2 folder holding PD2.EXE beside `fantasiesDir` (when there is one) or in `preferences`.
std::optional<std::filesystem::path> findDreams2(const std::filesystem::path& fantasiesDir, const std::filesystem::path& preferences);

/// Pinball Illusions' folder: an ILLUSIONS folder holding ILLUSION.EXE in `preferences`.
std::optional<std::filesystem::path> findIllusions(const std::filesystem::path& preferences);

/// Every game found: Fantasies in `fantasiesDir` when it holds a release the engine plays (the
/// caller has looked: platform/DataLocator), Dreams by findDreams.
Library scanLibrary(const std::optional<std::filesystem::path>& fantasiesDir,
                    const std::optional<std::filesystem::path>& dreamsDir, const std::filesystem::path& preferences);

}  // namespace encore
