// The ball and the things that move with it: Pinball Illusions' routines of the main program (ILLUSION.386), written again.
// Each function says the address it comes from (an offset from the image base, as in re/illusions listings).
#include "engine/illusions/Routines.h"

namespace encore::illusions {
namespace {

// 16482: adds up a list: for each of ecx entries four bytes apart from [ebx+2], al gains the byte and ax two more
// (the width of a run and its edges); leaves the sum in ax, ebx past the list and ecx at nought.
void sumRuns(Space& m, Regs& r) {
  u32 ax = r.eax() & 0xffff;
  while (r.ecx() != 0) {
    u32 al = (ax & 0xff) + m.b(r.ebx() + 2);
    u32 ah = ((ax >> 8) & 0xff) + (al >> 8);  // adc ah, 0
    ax = ((ah & 0xff) << 8) | (al & 0xff);
    ax = (ax + 2) & 0xffff;
    r.ebx() += 4;
    r.ecx()--;
  }
  r.eax() = (r.eax() & 0xffff0000) | ax;
}

}  // namespace

void addBallRoutines(std::vector<Routine>& into) {
  into.push_back({0x16482, "sumRuns", sumRuns, (1u << Regs::EAX) | (1u << Regs::EBX) | (1u << Regs::ECX), 0, 324});
}

}  // namespace encore::illusions
