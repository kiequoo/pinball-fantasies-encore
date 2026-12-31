#include "game/PauseMenu.h"

#include <algorithm>

namespace encore {

namespace {
constexpr Rgb kBack{26, 16, 0};     // a dot not lit
constexpr Rgb kFrame{120, 76, 0};   // the line round the panel
constexpr Rgb kDim{196, 126, 0};    // a row not chosen
constexpr Rgb kLit{255, 214, 64};   // the row chosen
constexpr Rgb kTitle{255, 150, 0};
constexpr Rgb kFoot{160, 102, 0};
constexpr int kPad = 6, kPitch = 10, kGap = 4, kChars = 30;
}  // namespace

PauseMenu::PauseMenu(bool artwork, bool angle) {
  using I = PauseItem;
  for (const I i : {I::Resume, I::Angle, I::Scrolling, I::Resolution, I::Music, I::DotMatrix, I::Lamps, I::Trail, I::Crt, I::Shape, I::Smooth,
                    I::Artwork, I::Sound, I::Rumble, I::RumbleBumpers, I::RumbleFlippers, I::RumbleLaunch,
                    I::RumbleNudge, I::PadLayout, I::ButtonNames, I::Display, I::WindowSize, I::GiveUp, I::Leave})
    if ((i != I::Artwork || artwork) && (i != I::Angle || angle)) items_.push_back(i);
}

void PauseMenu::move(int by) {
  const int n = static_cast<int>(items_.size());
  at_ = static_cast<std::size_t>((static_cast<int>(at_) + by % n + n) % n);
}

int PauseMenu::values(PauseItem item) {
  switch (item) {
    case PauseItem::Angle: case PauseItem::Scrolling: case PauseItem::Lamps: case PauseItem::Rumble: return 3;
    case PauseItem::ButtonNames: return 4;
    case PauseItem::Resolution: case PauseItem::DotMatrix: return 4;
    case PauseItem::Music: case PauseItem::Trail: case PauseItem::Crt: case PauseItem::Artwork: case PauseItem::Sound: return 2;
    case PauseItem::RumbleBumpers: case PauseItem::RumbleFlippers: case PauseItem::RumbleLaunch: case PauseItem::RumbleNudge:
    case PauseItem::PadLayout: case PauseItem::WindowSize: case PauseItem::Shape: case PauseItem::Smooth: return 2;
    case PauseItem::Display: return 3;
    default: return 0;
  }
}

std::string PauseMenu::label(PauseItem item) {
  switch (item) {
    case PauseItem::Resume: return "RESUME";
    case PauseItem::Angle: return "ANGLE";
    case PauseItem::Scrolling: return "SCROLLING";
    case PauseItem::Resolution: return "SCREEN";
    case PauseItem::Music: return "MUSIC";
    case PauseItem::DotMatrix: return "DOT MATRIX";
    case PauseItem::Lamps: return "LAMPS";
    case PauseItem::Trail: return "BALL TRAIL";
    case PauseItem::Crt: return "CRT LOOK";
    case PauseItem::Artwork: return "ARTWORK";
    case PauseItem::Sound: return "SOUND";
    case PauseItem::Rumble: return "RUMBLE";
    case PauseItem::RumbleBumpers: return "RUMBLE BUMPERS";
    case PauseItem::RumbleFlippers: return "RUMBLE FLIPPERS";
    case PauseItem::RumbleLaunch: return "RUMBLE LAUNCH";
    case PauseItem::RumbleNudge: return "RUMBLE NUDGE";
    case PauseItem::PadLayout: return "PAD";
    case PauseItem::ButtonNames: return "BUTTON NAMES";
    case PauseItem::Display: return "DISPLAY";
    case PauseItem::WindowSize: return "RESOLUTION";
    case PauseItem::Shape: return "SHAPE";
    case PauseItem::Smooth: return "SMOOTH SCROLL";
    case PauseItem::GiveUp: return "GIVE UP GAME";
    case PauseItem::Leave: return "LEAVE TABLE";
  }
  return "";
}

std::string PauseMenu::value(PauseItem item, const PauseValues& v) {
  const auto onOff = [](bool on) { return on ? "ON" : "OFF"; };
  switch (item) {
    case PauseItem::Angle: return v.angle == Angle::Low ? "LOW" : v.angle == Angle::Higher ? "HIGHER" : "HIGH";
    case PauseItem::Scrolling: return v.scrolling == ScrollSpeed::Hard ? "HARD" : v.scrolling == ScrollSpeed::Soft ? "SOFT" : "MEDIUM";
    case PauseItem::Resolution:
      return v.resolution == Resolution::High ? "HIGH" : v.resolution == Resolution::Full ? "FULL" : v.resolution == Resolution::Tall ? "TALL" : "NORMAL";
    case PauseItem::Music: return onOff(!v.musicOff);
    case PauseItem::DotMatrix:
      return v.dots == DotMatrix::Top ? "TOP" : v.dots == DotMatrix::Left ? "LEFT" : v.dots == DotMatrix::Right ? "RIGHT" : "BOTTOM";
    case PauseItem::Lamps: return v.lamps == 1 ? "ALL ON" : v.lamps == 2 ? "ALL OFF" : "NORMAL";
    case PauseItem::Trail: return onOff(v.trail);
    case PauseItem::Crt: return onOff(v.crt);
    case PauseItem::Artwork: return v.remastered ? "REMASTERED" : "ORIGINAL";
    case PauseItem::Sound: return v.balanced ? "BALANCED" : "ORIGINAL";
    case PauseItem::Rumble: return v.rumble == RumbleStrength::Strong ? "STRONG" : v.rumble == RumbleStrength::Light ? "LIGHT" : "OFF";
    case PauseItem::RumbleBumpers: return onOff(v.rumbleBumpers);
    case PauseItem::RumbleFlippers: return onOff(v.rumbleFlippers);
    case PauseItem::RumbleLaunch: return onOff(v.rumbleLaunch);
    case PauseItem::RumbleNudge: return onOff(v.rumbleNudge);
    case PauseItem::PadLayout: return v.classicPad ? "CLASSIC" : "SHOULDER";
    case PauseItem::ButtonNames: return v.buttonNames == 1 ? "XBOX" : v.buttonNames == 2 ? "SONY" : v.buttonNames == 3 ? "NINTENDO" : "AUTO";
    case PauseItem::Display:
      return v.confirm > 0 ? "KEEP? " + std::to_string(v.confirm) : std::string(displayModeName(v.display)) + (v.displayPending ? " *" : "");
    case PauseItem::WindowSize: return v.confirm > 0 ? "KEEP? " + std::to_string(v.confirm) : v.size + (v.displayPending ? " *" : "");
    case PauseItem::Shape: return v.squarePixels ? "SQUARE" : "4:3";
    case PauseItem::Smooth: return onOff(v.smooth);
    default: return "";
  }
}

DotBoard PauseMenu::board(const PauseValues& v, PadStyle style) const {
  // as tall as the rows need: a gap before the first of the settings and before the actions
  const int rows = static_cast<int>(items_.size());
  const int top = kPad + kPitch + kGap;  // under the title
  const int bodyHigh = rows * kPitch + 2 * kGap;
  DotBoard b;
  b.width = 2 * kPad + kChars * 6 - 1;
  b.height = top + bodyHigh + kGap + 7 + kPad;
  b.dots.assign(static_cast<std::size_t>(b.width * b.height), kBack);
  const auto put = [&](int x, int y, Rgb c) { b.dots[static_cast<std::size_t>(y * b.width + x)] = c; };
  // the line round it, a dot in from the edge, with the corners left
  for (int x = 2; x < b.width - 2; ++x) put(x, 1, kFrame), put(x, b.height - 2, kFrame);
  for (int y = 2; y < b.height - 2; ++y) put(1, y, kFrame), put(b.width - 2, y, kFrame);

  board::write(b, kPad + 12, kPad, "PAUSED", 1, kTitle);
  int y = top;
  for (std::size_t i = 0; i < items_.size(); ++i) {
    const PauseItem item = items_[i];
    // a gap after resume, and before the actions
    if (i > 0 && (items_[i - 1] == PauseItem::Resume || item == PauseItem::GiveUp)) y += kGap;
    const bool chosen = i == at_;
    const Rgb c = chosen ? kLit : kDim;
    if (chosen) board::write(b, kPad, y, ">", 1, c);
    board::write(b, kPad + 12, y, label(item), 1, c);
    const std::string val = value(item, v);
    if (!val.empty()) board::write(b, b.width - kPad - board::textWidth(val, 1), y, val, 1, c);
    y += kPitch;
  }
  const bool apply = v.displayPending && (items_[at_] == PauseItem::Display || items_[at_] == PauseItem::WindowSize);
  std::string foot = apply ? "ENTER APPLY  TAB CLOSE" : "ENTER CHANGE  TAB CLOSE";
  if (style != PadStyle::Keys) {
    const PadNames& n = padNames(style);
    foot = std::string(n.south) + (apply ? " APPLY  " : " CHANGE  ") + std::string(n.east) + " RESUME";
  }
  board::write(b, (b.width - board::textWidth(foot, 1)) / 2, b.height - kPad - 7, foot, 1, kFoot);
  return b;
}

}  // namespace encore
