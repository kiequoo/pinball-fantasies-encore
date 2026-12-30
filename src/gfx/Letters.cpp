#include "gfx/Letters.h"

namespace encore {

/// One letter of the intro's font, whose cells are 18 x 14 and are shown twice as tall.
/// It holds capitals, digits and five marks (the ? added for this version), and nothing else is drawn.
void putChar(Framebuffer& fb, const AskFont& font, u8 chr, int x, int y, u8 bank) {
  int idx = -1;
  if (chr >= '0' && chr <= '9') idx = chr - '0';
  else if (chr >= 'A' && chr <= 'Z') idx = chr - 'A' + 10;
  else if (chr == '.') idx = 36;
  else if (chr == ':') idx = 37;
  else if (chr == '-') idx = 38;
  else if (chr == '>') idx = 39;
  else if (chr == '?') idx = 40;
  if (idx < 0) return;
  const int fx = idx % 20 * 32, fy = idx / 20 * 14;
  for (int cy = 0; cy < 14; ++cy)
    for (int cx = 0; cx < 18; ++cx) {
      if (fx + cx >= font.width || fy + cy >= font.height) continue;
      const u8 v = static_cast<u8>(font.index[static_cast<std::size_t>(fy + cy) * font.width + fx + cx] | bank);
      fb.put(x + cx, y + cy * 2, v);
      fb.put(x + cx, y + cy * 2 + 1, v);
    }
}

void putText(Framebuffer& fb, const AskFont& font, std::string_view text, int x, int y, u8 bank) {
  for (std::size_t i = 0; i < text.size(); ++i)
    putChar(fb, font, static_cast<u8>(text[i]), x + static_cast<int>(i) * kLetterW, y, bank);
}

/// Middled in the frame, so a line reads the same whatever the window is doing.
void putTextCentred(Framebuffer& fb, const AskFont& font, std::string_view text, int y, u8 bank) {
  putText(fb, font, text, (fb.width() - static_cast<int>(text.size()) * kLetterW) / 2, y, bank);
}

/// A small triangle, up or down: there is more of a list that way.
void putMore(Framebuffer& fb, int x, int y, bool up, u8 index) {
  constexpr int kHeight = 10, kWidth = 18;
  for (int row = 0; row < kHeight; ++row) {
    const int w = (up ? row + 1 : kHeight - row) * kWidth / kHeight;
    fb.fillRect(Rect{x + (kWidth - w) / 2, y + row, w, 1}, index);
  }
}

/// A solid arrow pointing at what is chosen, in one colour of its own: the font's own marks
/// are as dark as the letters and go unseen on a dark screen.
void putArrow(Framebuffer& fb, int x, int y, u8 index) {
  constexpr int kHeight = 20, kWidth = 12;
  for (int row = 0; row < kHeight; ++row) {
    const int from = row < kHeight / 2 ? row : kHeight - 1 - row;  // narrowing to the point
    fb.fillRect(Rect{x, y + row, kWidth * from * 2 / kHeight + 1, 1}, index);
  }
}

}  // namespace encore
