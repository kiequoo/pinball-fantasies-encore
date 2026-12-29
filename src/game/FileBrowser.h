#pragma once
// A folder to look through for the player's copy of a game, with no window and no windowing
// library in it: the list of what is there, a cursor, and where to start from. The import screen
// (game/App.cpp) draws it in the game's own letters, so that it is the same with the keyboard as
// with a controller, which a system's file chooser is not.
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace encore {

/// A place to start looking from.
struct Place {
  std::string label;  ///< as the screen shows it, in capitals
  std::filesystem::path path;
};

/// The places worth starting from that there are on this computer: the folder looked in last
/// (`last`, if it is still there), the home folder, `downloads`, where GOG keeps what it installs,
/// the discs and drives that are in, and `own`, the folder the game reads its files from.
/// None is given twice.
std::vector<Place> importPlaces(const std::filesystem::path& last, const std::filesystem::path& downloads,
                                const std::filesystem::path& own);

/// Text as the intro's letters can show it: capitals, digits and . : - > ?. Letters are made
/// capitals, a folder's separator becomes >, a space stays and anything else (or a run of bytes of
/// one letter outside ASCII) is a single ?.
std::string displayText(std::string_view text);
/// `text` in at most `width` letters: what does not fit is cut and replaced by "..", from the
/// front (`keepEnd`: what a path or a file's extension ends with is what matters) or the end.
std::string fitText(const std::string& text, std::size_t width, bool keepEnd);

/// Whether a file of this name could be a source of a game: a zip, an installer, a disc image.
/// (A folder of loose files is imported with IMPORT THIS FOLDER.)
bool couldHoldAGame(const std::filesystem::path& file);

class FileBrowser {
 public:
  enum class RowKind { ImportHere, Up, Folder, File };
  struct Row {
    RowKind kind;
    std::string name;  ///< the file's or folder's own name (empty for the first two)
  };
  /// What taking the row under the cursor came to.
  struct Taken {
    enum class Kind { Nothing, Opened, Import } kind = Kind::Nothing;
    std::filesystem::path path;  ///< for Import: the folder or file to import
  };

  /// Opens `folder`, which is also as far up as `back()` goes.
  explicit FileBrowser(std::filesystem::path folder);

  const std::filesystem::path& folder() const { return folder_; }
  /// False when the folder could not be read; the rows are then only those two.
  bool readable() const { return readable_; }
  const std::vector<Row>& rows() const { return rows_; }
  std::size_t cursor() const { return cursor_; }

  /// The cursor `by` rows on, round the ends.
  void move(int by);
  /// A screenful of `visible` rows on (or back), stopping at the ends.
  void page(int direction, std::size_t visible);
  /// The first row to draw, with `visible` rows to draw, so that the cursor is among them.
  std::size_t firstRow(std::size_t visible);

  Taken take();
  /// One folder up, the cursor on the one just left; false at the top of the place it started from.
  bool back();

 private:
  void open(const std::filesystem::path& folder, const std::string& select = {});
  std::filesystem::path top_, folder_;
  bool readable_ = true;
  std::vector<Row> rows_;
  std::size_t cursor_ = 0, scroll_ = 0;
};

}  // namespace encore
