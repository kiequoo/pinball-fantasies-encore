#pragma once
// The ball's pictures are drawn by code the program has in its memory, one routine for each shape, written out pixel by pixel (the draw routines at
// 36320 and the three after it, the erase routines at 371a0 and so on, and the fills at 2601d..). They use a few dozen forms of the 386's
// instructions and nothing else. This runs them: the code is read from the program's memory as it is there, so the shapes stay the player's own.
#include <stdexcept>
#include <vector>

#include "Space.h"

namespace encore::illusions {

struct PixelRegs {
  u32 r[8]{};            ///< eax ecx edx ebx esp ebp esi edi (Regs order)
  u32 es = 0, fs = 0, gs = 0, ds = 0;  ///< the segments' linear bases
  bool cf = false, zf = false;
};

/// Runs the code at `entry` (an offset in the program's memory) until its `ret`.
void runPixelCode(Space& m, u32 entry, PixelRegs& regs);

}  // namespace encore::illusions
