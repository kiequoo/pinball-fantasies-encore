#include "data/Library.h"

#include "core/File.h"
#include "core/Log.h"

namespace encore {

std::optional<std::filesystem::path> findDreams(const std::optional<std::filesystem::path>& explicitDir,
                                                const std::filesystem::path& fantasiesDir,
                                                const std::filesystem::path& preferences) {
  if (explicitDir) return explicitDir;
  std::optional<std::filesystem::path> dir;
  if (!fantasiesDir.empty()) dir = file::findCaseInsensitive(fantasiesDir.parent_path(), "DREAMS");
  // (where an import puts it, if the original game is kept somewhere else with --data)
  if (!dir || !file::findCaseInsensitive(*dir, "PD.EXE")) dir = file::findCaseInsensitive(preferences, "DREAMS");
  if (dir && file::findCaseInsensitive(*dir, "PD.EXE")) return dir;
  return std::nullopt;
}

std::optional<std::filesystem::path> findDreams2(const std::filesystem::path& fantasiesDir, const std::filesystem::path& preferences) {
  std::optional<std::filesystem::path> dir;
  if (!fantasiesDir.empty()) dir = file::findCaseInsensitive(fantasiesDir.parent_path(), "DREAMS2");
  if (!dir || !file::findCaseInsensitive(*dir, "PD2.EXE")) dir = file::findCaseInsensitive(preferences, "DREAMS2");
  if (dir && file::findCaseInsensitive(*dir, "PD2.EXE")) return dir;
  return std::nullopt;
}

std::optional<std::filesystem::path> findIllusions(const std::filesystem::path& preferences) {
  const auto dir = file::findCaseInsensitive(preferences, "ILLUSIONS");
  if (dir && file::findCaseInsensitive(*dir, "ILLUSION.EXE")) return dir;
  return std::nullopt;
}

Library scanLibrary(const std::optional<std::filesystem::path>& fantasiesDir,
                    const std::optional<std::filesystem::path>& dreamsDir, const std::filesystem::path& preferences) {
  Library library;
  if (fantasiesDir) {
    try {
      library.fantasies = GameFiles::fromDirectory(*fantasiesDir);
    } catch (const std::exception& e) {
      log::error(std::string("Pinball Fantasies is left out: ") + e.what());
    }
  }
  library.dreams = findDreams(dreamsDir, library.fantasies ? library.fantasies->directory : std::filesystem::path(), preferences);
  library.dreams2 = findDreams2(library.fantasies ? library.fantasies->directory : std::filesystem::path(), preferences);
  library.illusions = findIllusions(preferences);
  return library;
}

}  // namespace encore
