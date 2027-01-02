// (see DreamsData.h)
#include "engine/dreams/DreamsData.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "core/Error.h"
#include "core/File.h"
#include "engine/table/Engine.h"

namespace encore {
namespace {

constexpr int kWidth = 320, kDreamsRows = 512, kRows = 576, kPitch = kWidth / 8;
/// Dreams' table stands at the bottom of this one, so that the drain is where the engine's is.
constexpr int kTop = kRows - kDreamsRows;
/// PD.EXE's maps' segment (1450), to the next one.
constexpr std::size_t kMapSegment = 0x1450 * 16, kMapSegmentSize = 0x6d90;

/// PD.EXE: the header's size, and the segment the tables' palettes are in.
constexpr std::size_t kHeader = 1024, kPaletteSegment = 0x70c * 16, kTitlePalette = 0x2e50;

/// PD.EXE's sound segment (pd:CODE:1c0d), and where its lists are in it, each a word for each
/// table: pointers to the jingles' places at 3ae, the effects' samples at 4ba7 and the tunes'
/// places at 3a2 (from its third word), the main tunes a byte each at 3ba, and the effects'
/// period at 4baf.
constexpr std::size_t kSoundSegment = 0x1c0d * 16, kJingleList = 0x3ae, kEffectList = 0x4ba7, kTuneList = 0x3a2 + 2 * 2,
                      kMainTune = 0x3ba, kEffectPeriod = 0x4baf, kSoundSize = 0x4c10;
/// PDTIT.VGA: 320 by 200, a byte a dot, with 240 colours in PD.EXE (pd:496f). Ignition's banner is
/// its first rows.
constexpr int kTitleWidth = 320, kTitleRows = 200, kBannerRows = 44, kBannerStep = 45, kTitleColours = 240;

/// And the ball's picture: for each of the video card's four planes a count of rows, then each
/// row as a skip, a count and that many bytes, every one a dot four along from the last.
constexpr std::size_t kBallShape = 0x12724, kPlungerShape = 0x12851;  ///< (ds:7d94 and ds:7ec1: the sprites at pd:7c4a and pd:7caa)
constexpr int kBallSize = 15, kPlungerWidth = 9, kPlungerHeight = 22;

/// How wide a sprite of four planes of `rows` rows is: to the furthest dot any of its rows has (a row is a skip, a count, the dots).
int spriteWidth(ByteView exe, std::size_t at, int rows) {
  int width = 0;
  for (int plane = 0; plane < 4; ++plane) {
    if (at >= exe.size() || exe[at] != rows) throw DataError("PD.EXE's sprite is not where it should be");
    ++at;
    for (int y = 0; y < rows; ++y) {
      if (at + 2 > exe.size()) throw DataError("PD.EXE is too short");
      const int skip = exe[at], count = exe[at + 1];
      width = std::max(width, (skip + count) * 4);
      at += 2 + static_cast<std::size_t>(count);
    }
  }
  return width;
}

/// A sprite of the video card's four planes, as PD.EXE draws the ball (pd:4ec1) and the plunger: `width` by `height`
/// dots, the dots it does not draw left clear.
BallSprite readSprite(ByteView exe, std::size_t at, int width, int height) {
  BallSprite ball;
  ball.width = width;
  ball.height = height;
  ball.pixels.assign(static_cast<std::size_t>(width * height), 0);
  ball.opaque.assign(static_cast<std::size_t>(width * height), 0);
  const auto next = [&] {
    if (at >= exe.size()) throw DataError("PD.EXE is too short");
    return exe[at++];
  };
  for (int plane = 0; plane < 4; ++plane) {
    const int rows = next();
    if (rows != height) throw DataError("PD.EXE's sprite is not where it should be");
    for (int y = 0; y < rows; ++y) {
      const int skip = next(), count = next();
      for (int i = 0; i < count; ++i) {
        const int x = (skip + i) * 4 + plane;
        const u8 colour = next();
        if (x >= width) throw DataError("PD.EXE's sprite is not where it should be");
        ball.pixels[static_cast<std::size_t>(y * width + x)] = colour;
        ball.opaque[static_cast<std::size_t>(y * width + x)] = 1;
      }
    }
  }
  return ball;
}
constexpr int kFrames = 5, kLevel = 2;  ///< a flipper's pictures, and the one that lies level
/// How far a flipper swings to either side of level, in radians.
constexpr float kSwing = 25.5f * 3.14159265f / 180.0f;

/// What differs between the tables' playfields. Places are in Dreams' dots.
struct Layout {
  const char* ext;            ///< the picture's and maps' extension
  std::size_t palette;        ///< in the palettes' segment (the word at 91bf its set-up writes)
  int colours;                ///< 64 and the word at 8e96
  std::size_t flipperPlaces;  ///< in the file: the places of the flippers' pictures (the word at 7cca)
  bool ramps;                 ///< whether it has a second level
};

/// Pinball Dreams 2's: what its set-ups write (PD2.EXE, read by re/genpd2setup.py): the palette's place (91bf), the
/// colours (8e96, and the 64 that Dreams adds) and the flippers' places (7cca, a place in the data segment; in the
/// 1993 layout the image is built in, it is the file offset).
Layout layoutOfPd2(int table) {
  static const char* const kExt[4] = {"UND", "SFR", "MNG", "STT"};
  if (table < 0 || table > 3) throw DataError("that Dreams 2 table is not ported");
  constexpr std::size_t kData = 0x0a59 * 16 + kHeader;  // the data segment in the image legacyPdExe builds
  return {kExt[table], dreams::pd2SetupWord(table, 0x91bf), 64 + dreams::pd2SetupWord(table, 0x8e96), kData + dreams::pd2SetupWord(table, 0x7cca), true};
}

const Layout& layoutOf(int table) {
  static const Layout layouts[4] = {
      {"IGN", 0x1ea8, 125, 0x1265c, false},
      {"STW", 0x20d6, 110, 0x126c0, true},
      {"BBX", 0x22aa, 115, 0x126c0, true},
      {"NTM", 0x249c, 126, 0x126c0, true},
  };
  if (table < 0 || table > 3) throw DataError("that Dreams table is not ported");
  return layouts[table];
}

Bytes need(const std::filesystem::path& path) {
  auto bytes = file::readAll(path);
  if (!bytes) throw DataError("cannot read " + path.string());
  return std::move(*bytes);
}

/// Where a flipper turns about. PD.EXE draws it as five pictures, each its level one turned; so
/// the pictures are one shape and one point stands still between any two of them. That point is
/// found from where the lit dots lie (their middle, and the way their length runs) in the
/// picture at rest and in the one raised.
struct Axis { int x, y; };
Axis axisBetween(const TableScreen::Bat& rest, const TableScreen::Bat& raised) {
  struct Lie { double x, y, angle; };
  const auto lie = [](const TableScreen::Bat& bat) {
    double sx = 0, sy = 0;
    long n = 0;
    for (int y = 0; y < bat.height; ++y)
      for (int x = 0; x < bat.width; ++x)
        if (bat.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(bat.width) + static_cast<std::size_t>(x)])
          sx += bat.x + x, sy += bat.y + y, ++n;
    if (n == 0) throw DataError("a flipper's picture has nothing in it");
    const double mx = sx / static_cast<double>(n), my = sy / static_cast<double>(n);
    double xx = 0, yy = 0, xy = 0;
    for (int y = 0; y < bat.height; ++y)
      for (int x = 0; x < bat.width; ++x)
        if (bat.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(bat.width) + static_cast<std::size_t>(x)]) {
          const double dx = bat.x + x - mx, dy = bat.y + y - my;
          xx += dx * dx, yy += dy * dy, xy += dx * dy;
        }
    return Lie{mx, my, 0.5 * std::atan2(2 * xy, xx - yy)};
  };
  const Lie a = lie(rest), b = lie(raised);
  double turn = b.angle - a.angle;
  while (turn > 1.57079633) turn -= 3.14159265;
  while (turn < -1.57079633) turn += 3.14159265;
  if (std::abs(turn) < 0.17453293) throw DataError("a flipper's pictures hardly turn");
  const double c = std::cos(turn), s = std::sin(turn);
  const double bx = b.x - (c * a.x - s * a.y), by = b.y - (s * a.x + c * a.y);
  const double d = (1 - c) * (1 - c) + s * s;
  return {static_cast<int>(std::lround(((1 - c) * bx - s * by) / d)), static_cast<int>(std::lround((s * bx + (1 - c) * by) / d))};
}

void set(Bytes& mask, int x, int y) { mask[static_cast<std::size_t>(y) * kPitch + (x >> 3)] |= static_cast<u8>(0x80 >> (x & 7)); }

}  // namespace

DreamsData DreamsData::load(const std::filesystem::path& dir, int table) {
  // (a folder with PD2.EXE is Pinball Dreams 2's, which has four tables of its own, numbered 0 to 3 as PD2.EXE does)
  const bool pd2 = file::findCaseInsensitive(dir, "PD2.EXE").has_value();
  const std::string program = pd2 ? "PD2.EXE" : "PD.EXE";
  const Layout layout = pd2 ? layoutOfPd2(table) : layoutOf(table);
  const std::string ext = layout.ext;
  const Bytes exe = dreams::legacyPdExe(dir / program), art = need(dir / ("TABLE2M." + ext));
  if (art.size() != static_cast<std::size_t>(kWidth) * kDreamsRows) throw DataError("TABLE2M." + ext + " is not a table's picture");
  if (exe.size() < kHeader + kPaletteSegment + layout.palette + static_cast<std::size_t>(layout.colours) * 3)
    throw DataError("PD.EXE is too short");

  DreamsData s;
  s.table_ = table;
  s.pd2_ = pd2;
  s.picture_.assign(static_cast<std::size_t>(kWidth) * kRows, 0);
  std::copy(art.begin(), art.end(), s.picture_.begin() + static_cast<std::ptrdiff_t>(kTop) * kWidth);
  {
    // The segments and letters are in the colours' segment. A segment is a group of a count, the
    // bytes it takes and that many offsets into video memory (80 bytes a row), or a lone 0 for none;
    // there are four sets of sixteen, one for each plane of the card: a byte's dot in plane p is the
    // dot at 4 * byte + p.
    constexpr std::size_t kLists = 0x1900, kLetters = 0x1ab8, kLetterCount = 63;
    const std::size_t base = kHeader + kPaletteSegment;
    if (exe.size() < base + kLetters + kLetterCount * 16) throw DataError("PD.EXE is too short");
    std::size_t at = base + kLists;
    for (std::size_t plane = 0; plane < 4; ++plane)
      for (auto& dots : s.segments_.dots) {
        const u16 n = rd16le(exe, at);
        at += 2;
        if (n == 0) continue;
        at += 2;
        for (u16 i = 0; i < n && at + 2 <= base + kLetters; ++i, at += 2) {
          const u16 offset = rd16le(exe, at);
          dots.push_back({static_cast<u8>((offset % 80) * 4 + plane), static_cast<u8>(offset / 80)});
        }
      }
    for (std::size_t i = 0; i < kLetterCount; ++i) {
      std::array<u8, 16> letter{};
      std::copy_n(exe.data() + base + kLetters + i * 16, 16, letter.begin());
      s.segments_.letters.push_back(letter);
    }
  }
  // As PD.EXE loads it (pd:CODE:2959): the table's colours, black up to 128, and the first 64
  // twice more.
  const u8* from = exe.data() + kHeader + kPaletteSegment + layout.palette;
  if (pd2) {
    // (Pinball Dreams 2's table has all 256 colours of its own, for the picture and for what stands over the ball)
    std::copy_n(from, 256 * 3, s.palette_.begin());
  } else {
    std::copy_n(from, layout.colours * 3, s.palette_.begin());
    std::copy_n(from, 64 * 3, s.palette_.begin() + 128 * 3);
    std::copy_n(from, 64 * 3, s.palette_.begin() + 192 * 3);
  }

  // The lamps: the colours from 40h, as many as the table has past the 64 of its artwork, in their
  // unlit values (which are in the palette) and then, in PD.EXE, their lit ones (pd:0e08: the word
  // at 8e98 and the one at 8e9a, which are that far apart for every table).
  const int lampCount = layout.colours - 64;
  // (Pinball Dreams 2 keeps a table's lit colours 0x240 bytes after the unlit ones: the words at 8e98 and 8e9a say where)
  const std::size_t litAt = pd2 ? static_cast<std::size_t>(dreams::pd2SetupWord(table, 0x8e9a) - dreams::pd2SetupWord(table, 0x8e98)) : static_cast<std::size_t>(lampCount) * 3;
  if (exe.size() < kHeader + kPaletteSegment + layout.palette + static_cast<std::size_t>(64 * 3) + litAt + static_cast<std::size_t>(lampCount) * 3)
    throw DataError("PD.EXE is too short");
  s.lamps_.table = table;
  s.lamps_.unlit.assign(from + 64 * 3, from + 64 * 3 + lampCount * 3);
  s.lamps_.lit.assign(from + 64 * 3 + litAt, from + 64 * 3 + litAt + lampCount * 3);
  // Which lamp each dot belongs to. Where the artwork dithers a lamp against what is behind it,
  // a gap with three or four neighbours of one lamp is taken into it (as TableScreen does for the
  // Fantasies tables), so that a redrawn picture does not show a chequerboard of lit and unlit.
  {
    const auto lampOf = [&](int x, int y) -> int {
      if (x < 0 || y < 0 || x >= kWidth || y >= kRows) return 0;
      const int c = s.picture_[static_cast<std::size_t>(y) * kWidth + x];
      return c >= 0x40 && c < 0x40 + lampCount ? c - 0x40 + 1 : 0;
    };
    s.lamps_.areas.assign(static_cast<std::size_t>(kWidth) * kRows, 0);
    for (int y = 0; y < kRows; ++y)
      for (int x = 0; x < kWidth; ++x) {
        int lamp = lampOf(x, y);
        if (!lamp) {
          const int around[4] = {lampOf(x - 1, y), lampOf(x + 1, y), lampOf(x, y - 1), lampOf(x, y + 1)};
          for (const int candidate : around) {
            if (!candidate) continue;
            if (std::count(around, around + 4, candidate) >= 3) lamp = candidate;
          }
        }
        s.lamps_.areas[static_cast<std::size_t>(y) * kWidth + x] = static_cast<u8>(lamp);
      }
  }

  if (layout.ramps) {
    // The colours from 128 are what stands over a ball below (pd:CODE:469f).
    s.cover_.assign(static_cast<std::size_t>(kPitch) * kRows, 0);
    for (int y = 0; y < kRows; ++y)
      for (int x = 0; x < kWidth; ++x)
        if (s.picture_[static_cast<std::size_t>(y) * kWidth + x] >= 128) set(s.cover_, x, y);
  }
  // the ball's maps, as PD.EXE loads them into their segment (pd:06ed)
  if (exe.size() < kHeader + kMapSegment + kMapSegmentSize) throw DataError("PD.EXE is too short");
  s.mapSegment_.assign(exe.begin() + kHeader + kMapSegment, exe.begin() + kHeader + kMapSegment + kMapSegmentSize);
  s.lowerMap_ = need(dir / ("TBLDETLO." + ext));
  if (layout.ramps) s.upperMap_ = need(dir / ("TBLDETHI." + ext));
  if (dreams::PdPhysics::kLowerMap + s.lowerMap_.size() > dreams::PdPhysics::kUpperMap ||
      dreams::PdPhysics::kUpperMap + s.upperMap_.size() > kMapSegmentSize)
    throw DataError("the collision maps are too long");
  s.memory_ = dreams::PdMemory::load(dir / program);
  s.ball_ = readSprite(exe, kBallShape, kBallSize, kBallSize);
  // (Pinball Dreams 2's plunger is another picture, of 24 rows)
  const int plungerRows = pd2 ? exe.at(kPlungerShape) : kPlungerHeight;
  s.plunger_ = readSprite(exe, kPlungerShape, pd2 ? spriteWidth(exe, kPlungerShape, plungerRows) : kPlungerWidth, plungerRows);
  if (exe.size() < kHeader + kSoundSegment + kSoundSize) throw DataError("PD.EXE is too short");
  const u8* sound = exe.data() + kHeader + kSoundSegment;
  const auto list = [&](std::size_t pointer, auto& into) {
    const std::size_t at = static_cast<std::size_t>(sound[pointer] | sound[pointer + 1] << 8);
    if (at + into.size() > kSoundSize) throw DataError("PD.EXE's sound lists are not where they should be");
    std::copy_n(sound + at, into.size(), into.begin());
  };
  const std::size_t n = static_cast<std::size_t>(table);
  list(kJingleList + 2 * n, s.sounds_.jingles);
  list(kEffectList + 2 * n, s.sounds_.effects);
  list(kTuneList + 2 * n, s.sounds_.tunes);
  s.sounds_.mainTune = sound[kMainTune + n];
  s.sounds_.period = static_cast<u16>(sound[kEffectPeriod + 2 * n] | sound[kEffectPeriod + 2 * n + 1] << 8);
  s.music_ = need(dir / ("LEVEL" + std::to_string(table + 1) + ".MOD"));
  // (Deluxe's has the banners as the first rows of its picture of them all, SELECT.VGA; Pinball Dreams 2 shows none: its tables
  // are named by the menu)
  if (pd2) {
    s.title_.assign(static_cast<std::size_t>(kTitleWidth) * kTitleRows, 0);
  } else if (file::findCaseInsensitive(dir, "PDTIT.VGA")) {
    s.title_ = need(dir / "PDTIT.VGA");
  } else {
    s.title_ = need(dir / "SELECT.VGA");
    if (s.title_.size() < static_cast<std::size_t>(kTitleWidth) * kTitleRows) throw DataError("SELECT.VGA is not the tables' banners");
    s.title_.resize(static_cast<std::size_t>(kTitleWidth) * kTitleRows);
  }
  if (s.title_.size() != static_cast<std::size_t>(kTitleWidth) * kTitleRows) throw DataError("PDTIT.VGA is not the tables' banners");
  if (exe.size() < kHeader + kPaletteSegment + kTitlePalette + 768) throw DataError("PD.EXE is too short");
  std::copy_n(exe.data() + kHeader + kPaletteSegment + kTitlePalette, kTitleColours * 3, s.titleColours_.begin());
  const Bytes spr = need(dir / "FLIPPERS.SPR");
  if (exe.size() < layout.flipperPlaces + 2 * kFrames * 10) throw DataError("PD.EXE is too short");
  for (int side = 0; side < 2; ++side) {
    std::vector<TableScreen::Bat> frames;
    for (int f = side * kFrames; f < (side + 1) * kFrames; ++f) {
      // a word for each picture saying where it is: its width, its height, its dots
      if (spr.size() < 2u * f + 2) throw DataError("FLIPPERS.SPR is too short");
      const std::size_t from = rd16le(spr, 2u * f);
      if (from + 4 > spr.size()) throw DataError("FLIPPERS.SPR is too short");
      TableScreen::Bat bat;
      bat.width = rd16le(spr, from);
      bat.height = spr[from + 2];
      const std::size_t dots = static_cast<std::size_t>(bat.width) * bat.height;
      if (from + 4 + dots > spr.size()) throw DataError("FLIPPERS.SPR is too short");
      bat.x = rd16le(exe, layout.flipperPlaces + 10u * f);
      bat.y = rd16le(exe, layout.flipperPlaces + 10u * f + 4) + kTop;
      for (std::size_t i = 0; i < dots; ++i) bat.pixels.push_back(spr[from + 4 + i] & 0x7f);
      frames.push_back(std::move(bat));
    }
    s.bats_.push_back(std::move(frames));
  }
  for (int side = 0; side < 2; ++side) {
    const auto& frames = s.bats_[static_cast<std::size_t>(side)];
    const Axis axis = axisBetween(frames.front(), frames.back());
    s.axes_[static_cast<std::size_t>(side)] = {axis.x, axis.y - kTop};
  }
  return s;
}

}  // namespace encore
