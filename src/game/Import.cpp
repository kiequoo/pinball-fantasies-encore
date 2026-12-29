#include "game/Import.h"

#include <system_error>

#include "core/File.h"
#include "core/Log.h"
#include "core/Sha256.h"
#include "data/Scanner.h"

namespace encore {
namespace {

/// Whether every file of the release that is checked by its contents is in `dir` and is the one.
bool holdsWhole(const std::filesystem::path& dir, const Release& r) {
  for (const ReleaseFile& f : r.files) {
    if (!f.checked) continue;
    const auto bytes = file::readAll(dir / f.path);
    if (!bytes || sha256Hex(*bytes) != f.sha256) return false;
  }
  return true;
}

/// Whether anything of the release's is already in `dir`, whatever it is.
bool holdsAny(const std::filesystem::path& dir, const Release& r) {
  std::error_code ec;
  for (const ReleaseFile& f : r.files)
    if (std::filesystem::exists(dir / f.path, ec)) return true;
  return false;
}

std::string list(const std::vector<std::string>& names) {
  std::string out;
  for (std::size_t i = 0; i < names.size(); ++i) out += (i ? ", " : "") + names[i];
  return out;
}

}  // namespace

ImportResult importGame(const std::filesystem::path& source, const std::filesystem::path& prefs,
                        const std::vector<Release>& releases) {
  ImportResult out;
  Scanner scanner(releases);
  scanner.addPath(source);
  const ScanResult scan = scanner.result();
  const std::string name = source.filename().empty() ? source.generic_string() : source.filename().string();

  if (scan.found.empty()) {
    out.closest = scan.closest;
    if (!scan.closest.empty()) {
      out.message = name + " looks like " + scan.closest + ", but not all of it is there or it is another version.\n";
      if (!scan.missing.empty()) out.message += "Missing or different: " + list(scan.missing) + ".\n";
      if (!scan.differing.empty()) out.message += "These are there with other contents: " + list(scan.differing) + ".\n";
    } else {
      out.message = "Nothing in " + name + " is a game this program knows.\n";
    }
    for (const auto& n : scan.notes) out.message += n + "\n";
    out.message += "See docs/game-files.md for the releases that can be read.";
    return out;
  }

  for (const ReleaseFound& found : scan.found) {
    const Release& r = *found.release;
    const std::string title = r.title;
    if (r.status != Status::Playable) {
      out.message += title + ": recognised, but it cannot be played yet; nothing was copied.\n";
      out.lines.push_back({title, ImportOutcome::NotPlayable});
      continue;
    }
    const std::filesystem::path dir = prefs / std::string(r.folder);
    if (holdsWhole(dir, r)) {
      out.imported = true;
      out.message += title + ": already in place (" + dir.string() + ").\n";
      out.lines.push_back({title, ImportOutcome::AlreadyThere});
      continue;
    }
    if (holdsAny(dir, r)) {
      out.message += title + ": " + dir.string() + " already holds other files of this game, so nothing was copied. Move that folder away to import this one.\n";
      out.lines.push_back({title, ImportOutcome::FolderTaken});
      continue;
    }
    bool ok = true;
    for (const auto& [path, data] : found.files) {
      std::error_code ec;
      if (!file::safeRelativePath(path) ||
          (std::filesystem::create_directories((dir / path).parent_path(), ec), ec) || !file::writeAll(dir / path, data)) {
        ok = false;
        break;
      }
    }
    // What was written is read back and checked, as the game will read it.
    if (ok && !holdsWhole(dir, r)) ok = false;
    if (!ok) {
      out.message += title + ": could not be written to " + dir.string() + ".\n";
      out.lines.push_back({title, ImportOutcome::WriteFailed});
      continue;
    }
    out.imported = out.changed = true;
    out.message += title + ": imported into " + dir.string() + ".\n";
    out.lines.push_back({title, ImportOutcome::Imported});
    log::info("imported " + title + " from " + source.generic_string());
  }
  for (const auto& n : scan.notes) out.message += n + "\n";
  return out;
}

}  // namespace encore
