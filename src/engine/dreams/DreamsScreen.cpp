#include "engine/dreams/DreamsScreen.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace encore {
namespace {

/// Dreams' table stands at the bottom of Party Land's 576 rows in DreamsData: the rows above are empty.
constexpr int kPad = 576 - DreamsScreen::kRows;
constexpr int kBoxX = 309, kBoxY = 500;  ///< a dot of the plunger's dark housing, under the lane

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
  if (!covers_.empty()) {
    coverShare_.assign(covers_.size(), 0);
    const auto at = [&](int x, int y) { return covers_[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)] != 0; };
    for (int y = 0; y < kRows; ++y)
      for (int x = 0; x < kWidth; ++x) {
        int near = 0;
        if (x > 0) near += at(x - 1, y);
        if (x < kWidth - 1) near += at(x + 1, y);
        if (y > 0) near += at(x, y - 1);
        if (y < kRows - 1) near += at(x, y + 1);
        int share = 255;
        if (!at(x, y) || near < 3) {  // (solid where it is solid; where it is dithered, the share of the dots round it)
          int covered = 0, counted = 0;
          for (int ny = std::max(y - 2, 0); ny <= std::min(y + 2, kRows - 1); ++ny)
            for (int nx = std::max(x - 2, 0); nx <= std::min(x + 2, kWidth - 1); ++nx) covered += at(nx, ny), ++counted;
          share = covered * 255 / counted;
        }
        coverShare_[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)] = static_cast<u8>(share);
      }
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
  // (the housing: the black the plunger moves in, round a dot of it)
  if (picture_[static_cast<std::size_t>(kBoxY) * kWidth + kBoxX] == 0) {
    const auto black = [&](int x, int y) { return picture_[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)] == 0; };
    int x0 = kBoxX, x1 = kBoxX, y0 = kBoxY, y1 = kBoxY;
    while (x0 > 0 && black(x0 - 1, kBoxY)) --x0;
    while (x1 < kWidth - 1 && black(x1 + 1, kBoxY)) ++x1;
    while (y0 > 0 && black(kBoxX, y0 - 1)) --y0;
    while (y1 < kRows - 1 && black(kBoxX, y1 + 1)) ++y1;
    box_ = {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
  }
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
  dac[static_cast<std::size_t>(unlit_) * 3] = 17, dac[static_cast<std::size_t>(unlit_) * 3 + 1] = 10, dac[static_cast<std::size_t>(unlit_) * 3 + 2] = 2;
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
  // the plunger, drawn back as far as it is pulled: in its housing, a dark box under the lane
  if (scene.plungerPull > 0 && box_[2] > 4) {
    const int x0 = box_[0] + 2, width = box_[2] - 4, down = box_[1] + 1 + scene.plungerPull * (box_[3] - 8) / 32;
    for (int y = down; y < box_[1] + box_[3] - 1; ++y)
      for (int x = width / 3; x < width - width / 3; ++x) put(x0 + x, y + 4, rod_);
    for (int y = 0; y < 4; ++y)
      for (int x = 0; x < width; ++x) put(x0 + x, down + y, knob_);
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
  if (v.segments) {
    // the display as PD.EXE draws it: sixteen segments to a letter, in a cell 16 dots across
    const DreamsData::Segments& seg = data_.segments();
    for (int i = 0; i < kLetters; ++i) {
      char c = scene.line[static_cast<std::size_t>(i)];
      c = c == '\\' ? '<' : c == ']' ? '>' : c;  // (the engine's brackets, which PD.EXE has as it has its own)
      const int index = c == ' ' ? 0 : c - 0x2f;
      if (index < 0 || static_cast<std::size_t>(index) >= seg.letters.size()) continue;
      for (std::size_t s = 0; s < 16; ++s) {
        const u8 colour = seg.letters[static_cast<std::size_t>(index)][s] == 0xff ? lit_ : unlit_;
        for (const DreamsData::Segments::Dot& dot : seg.dots[s]) {
          const int y = view + kDisplayGap + dot.y;
          if (y < height) frame[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(i * 16 + dot.x)] = colour;
        }
      }
    }
  } else {
  // the display: a grid of dots a dot wide with a dot between, as the original's matrix is, which stays even
  // at any size the picture is drawn; twenty letters of five dots by seven, each in a cell of eight dots
  // across, in the middle of the rows
  constexpr int kPitch = 2, kGridRows = DotBoard::kDisplayHigh, kLetterTop = (kGridRows - 7) / 2;
  for (int gy = 0; gy < kGridRows; ++gy)
    for (int gx = 0; gx < DotBoard::kDisplayWide; ++gx) {
      const int letter = gx / 8, c = gx % 8 - 1, r = gy - kLetterTop;
      bool on = false;
      if (letter < kLetters && c >= 0 && c < 5 && r >= 0 && r < 7)
        on = (shape(scene.line[static_cast<std::size_t>(letter)])[static_cast<std::size_t>(r)] & (0x10 >> c)) != 0;
      const int y = view + kDisplayGap + gy * kPitch, x = gx * kPitch;  // (on the even dots, which is where the app reads them)
      if (y < height) frame[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)] = on ? lit_ : unlit_;
    }
  }
  // (a display above the table: its rows taken to the top, and its black rows under its dots)
  if (v.displayTop) {
    const auto row = [&](int y) { return frame + static_cast<std::size_t>(y) * kWidth; };
    std::rotate(frame, row(view), row(height));
    std::rotate(frame, row(kDisplayGap), row(kDisplayRows));
  }
}

Cutout DreamsScreen::ballPicture() const {
  Cutout c;
  if (!ball_.valid()) return c;
  c.width = ball_.width;
  c.height = ball_.height;
  c.rgba.assign(static_cast<std::size_t>(c.width * c.height * 4), 0);
  const auto wide = [](u8 v) { return static_cast<u8>((v << 2) | (v >> 4)); };
  const auto& palette = data_.palette();
  for (int y = 0; y < c.height; ++y)
    for (int x = 0; x < c.width; ++x) {
      if (!ball_.covers(x, y)) continue;
      const std::size_t i = static_cast<std::size_t>(y * c.width + x), p = static_cast<std::size_t>(ball_.at(x, y)) * 3;
      c.rgba[i * 4] = wide(palette[p]), c.rgba[i * 4 + 1] = wide(palette[p + 1]), c.rgba[i * 4 + 2] = wide(palette[p + 2]), c.rgba[i * 4 + 3] = 0xff;
    }
  return c;
}

void DreamsScreen::drawHd(const Scene& scene, const HdScene& extra, const dreams::PdMemory& m, const View& v, HdFrame& hd) const {
  constexpr int kHdRows = kRows + kPad;  // (the redrawn picture has the 64 black rows above the table)
  constexpr float kSwing = 25.5f * 3.14159265f / 180.0f;
  hd.reset(kWidth, v.height);
  if ((hd.ownSprites & 3) != 3) return;
  const int height = v.height, view = height - kDisplayRows, top = v.top;
  const int table = std::clamp(data_.table(), 0, 3);
  const auto off = static_cast<u16>(static_cast<int>(HdPicture::DreamPlayfield1Off) + table);
  const auto on = static_cast<u16>(static_cast<int>(HdPicture::DreamPlayfield1On) + table);
  hd.used |= (u64{1} << off) | (u64{1} << on);
  hd.size[off] = hd.size[on] = {static_cast<u16>(kWidth), static_cast<u16>(kHdRows)};

  // which lamps are lit: the colour the rules have given it is nearer its lit or its unlit one
  const TableScreen::DreamsLamps& lamps = data_.lamps();
  std::array<bool, 256> lampLit{};
  const u16 count = m.w(dreams::at::lampCount);
  for (std::size_t l = 0; l < lamps.unlit.size() / 3 && l + 1 < lampLit.size(); ++l) {
    int toLit = 0, toUnlit = 0;
    for (std::size_t part = 0; part < 3; ++part) {
      const int now = l < count ? m.b(static_cast<u16>(dreams::at::lampColours + l * 3 + part)) : 0;
      toLit += std::abs(now - (lamps.lit[l * 3 + part] & 0x3f));
      toUnlit += std::abs(now - (lamps.unlit[l * 3 + part] & 0x3f));
    }
    lampLit[l + 1] = v.lamps == kLampsLit ? true : v.lamps == kLampsOut ? false : toLit < toUnlit;
  }
  // every dot of the window is a dot of the redrawn picture, how lit taken over the dots round it
  for (int y = 0; y < view; ++y) {
    const int row = top + y;
    if (row < 0 || row >= kRows) continue;
    const int hdRow = row + kPad;
    HdPixel* out = hd.map.data() + static_cast<std::size_t>(y) * kWidth;
    for (int x = 0; x < kWidth; ++x) {
      int around = 0;
      for (int ny = std::max(hdRow - 1, 0); ny <= std::min(hdRow + 1, kHdRows - 1); ++ny)
        for (int nx = std::max(x - 1, 0); nx <= std::min(x + 1, kWidth - 1); ++nx)
          around += lampLit[lamps.areas[static_cast<std::size_t>(ny) * kWidth + static_cast<std::size_t>(nx)]];
      const u16 lit = static_cast<u16>(around * HdFrame::kLitMax / 9);
      out[x] = {static_cast<u16>(x * 8), static_cast<u16>(hdRow * 8), static_cast<u16>(off | (lit << HdFrame::kLitShift)), 0};
    }
  }
  // the plunger is shown in the original's dots
  if (scene.plungerPull > 0 && box_[2] > 4)
    for (int row = box_[1]; row < box_[1] + box_[3]; ++row) {
      const int y = row - top;
      if (y < 0 || y >= view) continue;
      for (int x = box_[0]; x < box_[0] + box_[2]; ++x) hd.map[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)] = HdPixel{};
    }
  // the flippers, turned about their hinges: Ignition's picture is 64 by 53 dots, which the
  // flipper's pictures fit
  for (std::size_t side = 0; side < 2; ++side) {
    const std::array<int, 2> axis = data_.flipperAxis(static_cast<int>(side));
    constexpr float kW = 64, kH = 53, kAxisX[2] = {9.486f, 48.514f}, kAxisY = 26.537f;
    const float left = static_cast<float>(axis[0]) - (side == 0 ? 9.0f : 48.0f), topRow = static_cast<float>(axis[1]) - 26.0f;
    HdSprite s;
    s.picture = static_cast<u16>(side);
    s.pivotFrameX = left + kAxisX[side];
    s.pivotFrameY = topRow + kAxisY - static_cast<float>(top);
    s.pivotSpriteX = kAxisX[side] / kW;
    s.pivotSpriteY = kAxisY / kH;
    s.scaleX = 1.0f / kW;
    s.scaleY = 1.0f / kH;
    const float raised = std::clamp(side == 0 ? extra.leftRaised : extra.rightRaised, 0.0f, 1.0f);
    s.angle = (side == 0 ? -1.0f : 1.0f) * 2 * kSwing * raised;  // (the left one's end rises to the right, the right one's to the left)
    s.clipTop = 0;
    s.clipBottom = static_cast<float>(view);
    hd.sprites.push_back(s);
  }
  // the ball goes last, so it passes in front of the flippers, with a faint trail just before it
  if (!scene.ball) return;
  hd.ballLayer = scene.onRamps ? 1 : 0;
  constexpr int kMargin = 3;
  const auto cover = [&](float fx, float fy) {
    if (scene.onRamps || coverShare_.empty()) return;
    const int px = static_cast<int>(std::lround(fx)), py = static_cast<int>(std::lround(fy));
    for (int oy = -kMargin; oy < 15 + kMargin; ++oy) {
      const int sy = py + oy, y = sy - top;
      if (y < 0 || y >= view || sy < 0 || sy >= kRows) continue;
      for (int ox = -kMargin; ox < 15 + kMargin; ++ox) {
        const int x = px + ox;
        if (x < 0 || x >= kWidth) continue;
        const std::size_t p = static_cast<std::size_t>(sy) * kWidth + static_cast<std::size_t>(x);
        HdPixel& pixel = hd.map[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)];
        pixel.flags = static_cast<u16>((pixel.flags & 0xff) | (coverShare_[p] << HdPixel::kCoverShift));
        if (covers_[p]) pixel.flags |= HdPixel::kHidesBall;
      }
    }
  };
  const auto ball = [&](float x, float y, float opacity) {
    HdSprite s;
    s.picture = HdSprite::kBall;
    s.pivotFrameX = x + 7.5f;
    s.pivotFrameY = y - static_cast<float>(top) + 7.5f;
    s.pivotSpriteX = s.pivotSpriteY = 0.5f;
    s.scaleX = s.scaleY = 1.0f / 15.0f;
    s.clipTop = 0;
    s.clipBottom = static_cast<float>(view);
    s.hiddenBy = HdPixel::kHidesBall;
    s.opacity = opacity;
    hd.sprites.push_back(s);
  };
  const std::size_t length = extra.trailSteps.size();
  for (std::size_t i = 0; extra.trail && i < length; ++i) {
    const float x = extra.trailSteps[i][0], y = extra.trailSteps[i][1];
    const float recent = static_cast<float>(i + 1) / static_cast<float>(length);
    const float away = std::hypot(x - extra.ballX, y - extra.ballY);
    if (away < 0.4f) continue;  // (a ball at rest keeps to itself)
    cover(x, y);
    ball(x, y, 0.22f * recent * recent * std::min(away / 2.5f, 1.0f));
  }
  cover(extra.ballX, extra.ballY);
  ball(extra.ballX, extra.ballY, 1.0f);
}

}  // namespace encore
