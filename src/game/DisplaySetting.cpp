#include "game/DisplaySetting.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace encore {

const char* displayModeName(DisplayMode mode) {
  return mode == DisplayMode::Borderless ? "BORDERLESS" : mode == DisplayMode::Fullscreen ? "FULLSCREEN" : "WINDOWED";
}

std::string sizeText(Size size) { return std::to_string(size.w) + "X" + std::to_string(size.h); }

std::string formatDisplay(const DisplaySetting& s) {
  const char* mode = s.mode == DisplayMode::Borderless ? "borderless" : s.mode == DisplayMode::Fullscreen ? "fullscreen" : "windowed";
  return std::string(mode) + " " + std::to_string(s.fullscreen.w) + "x" + std::to_string(s.fullscreen.h) + " " +
         std::to_string(s.window.w) + "x" + std::to_string(s.window.h) + "\n";
}

std::optional<DisplaySetting> parseDisplay(std::string_view text) {
  char mode[16] = {};
  int fw = 0, fh = 0, ww = 0, wh = 0;
  const std::string copy(text);
  if (std::sscanf(copy.c_str(), "%15s %dx%d %dx%d", mode, &fw, &fh, &ww, &wh) != 5) return std::nullopt;
  DisplaySetting s;
  const std::string_view m = mode;
  if (m == "windowed") s.mode = DisplayMode::Windowed;
  else if (m == "borderless") s.mode = DisplayMode::Borderless;
  else if (m == "fullscreen") s.mode = DisplayMode::Fullscreen;
  else return std::nullopt;
  // (a size that is nonsense is no size: the desktop's, or the game's own, is used instead)
  const auto sane = [](int w, int h) { return w >= 320 && h >= 240 && w <= 16384 && h <= 16384 ? Size{w, h} : Size{}; };
  s.fullscreen = sane(fw, fh);
  s.window = sane(ww, wh);
  return s;
}

DisplaySetting displayFromLegacy(std::string_view fullscreenTxt) {
  DisplaySetting s;
  if (!fullscreenTxt.empty() && fullscreenTxt[0] == '1') s.mode = DisplayMode::Borderless;
  return s;
}

std::vector<Size> windowSizes(Size desktop, Size current) {
  std::vector<Size> out;
  for (const Size s : {Size{640, 480}, Size{960, 720}, Size{1280, 720}, Size{1280, 960}, Size{1600, 900}, Size{1920, 1080},
                       Size{2560, 1440}, Size{3840, 2160}})
    if (desktop.empty() || (s.w <= desktop.w && s.h <= desktop.h)) out.push_back(s);
  if (!current.empty() && std::find(out.begin(), out.end(), current) == out.end()) {
    out.push_back(current);
    std::sort(out.begin(), out.end(), [](Size a, Size b) { return a.w != b.w ? a.w < b.w : a.h < b.h; });
  }
  return out;
}

Size shownSize(const DisplayChoices& c) {
  switch (c.setting.mode) {
    case DisplayMode::Windowed: return c.setting.window;
    case DisplayMode::Borderless: return c.desktop;
    case DisplayMode::Fullscreen: return c.setting.fullscreen.empty() ? c.desktop : c.setting.fullscreen;
  }
  return {};
}

DisplaySetting stepMode(const DisplayChoices& c, int dir) {
  DisplaySetting s = c.setting;
  s.mode = static_cast<DisplayMode>((static_cast<int>(s.mode) + (dir < 0 ? 2 : 1)) % 3);
  if (s.mode == DisplayMode::Fullscreen && s.fullscreen.empty()) s.fullscreen = c.desktop;
  return s;
}

DisplaySetting stepSize(const DisplayChoices& c, int dir) {
  DisplaySetting s = c.setting;
  if (s.mode == DisplayMode::Borderless) return s;
  const std::vector<Size>& list = s.mode == DisplayMode::Windowed ? c.windowed : c.fullscreen;
  if (list.empty()) return s;
  const Size now = shownSize(c);
  const auto n = static_cast<int>(list.size());
  int at = -1;
  for (int i = 0; i < n; ++i)
    if (list[static_cast<std::size_t>(i)] == now) at = i;
  if (at < 0) {  // (a size that is in no list: the nearest, so that a step goes on from about where it was)
    long best = -1;
    for (int i = 0; i < n; ++i) {
      const Size l = list[static_cast<std::size_t>(i)];
      const long d = std::labs(static_cast<long>(l.w) * l.h - static_cast<long>(now.w) * now.h);
      if (best < 0 || d < best) best = d, at = i;
    }
  }
  const Size next = list[static_cast<std::size_t>((at + (dir < 0 ? -1 : 1) + n) % n)];
  (s.mode == DisplayMode::Windowed ? s.window : s.fullscreen) = next;
  return s;
}

}  // namespace encore
