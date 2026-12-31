#include "engine/dreams/GameOver.h"

#include <utility>

#include "engine/dreams/FlowCodes.h"
#include "engine/dreams/NameEntry.h"

namespace encore {
namespace {

namespace pd = dreams::at;
using namespace dreams::flow;
using Mode = FlowState::Mode;

}  // namespace

/// The game is over (pd:1926): the names of those who beat a best score are asked for, one after the other
/// (pd:1a64), and then each player's score is shown, the last player first, for 70 frames and the next text
/// for 17, four times round, before the attract mode.
void GameOver::begin() {
  flow_.mode = Mode::Over;
  flow_.mayJoin = false;
  flow_.hidden = true;
  memory_->b(kJingleRequest, kGameOverJingle);
  if (probing_) {  // (the referee runs PD.EXE's next state, the game over, as a step of its own)
    pending_ = true;
    return;
  }
  overNames(0);
}

void GameOver::probeOver() {
  if (!std::exchange(pending_, false)) return;
  overNames(0);
  script_.frame();  // (the last frame of the ball lost's own, where this state would have begun)
}

void GameOver::overNames(int player) {
  if (player >= flow_.players) return overBegin();
  const Bcd s = score_(player);
  if (const int rank = bestRank(best_, s); rank >= 0) startName(player, rank);
  else if (longFloor_ && !s.isZero() && s > *longFloor_) startName(player, -1);  // (only the anthology's list has a place for it)
  script_.after(0, [this, player] { overNames(player + 1); });
}

void GameOver::overBegin() {
  dreams::PdMemory& m = *memory_;
  putBest_();  // (pd:0e45)
  rules_->gameOverReset();
  m.b(0x8f5e, static_cast<u8>(flow_.players - 1));
  m.b(pd::playerCount, 0xff);  // no game is on
  m.w(0x8f5a, 4);
  flow_.mode = Mode::Over;
  overShow(4, flow_.players - 1);
}

void GameOver::overShow(int rounds, int player) {
  dreams::PdMemory& m = *memory_;
  const u16 record = static_cast<u16>(pd::players + player * pd::playerSize);
  m.w(pd::playerRecord, record);
  m.b(0x6645 + 7, static_cast<u8>('1' + player));
  rules_->showTextAt(0x6645);
  rules_->showNumberAt(record, 8, 6);
  const auto frames = [this](int n) {  // (each time round pd:1998's loop begins with the picture's wait)
    script_.after(1, [] {});
    script_.until([n]() mutable { return --n <= 0; });  // (the lamps move each frame of this mode as it is)
  };
  frames(0x46);
  script_.after(0, [this] { rules_->showTextAt(memory_->w(0x89ae)); });
  frames(0x11);
  script_.after(0, [this, rounds, player] {
    if (player > 0) return overShow(rounds, player - 1);
    if (rounds > 1) return overShow(rounds - 1, flow_.players - 1);
    finish_();
  });
}

void GameOver::startName(int player, int rank) {
  entry_ = NameEntry(player, rank);
  flow_.mode = Mode::Name;
  memory_->b(kJingleRequest, 1);
  script_.until([this] {
    if (!entry_.done()) return false;
    const Bcd s = score_(entry_.player());
    if (const int rank = bestRank(best_, s); rank >= 0) {
      for (int i = static_cast<int>(best_.size()) - 1; i > rank; --i) best_[static_cast<std::size_t>(i)] = best_[static_cast<std::size_t>(i - 1)];
      best_[static_cast<std::size_t>(rank)].score = s;
      best_[static_cast<std::size_t>(rank)].name = entry_.letters();
      putBest_();
    }
    named_(entry_.player(), entry_.letters());
    flow_.mode = Mode::Over;
    return true;
  });
}

}  // namespace encore
