#pragma once
// How the game is shown on the screen: in a window, borderless over the whole desktop, or in a
// screen mode of its own (exclusive fullscreen), and at what size. This is the part of it the
// game keeps in `display.txt` and the menus show; it knows nothing of SDL (platform/Window.h
// carries it out).
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/Types.h"

namespace encore {

enum class DisplayMode : u8 { Windowed, Borderless, Fullscreen };

struct Size {
  int w = 0, h = 0;
  bool operator==(const Size& o) const { return w == o.w && h == o.h; }
  bool operator!=(const Size& o) const { return !(*this == o); }
  bool empty() const { return w <= 0 || h <= 0; }
};

struct DisplaySetting {
  DisplayMode mode = DisplayMode::Windowed;
  Size fullscreen;  ///< the screen mode of exclusive fullscreen, last chosen (empty: the desktop's)
  Size window;      ///< the window's size, last chosen or dragged to (empty: the game's own)
  bool operator==(const DisplaySetting& o) const { return mode == o.mode && fullscreen == o.fullscreen && window == o.window; }
};

/// The words the menus use for a mode.
const char* displayModeName(DisplayMode mode);
/// "1920X1080", in the game's letters.
std::string sizeText(Size size);

/// `display.txt`: "borderless 1920x1080 1280x720", the mode, then the fullscreen size and the window's.
std::string formatDisplay(const DisplaySetting& s);
/// Reads it back; nothing for a file that is not one.
std::optional<DisplaySetting> parseDisplay(std::string_view text);
/// What the old `fullscreen.txt` ("1" or "0") meant, for a game that has no `display.txt` yet.
DisplaySetting displayFromLegacy(std::string_view fullscreenTxt);

/// What the menus change a setting among: the setting as it is, the desktop's size, and the sizes a
/// window, and a screen mode, can have.
struct DisplayChoices {
  DisplaySetting setting;
  Size desktop;
  std::vector<Size> windowed, fullscreen;
};
/// The size the setting shows: the window's, the desktop's (borderless), or the screen mode's.
Size shownSize(const DisplayChoices& c);
/// The setting with its mode, or its size, one step on (`dir` 1) or back (-1), round the ends. Borderless has
/// no size to step: it is the desktop's.
DisplaySetting stepMode(const DisplayChoices& c, int dir);
DisplaySetting stepSize(const DisplayChoices& c, int dir);

/// The sizes offered for a window on a desktop of `desktop`: the usual ones that fit, and `current`
/// where it is none of them (a window dragged to a size shows it).
std::vector<Size> windowSizes(Size desktop, Size current);

}  // namespace encore
