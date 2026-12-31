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

/// A side of the window, all of it dots, and how many of its pixels one of the board's dots
/// takes across and down; the board is in its middle and unlit dots go on to its edges.
struct BoardPlace {
  Rect side;
  double dotWide = 0, dotHigh = 0;
};

/// In the window's pixels, (0, 0) at its bottom left.
struct BesideRects {
  Rect table;
  BoardPlace display, numbers;
};

/// `numbersRows`: the numbers board's height in dots.
inline BesideRects besideRects(int frameW, int tableRows, double pixelAspect, int numbersRows, bool displayLeft,
                               int windowW, int windowH) {
  const int tableW = std::min(tableWidth(frameW, tableRows, pixelAspect, windowH), windowW);
  const int side = (windowW - tableW) / 2;
  BesideRects r;
  r.table = {side, 0, tableW, windowH};
  const Rect left{0, 0, side, windowH}, right{side + tableW, 0, windowW - side - tableW, windowH};
  // Dots square, on both sides. The display's as large as lets it be no longer than the window
  // is high and no wider than its side; the numbers' as large as their side allows, though no
  // more than twice that.
  // Neither board reaches the screen's top or bottom: the score is at the display's far end,
  // and against the very edge it is hard to read.
  constexpr int kEnd = 6;  // dots of the grid left clear at each end, besides the margin
  const double turned = std::min(static_cast<double>(windowH) / (kTurnedHigh + 2 * kEnd), static_cast<double>(side) / kTurnedWide);
  const double dot = std::max(std::min({side * 0.94 / kNumbersWide, static_cast<double>(windowH) / (numbersRows + 2 * kEnd),
                                        turned * 2}), 0.0);
  r.display = {displayLeft ? left : right, turned, turned};
  r.numbers = {displayLeft ? right : left, dot, dot};
  return r;
}

/// The display and the numbers as one dot matrix, for a screen of its own (the table is elsewhere): the display across the
/// top and the numbers under it, on one grid of one size of dot, the unlit dots going on to the screen's edges. The numbers
/// are drawn two dots to a dot, as a matrix shows big letters, when that leaves the dots not much smaller.
inline DotBoard screenBoard(const DotBoard& display, const DotBoard& numbers, int windowW, int windowH) {
  constexpr int kGap = 4;
  const Rgb unlit = display.dots.empty() ? Rgb{} : display.dots.front();
  const auto dotFor = [&](int scale) {
    const double w = std::max(display.width, numbers.width * scale), h = display.height + kGap + numbers.height * scale;
    return std::max(std::min(windowW / w, windowH / h), 0.0);
  };
  const int scale = dotFor(2) >= 0.6 * dotFor(1) ? 2 : 1;
  DotBoard b;
  b.width = std::max(display.width, numbers.width * scale);
  b.height = display.height + kGap + numbers.height * scale;
  b.dots.assign(static_cast<std::size_t>(b.width * b.height), unlit);
  for (int y = 0; y < display.height; ++y)
    for (int x = 0; x < display.width; ++x)
      b.dots[static_cast<std::size_t>(y * b.width + (b.width - display.width) / 2 + x)] = display.dots[static_cast<std::size_t>(y * display.width + x)];
  const int left = (b.width - numbers.width * scale) / 2, top = display.height + kGap;
  for (int y = 0; y < numbers.height * scale; ++y)
    for (int x = 0; x < numbers.width * scale; ++x)
      b.dots[static_cast<std::size_t>((top + y) * b.width + left + x)] = numbers.dots[static_cast<std::size_t>((y / scale) * numbers.width + x / scale)];
  return b;
}

/// Where that board goes: the whole window, its dots square and as large as fit, the board in the middle.
inline BoardPlace screenPlace(const DotBoard& board, int windowW, int windowH) {
  BoardPlace p;
  if (board.width <= 0 || board.height <= 0 || windowW <= 0 || windowH <= 0) return p;
  p.side = {0, 0, windowW, windowH};
  p.dotWide = p.dotHigh = std::min(static_cast<double>(windowW) / board.width, static_cast<double>(windowH) / board.height);
  return p;
}

}  // namespace encore
