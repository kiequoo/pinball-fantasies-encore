#pragma once
// The game over (pd:1926): the names of those who beat a best score are asked for, one after the other (pd:1a64), and then each
// player's score is shown, the last player first, for 70 frames and the next text for 17, four times round, before the attract
// mode. Steps of the script of waits; the game's part (a score, the table of best scores kept, the end of the machine) is called.
#include <array>
#include <functional>
#include <memory>
#include <optional>

#include "engine/dreams/FlowState.h"
#include "engine/dreams/NameEntry.h"
#include "engine/dreams/PdRules.h"
#include "engine/dreams/WaitScript.h"
#include "engine/Values.h"
#include "game/Config.h"

namespace encore {

class GameOver {
 public:
  struct Calls {
    std::function<Bcd(int player)> score;
    std::function<void()> putBest;  ///< the best scores into the program's table and the texts that show them (pd:0e45)
    std::function<void(int player, const std::array<u8, 3>& letters)> named;  ///< initials typed for a best score
    std::function<void()> finish;   ///< the end of it all: back to the attract mode
  };
  /// The memory and the rules are held as their owner holds them (the rules are made again with each game); `probing` is
  /// read each time: it is set when the referee runs PD.EXE's flow beside this one.
  GameOver(const std::unique_ptr<dreams::PdMemory>& memory, const std::unique_ptr<dreams::PdRules>& rules, WaitScript& script,
           FlowState& flow, HighScores& best, NameEntry& entry, const bool& probing, const std::optional<Bcd>& longFloor, Calls calls)
      : memory_(memory), rules_(rules), script_(script), flow_(flow), best_(best), entry_(entry), probing_(probing), longFloor_(longFloor),
        score_(std::move(calls.score)), putBest_(std::move(calls.putBest)), named_(std::move(calls.named)),
        finish_(std::move(calls.finish)) {}

  /// The last ball is counted: the game is over.
  void begin();
  /// The referee's game over: with the flow run beside PD.EXE's, it begins as a step of its own, once the ball lost's last frame is over.
  void probeOver();

 private:
  void overNames(int player);
  void overBegin();
  void overShow(int rounds, int player);
  void startName(int player, int rank);

  const std::unique_ptr<dreams::PdMemory>& memory_;
  const std::unique_ptr<dreams::PdRules>& rules_;
  WaitScript& script_;
  FlowState& flow_;
  HighScores& best_;
  NameEntry& entry_;
  const bool& probing_;
  const std::optional<Bcd>& longFloor_;  ///< a score above it is asked a name for even where it takes no place among the four
  bool pending_ = false;
  std::function<Bcd(int)> score_;
  std::function<void()> putBest_;
  std::function<void(int, const std::array<u8, 3>&)> named_;
  std::function<void()> finish_;
};

}  // namespace encore
