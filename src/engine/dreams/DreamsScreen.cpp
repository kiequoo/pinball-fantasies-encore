#include "engine/dreams/DreamsScreen.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace encore {
namespace {

/// Dreams' table stands at the bottom of Party Land's 576 rows in DreamsData: the rows above are empty.
constexpr int kPad = 576 - DreamsScreen::kRows;
constexpr int kLaneX = 308, kLaneWidth = 7, kPlungerRest = 482;

/// Letters, a dot five by seven (gfx/DotBoard.h), and the marks the display uses that it has no letter for.
std::array<u8, 7> shape(char c) {
  switch (c) {
    case '.': return {0, 0, 0, 0, 0, 0x0c, 0x0c};
    case ':': return {0, 0x0c, 0x0c, 0, 0x0c, 0x0c, 0};
    case '!': return {0x04, 0x04, 0x04, 0x04, 0x04, 0, 0x04};
    case '?': return {0x0e, 0x11, 0x01, 0x02, 0x04, 0, 0x04};
    case '/': return {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10};
    case '*': return {0, 0x15, 0x0e, 0x1f, 0x0e, 0x15, 0};
    case '+': return {0, 0x04, 0x04, 0x1f, 0x04, 0x04, 0};
    case ']': return {0x06, 0x01, 0x01, 0x01, 0x01, 0x01, 0x06};
    case '\\': return {0x0c, 0x10, 0x10, 0x10, 0x10, 0x10, 0x0c};
    default: return board::glyph(c);
  }
}

u8 nearest(const std::array<u8, 768>& palette, int r, int g, int b) {
  int best = 0, distance = 1 << 30;
  for (int i = 0; i < 256; ++i) {
    const int dr = (palette[static_cast<std::size_t>(i) * 3] << 2) - r, dg = (palette[static_cast<std::size_t>(i) * 3 + 1] << 2) - g,
              db = (palette[static_cast<std::size_t>(i) * 3 + 2] << 2) - b;
    const int d = dr * dr + dg * dg + db * db;
    if (d < distance) distance = d, best = i;
  }
  return static_cast<u8>(best);
}

}  // namespace

DreamsScreen::DreamsScreen(const DreamsData& data) : data_(data), ball_(data.ball()) {
  const Bytes& whole = data.picture();
  picture_.assign(whole.begin() + static_cast<std::ptrdiff_t>(kPad) * kWidth, whole.end());
  for (std::size_t side = 0; side < 2 && side < data.bats().size(); ++side)
    for (const TableScreen::Bat& from : data.bats()[side]) {
      Bat bat;
      bat.x = from.x, bat.y = from.y - kPad, bat.width = from.width, bat.height = from.height, bat.pixels = from.pixels;
      bats_[side].push_back(std::move(bat));
    }
  const Bytes& cover = data.cover();
  if (!cover.empty()) {
    constexpr int kPitch = kWidth / 8;
    covers_.assign(static_cast<std::size_t>(kWidth) * kRows, 0);
    for (int y = 0; y < kRows; ++y)
      for (int x = 0; x < kWidth; ++x)
        covers_[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)] =
            (cover[static_cast<std::size_t>(y + kPad) * kPitch + static_cast<std::size_t>(x >> 3)] & (0x80 >> (x & 7))) ? 1 : 0;
  }
  // The display's two colours are two the picture, the flippers and the ball do not use.
  std::array<bool, 256> used{};
  for (const u8 c : picture_) used[c] = true;
  for (const auto& side : bats_)
    for (const Bat& bat : side)
      for (const u8 c : bat.pixels) used[c] = true;
  for (const u8 c : ball_.pixels) used[c] = true;
  for (int i = 0; i < 0x40 + 0x40; ++i) used[static_cast<std::size_t>(i)] = i < 0x40 || used[static_cast<std::size_t>(i)];
  std::array<u8, 2> spare{};
  int found = 0;
  for (int i = 255; i >= 0 && found < 2; --i)
    if (!used[static_cast<std::size_t>(i)]) spare[static_cast<std::size_t>(found++)] = static_cast<u8>(i);
  lit_ = spare[0];
  unlit_ = spare[1];
  rod_ = nearest(data.palette(), 150, 150, 160);
  knob_ = nearest(data.palette(), 230, 230, 235);
}

void DreamsScreen::colours(const dreams::PdMemory& m, Rgb* out, int lamps, bool mono) const {
  std::array<u8, 768> dac = data_.palette();
  const u16 count = m.w(dreams::at::lampCount);
  for (u16 i = 0; i < count * 3 && 0x40 * 3 + i < 768; ++i) dac[static_cast<std::size_t>(0x40 * 3 + i)] = m.b(static_cast<u16>(dreams::at::lampColours + i));
  if (lamps != kLampsAsGame) {
    const auto& lit = data_.lamps().lit;
    const auto& unlit = data_.lamps().unlit;
    for (std::size_t i = 0; i < lit.size() && 0x40 * 3 + i < 768; ++i) dac[0x40 * 3 + i] = (lamps == kLampsLit ? lit : unlit)[i] & 0x3f;
  }
  dac[static_cast<std::size_t>(lit_) * 3] = 63, dac[static_cast<std::size_t>(lit_) * 3 + 1] = 36, dac[static_cast<std::size_t>(lit_) * 3 + 2] = 4;
  dac[static_cast<std::size_t>(unlit_) * 3] = 9, dac[static_cast<std::size_t>(unlit_) * 3 + 1] = 5, dac[static_cast<std::size_t>(unlit_) * 3 + 2] = 1;
  const auto wide = [](u8 v) { return static_cast<u8>((v << 2) | (v >> 4)); };  // 0-63 as 0-255
  for (std::size_t i = 0; i < 256; ++i) {
    Rgb c{wide(dac[i * 3]), wide(dac[i * 3 + 1]), wide(dac[i * 3 + 2])};
    if (mono) {
      const auto grey = static_cast<u8>((c.r * 30 + c.g * 59 + c.b * 11) / 100);
      c = Rgb{grey, grey, grey};
    }
    out[i] = c;
  }
}

void DreamsScreen::draw(const Scene& scene, u8* frame, const View& v) const {
  const int height = v.height, view = height - kDisplayRows, top = v.top;
  std::memset(frame, 0, static_cast<std::size_t>(kWidth) * static_cast<std::size_t>(height));
  for (int y = 0; y < view; ++y) {
    const int row = top + y;
    if (row < 0 || row >= kRows) continue;
    std::memcpy(frame + static_cast<std::size_t>(y) * kWidth, picture_.data() + static_cast<std::size_t>(row) * kWidth, kWidth);
  }
  const auto put = [&](int x, int row, u8 colour) {
    const int y = row - top;
    if (x >= 0 && x < kWidth && y >= 0 && y < view) frame[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)] = colour;
  };
  // the flippers: the picture of each, in its place over the artwork
  for (std::size_t side = 0; side < 2; ++side) {
    if (bats_[side].empty()) continue;
    const int at = std::clamp(side == 0 ? scene.leftBat : scene.rightBat, 0, static_cast<int>(bats_[side].size()) - 1);
    const Bat& bat = bats_[side][static_cast<std::size_t>(at)];
    for (int y = 0; y < bat.height; ++y)
      for (int x = 0; x < bat.width; ++x)
        if (const u8 colour = bat.pixels[static_cast<std::size_t>(y * bat.width + x)]) put(bat.x + x, bat.y + y, colour);
  }
  // the plunger, drawn back as far as it is pulled (the artwork has it at rest, which it covers)
  if (scene.plungerPull > 0) {
    for (int y = kPlungerRest - 2; y < kRows; ++y)
      for (int x = 0; x < kLaneWidth; ++x) put(kLaneX + x, y, 0);
    const int down = kPlungerRest + scene.plungerPull / 2;
    for (int y = 0; y < 5; ++y)
      for (int x = 0; x < kLaneWidth; ++x) put(kLaneX + x, down + y, knob_);
    for (int y = down + 5; y < kRows; ++y)
      for (int x = 2; x < kLaneWidth - 2; ++x) put(kLaneX + x, y, rod_);
  }
  // the ball, but for the dots of it that something on the table stands over (on the lower level)
  if (scene.ball && ball_.valid()) {
    for (int y = 0; y < ball_.height; ++y)
      for (int x = 0; x < ball_.width; ++x) {
        if (!ball_.covers(x, y)) continue;
        const int px = scene.ballX + x, py = scene.ballY + y;
        if (px < 0 || px >= kWidth || py < 0 || py >= kRows) continue;
        if (!scene.onRamps && !covers_.empty() && covers_[static_cast<std::size_t>(py) * kWidth + static_cast<std::size_t>(px)]) continue;
        put(px, py, ball_.at(x, y));
      }
  }
  // the display: twenty letters of five dots by seven, each dot three wide and four high
  for (int i = 0; i < kLetters; ++i) {
    const auto rows = shape(scene.line[static_cast<std::size_t>(i)]);
    for (int r = 0; r < 7; ++r)
      for (int c = 0; c < 5; ++c) {
        const u8 colour = (rows[static_cast<std::size_t>(r)] & (0x10 >> c)) ? lit_ : unlit_;
        for (int dy = 0; dy < 3; ++dy)
          for (int dx = 0; dx < 2; ++dx) {
            const int x = i * 16 + 1 + c * 3 + dx, y = view + kDisplayGap + 1 + r * 4 + dy;
            if (x < kWidth && y < height) frame[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)] = colour;
          }
      }
  }
  // (a display above the table: its rows taken to the top, and its black rows under its dots)
  if (v.displayTop) {
    const auto row = [&](int y) { return frame + static_cast<std::size_t>(y) * kWidth; };
    std::rotate(frame, row(view), row(height));
    std::rotate(frame, row(kDisplayGap), row(kDisplayRows));
  }
}

}  // namespace encore
