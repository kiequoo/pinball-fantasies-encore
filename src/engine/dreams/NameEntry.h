#pragma once
// The three initials typed for a best score, and the place a score would take in the table.
#include <algorithm>
#include <array>
#include <string>

#include "core/Keys.h"
#include "engine/Values.h"
#include "game/Config.h"

namespace encore {

/// The place (from 0) a score takes among the best, or -1 if it takes none (a score of nought never does).
inline int bestRank(const HighScores& best, const Bcd& score) {
  if (score == Bcd{}) return -1;
  for (std::size_t i = 0; i < best.size(); ++i)
    if (score > best[i].score) return static_cast<int>(i);
  return -1;
}

class NameEntry {
 public:
  NameEntry() = default;
  NameEntry(int player, int rank) : player_(player), rank_(rank) {}

  /// A key typed: a letter or digit goes in, left takes the last back out, Enter ends it.
  void key(Key key) {
    if (key == Key::Enter) {
      done_ = true;
    } else if (key == Key::ArrowLeft) {
      if (at_ > 0) letters_[static_cast<std::size_t>(--at_)] = ' ';
    } else if (const u8 c = keyChar(key); c != 0 && at_ < 3) {
      letters_[static_cast<std::size_t>(at_++)] = c;
    }
  }
  /// What the display says at this frame: the player and the letters, the next one blinking or, when a letter is offered
  /// for it (`offered`, not 0), shown.
  std::string line(u32 frame, u8 offered) const {
    std::string text = "PLAYER " + std::to_string(player_ + 1) + "  NAME: ";
    for (int i = 0; i < 3; ++i) {
      char c = static_cast<char>(letters_[static_cast<std::size_t>(i)]);
      if (i == at_ && offered != 0) c = static_cast<char>(offered);
      else if (i == at_ && (frame / 20) % 2 == 0) c = '_';
      text += c;
    }
    return text;
  }
  int player() const { return player_; }
  int rank() const { return rank_; }
  bool done() const { return done_; }
  const std::array<u8, 3>& letters() const { return letters_; }

 private:
  int player_ = 0, rank_ = 0, at_ = 0;
  std::array<u8, 3> letters_{' ', ' ', ' '};
  bool done_ = false;
};

}  // namespace encore
