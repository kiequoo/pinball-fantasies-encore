#include "data/Scanner.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <system_error>

#include "core/CdImage.h"
#include "core/File.h"
#include "core/Sha256.h"
#include "core/Zip.h"

namespace encore {
namespace {

constexpr int kMaxDepth = 4;          ///< an installer holding a disc holding a zip is three
constexpr int kMaxFolderDepth = 8;
constexpr std::size_t kSniff = 16 * 2352 + 32;  ///< enough of a file to see whether it is a disc

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string baseName(const std::string& path) {
  const auto slash = path.find_last_of('/');
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string folderOf(const std::string& path) {
  const auto slash = path.find_last_of('/');
  return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

bool endsWith(const std::string& s, const char* tail) {
  const std::string t = lower(s), e = tail;
  return t.size() >= e.size() && t.compare(t.size() - e.size(), e.size(), e) == 0;
}

/// A name that says a file holds other files: the only thing a name is used for in looking
/// *into* an archive, where a file's size cannot say. (A file on disk is looked at instead.)
bool namedAsContainer(const std::string& name) {
  return endsWith(name, ".gog") || endsWith(name, ".iso") || endsWith(name, ".zip") || endsWith(name, ".img") ||
         endsWith(name, ".bin");
}

bool namedAsArchive(const std::string& name) { return endsWith(name, ".zip") || endsWith(name, ".sh"); }

bool looksLikeZip(ByteView data) {
  return data.size() > 4 && data[0] == 'P' && data[1] == 'K' && data[2] == 3 && data[3] == 4;
}

/// What is read into memory whole, so that a scan of a folder of other things (somebody's
/// downloads, a collection of disc images) cannot use all of it. An installer of one of these games
/// is some hundred MB; a file past the first is looked at no further, and the scan stops reading
/// when the second is used up.
constexpr u64 kLargestFile = 512ull << 20;
constexpr u64 kBudget = 2048ull << 20;
constexpr std::size_t kMostNotes = 12;

/// Big enough to be an installer or an archive, not a script that happens to be called .sh.
constexpr std::size_t kLeastArchive = 1u << 20;

}  // namespace

Scanner::Scanner(const std::vector<Release>& releases) : releases_(releases) {
  for (const Release& r : releases_)
    for (const ReleaseFile& f : r.files) {
      if (f.checked) sizes_.insert(f.size);
      else byNameOnly_.insert(lower(baseName(f.path)));
    }
}

void Scanner::addFile(const std::string& path, ByteView data) { open(path, data, 0); }

void Scanner::open(const std::string& path, ByteView data, int depth) {
  // Whether it is one of the files looked for: by its contents or, for those no contents check
  // can be made of (INTRO.MOD differs between copies of the 1994 game), by its name.
  const std::string name = lower(baseName(path));
  for (const Release& r : releases_)
    for (const ReleaseFile& f : r.files)
      if (lower(baseName(f.path)) == name) namesSeen_[name] = true;
  if (byNameOnly_.count(name)) byName_[name].push_back({folderOf(path), Bytes(data.begin(), data.end())});
  if (sizes_.count(data.size())) {
    const std::string sum = sha256Hex(data);
    for (const Release& r : releases_)
      for (const ReleaseFile& f : r.files)
        if (f.checked && f.size == data.size() && sum == f.sha256) {
          byHash_[sum] = {folderOf(path), Bytes(data.begin(), data.end())};
          return;
        }
  }

  // Or it holds files: a disc image, or a zip (an installer script has one on its end).
  if (depth >= kMaxDepth) return;
  // Which of its files are worth copying out: those of a size some release's file has, those
  // looked for by name, and those that may hold others. (An installer is mostly music, which is
  // never looked at.)
  const auto wanted = [&](const std::string& inner, std::size_t size) {
    return sizes_.count(size) != 0 || byNameOnly_.count(lower(baseName(inner))) != 0 || namedAsContainer(inner);
  };
  std::vector<ZipEntry> inside;
  if (isCdImage(data)) inside = readCdImage(data, wanted);
  else if (isZip(data)) inside = readZip(data, wanted);
  for (const ZipEntry& e : inside) {
    if (!file::safeRelativePath(e.name)) continue;
    open(path + "/" + e.name, e.data, depth + 1);
  }
}

void Scanner::addDiskFile(const std::filesystem::path& file) {
  std::error_code ec;
  const auto size = std::filesystem::file_size(file, ec);
  if (ec) return;
  const std::string name = file.generic_string();

  // Worth reading whole: a size some file of some release has, a file looked for by name, a
  // script or zip that may hold them, or a disc image (seen by its first sectors, whatever it
  // is called).
  const std::string base = lower(file.filename().string());
  bool read = sizes_.count(size) != 0 || byNameOnly_.count(base) != 0 || (namedAsArchive(name) && size >= kLeastArchive);
  if (!read && size >= kSniff) {
    std::ifstream in(file, std::ios::binary);
    Bytes head(kSniff);
    in.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(head.size()));
    head.resize(static_cast<std::size_t>(in.gcount()));
    read = isCdImage(head) || looksLikeZip(head);
  }
  if (!read) return;
  if (size > kLargestFile) {
    note(name + ": too big to look into (" + std::to_string(size >> 20) + " MB); skipped");
    return;
  }
  if (readSoFar_ + size > kBudget) {
    note(name + ": skipped, as the scan has read as much as it is to");
    return;
  }
  readSoFar_ += size;
  const auto bytes = file::readAll(file);
  if (!bytes) {
    note(name + ": cannot be read");
    return;
  }
  open(name, *bytes, 0);
}

void Scanner::note(const std::string& text) {
  if (notes_.size() < kMostNotes) notes_.push_back(text);
  else if (notes_.size() == kMostNotes) notes_.push_back("... and more");
}

void Scanner::addFolder(const std::filesystem::path& dir, int depth) {
  if (depth > kMaxFolderDepth) return;
  std::error_code ec;
  std::vector<std::filesystem::path> entries;
  for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) entries.push_back(it->path());
  std::sort(entries.begin(), entries.end());
  for (const auto& p : entries) {
    std::error_code e2;
    if (std::filesystem::is_symlink(p, e2)) continue;  // (nothing is followed out of the folder)
    if (std::filesystem::is_directory(p, e2)) addFolder(p, depth + 1);
    else if (std::filesystem::is_regular_file(p, e2)) addDiskFile(p);
  }
}

void Scanner::addPath(const std::filesystem::path& path) {
  std::error_code ec;
  if (std::filesystem::is_directory(path, ec)) {
    addFolder(path, 0);
    return;
  }
  if (!std::filesystem::exists(path, ec)) {
    note(path.generic_string() + ": not found");
    return;
  }
  // Named by the player, so read whatever it is, up to what is read whole.
  if (const auto size = std::filesystem::file_size(path, ec); !ec && size > kLargestFile) {
    note(path.generic_string() + ": too big to look into (" + std::to_string(size >> 20) + " MB)");
    return;
  }
  const auto bytes = file::readAll(path);
  if (!bytes) {
    note(path.generic_string() + ": cannot be read");
    return;
  }
  open(path.generic_string(), *bytes, 0);
  if (endsWith(path.generic_string(), ".exe"))
    note(path.filename().string() +
                     ": a Windows installer is not opened yet; use GOG's Linux installer (.sh) or the folder the game was installed to");
}

ScanResult Scanner::result() const {
  ScanResult out;
  out.notes = notes_;

  struct Tally {
    const Release* release;
    std::map<std::string, Bytes> files;
    std::vector<std::string> missing, differing;
  };
  std::vector<Tally> tallies;
  for (const Release& r : releases_) {
    Tally t{&r, {}, {}, {}};
    // The files of a known hash first; those known only by name are then the ones in the folder
    // the first of those was in (a Dreams folder has an INTRO.MOD of its own, and so do other games).
    std::string beside;
    bool any = false;
    for (const ReleaseFile& f : r.files) {
      if (!f.checked) continue;
      if (const auto it = byHash_.find(f.sha256); it != byHash_.end()) {
        t.files[f.path] = it->second.data;
        if (!any) beside = it->second.folder;
        any = true;
      }
    }
    for (const ReleaseFile& f : r.files) {
      if (f.checked || !any) continue;
      const auto it = byName_.find(lower(baseName(f.path)));
      if (it == byName_.end()) continue;
      for (const Candidate& c : it->second)
        if (c.folder == beside) {
          t.files[f.path] = c.data;
          break;
        }
    }
    for (const ReleaseFile& f : r.files) {
      if (t.files.count(f.path)) continue;
      t.missing.push_back(f.path);
      if (namesSeen_.count(lower(baseName(f.path)))) t.differing.push_back(f.path);
    }
    tallies.push_back(std::move(t));
  }

  const Tally* best = nullptr;
  for (const Tally& t : tallies) {
    if (t.missing.empty()) {
      out.found.push_back({t.release, t.files});
      continue;
    }
    if (t.files.empty()) continue;
    if (!best || t.files.size() * best->release->files.size() > best->files.size() * t.release->files.size()) best = &t;
  }
  if (out.found.empty() && best) {
    out.closest = best->release->title;
    out.missing = best->missing;
    out.differing = best->differing;
  }
  return out;
}

}  // namespace encore
