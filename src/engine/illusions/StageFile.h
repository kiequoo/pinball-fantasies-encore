#pragma once
// A table's picture as the game keeps it on disk (DATA\S00n\STAGE.M, see docs/illusions.md): 384 dots across and 600 rows, eight bitplanes, each row's
// planes one after another (48 bytes a plane), the first plane the lowest bit of a dot's colour and the high bit of a byte the leftmost dot.
#include <cstddef>
#include <vector>

#include "core/Types.h"

namespace encore::illusions {

constexpr int kStageWidth = 384, kStageHeight = 600;

/// The picture's colour indexes, a byte a dot, top row first; empty if the file is not the size of a stage.
inline std::vector<u8> readStage(const u8* bytes, std::size_t size) {
  constexpr std::size_t kPlane = kStageWidth / 8;
  if (size != static_cast<std::size_t>(kStageHeight) * 8 * kPlane) return {};
  std::vector<u8> out(static_cast<std::size_t>(kStageWidth) * kStageHeight);
  for (int y = 0; y < kStageHeight; y++)
    for (int plane = 0; plane < 8; plane++) {
      const u8* row = bytes + (static_cast<std::size_t>(y) * 8 + static_cast<std::size_t>(plane)) * kPlane;
      for (int x = 0; x < kStageWidth; x++)
        if ((row[x >> 3] >> (7 - (x & 7))) & 1) out[static_cast<std::size_t>(y) * kStageWidth + static_cast<std::size_t>(x)] |= static_cast<u8>(1u << plane);
    }
  return out;
}

}  // namespace encore::illusions
