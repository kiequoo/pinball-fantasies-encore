#pragma once
// The bonus counted when a ball is lost (pd:2f7a on): first as often over as its multiplier, then a digit at a time on to the
// score, and then what the millions earned are worth (pd:17ca), a step of the script of waits at a time. It reads and writes
// PD.EXE's memory, runs the rules' display and counting, and tells when it is over; it knows nothing of the rest of the flow.
#include <functional>
#include <memory>

#include "engine/dreams/PdRules.h"
#include "engine/dreams/WaitScript.h"

namespace encore {

class BonusCount {
 public:
  /// The memory and the rules are made when the game's machine is (and the rules again with each game): so they are held as
  /// their owner holds them.
  BonusCount(const std::unique_ptr<dreams::PdMemory>& memory, const std::unique_ptr<dreams::PdRules>& rules, WaitScript& script)
      : memory_(memory), rules_(rules), script_(script) {}
  /// Counts the bonus of the player whose record the rules have, and calls `done` when it is all counted.
  void begin(std::function<void()> done);

 private:
  void bonus();
  void multiplierStep(int left, unsigned char digit);
  void toCount();
  void afterBonus();
  void millions();

  const std::unique_ptr<dreams::PdMemory>& memory_;
  const std::unique_ptr<dreams::PdRules>& rules_;
  WaitScript& script_;
  std::function<void()> done_;
};

}  // namespace encore
