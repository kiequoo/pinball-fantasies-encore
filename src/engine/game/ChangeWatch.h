#pragma once
// Tells whoever keeps the options and the best scores when either has changed, for both games: the table is asked
// each frame whether they moved from what was last handed on, and says so once (PlayableTable::optionsChanged).
#include <utility>

#include "game/Config.h"

namespace encore {

inline bool sameOptions(const Options& a, const Options& b) {
  return a.balls == b.balls && a.angle == b.angle && a.scrollSpeed == b.scrollSpeed && a.resolution == b.resolution &&
         a.noMusic == b.noMusic && a.mono == b.mono;
}

inline bool sameScores(const HighScores& a, const HighScores& b) {
  for (std::size_t i = 0; i < a.size(); ++i)
    if (a[i].score != b[i].score || a[i].name != b[i].name) return false;
  return true;
}

class ChangeWatch {
 public:
  /// What they are now, which is not a change.
  void begin(const Options& options, const HighScores& scores) {
    options_ = options;
    scores_ = scores;
  }
  /// One frame's look: what differs from what was last seen is a change, to be asked for once.
  void look(const Options& options, const HighScores& scores) {
    if (!sameOptions(options, options_)) {
      options_ = options;
      optionsChanged_ = true;
    }
    if (!sameScores(scores, scores_)) {
      scores_ = scores;
      scoresChanged_ = true;
    }
  }
  bool optionsChanged() { return std::exchange(optionsChanged_, false); }
  bool scoresChanged() { return std::exchange(scoresChanged_, false); }

 private:
  Options options_;
  HighScores scores_{};
  bool optionsChanged_ = false, scoresChanged_ = false;
};

}  // namespace encore
