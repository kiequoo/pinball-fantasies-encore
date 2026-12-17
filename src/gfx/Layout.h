#pragma once
// Where a table's picture goes in the window, the dot display under it (or over it) as the frame
// has it, or turned on its side and stood beside the table.
#include <algorithm>
#include <cmath>

#include "core/Types.h"

namespace encore {

/// The display turned on its side: the table's rows and the display's, and the size of each in
/// frame rows' heights (one unit), so that one scale puts both in the window.
struct SideLayout {
  int tableRows = 0;      ///< the frame's rows that are the table's, from the top
  int displayFirst = 0;   ///< the display's first row with dots, and how many it has from there
  int displayRows = 0;
  double tableWidth = 0;  ///< the table's width; its height is tableRows
  double thickness = 0;   ///< the turned display's width; its height is the table's
  double pad = 0;         ///< black on each side of it
};

/// `displayRows`: how many of the frame's last rows are the display, `gap` of them black.
inline SideLayout sideLayout(int frameW, int frameH, double pixelAspect, int displayRows, int gap) {
  SideLayout l;
  l.tableRows = frameH - displayRows;
  l.displayFirst = l.tableRows + gap;
  l.displayRows = displayRows - gap;
  l.tableWidth = frameW * pixelAspect;
  // (the frame's width, as the table's height is long, and as thick as that leaves its rows)
  const double row = l.tableRows / l.tableWidth;
  l.thickness = l.displayRows * row;
  l.pad = row;
  return l;
}

/// Whether the display stood beside the table leaves the table no smaller than it is with the
/// display under it. `tableRows` rows of table beside a turned display, against a frame of
/// `stackedRows` with the two stacked (a scrolling screen shows more table beside than over).
inline bool sidewaysFits(int windowW, int windowH, int frameW, int tableRows, int stackedRows, double pixelAspect,
                         int displayRows, int gap) {
  if (windowW <= 0 || windowH <= 0) return false;
  const SideLayout l = sideLayout(frameW, tableRows + displayRows, pixelAspect, displayRows, gap);
  const double beside = std::min(windowW / (l.tableWidth + l.thickness + 2 * l.pad), windowH / static_cast<double>(tableRows));
  const double stacked = std::min(windowW / l.tableWidth, windowH / static_cast<double>(stackedRows));
  return beside >= stacked * 0.999;
}

/// The two rectangles in the window's pixels, (0, 0) at its bottom left.
struct SideRects {
  Rect table, display;
};

inline SideRects sideRects(const SideLayout& l, bool left, int windowW, int windowH) {
  const double column = l.thickness + 2 * l.pad;
  const double s = std::min(windowW / (l.tableWidth + column), windowH / static_cast<double>(l.tableRows));
  const auto px = [&](double v) { return static_cast<int>(std::lround(v * s)); };
  const int tableW = px(l.tableWidth), h = std::min(px(l.tableRows), windowH), columnW = px(column);
  const int x = std::max((windowW - tableW - columnW) / 2, 0), y = (windowH - h) / 2;
  SideRects r;
  r.table = {left ? x + columnW : x, y, tableW, h};
  r.display = {(left ? x : x + tableW) + px(l.pad), y, px(l.thickness), h};
  return r;
}

}  // namespace encore
