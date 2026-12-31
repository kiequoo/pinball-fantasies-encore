#pragma once
// The two dot boards drawn on the CPU into a buffer of 32-bit pixels (0x00RRGGBB), for a screen
// that is not a window: a panel handed over by the system, where there is no OpenGL to draw with
// (platform/DrmLeaseScreen.cpp). The same picture as the board shader (shaders/board.frag) and the
// same places (Layout.h), the dots square.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string_view>

#include "core/Types.h"
#include "gfx/DotBoard.h"
#include "gfx/Layout.h"

namespace encore {

/// How far the picture is turned, clockwise, to stand upright on a panel that is mounted turned.
enum class Turn : u8 { None, Quarter, Half, ThreeQuarters };

/// A turn from degrees (0, 90, 180, 270; anything else is none).
inline Turn turnFromDegrees(int degrees) {
  switch (((degrees % 360) + 360) % 360) {
    case 90: return Turn::Quarter;
    case 180: return Turn::Half;
    case 270: return Turn::ThreeQuarters;
    default: return Turn::None;
  }
}

/// How far the picture is turned clockwise to stand upright, for a connector's "panel orientation". "Left Side Up" says the
/// panel's left edge is at the device's top, the panel itself turned clockwise a quarter, so the picture is turned a quarter
/// against it: 270.
inline int degreesForOrientation(std::string_view orientation) {
  if (orientation == "Left Side Up") return 270;
  if (orientation == "Right Side Up") return 90;
  if (orientation == "Upside Down") return 180;
  return 0;
}

struct PanelSize {
  int w = 0, h = 0;
};

/// The size the picture is laid out in for a panel `physW` by `physH` in its own pixels.
inline PanelSize uprightSize(int physW, int physH, Turn turn) {
  return turn == Turn::Quarter || turn == Turn::ThreeQuarters ? PanelSize{physH, physW} : PanelSize{physW, physH};
}

/// Where the upright picture's pixel (x, y), from its top left, is in the panel's own.
inline Point panelPixel(int x, int y, int physW, int physH, Turn turn) {
  switch (turn) {
    case Turn::Quarter: return {physW - 1 - y, x};
    case Turn::Half: return {physW - 1 - x, physH - 1 - y};
    case Turn::ThreeQuarters: return {y, physH - 1 - x};
    default: return {x, y};
  }
}

namespace detail {

inline u32 packRgb(Rgb c) { return (static_cast<u32>(c.r) << 16) | (static_cast<u32>(c.g) << 8) | c.b; }

inline void drawOneBoard(u32* pixels, std::size_t pitch, int physW, int physH, Turn turn, int upW, int upH, const DotBoard& board,
                         const BoardPlace& at) {
  if (board.width <= 0 || at.side.w <= 0 || at.dotWide <= 0 || at.dotHigh <= 0) return;
  // (Layout.h counts from the bottom left; here from the top left)
  const int sideX = at.side.x, sideY = upH - (at.side.y + at.side.h);
  const double originX = sideX + (at.side.w - at.dotWide * board.width) / 2, originY = sideY + (at.side.h - at.dotHigh * board.height) / 2;
  const auto put = [&](int x, int y, u32 colour) {
    if (x < 0 || y < 0 || x >= upW || y >= upH) return;
    const Point p = panelPixel(x, y, physW, physH, turn);
    pixels[static_cast<std::size_t>(p.y) * pitch + static_cast<std::size_t>(p.x)] = colour;
  };
  const u32 unlit = packRgb(board.dots.front());
  for (int y = sideY; y < sideY + at.side.h; ++y)
    for (int x = sideX; x < sideX + at.side.w; ++x) put(x, y, 0);
  // Each dot a square 0.6 of its cell, as the shader draws it; the cells beyond the board, to the
  // edges of the side, unlit.
  const int firstX = static_cast<int>(std::floor((sideX - originX) / at.dotWide)), lastX = static_cast<int>(std::ceil((sideX + at.side.w - originX) / at.dotWide));
  const int firstY = static_cast<int>(std::floor((sideY - originY) / at.dotHigh)), lastY = static_cast<int>(std::ceil((sideY + at.side.h - originY) / at.dotHigh));
  for (int cy = firstY; cy < lastY; ++cy)
    for (int cx = firstX; cx < lastX; ++cx) {
      const bool inside = cx >= 0 && cy >= 0 && cx < board.width && cy < board.height;
      const u32 colour = inside ? packRgb(board.dots[static_cast<std::size_t>(cy * board.width + cx)]) : unlit;
      const int x0 = std::max(sideX, static_cast<int>(std::lround(originX + (cx + 0.2) * at.dotWide)));
      const int x1 = std::min(sideX + at.side.w, std::max(x0 + 1, static_cast<int>(std::lround(originX + (cx + 0.8) * at.dotWide))));
      const int y0 = std::max(sideY, static_cast<int>(std::lround(originY + (cy + 0.2) * at.dotHigh)));
      const int y1 = std::min(sideY + at.side.h, std::max(y0 + 1, static_cast<int>(std::lround(originY + (cy + 0.8) * at.dotHigh))));
      for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) put(x, y, colour);
    }
}

}  // namespace detail

/// Draws both boards over the whole panel (`physW` by `physH`, `pitch` pixels to a row), turned
/// as the panel is mounted. The display flat (flatBoard), the numbers upright.
inline void drawBoardsInto(u32* pixels, std::size_t pitch, int physW, int physH, Turn turn, const DotBoard& display, const DotBoard& numbers) {
  const PanelSize up = uprightSize(physW, physH, turn);
  for (int y = 0; y < physH; ++y) std::fill_n(pixels + static_cast<std::size_t>(y) * pitch, physW, u32{0});
  const ScreenRects rects = screenRects(up.w, up.h, numbers.width, numbers.height);
  detail::drawOneBoard(pixels, pitch, physW, physH, turn, up.w, up.h, display, rects.display);
  detail::drawOneBoard(pixels, pitch, physW, physH, turn, up.w, up.h, numbers, rects.numbers);
}

}  // namespace encore
