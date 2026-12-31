#pragma once
// The table programs (T00n.BPC) hold a little code of their own: the bonus screen, the start of a ball. It is a few dozen instruction forms of the 386 and nothing else
// (moves, address arithmetic, the decimal adds of the scores, calls to the main program's routines through its table of them), so it is run here, from the player's own file as it is
// in the program's memory, and its calls into the main program go to our routines.
#include "Space.h"

namespace encore::illusions {

/// The table code lies at and above this offset of the program's memory (the main program is below it).
constexpr u32 kTableCodeBase = 0x700000;

/// Runs the table code at `entry` until its `ret`, with these registers and flags; they come back as the code leaves them.
void runTableCode(Space& m, Regs& regs, u32 entry);

}  // namespace encore::illusions
