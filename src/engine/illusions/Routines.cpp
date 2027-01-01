#include "engine/illusions/Routines.h"

#include <stdexcept>

#include "engine/illusions/TableCode.h"

namespace encore::illusions {

const std::vector<Routine>& routines() {
  static const std::vector<Routine> all = [] {
    std::vector<Routine> v;
    addBallRoutines(v);
    addDisplayRoutines(v);
    addFrameRoutines(v);
    addBallPictureRoutines(v);
    addResetRoutines(v);
    addBootRoutines(v);
    return v;
  }();
  return all;
}

void Space::call(u32 entry, Regs& regs) {
  for (const Routine& r : routines())
    if (r.entry == entry) { r.run(*this, regs); return; }
  if (entry >= kTableCodeBase) { runTableCode(*this, regs, entry); return; }
  if (!host) throw std::runtime_error("illusions: a routine of the original is called and there is no machine to run it");
  host(entry, regs);
}

}  // namespace encore::illusions
