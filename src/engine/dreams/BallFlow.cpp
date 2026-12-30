#include "engine/dreams/BallFlow.h"

#include <algorithm>

#include "engine/dreams/FlowCodes.h"

namespace encore {
namespace {

namespace pd = dreams::at;
using namespace dreams::flow;
using Phase = FlowState::Phase;

}  // namespace

/// A ball served (the state at pd:0548): everything is put right for the player, the jingles are
/// played, and then the ball waits in the lane for the plunger.
void BallFlow::begin() {
  dreams::PdMemory& m = *memory_;
  // (pd:185f gives the next player's number and bit, but its record is the last player's still while the ball is
  // put back, pd:0fe0: it is the last ball's bonus that pd:1b57 clears; the serve's own state takes the record)
  const u16 last = m.w(pd::playerRecord);
  rules_->setPlayer(flow_.player - 1);
  const u16 next = m.w(pd::playerRecord);
  m.w(pd::playerRecord, last);
  flow_.keptBonus = m.b(0x8f6f) != 0 && m.b(0x8f62) == 0 ? last : 0;
  rules_->resetBall();  // pd:0fe0
  // (its five frames of lamps are the last player's still; the serve's own state takes the new record, pd:0554)
  ball_->mapCode(0xfd);  // the playfield's map and lists
  m.b(0x8f6d, 0);
  flow_.tilted = flow_.lost = flow_.held = flow_.releasing = false;
  flow_.hidden = false;
  flow_.lockFrames = 0;
  flow_.rolled = FlowState::kRolls;
  flow_.phase = Phase::Intro;
  flow_.introFrames = 0;
  flow_.song = data_.sounds().jingles[kPlungerJingle];
  flow_.lead = rules_->resetLamps;
  script_.after(flow_.lead + 1, [this, next] { memory_->w(pd::playerRecord, next); });  // (after the lead frames' last, which the old record's lamps still see: pd:0559)
  flow_.introEnd = flow_.lead + (m.deluxe ? 330 : 220);  // (Deluxe has one more frame, without lamps)  // (Deluxe's pd:04e6 waits 105, 180 and 45 frames, 1993's pd:0548 45, 130 and 45)
  script_.after(m.deluxe ? 104 : 44, [this] { memory_->b(kJingleRequest, kNewGameJingle); });
  script_.after(m.deluxe ? 180 : 130, [this] { memory_->b(kSoundRequest, kNewBallEffect); });
  script_.after(45, [this] { memory_->b(kJingleRequest, kPlungerJingle); });
  script_.after(70, [] {});
  if (m.deluxe) script_.after(15, [this] {  // (15 frames, the last of them the lane's first)
      // (the ball and the layers are drawn once the wait is over, pd:053a)
    memory_->w(0x9211, memory_->w(0x9211) | 1);
    memory_->b(0x7c4a, memory_->b(0x7c4a) | 3);
  });
  script_.after(0, [this] {
    flow_.phase = Phase::Lane;
    // (Deluxe's flippers are off from the loop's fifth frame until the ball is out of the lane, pd:054b to pd:05b8; 1993's are not)
    if (memory_->deluxe) script_.after(4, [this] { if (flow_.phase == Phase::Lane) memory_->b(0x8f95, 0xff); });
    flow_.firstLane = true;  // (this frame is the frame before the loop and the loop's first together: one tick fewer)
    for (int i = 0; i < 3; ++i) ball_->step();
    rollBall_(false);  // (pd:0594: one more frame of the ball before the loop: the plunger is the loop's own, pd:131e)
  });
}

bool BallFlow::lockedBallWaits() const {
  const dreams::PdMemory& m = *memory_;
  // PD.EXE still says a ball is locked after it has given the last one back (its list of locks
  // ends in FFFFh, which it reads as a full one), and would then give back a ball from nowhere:
  // only a lock with a ball in it counts here.
  bool locked = false;
  for (u16 lock = m.w(0x8990); !(m.w(lock) & 0x8000); lock = static_cast<u16>(lock + 6)) locked = locked || (m.w(static_cast<u16>(lock + 4)) & 0x8000) != 0;
  return locked;
}

/// A ball is lost (pd:1639): it runs on a moment, the lost ball is told, and then a locked ball comes back,
/// or the bonus is counted and the next ball is played.
void BallFlow::lost() {
  dreams::PdMemory& m = *memory_;
  flow_.phase = Phase::Lost;
  flow_.rolled = 0;
  m.b(kJingleRequest, 0x80);
  m.b(0x8f95, 0xff);
  script_.after(0, [this] { memory_->w(0x9211, static_cast<u16>(memory_->w(0x9211) & 0xfffe)); });  // (the ball is not drawn: pd:1643, in the stage after the drain's own)
  script_.until([this] { return flow_.rolled >= FlowState::kRolls - 1; });  // (the last of them is this frame's own)
  script_.after(0, [this] {
    const u16 record = memory_->w(pd::playerRecord);  // the bonus, kept for the count a held bonus makes twice
    for (u16 i = 0; i < 8; ++i) memory_->b(static_cast<u16>(0x8e82 + i), memory_->b(static_cast<u16>(record + 8 + i)));
  });
  script_.after(25, [this] {
    memory_->b(kSoundRequest, kLostEffect);
    memory_->b(kJingleRequest, kLostJingle);
  });
  script_.after(0, [this] { afterLost(); });
}

void BallFlow::afterLost() {
  dreams::PdMemory& m = *memory_;
  if (!flow_.tilted && m.b(pd::ballLocked) != 0 && lockedBallWaits()) {  // a locked ball comes back in its place
    rules_->releaseLocked();
    m.b(kDrained, 0);
    flow_.lost = false;
    flow_.held = flow_.releasing = true;
    flow_.hidden = true;
    flow_.lockFrames = 0;
    flow_.rolled = FlowState::kRolls;
    flow_.phase = Phase::Play;
    return;
  }
  m.w(0x9bf0, 0);
  rules_->lampsOut();
  m.b(0x8f95, 0xff);
  m.b(0x8f6d, 0xff);
  rules_->showTextAt(m.w(0x89ac));  // the ball is lost
  flow_.hidden = true;
  // (pd:16cf waits twice a time round, pd:2a14 for one frame and pd:2a2c for another, 70 times)
  script_.after(0x8c, [this] {
    if (flow_.tilted) next();
    else bonus_.begin([this] { next(); });
  });
}

/// A locked ball is given back, or a new one served, a moment after (pd:189b).
void BallFlow::holdAndRelease() {
  dreams::PdMemory& m = *memory_;
  if (m.b(pd::lockPending) == 0) {
    flow_.lockFrames = 0;
  } else if (!rules_->busy() && ++flow_.lockFrames >= 60 / 3) {
    flow_.lockFrames = 0;
    if (flow_.releasing) {
      flow_.releasing = false;
      m.b(pd::lockPending, 0);
      m.b(pd::ballHeld, 0);
    } else {
      serveAfterLock();
      return;
    }
  }
  // the rules hold the ball and give it out again where it is to go
  const bool hold = m.b(pd::ballHeld) != 0 || rules_->busy();
  if (hold && !flow_.held && !flow_.hidden) {
    flow_.held = true;
    flow_.hidden = true;
  }
  if (flow_.held && !hold) {
    flow_.held = false;
    flow_.hidden = false;
  }
}

/// A ball locked away: another is served to the plunger.
void BallFlow::serveAfterLock() {
  dreams::PdMemory& m = *memory_;
  ball_->mapCode(0xfd);
  rules_->toStart();
  rules_->newBall();  // (with a ball locked, only what is the ball's own)
  m.b(kDrained, 0);
  flow_.held = false;
  flow_.hidden = true;
  flow_.phase = Phase::Intro;
  flow_.song = data_.sounds().jingles[kPlungerJingle];
  m.b(kSoundRequest, kNewBallEffect);
  script_.after(20, [this] {
    flow_.hidden = false;
    flow_.phase = Phase::Lane;
    memory_->b(0x91b4, 0);
  });
}

/// The next player, the next ball, or the end of the game (pd:1844).
void BallFlow::next() {
  dreams::PdMemory& m = *memory_;
  if (m.b(kExtraBall) == 0) {
    const u8 next = static_cast<u8>(m.b(pd::playerIndex) + 1);
    m.b(pd::playerBit, static_cast<u8>(m.b(pd::playerBit) << 1));
    m.b(pd::playerIndex, next);
    if (m.b(kLastPlayer) < next) {  // every player has had this ball
      m.b(kBallIndex, static_cast<u8>(m.b(kBallIndex) + 1));
      m.b(kBallsLeft, static_cast<u8>(m.b(kBallsLeft) - 1));
      if (m.b(kBallIndex) == m.b(kBallsInGame)) return gameOver_();
      m.b(pd::playerIndex, 0);
      m.b(pd::playerBit, 1);
    }
  }
  flow_.player = m.b(pd::playerIndex) + 1;
  flow_.ballNumber = m.b(kBallIndex) + 1;
  if (flow_.ballNumber > 1 || flow_.player > 1) flow_.mayJoin = false;
  begin();
  if (!m.deluxe) {  // (1993's pd:1867 draws the ball and all the layers again; Deluxe's pd:17c0 does not)
    m.w(0x9211, m.w(0x9211) | 1);
    m.b(0x7c4a, m.b(0x7c4a) | 3);
  }
}

}  // namespace encore
