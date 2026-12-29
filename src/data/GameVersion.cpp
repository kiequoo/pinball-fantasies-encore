#include "data/GameVersion.h"

#include <optional>

#include "core/File.h"
#include "core/Sha256.h"
#include "data/Releases.h"

namespace encore {

std::vector<std::string> unsupportedGameFiles(const std::filesystem::path& dir) {
  // The releases of Pinball Fantasies the engine plays, as the table of releases has them
  // (data/Releases.cpp): the folder has to be wholly one of them. If it is none, the files named
  // are those of the first (GOG's) release, or of the closest one.
  std::vector<std::string> closest;
  bool first = true;
  for (const Release& release : knownReleases()) {
    if (std::string(release.game) != "Fantasies" || release.status != Status::Playable) continue;
    std::vector<std::string> bad;
    for (const ReleaseFile& f : release.files) {
      if (!f.checked) continue;
      const auto path = file::findCaseInsensitive(dir, f.path);
      const auto bytes = path ? file::readAll(*path) : std::nullopt;
      if (!bytes || sha256Hex(*bytes) != f.sha256) bad.emplace_back(f.path);
    }
    if (bad.empty()) return bad;
    if (first || bad.size() < closest.size()) closest = std::move(bad);
    first = false;
  }
  return closest;
}

}  // namespace encore
