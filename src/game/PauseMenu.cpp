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

PauseMenu::PauseMenu(bool artwork, bool angle, bool gameSettings) {
  using I = PauseItem;
  top_ = {I::Resume, I::GroupGame, I::GroupVideo, I::GroupSound, I::GroupController, I::GiveUp, I::Leave};
  const auto keep = [&](std::vector<I> rows) {
    std::vector<I> out;
    for (const I i : rows)
      if ((i != I::Artwork || artwork) && (i != I::Angle || angle) && ((i != I::Scrolling && i != I::Lamps) || gameSettings)) out.push_back(i);
    out.push_back(I::Back);
    return out;
  };
  pages_[0] = keep({I::Angle, I::Scrolling, I::Lamps});
  pages_[1] = keep({I::Resolution, I::Display, I::WindowSize, I::Shape, I::Smooth, I::DotMatrix, I::Trail, I::Crt, I::Artwork});
  pages_[2] = keep({I::Music, I::MusicVolume, I::EffectsVolume, I::Sound});
  pages_[3] = keep({I::PadLayout, I::ButtonNames, I::Rumble, I::RumbleBumpers, I::RumbleFlippers, I::RumbleLaunch, I::RumbleNudge});
  if (pages_[0].size() == 1) top_.erase(std::find(top_.begin(), top_.end(), I::GroupGame));  // (nothing on the page but the way back: no page)
}

bool PauseMenu::has(PauseItem item) const {
  for (const PauseItem i : top_)
    if (i == item) return true;
  for (const auto& page : pages_)
    for (const PauseItem i : page)
      if (i == item) return true;
  return false;
}

void PauseMenu::enter(PauseItem group) {
  const int n = static_cast<int>(group) - static_cast<int>(PauseItem::GroupGame);
  if (n < 0 || n > 3) return;
  group_ = group;
  page_ = &pages_[n];
  at_ = 0;
}

bool PauseMenu::back() {
  if (!inGroup()) return false;
  const PauseItem was = group_;
  group_ = PauseItem::Resume;
  page_ = &top_;
  for (std::size_t i = 0; i < top_.size(); ++i)
    if (top_[i] == was) at_ = i;
  return true;
}

void PauseMenu::move(int by) {
  const int n = static_cast<int>(page_->size());
  at_ = static_cast<std::size_t>((static_cast<int>(at_) + by % n + n) % n);
}

int PauseMenu::values(PauseItem item) {
  switch (item) {
    case PauseItem::Angle: case PauseItem::Scrolling: case PauseItem::Lamps: case PauseItem::Rumble: case PauseItem::Sound: return 3;
    case PauseItem::ButtonNames: return 4;
    case PauseItem::Resolution: case PauseItem::DotMatrix: return 4;
    case PauseItem::Music: case PauseItem::Trail: case PauseItem::Crt: case PauseItem::Artwork: return 2;
    case PauseItem::RumbleBumpers: case PauseItem::RumbleFlippers: case PauseItem::RumbleLaunch: case PauseItem::RumbleNudge:
    case PauseItem::PadLayout: case PauseItem::WindowSize: case PauseItem::Shape: case PauseItem::Smooth: return 2;
    case PauseItem::Display: return 3;
    case PauseItem::MusicVolume: case PauseItem::EffectsVolume: return 11;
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
    case PauseItem::MusicVolume: return "MUSIC VOLUME";
    case PauseItem::EffectsVolume: return "EFFECTS VOLUME";
    case PauseItem::GroupGame: return "GAME";
    case PauseItem::GroupVideo: return "VIDEO";
    case PauseItem::GroupSound: return "SOUND";
    case PauseItem::GroupController: return "CONTROLLER";
    case PauseItem::Back: return "BACK";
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
    case PauseItem::Sound: return v.sound == Mixing::Original ? "DOS" : v.sound == Mixing::Amiga ? "AMIGA" : "REMASTERED";
    case PauseItem::Rumble: return v.rumble == RumbleStrength::Strong ? "STRONG" : v.rumble == RumbleStrength::Light ? "LIGHT" : "OFF";
    case PauseItem::RumbleBumpers: return onOff(v.rumbleBumpers);
    case PauseItem::RumbleFlippers: return onOff(v.rumbleFlippers);
    case PauseItem::RumbleLaunch: return onOff(v.rumbleLaunch);
    case PauseItem::RumbleNudge: return onOff(v.rumbleNudge);
    case PauseItem::PadLayout: return v.classicPad ? "CLASSIC" : "SHOULDER";
    case PauseItem::ButtonNames: return v.buttonNames == 1 ? "XBOX" : v.buttonNames == 2 ? "SONY" : v.buttonNames == 3 ? "NINTENDO" : "AUTO";
    case PauseItem::Display:
      return v.confirm > 0 ? "KEEP? " + std::to_string(v.confirm) : (v.modePending ? "* " : "") + std::string(displayModeName(v.display));
    case PauseItem::WindowSize: return v.confirm > 0 ? "KEEP? " + std::to_string(v.confirm) : (v.sizePending ? "* " : "") + v.size;
    case PauseItem::Shape: return v.squarePixels ? "SQUARE" : "4:3";
    case PauseItem::Smooth: return onOff(v.smooth);
    case PauseItem::MusicVolume: return std::to_string(v.musicVolume * 10);
    case PauseItem::EffectsVolume: return std::to_string(v.effectsVolume * 10);
    default: return "";
  }
}

DotBoard PauseMenu::board(const PauseValues& v, PadStyle style) const {
  // as tall as the rows need: a gap before the first of the settings and before the actions
  const int rows = static_cast<int>(page_->size());
  const int top = kPad + kPitch + kGap;  // under the title
  const int bodyHigh = rows * kPitch + (inGroup() ? 1 : 2) * kGap;  // (a gap after resume and before the actions; before BACK on a sub-page)
  DotBoard b;
  b.width = 2 * kPad + kChars * 6 - 1;
  b.height = top + bodyHigh + kGap + 7 + kPad;
  b.dots.assign(static_cast<std::size_t>(b.width * b.height), kBack);
  const auto put = [&](int x, int y, Rgb c) { b.dots[static_cast<std::size_t>(y * b.width + x)] = c; };
  // the line round it, a dot in from the edge, with the corners left
  for (int x = 2; x < b.width - 2; ++x) put(x, 1, kFrame), put(x, b.height - 2, kFrame);
  for (int y = 2; y < b.height - 2; ++y) put(1, y, kFrame), put(b.width - 2, y, kFrame);

  board::write(b, kPad + 12, kPad, inGroup() ? "PAUSED: " + label(group_) : std::string("PAUSED"), 1, kTitle);
  int y = top;
  for (std::size_t i = 0; i < page_->size(); ++i) {
    const PauseItem item = (*page_)[i];
    // a gap after resume, and before the actions
    if (i > 0 && ((*page_)[i - 1] == PauseItem::Resume || item == PauseItem::GiveUp || item == PauseItem::Back)) y += kGap;
    const bool chosen = i == at_;
    const Rgb c = chosen ? kLit : kDim;
    if (chosen) board::write(b, kPad, y, ">", 1, c);
    board::write(b, kPad + 12, y, label(item), 1, c);
    const std::string val = value(item, v);
    if (!val.empty()) board::write(b, b.width - kPad - board::textWidth(val, 1), y, val, 1, c);
    y += kPitch;
  }
  const PauseItem now = (*page_)[at_];
  const bool display = now == PauseItem::Display || now == PauseItem::WindowSize;
  const bool keepAsked = v.confirm > 0 && display;
  const bool apply = v.displayPending && display;
  // What the buttons do on the row: left and right choose a value, A steps on to the next, or opens, applies, presses
  const char* verb = "NEXT";
  if (now == PauseItem::GroupGame || now == PauseItem::GroupVideo || now == PauseItem::GroupSound || now == PauseItem::GroupController) verb = "OPEN";
  else if (now == PauseItem::Back) verb = "BACK";
  else if (now == PauseItem::Resume) verb = "RESUME";
  else if (now == PauseItem::GiveUp || now == PauseItem::Leave) verb = "SELECT";
  else if (apply) verb = "APPLY";
  const bool value = std::string_view(verb) == "NEXT" || apply;  // (the arrows choose here too)
  std::string foot;
  if (style == PadStyle::Keys) foot = std::string("ENTER ") + verb + (value ? "  < > CHANGE" : "  TAB CLOSE");
  else foot = std::string(padNames(style).south) + " " + verb + (value ? "  < > CHANGE  " : "  ") + std::string(padNames(style).east) + " RESUME";
  if (keepAsked) {  // (a new screen mode: the old one comes back unless right keeps it)
    foot = style == PadStyle::Keys ? "ENTER UNDO  RIGHT KEEP" : std::string(padNames(style).south) + " UNDO  RIGHT KEEP";
  }
  board::write(b, (b.width - board::textWidth(foot, 1)) / 2, b.height - kPad - 7, foot, 1, kFoot);
  return b;
}

}  // namespace encore
