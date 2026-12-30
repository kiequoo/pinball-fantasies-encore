#pragma once
// What the keys of the pause do to the options that both games have, and what the display says of each: the scrolling
// speed (S), the size of the screen (R) and the lamps shown all lit or all out (F7). The rest (the angle, the music) is
// each game's own.
#include <string>
#include <string_view>

#include "core/PadMap.h"
#include "game/Config.h"

namespace encore {

inline ScrollSpeed nextScrollSpeed(ScrollSpeed s) { return static_cast<ScrollSpeed>((static_cast<int>(s) + 1) % 3); }
inline std::string_view scrollingText(ScrollSpeed s) {
  return s == ScrollSpeed::Hard ? "SCROLLING HARD" : s == ScrollSpeed::Soft ? "SCROLLING SOFT" : "SCROLLING MEDIUM";
}
inline Resolution nextResolution(Resolution r) { return static_cast<Resolution>((static_cast<int>(r) + 1) % 4); }
inline constexpr std::string_view kResolutionChanged = "RESOLUTION CHANGED";
/// The lamps as the game has them (0), all lit (1) or all out (2).
inline int nextLamps(int lamps) { return (lamps + 1) % 3; }


/// What the pause's display says of the options (the angle, the scrolling, the size of screen), by what is pressed.
inline std::string padOptionsText(PadStyle style) {
  if (style == PadStyle::Keys) return "ASMRD FOR OPTIONS";
  const PadNames& n = padNames(style);
  const std::string buttons = std::string(n.west) + " " + std::string(n.east) + " " + std::string(n.south);
  return buttons + (buttons.size() > 8 ? " OPTIONS" : " FOR OPTIONS");  // (the display is 20 letters wide)
}
/// What the pause's display says of how to go on.
inline std::string unpauseText(PadStyle style) {
  return style != PadStyle::Keys ? std::string(padNames(style).start) + " UNPAUSES" : std::string("P TO UNPAUSE");
}

}  // namespace encore
