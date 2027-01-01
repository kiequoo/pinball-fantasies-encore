#include "engine/illusions/LampPictures.h"

#include <algorithm>
#include <stdexcept>

#include "engine/illusions/IllusionsEngine.h"

namespace encore::illusions {
namespace {

constexpr u32 kListSel = 0x28c19, kSpriteSel = 0x28c25;
constexpr int kWidth = 336, kHeight = 600, kAbove = 64;  // (the card's rows above the stage's first)

u32 read32(const Space& m, u32 linear) { return m.lb(linear) | m.lb(linear + 1) << 8 | m.lb(linear + 2) << 16 | static_cast<u32>(m.lb(linear + 3)) << 24; }

/// Every lamp's byte set to `on` (0xff) or off (0), each with its shown copy the other way so that the sweeps draw it, and the sweeps run: one lamp
/// at a time, so that one whose picture is not for showing (a sprite placed out of the card) is left out and the rest are drawn.
void setAll(IllusionsEngine& engine, bool on) {
  Space& m = engine.space();
  const u8 value = on ? 0xff : 0;
  const auto sweep = [&](u32 entry) {
    m.setB(0xbad1, 0);
    Regs r;
    try {
      m.call(entry, r);
    } catch (const std::exception&) {  // (a sprite that is not for the card: the table's first, which has none)
    }
  };
  {  // 29033: the sprites of the list at 28c19, half of whose pictures are the on ones
    const u32 list = m.base(static_cast<u16>(m.w(kListSel)));
    const u32 half = std::min<u32>(read32(m, list) >> 1, 0xff);
    for (u32 i = 0; i < half; i++) {
      m.setB(0x283be + i, value);
      m.setB(0x284bd + i, static_cast<u8>(value ^ 0xff));
      m.setD(0x2909b, i);
      sweep(0x29033);
    }
  }
  {  // 28f41: the second table, 0x64 entries of eight bytes, the pictures of the list at 28c25 (twice the entry's, less one when on)
    const u32 list = m.base(static_cast<u16>(m.w(kSpriteSel)));
    const u32 pictures = read32(m, list);  // (the sprites' count)
    for (u32 i = 1; i < 0x64; i++) {
      if (i * 2 > pictures) break;
      if (m.w(i * 8 + 0x285be) == 0 && m.w(i * 8 + 0x285c0) == 0) continue;  // (an entry no lamp uses)
      m.setB(i * 8 + 0x285bd, value);
      m.setB(i * 8 + 0x285bc, static_cast<u8>(value ^ 0xff));
      m.setD(0x28fb6, i);
      sweep(0x28f41);
    }
  }
}

std::vector<u8> card(const IllusionsEngine& engine) {
  const auto& vga = engine.vga();
  std::vector<u8> out(static_cast<std::size_t>(kWidth) * kHeight);
  for (int y = 0; y < kHeight; y++)
    for (int x = 0; x < kWidth; x++) out[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)] = vga.planes[static_cast<std::size_t>(x & 3)][static_cast<std::size_t>(((y + kAbove) * 84 + (x >> 2)) & 0xffff)];
  return out;
}

}  // namespace

LampPictures lampPictures(const std::vector<u8>& snapshot) {
  LampPictures out;
  try {
    IllusionsEngine engine(snapshot);
    // (the table's own code puts its lamps in the second table as it starts: run it until it has)
    for (int i = 0; i < 90; i++) engine.frame();
    setAll(engine, false);
    out.off = card(engine);
    setAll(engine, true);
    out.on = card(engine);
  } catch (const std::exception&) {
    return {};
  }
  return out;
}

}  // namespace encore::illusions
