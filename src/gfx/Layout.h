#pragma once
// Where a table's picture goes in the window with the dot boards beside it (DotBoard.h).
#include <algorithm>
#include <cmath>

#include "core/Types.h"
#include "gfx/DotBoard.h"

namespace encore {

/// The width of a table `tableRows` of the frame's rows high, as tall as the window.
inline int tableWidth(int frameW, int tableRows, double pixelAspect, int windowH) {
  return static_cast<int>(std::lround(frameW * pixelAspect * windowH / tableRows));
}

/// Whether there is room beside the table, as tall as the window and in its middle, for the
/// boards: on each side the turned display's width, the display as long as the window is high.
inline bool boardsFit(int windowW, int windowH, int frameW, int tableRows, double pixelAspect) {
  if (windowW <= 0 || windowH <= 0) return false;
  const int side = (windowW - tableWidth(frameW, tableRows, pixelAspect, windowH)) / 2;
  return side * kTurnedHigh >= windowH * kTurnedWide;
}

/// The three rectangles in the window's pixels, (0, 0) at its bottom left.
struct BesideRects {
  Rect table, display, numbers;
};

/// `numbersRows`: the numbers board's height in dots.
inline BesideRects besideRects(int frameW, int tableRows, double pixelAspect, int numbersRows, bool displayLeft,
                               int windowW, int windowH) {
  const int tableW = std::min(tableWidth(frameW, tableRows, pixelAspect, windowH), windowW);
  const int side = (windowW - tableW) / 2;
  BesideRects r;
  r.table = {side, 0, tableW, windowH};
  const int left = 0, right = side + tableW;
  // The display the window's height long; the numbers as large as their side allows, though
  // no dot of theirs more than twice one of the display's. Each in the middle of its side.
  const double turned = std::min(static_cast<double>(windowH) / kTurnedHigh, static_cast<double>(side) / kTurnedWide);
  const double dot = std::max(std::min({side * 0.94 / kNumbersWide, static_cast<double>(windowH) / std::max(numbersRows, 1),
                                        turned * 2}), 0.0);
  const auto place = [&](int x, double cell, int wide, int high) {
    const int w = static_cast<int>(cell * wide), h = static_cast<int>(cell * high);
    return Rect{x + (side - w) / 2, (windowH - h) / 2, w, h};
  };
  r.display = place(displayLeft ? left : right, turned, kTurnedWide, kTurnedHigh);
  r.numbers = place(displayLeft ? right : left, dot, kNumbersWide, numbersRows);
  return r;
}

}  // namespace encore
