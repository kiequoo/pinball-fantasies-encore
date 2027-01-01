#pragma once
// The table's picture on the card with every lamp's sprite off, and with every one on (the game draws a lamp as one of two sprites, the byte of each in
// its table at 283be and, for those not placed on a multiple of four dots, 285bd). Made from the table's start-up snapshot by setting every byte and
// running the program's own sweeps (29033 and 28f41) on a copy of it, after the table has run a while (it fills the second table as it starts). Each is 336 by 600 colour indexes, the stage's rows from the first.
#include <vector>

#include "core/Types.h"

namespace encore::illusions {

struct LampPictures {
  std::vector<u8> off, on;
  bool valid() const { return !off.empty() && off.size() == on.size(); }
};

LampPictures lampPictures(const std::vector<u8>& snapshot);

}  // namespace encore::illusions
