#pragma once
// Where the screen looks on a table taller than it: this version's own following of the ball, the same for
// every size of screen and for both games (the originals scroll by their own routines, for their one size;
// that is left to each game's rules). What differs is what each game wants followed, which it works out and
// hands in as a row.
#include <algorithm>
#include <optional>

#include "engine/Values.h"
#include "engine/view/TableScreen.h"
#include "game/Config.h"

namespace encore {

struct ViewCamera {
  i16 raw = 0;              ///< the first row shown, in sixteenths
  u16 pos = 0;              ///< and whole
  std::optional<int> said;  ///< a place the table said to look at instead of the ball (Fantasies' tables do)
  bool up = true;           ///< which way the screen drifts while nobody plays

  /// The whole table is on the screen at once, which then never scrolls (Full and Tall).
  static bool wholeTable(const Options& o) { return o.resolution == Resolution::Full || o.resolution == Resolution::Tall; }

  /// The screen: this many rows, the display's among them. `tableRows` is the table's height; `sideways`: the
  /// display stands beside the table, so a scrolling screen shows that many more of its rows.
  static int screenHeight(const Options& o, int tableRows, bool sideways) {
    return wholeTable(o) ? tableRows + TableScreen::kDisplayRows
                         : TableScreen::height(o.resolution == Resolution::High) + (sideways ? TableScreen::kDisplayRows : 0);
  }

  /// How far down the screen the ball is kept.
  static int lead(const Options& o) { return o.resolution == Resolution::Normal ? 75 : o.resolution == Resolution::High ? 130 : 0; }

  /// The last row the screen can start at, when it shows `viewRows` of a table `tableRows` high.
  static int top(int tableRows, int viewRows) { return tableRows - viewRows; }

  /// Looks at this row at once.
  void set(int row) {
    pos = static_cast<u16>(row);
    raw = static_cast<i16>(row << 4);
  }

  /// Moved by hand while paused (the arrow keys), four rows a frame.
  void byHand(bool upKey, bool downKey, int top) {
    if (top > 0 && upKey != downKey) set(std::clamp(static_cast<int>(pos) + (downKey ? 4 : 0) - (upKey ? 4 : 0), 0, top));
  }

  /// Drifts up and down the table while nobody plays, a row a frame.
  void drift(int top) {
    if (top <= 0) {
      pos = 0;
      return;
    }
    if (pos == 0) up = false;
    else if (pos >= top) up = true;
    set(up ? pos - 1 : pos + 1);
  }

  /// Follows `target` (a row, kept within the table), so far each frame as the scrolling option has it, and
  /// never so far behind that the ball is off the screen.
  void follow(int target, int top, const Options& o) {
    if (top <= 0) {
      pos = 0;
      return;
    }
    const int lead = ViewCamera::lead(o);
    const i16 speed = o.scrollSpeed == ScrollSpeed::Hard ? 20 : o.scrollSpeed == ScrollSpeed::Medium ? 11 : 9;
    i16 delta = static_cast<i16>(target - (raw >> 4));
    raw = static_cast<i16>(raw + ((delta * speed) >> 2));
    delta = static_cast<i16>(target - (raw >> 4));
    if (delta <= -lead) raw = static_cast<i16>(raw + ((delta + lead) << 4));
    else if (delta >= lead + 40) raw = static_cast<i16>(raw + ((delta - lead - 40) << 4));
    pos = static_cast<u16>(std::max(raw >> 4, 0));
  }
};

}  // namespace encore
