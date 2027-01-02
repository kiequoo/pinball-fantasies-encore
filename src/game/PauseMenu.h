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
  Resume, Angle, Scrolling, Resolution, Music, MusicVolume, EffectsVolume, DotMatrix, Lamps, Trail, Crt, Shape, Smooth, Artwork, Sound, Rumble, RumbleBumpers, RumbleFlippers, RumbleLaunch, RumbleNudge, PadLayout, ButtonNames, Display, WindowSize,
  GiveUp, Leave,
  GroupGame, GroupVideo, GroupSound, GroupController, Back,  ///< the sub-pages, and the way back from one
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
  Mixing sound = Mixing::Balanced;  ///< how the sound is mixed
  RumbleStrength rumble = RumbleStrength::Light;
  bool rumbleBumpers = true, rumbleFlippers = true, rumbleLaunch = true, rumbleNudge = true;
  bool classicPad = false;  ///< the pad's buttons as the original's (PadLayout::Classic)
  u8 buttonNames = 0;       ///< 0 chosen from the pad, 1 Xbox's, 2 Sony's, 3 Nintendo's
  DisplayMode display = DisplayMode::Windowed;
  std::string size;  ///< the display's size as shown (1920X1080)
  int confirm = 0;   ///< seconds left to keep a new screen mode, or 0
  bool displayPending = false;  ///< DISPLAY or RESOLUTION is chosen and not applied: A applies
  bool modePending = false, sizePending = false;  ///< and which of the two differs from the window now
  bool squarePixels = false, smooth = true;
  int musicVolume = 10, effectsVolume = 10;  ///< in tenths
};

class PauseMenu {
 public:
  /// `artwork`: there are redrawn pictures to switch to (not for Pinball Dreams, nor without them).
  /// `angle`: the table has one to change (Pinball Dreams' tables have not).
  /// `gameSettings`: the scrolling and the lamps can be changed (Pinball Illusions' are the original's own).
  explicit PauseMenu(bool artwork, bool angle = true, bool gameSettings = true);

  /// The rows of the page shown: the list of sub-pages with resume, give up and leave, or one sub-page's settings.
  const std::vector<PauseItem>& items() const { return *page_; }
  PauseItem current() const { return (*page_)[at_]; }
  /// Whether `item` is in the menu on some page (the table has no angle, nor, without redrawn pictures, an artwork row).
  bool has(PauseItem item) const;
  /// Into the sub-page a group row opens; and back from it to the list, the cursor on its row (false: already on the list).
  void enter(PauseItem group);
  bool back();
  bool inGroup() const { return group_ != PauseItem::Resume; }
  /// The cursor on the one `by` rows on (or back), round the end.
  void move(int by);

  /// How many values the item takes in turn: 0 for those that are not a setting (resume, give up, leave).
  static int values(PauseItem item);
  static std::string label(PauseItem item);
  static std::string value(PauseItem item, const PauseValues& v);

  /// The panel, upright, in `style`'s names for the buttons.
  DotBoard board(const PauseValues& v, PadStyle style) const;

 private:
  std::vector<PauseItem> top_, pages_[4];
  const std::vector<PauseItem>* page_ = &top_;
  PauseItem group_ = PauseItem::Resume;  ///< the sub-page shown, as its row; Resume for the list
  std::size_t at_ = 0;
};

}  // namespace encore
