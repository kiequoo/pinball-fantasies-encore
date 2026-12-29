#pragma once
// Says what a pile of files is, by their contents: which releases of the games (data/Releases.h)
// are in a folder, a zip, a disc image or a GOG installer, and for something that is not quite
// one, which it is closest to and what is wrong.
//
// A source is looked into as far as it goes. A folder is searched all through; any file in it that
// is a disc image or a zip (whatever its name) is opened and its files looked at too, and so on,
// so that GOG's installer (a script with a zip on the end, holding a disc image), the folder it
// installs (with the disc image in it) and a plain folder of game files are all the same to it.
// Nothing is run and nothing is written.
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/Types.h"
#include "data/Releases.h"

namespace encore {

/// A release found whole, with its files under the names the game keeps them by.
struct ReleaseFound {
  const Release* release = nullptr;
  std::map<std::string, Bytes> files;  ///< `ReleaseFile::path` -> contents
};

struct ScanResult {
  std::vector<ReleaseFound> found;
  /// When nothing was found whole: the release most of whose files were found, and what is
  /// wrong with it. Empty when no file of any release was.
  std::string closest;
  std::vector<std::string> missing;    ///< its files that were not found
  std::vector<std::string> differing;  ///< of those, the ones a file of the same name was found for
  /// Said when it matters: a kind of file this reader cannot open, a path that cannot be read.
  std::vector<std::string> notes;
};

class Scanner {
 public:
  explicit Scanner(const std::vector<Release>& releases = knownReleases());

  /// A folder, or a file: a zip, a GOG installer script, a disc image or a game file.
  void addPath(const std::filesystem::path& path);
  /// A file already in memory, called `path` (inside whatever held it, joined with '/').
  void addFile(const std::string& path, ByteView data);

  ScanResult result() const;

 private:
  struct Candidate {
    std::string folder;
    Bytes data;
  };
  void addFolder(const std::filesystem::path& dir, int depth);
  void addDiskFile(const std::filesystem::path& file);
  void open(const std::string& path, ByteView data, int depth);

  const std::vector<Release>& releases_;
  std::set<std::size_t> sizes_;          ///< the size of every checked file of every release
  std::set<std::string> byNameOnly_;     ///< the names (lowercase) of the files no contents check
  std::map<std::string, Candidate> byHash_;                 ///< files of a known hash, and where each was
  std::map<std::string, std::vector<Candidate>> byName_;    ///< files looked for by name (lowercase)
  std::map<std::string, bool> namesSeen_;                   ///< the names of release files met (lowercase)
  std::vector<std::string> notes_;
  u64 readSoFar_ = 0;  ///< bytes read whole from disk so far, against a budget (Scanner.cpp)
  void note(const std::string& text);
};

}  // namespace encore
