#pragma once
// Where a Pinball Dreams game is in its flow, which the steps that run it (a ball served, lost and counted, the next
// player, the game over) set and the frame of the ball and the screen read.
#include "core/Types.h"

namespace encore {

struct FlowState {
  /// The ball's frames after it is lost, before it is counted (pd:1639 and Deluxe's pd:15f4 call the ball's frame 17 times).
  static constexpr int kRolls = 17;
  enum class Mode { Attract, Game, Over, Name };
  enum class Phase { Intro, Lane, Play, Lost };

  Mode mode = Mode::Attract;
  Phase phase = Phase::Intro;
  int players = 1, player = 1, ballNumber = 1;
  bool tilted = false, lost = false;
  bool hidden = true;     ///< the ball is not on the table (waiting to be served, lost, or held by a hole)
  bool held = false;      ///< a hole has the ball
  bool releasing = false; ///< a locked ball is on its way back
  bool mayJoin = false;   ///< another player may still be added (before the first ball is lost)
  int lockFrames = 0;     ///< frames a lock has waited to give a ball back or serve another
  int rolled = kRolls;    ///< frames the lost ball has run on
  u8 song = 0;            ///< the tune the table is on, which a jingle goes back to
};

}  // namespace encore
