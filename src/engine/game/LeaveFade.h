#pragma once
// What happens to a table that is left, the same in both games (the original's own, cs:3a11 and cs:4f3c in Pinball
// Fantasies' tables): over 128 frames its music fades away and its picture goes dark, and then it is over.
#include <algorithm>

#include "engine/Values.h"
#include "engine/audio/MusicDriver.h"
#include "gfx/HdLayer.h"
#include "gfx/Palette.h"

namespace encore {

struct LeaveFade {
  int level = 0x100;  ///< how bright it still is, of 256

  void restart() { level = 0x100; }
  /// One frame of it: the music a step quieter every eighth frame.
  void step(MusicDriver& music) {
    level -= 2;
    if (level >= 0 && (level & 0x0f) == 0) music.volume(static_cast<u16>(level));
  }
  bool done() const { return level <= 0; }

  /// Every colour by how bright the table still is, and the redrawn pictures with them.
  void dim(Rgb* colours, HdFrame* hd) const {
    const int bright = std::max(level, 0);
    for (std::size_t i = 0; i < 256; ++i)
      colours[i] = Rgb{static_cast<u8>(colours[i].r * bright >> 8), static_cast<u8>(colours[i].g * bright >> 8), static_cast<u8>(colours[i].b * bright >> 8)};
    if (hd) {
      hd->fade.fill(static_cast<float>(bright) / static_cast<float>(0x100));
      hd->spriteTint = static_cast<float>(bright) / static_cast<float>(0x100);
    }
  }
};

}  // namespace encore
