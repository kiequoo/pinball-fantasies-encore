#pragma once
// The routines of Pinball Illusions' program that are written again in C++ (one file a group of them, each function naming the
// address of the original it comes from). The referee hooks each one at that address: in `check` mode it runs the original, then ours
// on the same memory, and compares; in `replace` mode ours runs in its place. See docs/illusions.md, "The rewrite".
#include <vector>

#include "engine/illusions/Space.h"

namespace encore::illusions {

struct Routine {
  u32 entry;                         ///< the original's address (an offset from the image base)
  const char* name;
  void (*run)(Space&, Regs&);        ///< takes the registers at the call and leaves them as the original does (the ones in `outputs`)
  u32 outputs;                       ///< what the original leaves that its callers use: bit n a register (Regs order), bit 8 the flags
  u32 popBytes;                      ///< the bytes a `ret n` takes off the stack besides the return address
  u32 cost;                          ///< the instructions the original takes on average (the referee's check prints it); in `replace` mode the clock is credited with it
  bool video = false;                ///< draws into the video memory: the referee compares the card's planes too
  bool longRun = false;              ///< runs many frames: no note is kept of its writes, so it cannot be undone (and falls back only before it begins)
  u32 resume = 0;                    ///< not a whole routine: a stretch inside one, from its entry to this address (where the original goes on, with the stack as it is)
};

constexpr u32 kFlagsOut = 0x100;
constexpr u32 kCarryOut = 0x200;  ///< only the carry is an output (a routine the callers test with jb/jae)
constexpr u32 kNoRegs = 0;

/// Every routine ported so far.
const std::vector<Routine>& routines();

/// The object at [0x10] looks at the list of trigger areas the world keeps at +from (2c41a, 2c467), the byte +8 set to `up`.
void loadAreas(Space& m, u32 from, u8 up);

/// The groups, each in its own file.
void addBallRoutines(std::vector<Routine>& into);
void addDisplayRoutines(std::vector<Routine>& into);
void addFrameRoutines(std::vector<Routine>& into);
void addBallPictureRoutines(std::vector<Routine>& into);
void addResetRoutines(std::vector<Routine>& into);
void addBootRoutines(std::vector<Routine>& into);
/// 29889 less its wait (the display's sweeps, the balls, the moving things, the view and the flippers), for the places where nothing sets the frame's flag.
void frameDraw(Space& m, Regs& r);

}  // namespace encore::illusions
