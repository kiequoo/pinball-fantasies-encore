#pragma once
// A ball's turn as PD.EXE has it: served to the plunger (pd:0548, Deluxe's pd:04e6), lost (pd:1639) and counted (BonusCount), a
// locked ball given back or another served after it (pd:189b). Steps of the script of waits that set the flow's state and
// PD.EXE's memory; what the ball does between them, and what comes next, are the game's, called back.
#include <functional>
#include <memory>

#include "engine/dreams/BonusCount.h"
#include "engine/dreams/DreamsData.h"
#include "engine/dreams/FlowState.h"
#include "engine/dreams/PdPhysics.h"
#include "engine/dreams/PdRules.h"
#include "engine/dreams/WaitScript.h"

namespace encore {

class BallFlow {
 public:
  struct Calls {
    std::function<void(bool plunger)> rollBall;  ///< a frame of the ball
    std::function<void()> gameOver;              ///< every player has had the last ball
  };
  /// The memory, the rules and the ball are made with the game's machine (and again with each game): so they are held as their
  /// owner holds them.
  BallFlow(const DreamsData& data, const std::unique_ptr<dreams::PdMemory>& memory, const std::unique_ptr<dreams::PdRules>& rules,
           const std::unique_ptr<dreams::PdPhysics>& ball, WaitScript& script, FlowState& flow, BonusCount& bonus, Calls calls)
      : data_(data), memory_(memory), rules_(rules), ball_(ball), script_(script), flow_(flow), bonus_(bonus),
        rollBall_(std::move(calls.rollBall)), gameOver_(std::move(calls.gameOver)) {}

  /// A ball served: everything is put right for the player, the jingles are played, and the ball waits in the lane.
  void begin();
  /// The ball is lost: it runs on a moment, and then a locked ball comes back, or the bonus is counted and the next ball played.
  void lost();
  /// The bonus is counted: the next player, the next ball, or the end of the game (pd:1844).
  void next();
  /// A locked ball is given back, or a new one served, a moment after.
  void holdAndRelease();

 private:
  void afterLost();
  bool lockedBallWaits() const;
  void serveAfterLock();

  const DreamsData& data_;
  const std::unique_ptr<dreams::PdMemory>& memory_;
  const std::unique_ptr<dreams::PdRules>& rules_;
  const std::unique_ptr<dreams::PdPhysics>& ball_;
  WaitScript& script_;
  FlowState& flow_;
  BonusCount& bonus_;
  std::function<void(bool)> rollBall_;
  std::function<void()> gameOver_;
};

}  // namespace encore
