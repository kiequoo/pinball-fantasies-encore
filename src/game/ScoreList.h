#pragma once
// The anthology's own long list of best scores, kept beside the DOS game's four (TABLEn.HI, Config.h).
// Ten a table, one list for the PC's physics and one for the Amiga's (they are different games, and
// comparing them is unfair); a game played with a cheat is in neither. Kept in scores.txt, plain text.
#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/Bcd.h"
#include "game/Config.h"

namespace encore {

struct ScoreEntry {
  Bcd score;
  std::array<u8, 3> name{' ', ' ', ' '};
  std::string date;  ///< "YYYY-MM-DD", or empty when it is not known (a score carried over from TABLEn.HI)
  bool operator==(const ScoreEntry&) const = default;
};

using ScoreList = std::vector<ScoreEntry>;

/// Scores kept in each list. A real table keeps a champion and four (as the original's do); ten is the places the dot matrix's side
/// panel tells the next score to beat for, and what the scores page shows at once.
constexpr std::size_t kScoreListSize = 10;

/// Puts a score in its place, after those equal to it (the older one is ahead, as in the table), and drops what falls
/// past the tenth. Returns its place (from 0), or -1 if it fell off or is nought.
int addScore(ScoreList& list, const ScoreEntry& entry);

/// A game's scores, one for each player, into the list. `names` are the initials each player typed (as many as the table asked
/// for, fewer or none; zeros are none), and a player with none is put down as "---". Returns how many were kept.
int addGameScores(ScoreList& list, const std::vector<Bcd>& scores, const std::vector<std::array<u8, 3>>& names, const std::string& date);

/// What a score has to beat to be kept: the tenth's, or nought while there are fewer than ten (a score of
/// nought is never kept).
Bcd scoreFloor(const ScoreList& list);

/// The lowest of the first `depth` scores that is still above `own`, and its place (1 the top); none once they are all passed.
struct Chase {
  Bcd score;
  int rank = 0;
};
std::optional<Chase> chaseScore(const ScoreList& list, const Bcd& own, int depth = static_cast<int>(kScoreListSize));

/// Every table's lists. Tables are numbered as `Config::highScores` is: Fantasies' four, Dreams' four, then Dreams 2's four.
class ScoreBook {
 public:
  static constexpr std::size_t kTables = 12;

  ScoreList& list(int table, bool amiga) { return (amiga ? amiga_ : pc_)[static_cast<std::size_t>(table)]; }
  const ScoreList& list(int table, bool amiga) const { return (amiga ? amiga_ : pc_)[static_cast<std::size_t>(table)]; }

  /// scores.txt in `dir`. Without one (the first run), each table's PC list begins as the four of its TABLEn.HI, and its Amiga
  /// list as the four the game is made with.
  static ScoreBook load(const std::filesystem::path& dir, const Config& config);
  void save(const std::filesystem::path& dir) const;

  /// The text of the file, and the book that text makes (what is not a line of a list is passed over).
  std::string toText() const;
  static ScoreBook fromText(std::string_view text);

 private:
  std::array<ScoreList, kTables> pc_, amiga_;
};

/// Today as "YYYY-MM-DD", in local time.
std::string today();

}  // namespace encore
