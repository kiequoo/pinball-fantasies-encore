#pragma once
// Pinball Illusions' table start-up with no machine: the program's image and its relocations as the DOS extender's loader leaves them, the extender's
// services (memory, selectors, files of the library) as a small model, and our own routines (Boot.cpp) run in the order the original's start-up runs them,
// to the first frame of the table (docs/illusions.md). What comes out is the snapshot the engine starts from (IllusionsEngine).
#include <cstdint>
#include <vector>

#include "data/PmaxLibrary.h"

namespace encore::illusions {

/// The snapshot of the table (1 to 4) for `players` players (0: at the start screen, before a game is asked for), as the engine reads it. Throws if the library lacks a file or the start-up needs a routine that is not ours.
std::vector<std::uint8_t> nativeSnapshot(const PmaxLibrary& library, int table, int players);

}  // namespace encore::illusions
