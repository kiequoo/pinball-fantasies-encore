#pragma once
// The menu a controller's pause opens: every setting the keyboard can change while paused (and
// the ones that only had a key, or none), then resume, giving up the game and leaving the table.
// It is drawn in the dots of the table's own display, floating over the table (gfx/Renderer.h).
// Nothing here knows of the windowing library: what is chosen is carried out by whoever owns it.
#include <string>
#include <vector>

#include "core/PadMap.h"
#include "core/Types.h"
#include "game/Config.h"
#include "game/DisplaySetting.h"
#include "gfx/DotBoard.h"

namespace encore {

enum class PauseItem : u8 {
  Resume, Angle, Scrolling, Resolution, Music, DotMatrix, Lamps, Trail, Crt, Shape, Smooth, Artwork, Sound, Rumble, RumbleBumpers, RumbleFlippers, RumbleLaunch, RumbleNudge, PadLayout, ButtonNames, Display, WindowSize,
  GiveUp, Leave,
};

/// Everything the menu shows the value of.
struct PauseValues {
  Angle angle = Angle::High;
  ScrollSpeed scrolling = ScrollSpeed::Medium;
  Resolution resolution = Resolution::Normal;
  bool musicOff = false;
  DotMatrix dots = DotMatrix::Bottom;
  int lamps = 0;  ///< 0 as the game has them, 1 all lit, 2 all out
  bool trail = true, crt = false;
  bool remastered = true;  ///< the redrawn pictures rather than the original's
  bool balanced = true;    ///< this version's mixing rather than the driver's
  RumbleStrength rumble = RumbleStrength::Light;
  bool rumbleBumpers = true, rumbleFlippers = true, rumbleLaunch = true, rumbleNudge = true;
  bool classicPad = false;  ///< the pad's buttons as the original's (PadLayout::Classic)
  u8 buttonNames = 0;       ///< 0 chosen from the pad, 1 Xbox's, 2 Sony's, 3 Nintendo's
  DisplayMode display = DisplayMode::Windowed;
  std::string size;  ///< the display's size as shown (1920X1080)
  int confirm = 0;   ///< seconds left to keep a new screen mode, or 0
  bool displayPending = false;  ///< DISPLAY and RESOLUTION are chosen and not applied: A applies
  bool squarePixels = false, smooth = true;
};

class PauseMenu {
 public:
  /// `artwork`: there are redrawn pictures to switch to (not for Pinball Dreams, nor without them).
  /// `angle`: the table has one to change (Pinball Dreams' tables have not).
  explicit PauseMenu(bool artwork, bool angle = true);

  const std::vector<PauseItem>& items() const { return items_; }
  PauseItem current() const { return items_[at_]; }
  /// The cursor on the one `by` rows on (or back), round the end.
  void move(int by);

  /// How many values the item takes in turn: 0 for those that are not a setting (resume, give up, leave).
  static int values(PauseItem item);
  static std::string label(PauseItem item);
  static std::string value(PauseItem item, const PauseValues& v);

  /// The panel, upright, in `style`'s names for the buttons.
  DotBoard board(const PauseValues& v, PadStyle style) const;

 private:
  std::vector<PauseItem> items_;
  std::size_t at_ = 0;
};

}  // namespace encore
