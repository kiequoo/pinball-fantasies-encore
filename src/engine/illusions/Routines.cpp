#include "engine/illusions/Routines.h"

namespace encore::illusions {

const std::vector<Routine>& routines() {
  static const std::vector<Routine> all = [] {
    std::vector<Routine> v;
    addBallRoutines(v);
    return v;
  }();
  return all;
}

}  // namespace encore::illusions
